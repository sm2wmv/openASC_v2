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

`peripherals` builds the nine added profiles; `everything` also includes the three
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
