# Peripheral firmware review

The original December 2026 peripheral review and the WMV2 bus update builds
are now on `codex/main-integration`. The update builds have been tested in
software. Physical testing with isolated outputs is still required.

## Scope and compatibility

The current build uses numbered [WMV2](WMV_PROTOCOL.md) on the front panel,
drivers, rotators, power meters and amplifier boards. Upgrade all participants
on one bus together. See the [migration guide](BUS_UPDATES.md) for the
distinction between ISP and bus updates. The motherboard uses its own link.

For an installation that still uses the original WMV bus, the
[December 17 prerelease](https://github.com/sm2wmv/openASC_v2/releases/tag/v2.2.3-9adx.20261217)
retains the original frame format. The optional [SK3W buttons](CONFIGURATOR.md#sk3w-antenna-buttons)
work with that release and older driver boards. The startup and TX/RX
limitations of those drivers still apply.

The FinnPA review below covers the existing control
board. The separate amplifier-control project remains independent.

No QPN framework code was changed. Generated board state machines and their matching
QM model files have only these confirmed timer fixes:

* Rotator brake delays retain their full 16-bit value instead of wrapping at 256 ticks.
* Amplifier state timers are disarmed when leaving their state. The transmitting
  state ignores an already queued idle timeout. Cancelled cooldowns cannot later
  switch off an amplifier that has returned to service. Normal idle shutdown remains.

## Fixes and scheduling

**Bus maintenance:** timer ISRs accumulate elapsed milliseconds. Foreground code
ages presence records at 100 ms and sends the existing PING every 1.5 seconds.
Queue pressure defers the PING without a busy loop or a burst of catch-up messages.
The bus core owns SYNC; applications no longer send duplicate synchronization frames.
The ATmega32 adapter handles its UART register selector and interrupt names.

**EEPROM:** the shared rotator/general-I/O writer keeps a separate active cursor
and resets CRC for each queued context. Repeated saves cannot corrupt the queue or
lose a later job. Queued readback returns the current RAM contents. Unchanged bytes
are skipped. Only the EEPROM-ready interrupt is masked while changing its queue;
bus interrupts remain available. EEPROM record layouts and calibration data stay unchanged.

**Rotator boards:** ADC/timer values are captured atomically, conversion results
are consumed only when ready, calibration division checks zero/invalid spans, and
heading/speed math uses wide intermediates. The no-target sentinel is retained in
status messages. Bus/ASCII commands validate lengths, indexes and numeric ranges.
Assertion messages use bounded buffers instead of large/unbounded stack copies.

**Serial rotators:** a complete command is queued to the UART, with no blocking
byte waits or 100 ms delays. Replies are parsed in foreground with length, digit,
range, UART-error and timeout checks. Stop cancels an older queued heading and is
sent after the current serial frame. Heading queries and status updates remain
at one-second intervals. Startup no longer publishes a fabricated heading, and
status stops after three seconds without a valid reply. Existing absolute-heading
and Stop commands are supported; CW/CCW remains unimplemented on this adapter.
Prosistel's existing 20-degree installation offset is retained.

The three-digit serial command encoding was checked against the
[Green Heron RT-21 manual](https://www.greenheronengineering.com/wp-content/uploads/2019/04/RT-21_Manual_current.pdf)
and [Prosistel protocol description](https://www.iz3mez.it/software/Prosistel/USB-RS232philosophy.pdf).

**SK3W amplifier controller:** a rejected band request leaves the previous band's
ownership intact. Startup samples the TX input state, and timer fixes above prevent
the idle shutdown from turning off an amplifier during TX.

**Power-meter pickups**

Both pickups schedule a WMV `0x70` report every 100 ms while active. Timer 0
runs at 960 Hz, so 96 ticks give ten reports per second. A WMV2 report is 19
bytes on the wire. At 57,600 baud, 8N1, ten reports take about 33 ms of wire
time per second per active pickup, excluding slot waits. The two extra bytes
cost about 3.5 ms per second per active pickup and add no extra frames.
The idle interval remains 2,000 ticks (about 2.08 seconds) and calibration builds
keep their slower reporting rate. The sensor wakes on RF and retries a busy
queue without sending a burst to catch up.

The first seven payload bytes retain their original meaning. All two-byte
fields are unsigned, most significant byte first.

| Offset | Bytes | Measurement |
| --- | --- | --- |
| 0 | 1 | Pickup type |
| 1 | 2 | Forward watts, latest four pairs |
| 3 | 2 | Reflected watts, latest four pairs |
| 5 | 2 | Filtered VSWR times 100 |
| 7 | 2 | Highest sampled forward watts since the previous queued report |

A peak uses individual calibrated forward readings, including those between
bar updates. It survives a full queue and clears on successful enqueue,
measurement reset, band change or maintenance hold. The transmitted peak is
at least the live reading when an averaging block crosses a report boundary.
The display controls how long to hold the marker and text. The filled bar,
reflected power and VSWR use the original fields. Short peaks between ADC
conversions can still be missed.

Update the front panel, Controller, Status Panel and bus analyzer before
installing new pickup firmware. These readers accept both seven and nine
bytes, using live watts as the peak input on older pickups. Older PC software
and the station overview can discard reports longer than seven bytes.

For each REF sample, the firmware interpolates between the two adjacent FWD
readings at the REF acquisition time. It first converts the ADC readings to
linear watts using the board's original voltage scale and calibration. A band
change or invalid measurement clears the filter.

* **V1** uses the [ATmega32 ADC](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/ATmega32A-DataSheet-Complete-DS40002072A.pdf#page=204)
  with the internal 2.56 V reference and a 115.2 kHz ADC clock. The interrupt
  collects ADC0, ADC1 and ADC0 back-to-back. The first conversion after ADC
  startup is discarded. Each triplet is timestamped using Timer 1. Four triplets
  span about 25 ms. Both the whole tick and the fraction of a tick vary to
  reduce repeated sampling at the same point on a periodic waveform.
  Frequency capture collects four edges for three period measurements, then
  masks its interrupt until rearmed. The timer continues to run throughout.
* **V2** alternates FWD and REF using single conversions at the 860 SPS setting
  on the [ADS1115](https://www.ti.com/lit/ds/symlink/ads1115.pdf). The firmware
  checks the ready bit and channel. Only the pickup's local I2C bus runs at
  388 kHz (TWBR 11 at 14.7456 MHz). Reading status and data and starting the
  next conversion take about 0.33 ms on the wire. The programmed waits range
  from 1.35 to 2.50 ms. A four-pair block spans about 14-22 ms plus processing
  time. Each set of three successive blocks includes short, medium and long
  waits. A short step halfway through each block further reduces the chance
  of repeatedly sampling FWD in a trough and REF at a peak. A converter error
  or excessive gap triggers a retry after about 40 ms.

Both boards use the same VSWR filter, separate from the live power values.

1. At key-down, start a fresh block at the first FWD reading at or above 10 W.
   A pair qualifies if both FWD readings are at least 10 W and differ by no
   more than 25% of the smaller reading.
2. Take the median of three qualifying REF/FWD ratios. If all four pairs
   qualify, keep the larger of the two overlapping medians. When modulation
   leaves fewer than three qualifying pairs, use the ratio of the two power
   sums over the same block.
3. V1 starts with the lower of two block estimates. V2 waits until three
   blocks are available before reporting, including after a band change or
   a drop below the measurement floor. Both then use a rolling median of three.
   If a block differs from that estimate by more than 5% in power ratio,
   limit it to the strongest REF divided by the strongest FWD in the same
   interval. This check can only reduce an estimate.
4. Keep the highest confirmed VSWR until a packet is queued while RF remains
   present. A block averaging below 10 W clears the history and reports zero
   VSWR. FWD and REF always follow the most recent block, so their ratio can
   differ from the VSWR in that packet.

Adjust the measurement floor and allowed FWD variation at compile time with
`VSWR_MIN_FORWARD_W` and `VSWR_MAX_CHANGE_PERCENT` in
`uC/powermeter/power_filter.h`.

The channels still sample at different times. Rapid modulation can skew VSWR
and brief faults can be missed. Before relying on the trip, compare the pickup
with a reference meter at low power above the measurement floor, using a dummy
load and a known mismatch. Check keying, steady carrier and SSB. On v2, verify
that the installed pull-ups and wiring allow reliable 388 kHz transfers.
Keep independent protection in place.

The standard host tests simulate v1 ADC and capture interrupts, and exercise
both pickup versions with changing power, queue delays and conversion errors.
After `python tools/test.py`, the executable `build/tests/sensor-v2-acquisition`
has three longer simulations, each using seven different transfer delays.

* `--stress` sweeps 1-1000 Hz sinusoidal power variation at 95% depth on
  1.5:1 and 3:1 loads. It reports the range of peak VSWR values times 100.
* `--phases` repeats the sweep at four starting phases for one second each.
  Each case checks whether any report reaches the 2.5:1 test reference.
  The station's configured trip level is independent of this test.
* `--keying` counts 3:1 faults reported for 40 and 60 ms carriers from idle,
  including reports queued in the 250 timer periods after key-up. Bursts
  shorter than the confirmation window can end before a report is queued.

With `PICKUP_UNIT_ID_2` the four-phase test peaked at 1.93:1 on the 1.5:1
load. Peaks for the 3:1 load ranged from 2.76:1 to 8.74:1. Rapid modulation
can still exaggerate a mismatch. The keying test reported 700 of 700 bursts
at 60 ms and 577 of 700 at 40 ms. At 40 ms that ranged from 100 of 100 at
nominal timing to 37 of 100 with 0.52 ms extra delay per conversion. A report
can arrive after the carrier ends. These results apply to the simulated
waveforms only. The model samples instantaneous power at conversion start
and omits the detector and ADC bandwidth, electrical effects and actual WMV
bus delays.

Calibration diagnostics use framed WMV ASCII messages instead of raw text on the
bus UART. Diagnostic/console output can be dropped when queues fill; it never
blocks relay or normal bus service.

## Builds

### Bus updates

Build the gateway and the complete set of 18 follower profiles with the
following commands. Keep the Configurator and the panel application from
the same integration revision.

```text
python tools/build.py updates
python tools/build.py bus-updates
```

For pickup bootloaders on Windows, select Atmel Studio 7's AVR GCC 5.4.0
using `--compiler` or `AVR_CC`. WinAVR 4.3.3 can build the standalone pickup
applications, but its pickup loader exceeded the 4 KiB boot section in testing.

The first command writes the panel and motherboard files to `build/updates/`.
The second writes a combined `<stem>-isp.hex` and an application
`<stem>.ascfw` for each profile to `build/bus-updates/`. Install the combined
image once by ISP with the matching boot fuses. For later transfers, select
**Device > Update firmware > Bus unit** and use the matching `.ascfw`.
One transfer can select one follower or several that use the same file.
See the [installation guide](BUS_UPDATES.md) for the station checks.

| Rotator file stem | Profile | Crystal | Follower addresses |
| --- | --- | --- | --- |
| `rotator_sj2w_genio` | `0x12` | 14.7456 MHz | 10–25 |
| `rotator_sk3w` | `0x13` | 14.7456 MHz | 2–15 |
| `rotator_sj2w` | `0x14` | 7.3728 MHz | 10–25 |
| `rotator_rs232_alfaspid` | `0x15` | 7.3728 MHz | 10–25 |
| `rotator_rs232_prosistel` | `0x16` | 7.3728 MHz | 10–25 |
| `rotator_rs232_green_heron` | `0x17` | 7.3728 MHz | 10–25 |

The two SJ2W boards need different firmware even at the same address.
All six rotators use the ATmega128. Stop all motion and isolate RF and
motor power. Keep the RS-232 controllers powered for feedback throughout
maintenance, including when a different board is the target. A bare
adapter with normal firmware cannot confirm a hold. The separate
`rotator_rs232_bench` fixture has its controller UART disabled and can
only participate as a passive peer. Leave its controller disconnected.

Both generations of ATmega32 pickups use a 14.7456 MHz crystal. Append
the calibration suffix to the prefix in this table to form the file stem.
The profile IDs correspond to the suffixes in the listed order.

| Pickup file prefix | Calibration suffix | Profile | Follower addresses |
| --- | --- | --- | --- |
| `sensor_unit_PICKUP_UNIT_ID_` | `1` or `2` | `0x20`, `0x21` | 16–31 |
| `sensor_unit_v2_PICKUP_UNIT_ID_` | `1` or `2` | `0x22`, `0x23` | 2–15 |
| `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_` | `160M`, `80M`, `40M`, `20M`, `15M`, `10M` | `0x24`–`0x29` | 2–15 |

For example, V1 ID 1 uses `sensor_unit_PICKUP_UNIT_ID_1-isp.hex` for the
first installation and `sensor_unit_PICKUP_UNIT_ID_1.ascfw` thereafter.
The calibration belongs to the physical pickup. The DIP switches set its
address independently. V1 adds 16 to the switch value and V2 adds zero.
A V2 master at address 1 can participate in a hold but cannot be a target.
Every address must be below the SYNC slot count. Address 31 needs at least
32 slots. Changing pickup generation or calibration requires the matching
combined image by ISP. A bus transfer preserves the installed profile.

### Standalone application builds

The following commands build applications without bus bootloaders. The
standalone pickup applications can join a hold as passive peers. Choose
the combined images above for boards that will receive bus updates.

```text
python tools/build.py all
python tools/build.py rotator_sj2w
python tools/build.py rotator_sj2w_genio
python tools/build.py rotator_sk3w
python tools/build.py rotator_rs232_alfaspid
python tools/build.py rotator_rs232_prosistel
python tools/build.py rotator_rs232_green_heron
python tools/build.py general_io_sk3w
python tools/build.py sensor_unit
python tools/build.py sensor_unit --calibration PICKUP_UNIT_ID_1
python tools/build.py sensor_unit --calibration PICKUP_UNIT_ID_2
python tools/build.py sensor_unit_v2 --calibration PICKUP_UNIT_ID_2
```

Match the hardware generation and existing pickup calibration before programming
by ISP. Both generations participate in the station hold during bus updates.

* **V1** uses `PICKUP_UNIT_ID_1` for the small FT140-61 pickup and
  `PICKUP_UNIT_ID_2` for the larger FT240-61 pickup. The original command
  without `--calibration` still builds ID 2 in `build/sensor_unit/`.
* **V2** requires an explicit calibration. Choose `PICKUP_UNIT_ID_1`,
  `PICKUP_UNIT_ID_2` or `PICKUP_UNIT_ID_SK3W_` followed by
  `160M`, `80M`, `40M`, `20M`, `15M` or `10M`.

Explicit choices use separate directories such as
`build/sensor_unit_PICKUP_UNIT_ID_1/`. The `bus-updates` command builds both
V1 profiles and all eight V2 profiles automatically.

`peripherals` builds the nine original profiles plus FinnPA. `everything` adds
the three primary boards. For either group, `--calibration` selects only the V2
profile. V1 keeps its ID 2 default. Sensor diagnostics accept `--calibration-log`
and go in a separate directory under `build/`. No build command programs hardware.

## Validation

The [pickup loader tests](../tests/wmv_update/meter_loader_test.c) exercise
single and group transfers, calibration mismatches, interrupted writes,
SYNC loss and restart. The [serial hold tests](../tests/wmv_update/serial_hold_test.c)
exercise controller feedback and gateway admission. The original peripheral
review also covered the following checks.

* All 12 board profiles compile with warnings treated as errors using AVR GCC 4.3.3.
  All eight sensor-v2 calibration variants and both calibration-log builds compile.
* The complete host firmware suite passes, including the original WMV/driver
  compatibility checks, routing, sequencing, menus and displays.
* New tests exercise the production EEPROM queue, board state machines with the
  unchanged QPN runtime, all three serial rotator services, sensor math, ADS1115
  transactions, telemetry timing, ASCII bounds and each added AVR adapter.
* Configurator tests pass, including station INI imports, generated transfers into
  the firmware parser, SK3W save/load/readback, and repeated programming.

Physical UART timing, relays/brakes, rotator direction/limits and calibrated sensor
readings still need hardware testing. Verify the board profile and pickup calibration
before using any development image. No hardware commands were sent during this review.

See [unused-file audit](UNUSED_UC_FILES.md) for the 28 obsolete files subsequently
removed with approval. The three wiring headers, QPN, generated models and FinnPA
were retained unchanged during that cleanup.

## FinnPA controller

`python tools/build.py finnpa` and the controller makefile both select WMV2
and bus discovery. FinnPA is programmed by ISP. It supports six bands, three
segments and 16 antenna combinations. Automatic recall, band relays, mains
and HV changes require PTT idle, including the relay release tail.

For [station maintenance](BUS_UPDATES.md#finnpa-at-address-13), keep the
controller powered and the amplifier off. The controller at fixed address
13 can join single and group updates, including Driver V2 at 1. Local
tuning and PTT remain inhibited until the matching release or cancellation.
An invalid receipt inhibits controls and prevents new updates. Keep RF
isolated and investigate the stored state before attempting recovery.

**Manual tuning is supported during TX.** Once a recall completes, moving
either capacitor within its travel limits keeps READY. Stop the motors and
press Save in Local mode to store the adjusted positions. The settling
tolerance applies only during automatic recall.

The application, motors, input debounce and EEPROM saves now run in foreground.
Timer ISRs notify foreground work. The current WMV transport uses USART2
and Timer2. TX/RX closes first. Grid follows after a nominal 20 ms and drops
first on release. TX/RX opens after a nominal 10 ms tail. A new PTT edge checks
both pots before closing TX/RX, even between motor ticks. A feedback fault
drops grid immediately. If TX/RX is already closed, its release timer starts
when the external PTT input goes inactive. Re-keying cancels a pending release.

Both capacitors must finish recall, including an already-at-target motor, before
reporting completion. At the end of motion, each capacitor must be within
four ADC counts of its target for two consecutive samples. The controller
allows eight samples for settling. Out-of-range feedback, failure to settle or
five seconds without progress stops both motors and reports an error. Repeating
or changing a target during motion does not restart the stall timer. A new
valid recall or local save is required to clear a failed tune. Changing mode
stops both motors. Save is ignored with mains off, while moving or recalling.
Recall takes priority when both buttons are pressed together.

### EEPROM layout

| Area | Address | Size |
| --- | ---: | ---: |
| Preserved original band/segment table | 1 | 72 |
| Migration version/state in the old gap | 73 | 5 |
| Recovery slot number and independent CRC16 | 78 | 4 |
| Expanded TUNE then LOAD tables | 82 | 1152 |
| Preset-save recovery journal | 1234 | 9 |
| Maintenance receipt | 4080 | 16 |

An unmarked expanded table is preserved if any slot has both TUNE and LOAD
words programmed, excluding an empty 0/0 pair. Otherwise, if the original
table has a pair, the 18 original presets are copied into all 16 combination
slots. A stray byte in the expanded
area cannot prevent this copy. A migration marker lets an interrupted copy resume.
The original 72 bytes are never written. Save updates only the selected TUNE/
LOAD pair, skips unchanged values, and uses a journal to recover an interrupted
save. Byte writes are started without waiting in the main loop, preserving
PTT responsiveness. Saves queued during a previous save retain their latest
values. Each Save verifies the recovery record before touching the table and
checks the stored pair before clearing the journal. Both the original and new
journals can be replayed. A damaged new journal with a trustworthy slot
number but unrecoverable positions leaves only that slot empty. Re-establish
it manually. If recovery cannot identify the slot reliably, FinnPA preserves
the EEPROM, reports ERROR when powered, and blocks recall and Save until
the EEPROM is repaired or restored from backup.

### Setup and operation

Back up flash, EEPROM and fuse settings before a hardware trial. For rollback,
use the matching pre-upgrade flash and EEPROM backups together. The original
migration code can overwrite the expanded table again when booted. After each
mains cycle, recall a valid preset in Standby before selecting Operate. The
controller discards the previous READY indication when mains goes off. During
bench testing, check the settling tolerance against real feedback. Test local jog/save/
recall, both motors finishing, power/operate states and PTT relay sequencing
before use under RF. In Local mode, Save uses the local band/segment selectors
and the last antenna combination selected by an accepted Remote recall.
This includes an empty preset. To set up the first preset, request the
combination in Remote, switch to Local, select the band and segment, and press
Recall to select the band relay. An empty preset reports ERROR without driving
the motors. Adjust the capacitors and press Save.

The Main box sends `AMPLIFIER_TUNE` with the existing four-byte payload
`[subaddress, band, segment, combination]`. The Configurator's **Antenna
presets** setting controls the last byte for manual and automatic recalls.

- With **Antenna presets** off (default), the Main box sends combination
  `1` (A1) for every segment recall. Store one A1 preset per band and segment.
  The selected TX antennas still control the station relays. Changing them
  alone keeps the current preset, and an A1 report is valid for any TX
  combination.
- With **Antenna presets** on, the Main box sends the selected A1-A4 TX
  mask. A TX combination change triggers a recall with segment `99`, which
  keeps the amplifier on its current segment. RX and submenu selections
  share the TX preset.

The Main box makes this choice using the existing preset table and command
format. For **AMP TUNE** and TX antenna changes it waits for relay work and
PTT release, then sends the latest selection. When the amplifier report
includes a combination, it must match A1 in shared mode or the selected TX
mask in per-antenna mode.

On an original WMV installation with FinnPA revision `43a9aa3`, leave
**Antenna presets** off and set **Band segments** to **3**. That firmware
uses the segment byte directly as a table index (`0` to `2` for S1 to S3).
It ignores the combination byte and cannot process antenna-only recalls with
segment `99`. Its five-byte report supplies band, segment, power and operating
status. The Main box accepts this report without a combination field. Use
matching bus firmware throughout the station. The WMV2 integration build
requires a coordinated bus upgrade.

If FinnPA ignores an antenna recall in Local mode, the Main box waits for
feedback. A different selection can supersede an unsuccessful request.
Selecting the original antenna again requires fresh matching status. The
Main box does not send repeated recalls in response to a mismatch.

The updated front panel limits segment keys to the configured count (three
for FinnPA). In Operate, a manual segment recall inhibits PTT until a matching
READY report arrives at least one status interval (1.5 s) after the request.
The panel checks the requested preset combination when the report includes it.
An Operate/Standby command inhibits PTT immediately. With updated FinnPA
and Main box firmware, a [sequence-matched status reply](WMV_PROTOCOL.md#finnpa-operate-and-standby)
confirms the new mode without a fixed delay. Operate still requires READY,
the correct band, the applicable preset checks and all other PTT checks.
A mode reply cannot confirm a separate preset recall.

If that reply is missing or the amplifier sends only ordinary status, the
Main box waits for a fresh report at least one status interval after its
transmit queue drains. If the mode stays unchanged, two reports at least
one interval apart confirm that FinnPA declined the toggle. After four missed status
intervals (6 s) in Operate or during a mode change, it marks the amplifier
as in error and inhibits PTT until status returns. It releases an amplifier
PTT request on status loss or mains off and rejects late presses until fresh
powered status arrives. This does not clear a held footswitch. PTT commands
must address one Main box. Other senders cannot release the amplifier's held
request. FinnPA cancels queued presses and retries when the button is released.
A frame already transmitting finishes, followed by the release. Failed releases
are retried at most once per status interval. If the original box loses its bus
slot, FinnPA still broadcasts status and retains the release for that address.

Regression coverage includes every interruption point in migration and saving,
preserved old EEPROM, multiple queued saves, both motors and exact targets,
invalid commands/indices, stalled feedback, local-mode releases, timestamp wrap,
rapid PTT re-keying, queue pressure, UART loopback and the FinnPA bus adapter.
The original WMV/driver compatibility tests and Configurator tests are retained.
Physical motor speed, relay timing and analogue feedback still need bench testing.
