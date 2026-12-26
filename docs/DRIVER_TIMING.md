# Estimating Driver V2 bus programming time

Updating six Driver V2 followers together took **2 minutes 2 seconds** in
the simulation. Programming them individually took **10 minutes 52 seconds**
in total. The group saved about 81% of the transfer time on this 25-slot
schedule. These are software estimates. The single-master bench capture
below measures a different interval.

The comparison uses the same eleven participants and a 20,266-byte Driver V2
application built with avr-gcc 5.4.0. Times start at the first USB request
to open the session and end with confirmation that the station has been
released. Allow about four seconds per separate bus scan, plus setup and
operator time. The Configurator reports elapsed transfer time for comparison
on the bench.

| Transfer | Before first fragment | Page transfer | Verification through release | Total |
| --- | ---: | ---: | ---: | ---: |
| Address 4 alone | 2.03 s | 103.78 s | 2.28 s | 108.09 s |
| Six followers together | 7.44 s | 107.31 s | 7.32 s | 122.07 s |
| Same group with one missed fragment and one lost reply | 7.44 s | 109.11 s | 7.56 s | 124.11 s |

## Driver at address 1 on the test bus

On 26 December 2026 the bench monitor observed **119.250 s** from the first
hold request to the last release reply on a physical three-board bus.
The USB gateway at 7 updated Driver V2 at 1, with a bare RS-232 adapter
at 18. The monitor matched 81 of 81 page checksums and the restarted
application CRC-32 E00060A9. It saw 3,400 valid frames, zero invalid frames
and 176 SYNCs, all from address 1. The longest interval between SYNCs at
the PC was 1.032 s. The capture excludes USB preflight from this measurement
and does not test a real rotator, FinnPA, group programming or relay contacts.

The 20,634-byte Driver V2 image from dc686f8 (CRC-32 E00060A9) takes 81
pages. These 25-slot runs use one preparation tick, four polling ticks and
zero additional USB delay. Each restarting master waits until it is back
online to transmit so it can receive its own SYNC echo.

| Gateway | Other peer | Targets | Normal | One lost fragment and one lost page reply |
| --- | --- | --- | --- | --- |
| 4 | 10 | 1 | 105.79 s | 107.47 s |
| 4 | 10 | 1 and 2 | 108.50 s | 109.58 s |
| 7 | 18 | 1 | 105.71 s | 107.42 s |

The model represents address 10 as an unselected driver and 18 as a
generic panel peer. It simulates their participation in maintenance.
It cannot validate serial rotator feedback. The AVR loader echo path
has separate transport tests. Measure SYNC gaps during entry and launch
on hardware before deploying.

## When a group update is possible

Both Driver V2 polarities use the same file. Each selected follower needs a
B3 loader, a valid installed image and support for group updates. All station
participants must support the group hold. The gateway checks these capabilities
before programming. An older B2 loader requires an ISP upgrade for group use.
A Driver V2 master at address 1 needs this kit's master-capable B3 loader
and application, and every participant must support extended holds.
The model uses the normal bus transport to simulate its 25-slot timing
during programming. It does not measure real flash, echo or restart delays.
See [bus updates](BUS_UPDATES.md) for deployment
and recovery instructions.

The gateway admits the selected boards individually, then broadcasts one copy
of each page to the group. Each board writes and verifies its own flash and
reports the result in its assigned slot. The gateway waits for all selected
boards before advancing. Verification and restart also require individual
replies. Ordinary switching and TX remain inhibited during the station hold.

## Reproduce the estimate

Use a group-capable Driver V2 `.ascfw` from the update kit, or build one with
`python3 tools/build.py bus-updates` and a compatible AVR toolchain. From the
repository root, compile the model with a host C99 compiler. It uses simulated
flash in memory and never opens a device.

```sh
mkdir -p build
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -IuC \
  -DOPENASC_WMV_V2 -DOPENASC_GATEWAY -DWMV_UPDATE_PROTOTYPE \
  -DOPENASC_GENERAL_IO=0x10 \
  uC/bootloader/general_io.c uC/bootloader/bus_pages.c uC/bootloader/update.c \
  uC/wmv_bus/protocol.c uC/front_panel/gateway.c tests/wmv_update/driver_timing.c \
  -o build/driver_timing

image=build/bus-updates/driver_unit_v2.ascfw
build/driver_timing "$image" 25 1 4 0 4 1 10
build/driver_timing --group "$image" 25 1 4 0 4 1,2 10
build/driver_timing --loss "$image" 25 1 4 0 4 1 10
build/driver_timing --group --loss "$image" 25 1 4 0 4 1,2 10
build/driver_timing "$image" 25 1 4 0 7 1 18
build/driver_timing --loss "$image" 25 1 4 0 7 1 18
build/driver_timing "$image" 25 1 4 0 7 4 1 3 5 6 P8 P9 P10 11 12
build/driver_timing --group "$image" 25 1 4 0 7 3,4,5,6,11,12 1 P8 P9 P10
build/driver_timing --group --loss "$image" 25 1 4 0 7 3,4,5,6,11,12 1 P8 P9 P10
```

The arguments after the filename are the SYNC slot count, frame preparation
ticks, interval between gateway foreground polls in ticks, extra host delay
per USB request/reply in milliseconds, gateway address, target or target list,
then the remaining station addresses. One Timer2 tick is about 135 microseconds.

- Use `--group` with at least two comma-separated Driver V2 addresses in the
  range 1–15. Use 25 slots when targeting address 1. Only the listed targets receive the update.
- The gateway is a panel. Prefix other panels with `P`, as in `P8`. Addresses
  above 15 are modeled as panels. Other addresses represent Driver V2 units.
- Include the simulated master at address 1 exactly once. Use unique addresses
  below the slot count and 2–24 participants in total.
- To reproduce the sequential total, run the single-target case once for each
  of 3, 4, 5, 6, 11 and 12. Move the chosen address into the target position
  and keep the remaining addresses in ascending order.
- `--loss` drops one fragment on the first page at the first target and one
  successful page reply on the second page at the second target. With one
  target, both losses affect that board. The file must contain at least two
  pages. The gateway resends the first page and repeats the second commit.
  The test checks that each board writes each application page only once.

## What affects the estimate

| Preparation ticks | Poll interval in ticks | Extra USB delay | Address 4 alone | Six together |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 1 | 0 ms | 98.77 s | 113.08 s |
| 1 | 4 | 0 ms | 108.09 s | 122.07 s |
| 2 | 8 | 16 ms | 123.07 s | 135.37 s |

These examples do not bound real hardware latency. A sparse station still
uses the master’s entire slot schedule. With only addresses 7, 4 and 1, the
middle case took 104.78 seconds for address 4 on the same 25-slot schedule.

Image size depends on the compiler and firmware revision. The example uses
80 padded pages of 256 bytes. Each requires 32 eight-byte fragments and a
commit, giving 2,640 outbound page frames for one group transfer. At two
rounds per firmware frame, a 25-slot schedule gives about 27.18 ms per frame
or 71.75 seconds of nominal pacing. The gateway can miss the remaining start
opportunity in its slot when the two-round gap expires. USB polling, hold
renewals, competing frames and page replies also affect the total.

## Model and limitations

The host runs the production gateway, WMV2 scheduler and framing, flash page
receiver, image verification and bootloader command logic. Each run verifies
every target’s application byte for byte, the two additional manifest writes,
the final reported checksum and the completed release. Unselected drivers
must have no flash writes.

The model reproduces 115,200 baud setup requests and replies, the Configurator
20 ms write and 80 ms other polling delays, 57,600 baud WMV2 traffic, SYNC,
PINGs, periodic holds, a 12 ms flash write stall per page, a 15 ms boot reset,
a 250 ms application startup and the 200 ms contact settling delay. It assumes
a shared ideal clock and responsive participants. The gateway spends at least
800 ms each on discovery and hold, then sends at least three release broadcasts
300 ms apart at the end. Target reboots must rejoin the SYNC schedule.

Timing for USB and peer applications is simulated. The model excludes initial
ISP installation, EEPROM write time, AVR instruction costs for complete CRC
scans, actual flash timing, USB driver buffering, desktop scheduling, oscillator
drift, physical relay behavior and power interruptions. The older 41-page
simulation in [WMV firmware updates](WMV_FIRMWARE_UPDATES.md) is a separate
transport test.
