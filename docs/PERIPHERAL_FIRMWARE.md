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

**Power-meter pickups:** no division by a zero capture period, unsigned wrap from
invalid readings, or uninitialized startup power. Reflected power comes from the
same sample as the forward peak. The original ten-sample sensor peak window is
retained, with one entry per 40 ms measurement (about 400 ms); this is separate from
the front-panel display hold settings. Changing calibration band clears old samples.
Telemetry remains 200 ms during power and two seconds when idle, with immediate
wakeup and retry when the bus queue is full.

Sensor v2 starts each ADS1115 channel conversion, waits without blocking the main
loop, and verifies completion/channel before using it. Failed reads suppress stale
telemetry and retry on the next sample. The existing ADC scaling and fitted
calibration coefficients are deliberately preserved. The
[ADS1115 data sheet](https://www.ti.com/lit/ds/symlink/ads1115.pdf) describes the
conversion-ready bit and channel selection; changing the legacy voltage scale
would require recalibrating the actual pickup.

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
