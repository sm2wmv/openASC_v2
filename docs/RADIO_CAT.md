# Radio CAT and transmit frequency

The TX profiles report **transmit** frequency. MP/MKV, FT-2000 and
FTDX101/K3/TS-590 include their XIT/TX clarifier; Icom uses the radio's explicit TX-frequency report without
model-specific offset calculations. They do not select a VFO, change the
radio's frequency, enable auto-info, or key the radio.

| Configurator profile | Stored model ID | Private frequency reads |
| --- | ---: | --- |
| FT-1000MP | 3 | `00 00 00 00 FA`, then `00 00 00 03 10` |
| FT-1000MKV | 4 | Same binary reads as MP |
| FT-2000 | 5 | `FT;IF;OI;` (eight-digit frequency fields) |
| FTDX101D / FTDX101MP | 6 | `FT;IF;OI;` |
| Elecraft K3 | 7 | `IF;FA;FB;` |
| Kenwood TS-590S / TS-590SG | 8 | `IF;FA;FB;FT;` |
| Icom CI-V TX (IC-7300 / IC-7610) | 9 | `FE FE <radio> E1 1C 03 FD` |

Existing model IDs 0–5 retain their meanings. Select the explicit TS-590
profile for TX-aware decoding; the existing generic Kenwood profile retains
its legacy IF-frequency behavior. The original Icom ID 1 retains its `00/03`
operating-frequency decoding, now with private polling replies. The WMV bus
protocol, setup frame format, legacy EEPROM
record sizes, band IDs and amplifier/FinnPA code are unchanged. Older firmware
does not understand the appended model IDs.

## Existing-profile audit (2026-12-04)

| Stored ID | Existing profile | Current implementation |
| ---: | --- | --- |
| 0 | Generic Kenwood | Reads `IF`; legacy operating-frequency parsing, not split/XIT aware. Use ID 8 for TS-590. |
| 1 | Legacy Icom CI-V | Reads `03`, observes `00/03`, validates five-byte BCD and radio source address. Does not resolve split TX. |
| 2 | FT-1000D | Unsupported; intentionally excluded, including firmware variants. |
| 3 | FT-1000MP | Binary flags and VFO records resolve split and TX clarifier. |
| 4 | FT-1000MKV | Same binary TX path as MP. |
| 5 | FT-2000 | ASCII FT/IF/OI select TX and apply TX clarifier. |

The audit checked the poll/parser paths and pre-rewrite source history
(`42825b8^`). The previously inactive MP/MKV/FT-2000 choices now have working
software paths and Configurator labels. FT-1000D remains **CAT unavailable**.
Stored IDs and saved settings retain their meanings. Manual/BCD operation
remains independent of CAT decoding and UART observation loss. FlexRadio
support remains deferred.

## Connection and modes

Front-panel 2.1.2 adds **USB via PC bridge** as an alternative CAT source. It
connects the existing front-panel USB/configuration port to microHAM Router's
2nd CAT port through a separate background utility. No motherboard update or
added RS232 interface is needed. See [USB CAT bridge](USB_CAT_BRIDGE.md).

With **Radio connector** selected (the default):

Connect the logger through openASC's PC-side CAT port (USART1), with the radio
on its radio-side port (USART3). This requires the existing serial interface;
it does not add USB host support. Set matching baud rate and stop bits at all
three devices, enable CAT, and choose the matching radio profile.

- **CAT-poll** observes logger replies and also reads frequency information
  during quiet intervals. The configured poll interval applies in both Auto and
  Manual; Manual keeps radio-presence monitoring without following frequency
  changes. The Configurator's **Don't poll radio during TX** is
  checked by default. Unchecking it permits read-only polls while openASC's PTT
  flags are set. Band/antenna changes still wait for PTT release. Already queued
  serial bytes and logger traffic continue to drain under either setting.
- **CAT-mon** sends no frequency polls. It needs the necessary frequency, TX selection
  and offset information in the traffic it observes. In particular, an RX-only
  frequency response cannot establish the other VFO's split TX frequency.
  An explicitly enabled RX preamp option still sends its bounded control/read
  transactions in this mode.

## MAIN preamp with RX ANT

In **RX Antennas**, select Disabled (default), IPO / Preamp off, AMP 1 or AMP 2.
This requires CAT enabled and the **FTDX101D / FTDX101MP** or **Elecraft K3**
profile. It applies only to MAIN / VFO A, irrespective of split TX selection.
Enabling RX ANT first reads the radio's MAIN frequency and preamp setting,
remembers the original, then applies the requested setting. Disabling RX ANT
restores the original. Selecting another external RX antenna while RX ANT stays
enabled does not replace the remembered original with the override.

Front-panel **2.1.4-dev** also has an **RX preamp** menu on the front panel,
with the same four choices. Press the encoder to edit, turn to choose, and press
again to save. The choice is saved in the existing CAT-options EEPROM record,
preserving the USB/radio-connector selection, and appears in Configurator
readback. CAT must be enabled with a supported radio profile; release PTT to
apply a change. With RX ANT active, a new choice is applied through a fresh
MAIN band/path check without replacing the originally saved radio setting.
Choosing Disabled restores that original in RX, even while RX ANT stays active.
Originals saved on other bands are still restored when those MAIN bands return.
The existing K3 capability fallback also applies to menu choices. A timed-out
old request does not discard a newer menu choice; its new attempt is bounded.

FTDX101 uses `PA0;` and `PA00;` / `PA01;` / `PA02;`; it never sends SUB `PA1…`.
K3 uses `PA;` and `PA0;` / `PA1;` / `PA2;`, never `PA$…`. AMP 2 falls back to
AMP 1 on K3 low bands. On 12/10/6 m it reads `OM;` and uses AMP 2 only if the
radio reports the required LNA capability. The K3's own `AR;` RX antenna path
is read, not changed, because its preamp memories depend on that path.

BCD band decoding can be used with CAT enabled for this preamp function. BCD
continues to supply the band and is polled even while a preamp transaction is
pending. MAIN CAT reads never overwrite its band or turn CAT silence into a BCD
radio-off indication. Front-panel 2.1.3 also uses matching fresh CAT data for
automatic segments in BCD mode and offers verified per-band radio power. See
[RADIO_BAND_FEATURES.md](RADIO_BAND_FEATURES.md) for fallback and menu behavior.

Original settings are kept in RAM per MAIN band and K3 RX path. A MAIN band/path
check precedes every write; restoration is sent only after that check confirms
the band and path belonging to the saved value.
The normal case restores immediately. During TX it waits for release; a saved
setting on another band waits until that MAIN band is revisited. Out-of-band,
malformed or missing replies cause no guessed write. Transactions have an
eight-second overall allowance and two-second reply limits, with no retry loop
that continuously fights manual changes. They read back writes for confirmation.
Frequency polling yields to a pending transaction and then resumes.

The inline connection tracks logger requests and preserves auto-info settings;
it never writes `AI`, `K2` or `K3` mode commands. Auto-info replies have no request
IDs and remain visible to the logger. USB mode relies on Router for client
sharing and does not change the radio's auto-info setting either.

Controlled setup/restart/shutdown requests restoration while CAT remains
available, bounded by the shutdown deadline after TX release. Unexpected reset
or loss of the radio/PC during restoration cannot guarantee restoration; no
original setting is written to EEPROM at runtime. Hardware validation remains
pending. Radio command details come from the official
[Yaesu CAT manual](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/FTDX101MP_D_CAT_OM_ENG_2308-L.pdf)
and [Elecraft programmer reference G5](https://ftp.elecraft.com/KX2/Manuals%20Downloads/K3S%26K3%26KX3%26KX2%20Pgmrs%20Ref%2C%20G5.pdf).

FT-2000 and FTDX101 use `FT` for MAIN/SUB TX selection and `IF`/`OI` for the
two VFOs and their TX clarifiers. `FA`/`FB` subsequently update the corresponding base
frequency. K3 uses IF split/XIT state and FA/FB; TS-590 uses IF/FT selection
and FA/FB, including RX on B with split TX on A. Offsets are applied in Hz
before conversion to the existing unsigned 16-bit kHz value.

### Missing-radio timeout

In front-panel **2.1.4-dev**, BCD's shared 40/60 m code selects 60 m only
while fresh CAT confirms 60 m; otherwise it selects 40 m. Elecraft K3's zero
code selects 60 m under the same CAT condition and otherwise remains None.
Other radios' zero codes and all unambiguous BCD bands retain their meaning.
Freshness is the greater of five seconds and twice the configured polling
interval plus two seconds. CAT loss/invalidated data removes the override;
this uses existing replies and adds no polling or WMV traffic. Manual band
selection still takes precedence, with radio-off detection as described below.

With CAT-poll enabled, ten unanswered response windows clear the observed
frequency and request band `None` through normal band synchronization, including
when a Controller selection has put band control in Manual. This
releases routes using the existing inhibit, PTT guards, ACKs and relay settling.
The threshold is `RADIO_POLL_MISSED_LIMIT` (10). A window is the greater of the
configured poll interval and `RADIO_POLL_RESPONSE_MS` (2,000 ms), so the default
timeout is 20 seconds from a complete valid response, or from the first polling
opportunity before any response. With the slowest 2,550 ms interval it is 25.5
seconds. Poll scheduling itself keeps the configured interval; this adds no
extra requests within each polling interval or WMV heartbeat traffic. Manual
band control now keeps the same polling cadence for radio-presence detection.

An unchanged valid frequency counts as a response. TX profiles require a refresh
of every field needed for the selected TX VFO, including selector and offset;
selector-only replies cannot indefinitely keep an old frequency alive. Noise,
partial frames and unrelated replies do not restart the allowance. PTT restarts
the full allowance after release, under either TX polling policy. CAT-mon,
disabled CAT and the ASCII auto-info monitoring fallback are excluded: a passive
radio can legitimately be silent at an unchanged frequency. With BCD band
decoding, CAT still polls and expires its auxiliary frequency without clearing
an unambiguous BCD band. The 60 m exceptions above fall back to their physical
BCD meaning. BCD uses a fresh band-None indication to clear a manual selection.
Radio-off/None restores the configured startup band-control mode, while normal
live frequency changes leave a manual selection intact.

A rejected band request now releases the selected routes without restoring
Auto. Only explicit None/radio-off requests restore the startup mode. BAND IN
USE covers both a selected band and a rejected target, including rejection
from None. It clears when a successful selection cancels that request, when
the peer moves to a non-conflicting band, or when its presence expires. Other
faults remain latched, and automatic clearing does not re-key held PTT. The
error menu shows `Clears when free` for this warning alone; its acknowledge
button cannot clear an active conflict.

Windows count unanswered polling opportunities even if UART ownership prevents
another physical request. Timeout never clears that ownership to force a retry;
late private replies must remain private. Fresh valid TX information can restore
normal AUTO selection. A stalled ASCII exchange may need a late response or
bridge reinitialization before private polling can continue; MP/MKV framing faults
already require reinitialization, and CI-V can retry at its normal safe boundary.
Existing corruption/unsupported-state handling can invalidate a band earlier.

The TX polling option is stored in INI key
`RadioInterface/radioNoPollDuringTX` and in a separate six-byte EEPROM extension.
Missing old-file/EEPROM values default to checked. Setup readback v3 exports it;
the Configurator also reads v1/v2 and supplies their previous checked behavior.

### FT-1000MP / FT-1000MKV setup

Select the existing MP or MKV profile, **4800 baud, 8 data bits, no parity,
2 stop bits**, and CAT-poll or CAT-mon. Both logger directions must pass
through openASC from the start of a CAT session: the binary radio stream has
no addresses, headers or terminators, so a radio-only monitoring tap cannot
establish message boundaries. Start the bridge before starting the logger.

Private polling requests the five-byte flags reply, then the 32-byte A/B VFO
reply. Split selects B for TX; simplex selects A. Frequency and signed TX
clarifier use 0.625-Hz units, combined before conversion to kHz. RX clarifier
alone has no effect on TX. The decoder also observes a logger's complete
1,863-byte status dump, retaining only its first 55 bytes. Monitor mode needs
flags plus both VFO records, or that complete status dump; an operating-record
read alone cannot establish split TX. Memory/QMB, memory checking/tuning and
FM repeater shift report unknown because the required TX data is not yet
implemented.

The bridge buffers complete five-byte commands and waits for each expected
reply before issuing another command. The first private request starts only
at a quiet boundary with no pending logger request or partial command. Logger
commands arriving during a private batch wait behind its 37 response bytes;
only their own replies are forwarded. Normal pacing adds roughly a tenth of
a second for a private batch. A logger's larger pacing setting can increase
this delay; openASC never changes pacing, VFO selection, split, clarifier or
PTT settings. Up to 15 complete commands can wait in the queue, including
any remaining private request.

Reply lengths are tracked for flags (five or six bytes), operating/memory
records (16), both VFOs (32), memory-channel number (one), meters (five), and
the full dump (1,863). These logger reads pass through unchanged, even with
long inter-byte pacing. Unknown command extensions are forwarded after
pending replies finish, but disable private polling and TX decoding for the
rest of that session because their response lengths are unknown.

An incomplete reply with a two-second inter-byte timeout, UART framing or
receive-overrun error, or command-queue overflow stops the binary bridge and
invalidates TX frequency. Later radio bytes stay suppressed and queued logger
commands are not transmitted. There is no safe automatic resynchronization
of an unframed stream. Stop the logger, let the radio finish transmitting,
reinitialize CAT (restart openASC), then restart the logger. Diagnostic bits
are timeout/unexpected reply `8`, UART loss `1`, and command-queue overflow
`4`; they do not create a new front-panel alarm. A foreground observation-ring
overflow only resets decoding; command ownership and logger forwarding remain
intact. Isolation assumes the radio returns the documented byte counts, in
order, without an extra device injecting bytes into the radio-side connection.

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

The TX profiles cover VFO operation, simplex, split and XIT/TX clarifier.
TS-590 and FT-2000 memory-channel operation need separate memory-TX readback;
MP/MKV memory restrictions are listed above. FT-2000 and FTDX101 FM repeater
shift need the configured shift magnitude. Those states report
unknown frequency rather than reusing the receive VFO. Frequencies above
65,535 kHz cannot be represented by the existing firmware ABI. This change
does not add bands, transverter support or a new RF safety interlock.

MP/MKV tests also exercise complete logger dumps, every documented short
reply size, long pacing, partial commands, queue overflow, observation loss,
and timeout/UART errors at every private reply byte position. FT-2000 tests
verify its eight-digit fields, split/clarifier selection and logger isolation.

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

## Protocol references

- [Yaesu FT-1000MP operating manual, CAT chapter](https://www.rigpix.com/yaesu/ft1000mp_manual.pdf): five-byte commands, response lengths and binary records (printed pages 74-83).
- [Yaesu Mark-V FT-1000MP Field operating manual](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/MARK-V%20FT-1000MP%20Field_OpMan.pdf): CAT command and record tables.
- [Hamlib MP/MKV implementation](https://github.com/Hamlib/Hamlib/blob/master/rigs/yaesu/ft1000mp.c) and [protocol constants](https://github.com/Hamlib/Hamlib/blob/master/rigs/yaesu/ft1000mp.h): corroborate 0.625-Hz frequency/clarifier units, two's-complement offsets, TX-clarifier bit 0, RX-clarifier bit 1 and five-byte flags reads across MP/MKV. Some Yaesu manual frequency examples and bit diagrams conflict; this implementation follows the working shared backend and the original MP frequency example.
- [Yaesu FT-2000 CAT reference](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/FT-2000_CAT_MANUAL_ENG_EH025H124.pdf): FT, IF, OI, FA/FB and AI; frequency fields have eight digits.
- [Yaesu FTDX101D/MP CAT reference, 2308-L](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/FTDX101MP_D_CAT_OM_ENG_2308-L.pdf): FT, IF, OI, FA/FB and AI.
- [Elecraft K3/K3S programmer's reference, G5](https://ftp.elecraft.com/K3S/Manuals%20Downloads/K3S%26K3%26KX3%26KX2%20Pgmrs%20Ref%2C%20G5.pdf): IF, FA/FB, FT and AI.
- [Kenwood TS-590S/SG command reference, revision 3](https://www.kenwood.com/i/products/info/amateur/pdf/ts590_g_pc_command_en_rev3.pdf): IF, FA/FB, FR/FT and AI.
- [Icom IC-7610 CI-V reference](https://www.icomjapan.com/support/manual/1745/): controller/radio addressing, `00/03` and `1C 03`, five-byte BCD frequency format.
- [Icom IC-7300 full manual](https://icomuk.co.uk/files/icom/PDF/advancedManuals/IC-7300_ENG_FM_12.pdf): chapter 19, TX-frequency read and antenna-controller output.
