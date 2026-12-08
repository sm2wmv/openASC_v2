# Peripheral firmware review

Development changes on `codex/peripheral-firmware`, December 2026. This is a
software-validated development revision; it has not been tested on the peripheral
hardware and no delivery package was created for this review.

## Scope and compatibility

The SJ2W/SK3W rotator boards, serial rotator interface, SK3W general-I/O amplifier
controller and both power-meter pickup boards now use the current WMV core and AVR
UART adapters. Frame encoding, command numbers, addresses and payload layouts stay
compatible. No additional polling protocol or driver-board update is required for
these changes or for the optional [SK3W buttons](CONFIGURATOR.md#sk3w-antenna-buttons).
Existing documented startup/TX-RX limitations of old driver firmware still apply.

FinnPA and the separate amplifier-control project were not modified. The unused
`powermeter/display_unit` has been removed as requested.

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
python tools/build.py sensor_unit_v2 --calibration PICKUP_UNIT_ID_2
```

`PICKUP_UNIT_ID_2` is an example, not a recommended calibration for unknown hardware.
Select the existing calibration for the actual pickup: `PICKUP_UNIT_ID_1`,
`PICKUP_UNIT_ID_2`, or `PICKUP_UNIT_ID_SK3W_160M`, `_80M`, `_40M`, `_20M`, `_15M`,
`_10M`. Sensor v2 refuses to build without that explicit choice. Sensor v1 retains
its original ID-2 selection in `main.h`.

`peripherals` builds the nine original profiles plus FinnPA; `everything` also includes the three
primary boards. Pass `--calibration` when selecting either group. Sensor diagnostic
builds accept `--calibration-log` and go in a separate output directory. Output
stays under ignored `build/`; no build command programs hardware.

## Validation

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

## FinnPA follow-up (2026-12-08)

FinnPA was subsequently authorized for repair. `python tools/build.py finnpa`
builds the ATmega2560 controller; it does not program hardware. This remains the
existing six-band, three-segment, 16-antenna-combination controller, with the
same motor wiring, limits, local jog/save/recall controls and WMV commands.
Manual capacitor adjustment during TX is retained. Automatic recall, band
relays, mains and HV changes require PTT idle, including the relay release tail.

The application, motors, input debounce and EEPROM saves now run in foreground.
Timer ISRs only notify foreground work; the current WMV transport uses USART2
and timer2. PTT sequencing keeps TX/RX on first, grid on after 20 ms, grid off
first and TX/RX off after 10 ms. Re-keying cancels a pending release. Both
capacitors must finish recall, including an already-at-target motor, before
reporting completion. Feedback outside the existing limits or no progress for
5 seconds stops the motors and reports an error. Local/remote changes stop
motors so a release in another mode cannot leave one running.

EEPROM layout (byte addresses):

| Area | Address | Size |
| --- | ---: | ---: |
| Preserved original band/segment table | 1 | 72 |
| Migration version/state in the old gap | 73 | 5 |
| Expanded TUNE then LOAD tables | 82 | 1152 |
| Preset-save recovery journal | 1234 | 9 |

An existing expanded table is adopted without copying the old table over it.
If the expanded area is erased, the 18 original presets are copied into all
16 combination slots, once. A migration marker lets an interrupted copy resume.
The original 72 bytes are never written. Save updates only the selected TUNE/
LOAD pair, skips unchanged values, and uses a journal to recover an interrupted
save. Byte writes are started without waiting in the main loop, preserving
PTT responsiveness. Saves queued during a previous save retain their latest
values. Already-corrupted contents from the old wrong-address Save routine
cannot be reconstructed automatically.

Back up flash, EEPROM and fuse settings before a hardware trial. For rollback,
use the matching pre-upgrade flash and EEPROM backups: the original migration
code can overwrite the expanded table again when booted. Test local jog/save/
recall, both motors finishing, power/operate states and PTT relay sequencing
before use under RF. In local mode, Save uses the local band/segment selectors
and the last remotely recalled antenna combination.

The Configurator's optional **Antenna presets** setting uses the original
`AMPLIFIER_TUNE` payload `[subaddress, band, 99, TX antenna mask]`, where 99
retains the amplifier's selected segment. It waits for antenna relay work and
PTT release, coalesces rapid selection changes, and waits for amplifier status
before permitting PTT. Original six-byte FinnPA status confirms the combination;
older five-byte status uses ready/standby after a full status interval. The
option does not introduce automatic band tuning or submenu presets. Unchecked
leaves the existing preset selection behavior intact.

Regression coverage includes every interruption point in migration and saving,
preserved old EEPROM, multiple queued saves, both motors and exact targets,
invalid commands/indices, stalled feedback, local-mode releases, timestamp wrap,
rapid PTT re-keying, queue pressure, UART loopback and the FinnPA bus adapter.
The original WMV/driver compatibility tests and Configurator tests are retained.
Physical motor speed, relay timing and analogue feedback still need bench testing.
