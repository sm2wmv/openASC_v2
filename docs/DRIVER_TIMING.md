# Estimating Driver V2 bus programming time

With the 19,346-byte Driver V2 application built with avr-gcc 5.4.0, the
example below took **103 simulated seconds** from the Configurator OPEN request
through the final RELEASE confirmation. Allow roughly two minutes per board
for planning. Add about four seconds for a separate bus scan, plus setup and
operator time. Actual equipment timings remain unmeasured. The
Configurator reports elapsed time from the start of the transfer through
release so the estimate can be checked on the bench.

Only the selected follower is programmed. Repeat the procedure for each target.
The station must support the maintenance hold, and ordinary switching and TX
are inhibited during the hold. The master cannot be a target. Both driver
polarities use the same update file. The initial ISP installation and the
conventional driver application are outside this model.

## Reproduce the estimate

Use an existing Driver V2 `.ascfw` from the update kit, or build one with
`python3 tools/build.py bus-updates` and a compatible AVR toolchain. From the
repository root, compile the model using a host C99 compiler. The model reads
the update file, writes simulated flash in memory, and never opens a device.

```sh
mkdir -p build
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -IuC \
  -DOPENASC_WMV_V2 -DOPENASC_GATEWAY -DWMV_UPDATE_PROTOTYPE \
  -DOPENASC_GENERAL_IO=0x10 \
  uC/bootloader/general_io.c uC/bootloader/bus_pages.c uC/bootloader/update.c \
  uC/wmv_bus/protocol.c uC/front_panel/gateway.c tests/wmv_update/driver_timing.c \
  -o build/driver_timing
build/driver_timing build/bus-updates/driver_unit_v2.ascfw 25 1 4 0 7 4 1 3 5 6 P8 P9 P10 11 12
```

The arguments after the filename are the SYNC slot count, frame preparation
ticks, interval between gateway foreground polls in ticks, extra host delay
per USB request/reply in milliseconds, gateway address, target address and
remaining addresses. The gateway is a panel. The target and other addresses
1–15 default to Driver V2 (positive, family 2). Prefix another panel address
with `P`, as in `P8`. Addresses above 15 are modeled as panels. Include the
simulated master at address 1 exactly once.
Use unique addresses below the slot count, with 2–24 participants in total.
One Timer2 tick is about 135 microseconds.

The example uses a 25-slot schedule and eleven simulated participants. The
first fragment was queued at 2.03 seconds. The pages took 98.52 seconds, and
verification, restart, restoration and release took 2.38 seconds. Changing
only the modeled processing timings gives the following sensitivity check.

| Preparation ticks | Poll interval in ticks | Extra USB delay | Total |
| ---: | ---: | ---: | ---: |
| 0 | 1 | 0 ms | 93.77 s |
| 1 | 4 | 0 ms | 102.93 s |
| 2 | 8 | 16 ms | 116.98 s |

These examples do not bound real hardware latency. A sparse station still
uses the master’s entire slot schedule. With the same 25 slots, the middle
case took 99.78 seconds with addresses 7, 4 and 1 only.

Changing the target in the eleven-unit example to program followers
3, 4, 5, 6, 11 and 12 in turn took 620.57 seconds in total. Add about 24
seconds for six scans. A different compiler can change the number of pages.
With avr-gcc 14.2.0 the same sources produced 18,772 bytes (74 pages) and the
middle case took 99.98 seconds for address 4.

## Model and limitations

The host runs the production gateway, WMV2 scheduler and framing, flash page
receiver, image verification and bootloader command logic. Each run verifies
the programmed application byte for byte, the two additional manifest writes,
the final reported checksum and the completed release.

The model reproduces 115,200 baud setup requests and replies, the Configurator
20 ms write and 80 ms other polling delays, 57,600 baud WMV2 traffic, SYNC,
PINGs, periodic holds, a 12 ms flash write stall per page, a 15 ms boot reset,
a 250 ms application startup and the 200 ms contact settling delay. It assumes
a shared ideal clock and responsive participants. The gateway spends at least
800 ms each on discovery and hold, then sends at least three release broadcasts
300 ms apart at the end. Target reboots must rejoin the SYNC schedule.

Each 256-byte page needs 32 eight-byte fragments and a commit. There are 76
pages in the example, including padding. At two rounds per firmware frame,
25 slots cost about 27.18 ms per frame or 68.2 seconds of nominal pacing for
2,508 frames. The gateway can miss the remaining start opportunity in its
slot when the two-round gap expires. USB polling, hold renewals, competing
frames and page replies also affect the total.

Timing for USB and peer applications is simulated. The model does not measure
EEPROM write time, AVR instruction costs for complete CRC scans, actual flash
timing, USB driver buffering, desktop scheduling, oscillator drift or physical
relay behavior. It injects no packet loss or power interruptions. The older
41-page simulation in `WMV_FIRMWARE_UPDATES.md` is a separate transport test.
