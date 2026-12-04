# Radio CAT and transmit frequency

The new profiles report the **transmit** VFO frequency, including XIT/TX
clarifier, in both receive and transmit. They do not select a VFO, change the
radio's frequency, enable auto-info, or key the radio.

| Configurator profile | Stored model ID | Private frequency reads |
| --- | ---: | --- |
| FTDX101D / FTDX101MP | 6 | `FT;IF;OI;` |
| Elecraft K3 | 7 | `IF;FA;FB;` |
| Kenwood TS-590S / TS-590SG | 8 | `IF;FA;FB;FT;` |

Existing model IDs 0–5 retain their meanings. Select the explicit TS-590
profile for TX-aware decoding; the existing generic Kenwood profile retains
its legacy IF-frequency behavior. Icom and the older Yaesu profiles are not
expanded by this change. The WMV bus protocol, setup frame format, EEPROM
record sizes, band IDs and amplifier/FinnPA code are unchanged. Older firmware
does not understand the three appended model IDs.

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

This isolation applies to the ASCII profiles in this change, including the
legacy Kenwood profile. The existing Icom CI-V bridge is unchanged.

## Supported scope and validation

The initial profiles cover VFO operation, simplex, split and XIT/TX clarifier.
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

Validation on 2026-12-04 passed the full host suite, Configurator tests and
generated setup-frame interoperability, GCC analysis of the three CAT/UART
modules, and the ATmega2560 compiler check. The development image uses 75,854
bytes of flash and 5,420 bytes of static RAM. Build outputs remain in ignored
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
