# 60 m, 6 m and configurable band segments

The integration front panel and Windows Configurator support up to six
segments per band. Only these two components need updating for S6.
The motherboard, WMV bus protocol, bootloader and FinnPA are unchanged.

## Configuring segments

In **TX Antennas**, select the band and set **Segments in use** to **1–6**.
Each row has **From kHz**, **To kHz**, **Outputs** and **AMP TUNE**. Reducing
the count disables the unused rows but retains their values in the GUI, INI
and box readback. The count is independent for every band. **Default limits**
divides that band's default range evenly across the selected number of rows;
it leaves the output assignments unchanged. Limits remain editable.

A single segment covers the whole configured range. For multiple segments,
each lower limit is inclusive and its upper limit is exclusive, except the
last segment's upper limit is inclusive. At a shared boundary the next segment
takes over. Gaps select no segment and inhibit PTT; overlapping legacy ranges
keep the earlier row's priority. In CAT Auto mode the initial band selection
uses the frequency's actual segment, without briefly applying segment 1.
Manual/BCD segment selection cycles through only the enabled rows.
Assign **Select segment 6** to an external keypad or AUX button to override
CAT until a band change or explicit **None**. The box displays `S6*`.
This action uses ID 73. The separate **Amp tune to segment 6** action
still addresses the amplifier only. Leave AMP TUNE off for S4–S6 with a
three-preset FinnPA. The box can still select those relay routes.

Example: segment 1 `7000–7100`, outputs `2,3,4@5`; segment 2 `7100–7300`,
outputs `2,3,5@5`. At 7100 kHz, outputs 2 and 3 on board 5 remain active.
Output 4 is released, acknowledgements are awaited, then output 5 is activated
after the existing 5 ms release guard. PTT remains inhibited through the TX
route transaction. Changes requested during TX wait for TX to end. RX antenna
and RX band routes retain their independent, non-inhibiting behavior.

Selective updates apply to the **band segment output group**. TX antenna and
submenu route groups retain their existing switching behavior; this is not
reference counting for physical outputs shared between different route groups.
Use consistent output assignments across those groups.

**RX Antennas** now includes a **60 m** band-output row, in addition to the
existing 160/80/40/30 m rows. Its stored slot is appended after the four legacy
slots so their meaning is retained.

## Let a support box join the RUN band

In the RUN box configuration, open **TX Antennas → Active band locks** and
check **Allow other boxes to join later**. The checkbox applies to all bands
on this box and defaults to off for existing INI files and EEPROM records.
Keep the RUN box's normal band locks checked.

With RUN on a band first, a support box with its own same-band lock disabled can
join without interrupting RUN. If support is already on the band, RUN's entry
check still blocks it. This also applies if RUN leaves and tries to return.
The decision uses the band reported in each box's normal WMV ping. Cross-band
locks and the separate PTT interlock continue to operate.

Use the 9A DX front-panel build `2.2.3-9A-F1` and the matching Configurator
to enable the option on RUN. The support box uses its existing firmware and
configuration. The Configurator can still write 9A DX layout 10 when the
option is off. Enabling it requires layout 11 and is checked before any write.

## Compatibility and controls

- Legacy band IDs 1–9 are unchanged. 60 m is ID 10; 6 m is ID 11.
- 60 m lights the 80 m and 40 m LEDs; 6 m lights the 12 m and 10 m LEDs.
- Controller band selection, Auto status, peer occupancy labels, power-meter
  settings and rotator map configuration include both bands. The map remains
  800×600. Missing new-band map entries do not inherit another band's rotators.
- Other front panels that need to recognise 60/6 m occupancy and band locks
  must also understand IDs 10/11. Legacy boxes do not gain that support merely
  by sharing the bus.
- Existing drivers and motherboards can handle selective band-output changes.
  The original driver has no handler for `DEACTIVATE_BAND_OUTPUT` (`0x19`), so
  removal uses its existing per-owned-output release command `0x17`; additions
  use `ACTIVATE_BAND_OUTPUT` (`0x18`). No new WMV command or extra polling is used.
- BCD code `0xA` maps to 6 m. 60 m requires CAT or manual selection because
  radios can share the same BCD code for 5 and 7 MHz. See the BAND DATA table in
  the [Yaesu FTX-1 manual](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/FTX-1_OM_ENG_EH084M201_2506E-DS.pdf).
- The unchanged amplifier firmware has nine band slots. New IDs are not sent
  in amplifier band/tune commands. Existing operate-mode band mismatch inhibits
  remain, as do the power-off command restrictions.

## Upgrade and storage

Back up the box configuration before upgrading. Existing five-segment
settings in EEPROM layout 6 load without an initial rewrite. The panel
recognizes 105-byte band records and returns an empty S6 when reading
them back. An upgrade from a pre-layout-6 release requires a full upload.

The Configurator reads setup versions 1–12. With no S6 data or assignments,
it saves INI format 3 and sends the five-slot protocol (v10, or v11 with
**Allow other boxes to join later**). Enabling S6, retaining data in the
disabled sixth row or assigning **Select segment 6** requires setup v12
and saves INI format 4. Before reverting to older firmware, restore a
compatible configuration without S6 and keep a backup of the six-row INI.

Before writing, the Configurator requests `READ_INFO` and verifies the version,
record sizes, band count and CRC. This prevents even table writes on unsupported
firmware; the original firmware ignored extra bytes on table-create requests.
Capabilities are available even if the EEPROM is blank or uses an older layout.
Actual record readback still validates EEPROM pointers and data.

Upload starts with `0x12 [version]` and finishes with `0x12 [version,1]`. Starting clears
the MCU's ready marker; completing requires all eleven band and antenna records
and the RX, settings, radio and sequencer records to have been saved successfully.
An incomplete upload remains in setup after restart. Resend the full configuration;
there is no second EEPROM bank for rolling back a partially written upload.

| External EEPROM allocation | Address | Reserved bytes |
| --- | ---: | ---: |
| Table | 0 | 256 |
| Eleven antenna records | 256 | 5,632 |
| RX antennas including 60 m route | 5,888 | 512 |
| Radio settings | 6,400 | 128 |
| PTT sequencers | 6,528 | 128 |
| Eleven band records, six segment slots each | 6,656 | 1,408 |
| Device settings and extensions | 8,064 | 256 |
| Runtime preferences | 8,320 | 128 |
| Forty-four submenu slots | 8,448 | 11,264 |
| **Total allocation** | | **19,712** |

This leaves **13,056 bytes** beyond the allocation on the 32,768-byte EEPROM.
Each packed band record grows from 105 to 125 bytes inside a 128-byte slot.
This uses 220 additional bytes across the eleven records without moving any
addresses. Only the active band's record is cached in RAM. The eleven
frequency envelopes still use 44 bytes.

## ATmega2560 front-panel RAM

These figures apply to the WMV2 USB-update build with the gateway enabled.
The five-segment baseline is `e0969a6`. The initial S6 image at `4b64eaa`
has update CRC-32 `238C1AD7`. The S6 image with A and B has CRC-32 `A88B667F`.

| SRAM in bytes | Five segments | Initial S6 | S6 with A and B |
| --- | ---: | ---: | ---: |
| Static allocation | 7,413 | 7,433 | 7,012 |
| USB loader handoff | 16 | 16 | 16 |
| Stack space out of 8,192 | 763 | 743 | 1,164 |
| Estimated deepest foreground path | 387 | 364 | 322 |
| Largest single interrupt, including callees | 92 | 92 | 92 |
| Estimated peak including interrupt | 479 | 456 | 414 |
| Estimated remaining margin | 284 | 287 | 750 |
| Margin with 600 bytes budgeted for stack | 163 | 143 | 564 |

A frees 233 bytes of static RAM by putting the LCD labels and five font
descriptors in flash, keeping the panel millisecond clock without its unused
scheduled event queue, and building the debug stream only when enabled.
Servicing Ethernet sockets separately from the receive callback also reduces
the estimated peak stack use by 42 bytes. Both clients remain available.

B frees a further 188 bytes of static RAM. The panel checks the 164-byte
EEPROM address directory against flash in three reads of 64, 64 and 36 bytes.
It computes fixed offsets for record access. All EEPROM slots stay in place.
A failed setup write stops the upload even if the previous directory still
reads back correctly. Compact relay state retains all destination addresses
and uses the existing band output tracker. UART buffers are unchanged.

For this estimate, compile with AVR GCC 5.4.0, the update build's `-Os`
flags and `-fstack-usage`. Check the application ELF with `avr-size -A`,
`avr-nm -nS` and `avr-objdump -d`. The application stack starts at
`0x21EF`. GCC includes the three-byte return address in these frame sizes.
Count an interrupt on top of the foreground path. The linked application
uses no heap and only enables interrupts in main. The loader runs separately.

The deep path considered is an Ethernet AUX command forwarded to the menu
that saves a CAT power setting to EEPROM. It includes both calls to
`controller_remote_receive`, the 64-byte EEPROM comparison buffer and TWI.
The busiest interrupt path considered is WMV receive through
`wmv_rx_byte` and `prune_messages`. The estimates account for tail jumps
and for arguments held on the stack only during particular calls. Summing
full frames even across tail jumps and transient arguments gives about
564 bytes for five segments, 539 for the first S6 build and 497 with A and B,
including one interrupt. Allowing 600
bytes is an engineering reserve for these builds. A hardware stack
watermark under load would be needed to measure the actual peak.

The initial S6 build reuses the idle current-band buffer for the
startup scan. The scan frame
falls from 113 bytes to 6. Reusing the status text buffer saves 25 bytes
on the display path. In-place radio settings edits save 23 bytes on the
deep EEPROM path. These savings occur on different paths.

## Validation

Host regressions cover six-segment boundaries, one-segment bands, gaps,
invalid counts, CAT entry into the correct segment, TX deferral, RX 60 m routing,
new band locks/LEDs/BCD decoding and manual cycling. Actual Configurator frames
are replayed through the firmware command handler for counts 1–6 and local INI
examples. Existing driver code and bus receiver tests verify retained common
outputs during release/add handoffs. Qt tests cover GUI/INI/readback, unsupported
firmware rejection before writes, Controller commands/status and unchanged map
dimensions. For A and B, 339 simulated LCD frames matched the initial S6
build byte for byte. Tests cover table corruption, failed reads and writes,
and all ten output routes at capacity. Physical hardware qualification is
still pending.
