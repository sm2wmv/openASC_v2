# 60 m, 6 m and configurable band segments

This work is on `codex/bands-segments`. The pre-change checkpoint is
`codex/checkpoint-before-band-segments` at `a8b8fc8`. No release package is made
for this branch yet. Amplifier-control and FinnPA are unchanged.

## Configuring segments

In **TX Antennas**, select the band and set **Segments in use** to **1–5**.
Each active row has **From kHz**, **To kHz** and **Outputs** together. Reducing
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
  remain, as do the power-off command restrictions. No automatic tune is added.

## Upgrade and storage

Front-panel `2.1.0-dev` and `2.1.1-dev` use EEPROM/readback **layout 6**. A full
configuration upload is required when upgrading from an earlier layout, such
as `2.0.7`. Updating from `2.1.0-dev` to `2.1.1-dev` preserves the layout and
needs no new configuration upload. The Configurator imports old INIs and
readback versions 1–5, retaining their original two-segment limits and routes.
Missing 60/6 m entries default to one segment with no outputs. INI format 2
stores `SegmentCount` and five `Segments` entries per band. Older Configurators
must not be used to program this firmware or edit these files.

Before writing, the Configurator requests `READ_INFO` and verifies the version,
record sizes, band count and CRC. This prevents even table writes on unsupported
firmware; the original firmware ignored extra bytes on table-create requests.
Capabilities are available even if the EEPROM is blank or uses an older layout.
Actual record readback still validates EEPROM pointers and data.

Upload starts with `0x12 [6]` and finishes with `0x12 [6,1]`. Starting clears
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
| Eleven band records, five segment slots each | 6,656 | 1,408 |
| Device settings and extensions | 8,064 | 256 |
| Runtime preferences | 8,320 | 128 |
| Forty-four submenu slots | 8,448 | 11,264 |
| **Total allocation** | | **19,712** |

This leaves **13,056 bytes** beyond the allocation on the 32,768-byte EEPROM.
The actual records use at most **10,405 bytes**, including the table and all
submenu slots populated with the larger stack type. Selecting fewer segments
does not shrink these fixed EEPROM slots. Only the active band's 105-byte
record is cached in RAM; all-band frequency envelopes use 44 bytes.

## Validation

Host regressions cover five-segment boundaries, one-segment bands, gaps,
invalid counts, CAT entry into the correct segment, TX deferral, RX 60 m routing,
new band locks/LEDs/BCD decoding and manual cycling. Actual Configurator frames
are replayed through the firmware command handler for counts 1–5 and local INI
examples. Existing driver code and bus receiver tests verify retained common
outputs during release/add handoffs. Qt tests cover GUI/INI/readback, unsupported
firmware rejection before writes, Controller commands/status and unchanged map
dimensions. Physical hardware qualification is still pending.
