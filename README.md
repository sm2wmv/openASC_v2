# openASC v2

Rewrite of SM2WMV's openASC AVR firmware, based on `sm2wmv/openasc` commit
`f37df21`. The original Git history is retained. Development belongs in
`sm2wmv/openASC_v2`; the original repository and amplifier-control are reference
projects and are not modified.

This is an ongoing rewrite, not a hardware-validated release. The bus, serial
links, display state/rendering, Ethernet service, PTT timing, storage access and
motherboard application have been replaced, along with antenna/band routing,
menus, the setup dispatcher and radio/CAT service. The Qt Controller v2 supports
Qt 5/6; it builds with Qt 6.5 and has socket and UI regression tests. Remaining
application, input and shutdown paths are under review and rewrite.
See [rewrite status](docs/REWRITE_STATUS.md), [wire contract](docs/WMV_PROTOCOL.md),
[behavior and validation](docs/BEHAVIOR_AND_VALIDATION.md), and
[requested future features](docs/FUTURE_WORK.md).

## Targets

* Front panel: ATmega2560, 14.7456 MHz, WMV USART2 and timer2.
* Motherboard: ATmega128, internal USART0 link, computer USART1 link, twelve relay
  outputs, AUX outputs, BCD input, power latch and PS/2 keyboard.

Other firmware and desktop applications are retained as reference, apart from
`c/openASC_Controller_v2` and two legacy Configurator packet-generation fixes.
Only the two MCU targets above are supported by the v2 build; other boards need their own adapter
before using the new bus implementation.

## Build and test

Python 3 and a host C compiler are needed for tests. An AVR GCC toolchain with
ATmega128/2560 headers is needed for firmware builds. No Python packages are needed.

```text
python tools/test.py
python tools/build.py all
```

Set `CC` / `AVR_CC`, or pass `--compiler`, to select toolchains. On this Windows
workstation the scripts discover Qt MinGW GCC and WinAVR. Output is confined to
ignored `build/`; no command flashes hardware. The test runner retrieves the
original WMV source from this repository's history and compiles it unchanged with
host UART/register shims for differential checks.

Software tests establish code behavior and compatibility cases. Oscilloscope or
logic-analyzer measurements and tests with actual old devices are still needed
for release, particularly interrupt latency, clock drift and simultaneous traffic.

New firmware code is GPL-3.0-or-later, following the original WMV/openASC source.
Retained third-party files keep their original license notices.

## Qt Controller v2

Install Qt Widgets, Network and Test plus CMake and a C++17 compiler. Select the
Qt installation with `CMAKE_PREFIX_PATH` if CMake cannot discover it.

```text
cmake -S c/openASC_Controller_v2 -B build/controller -DCMAKE_PREFIX_PATH=<Qt installation>
cmake --build build/controller
ctest --test-dir build/controller --output-on-failure
```

The qmake project is retained. The configurable user-inactivity disconnect is
preserved: user commands renew the timer, display/status traffic does not.
A separate hard-coded 15-second packet-idle disconnect was removed because an
unchanging logo/menu legitimately produces no display frames.
