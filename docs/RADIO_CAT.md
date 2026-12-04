# Radio CAT and transmit frequency

The new profiles report **transmit** frequency. FTDX101/K3/TS-590 include their
XIT/TX clarifier; Icom uses the radio's explicit TX-frequency report without
model-specific offset calculations. They do not select a VFO, change the
radio's frequency, enable auto-info, or key the radio.

| Configurator profile | Stored model ID | Private frequency reads |
| --- | ---: | --- |
| FTDX101D / FTDX101MP | 6 | `FT;IF;OI;` |
| Elecraft K3 | 7 | `IF;FA;FB;` |
| Kenwood TS-590S / TS-590SG | 8 | `IF;FA;FB;FT;` |
| Icom CI-V TX (IC-7300 / IC-7610) | 9 | `FE FE <radio> E1 1C 03 FD` |

Existing model IDs 0–5 retain their meanings. Select the explicit TS-590
profile for TX-aware decoding; the existing generic Kenwood profile retains
its legacy IF-frequency behavior. The original Icom ID 1 retains its `00/03`
operating-frequency decoding, now with private polling replies. The WMV bus
protocol, setup frame format, EEPROM
record sizes, band IDs and amplifier/FinnPA code are unchanged. Older firmware
does not understand the appended model IDs.

## Existing-profile audit (2026-12-04)

| Stored ID | Existing profile | Current implementation |
| ---: | --- | --- |
| 0 | Generic Kenwood | Reads `IF`; legacy operating-frequency parsing, not split/XIT aware. Use ID 8 for TS-590. |
| 1 | Legacy Icom CI-V | Reads `03`, observes `00/03`, validates five-byte BCD and radio source address. Does not resolve split TX. |
| 2 | FT-1000D | No poll request or active decoder. |
| 3 | FT-1000MP | No poll request or active decoder. |
| 4 | FT-1000MKV | No poll request or active decoder. Historical code had an untested frequency helper, but the receive path did not call it. |
| 5 | FT-2000 | No poll request or active decoder. |

The audit checked the current poll/parser paths and pre-rewrite source history
(`42825b8^`). Configurator now marks IDs 2–5 **CAT unavailable**, preserving
their order and existing saved settings. Manual/BCD use is unaffected. These
entries are not newly implemented or claimed as hardware-tested support.
FTDX101, K3 and TS-590 have explicit TX-aware paths and regression coverage.
The audit also corrected the new profiles' unknown-CAT-state handling so it
cannot clear a band supplied by manual/BCD operation, including on UART loss.

## Connection and modes

Connect the logger through openASC's PC-side CAT port (USART1), with the radio
on its radio-side port (USART3). This requires the existing serial interface;
it does not add USB host support. Set matching baud rate and stop bits at all
three devices, enable CAT, and choose the matching radio profile.

- **CAT-poll** observes logger replies and also reads frequency information
  during quiet intervals. The existing poll interval and AUTO band-change
  setting govern polling. No new polls start while openASC's PTT flags are set.
- **CAT-mon** sends no commands. It needs the necessary frequency, TX selection
  and offset information in the traffic it observes. In particular, an RX-only
  frequency response cannot establish the other VFO's split TX frequency.

FTDX101 uses `FT` for MAIN/SUB TX selection and `IF`/`OI` for the two VFOs and
their TX clarifiers. `FA`/`FB` subsequently update the corresponding base
frequency. K3 uses IF split/XIT state and FA/FB; TS-590 uses IF/FT selection
and FA/FB, including RX on B with split TX on A. Offsets are applied in Hz
before conversion to the existing unsigned 16-bit kHz value.

### Icom CI-V setup

Choose **Icom CI-V TX (IC-7300 / IC-7610)** for radios implementing the common
`1C 03` read-transmit-frequency command. This is a command-family profile,
not an autodetected model list: IC-7300 and IC-7610 manuals establish the
initial protocol coverage. Other Icom models must support that command and
the same five-byte frequency format. Set the radio's CI-V address in the
Configurator hex field, for example `0x94` (IC-7300) or `0x98` (IC-7610),
matching any address change made on the radio.

Polling and monitoring both consume `1C 03`; `00/03` receive-frequency reports
cannot overwrite the TX value. No separate XIT/RIT handling is added. In
monitor-only mode, the logger must request TX frequency or the radio must
already send its antenna-controller TX reports (`CI-V Output (for ANT)`).
openASC does not enable that setting itself. The older **Icom CI-V (legacy
00/03)** choice is retained for radios without the TX command; its operating
frequency must not be interpreted as a guaranteed split TX frequency.

Use the existing serial electrical interface with the appropriate CI-V level
converter. This firmware does not add a direct USB-host connection. All
profiles, including their CI-V address, use the existing Configurator
GUI/INI/readback/write path and unchanged nine-byte radio setup payload.

## Keeping openASC polls out of the logger

The ASCII bridge tracks the commands it injected and the logger's outstanding
reads of the same commands. It inserts complete read batches only at an idle
command boundary, after at least 100 ms of silence on both ports. Logger
commands arriving during a batch follow it intact. Radio bytes still reach the
foreground frequency decoder, but owned responses do not reach the PC port.
An identical response to a subsequent logger read is forwarded normally.
Unrelated radio replies pass through.

Before its first frequency batch, openASC privately reads `AI;`. If auto-info
is enabled, it monitors that stream instead of injecting indistinguishable
extra frequency replies. It never sends `AI0;` or `AI1;` itself. Logger-issued
AI changes are tracked and preserved. In monitor mode the bridge does not add
this discovery query either.

ASCII CAT has no request IDs. After a missing/damaged reply, openASC retains
ownership rather than declaring a later poll reply to be logger traffic.
Further polls pause until the missing responses arrive or CAT is reinitialized.
A two-second wait or an error response latches UART diagnostic bit 8. This bit
is available through `usart_take_faults`; it is not a new front-panel alarm.
Errors while a private batch is pending are suppressed conservatively; an
ambiguous or lost reply can require the logger to retry its own command.
Receive corruption does not splice fragments into a frequency update.

Both Icom profiles use **controller E1** for openASC's private reads. Reserve
E1 on the bridged CI-V bus; the logger normally uses **E0**. The bridge hides
E1 echoes and replies after the first private poll, including negative,
duplicate and late replies, while still observing radio bytes for frequency
decoding. Logger-addressed and broadcast frames continue through. Addressed
replies allow retries after a two-second timeout without exposing a late reply.
Polling never injects SET commands, PTT commands or broadcast requests.

If the radio rejects a private frequency read, further polls pause until CAT
is reinitialized; the TX profile reports unknown instead of falling back to
RX frequency. If a logger uses E1 before the first private poll, openASC stays
in monitoring mode and latches diagnostic bit 16. An E1 conflict after polling
has begun also stops new polls, but the E1 filter must remain active to protect
late private replies. Correct the logger controller address and reinitialize
CAT in that case. These diagnostics are not new front-panel alarms.

## Supported scope and validation

The ASCII TX profiles cover VFO operation, simplex, split and XIT/TX clarifier.
TS-590 memory-channel operation needs separate memory-TX readback, and FTDX101
FM repeater shift needs the configured shift magnitude. Those states report
unknown frequency rather than reusing the receive VFO. Frequencies above
65,535 kHz cannot be represented by the existing firmware ABI. This change
does not add bands, transverter support or a new RF safety interlock.

Host tests cover both TX VFOs, split changes, positive/negative offsets, RIT-only
operation, kHz boundaries, malformed/overflowing frames, loss of cached state,
poll versus monitor mode, concurrent and identical logger queries, late and
damaged replies, auto-info handling, and Configurator GUI/INI/readback/write
round trips. Existing WMV and mixed-version driver tests remain in the suite.
Icom tests cover private versus logger addresses, source-address matching,
RX/TX interleaving, binary zero bytes, BCD boundaries, malformed digits,
collisions, damage at every frame position, negative replies, long unrelated
scope messages, controller-address conflicts and late replies after retry.

Validation on 2026-12-04 passed the full host suite, Configurator tests and
generated setup-frame interoperability, GCC analysis of the three CAT/UART
modules, and the ATmega2560 compiler check. Build outputs remain in ignored
`build/`; no release image/package is published.

Software validation is not radio qualification. Before deployment, capture
both serial directions with each actual radio/logger pair, exercise tuning,
split, XIT, disconnect/reconnect, radio power cycling, and competing CAT reads.
Confirm that PC captures contain only logger-requested replies (or auto-info
the logger enabled), and that the selected TX frequency/band follows the radio.
No distribution package or hardware programming is part of this change.

## Manufacturer references

- [Yaesu FTDX101D/MP CAT reference, 2308-L](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/FTDX101MP_D_CAT_OM_ENG_2308-L.pdf): FT, IF, OI, FA/FB and AI.
- [Elecraft K3/K3S programmer's reference, G5](https://ftp.elecraft.com/K3S/Manuals%20Downloads/K3S%26K3%26KX3%26KX2%20Pgmrs%20Ref%2C%20G5.pdf): IF, FA/FB, FT and AI.
- [Kenwood TS-590S/SG command reference, revision 3](https://www.kenwood.com/i/products/info/amateur/pdf/ts590_g_pc_command_en_rev3.pdf): IF, FA/FB, FR/FT and AI.
- [Icom IC-7610 CI-V reference](https://www.icomjapan.com/support/manual/1745/): controller/radio addressing, `00/03` and `1C 03`, five-byte BCD frequency format.
- [Icom IC-7300 full manual](https://icomuk.co.uk/files/icom/PDF/advancedManuals/IC-7300_ENG_FM_12.pdf): chapter 19, TX-frequency read and antenna-controller output.
