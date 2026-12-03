# openASC v2

Rewrite of SM2WMV's openASC AVR firmware, based on `sm2wmv/openasc` commit
`f37df21`. The original Git history is retained. Development belongs in
`sm2wmv/openASC_v2`; the original repository and amplifier-control are reference
projects and are not modified.

This is work in progress, not a finished replacement firmware release. The first
implemented component is the WMV bus, integrated with the existing front panel.
The front-panel application and motherboard rewrite follow in separate changes.
See [rewrite status](docs/REWRITE_STATUS.md) and [wire contract](docs/WMV_PROTOCOL.md).

## Targets

* Front panel: ATmega2560, 14.7456 MHz, WMV USART2 and timer2.
* Motherboard: ATmega128, internal USART0 link, computer USART1 link, twelve relay
  outputs, AUX outputs, BCD input, power latch and PS/2 keyboard.

Other firmware and desktop applications are retained as reference. Only the two
targets above are supported by the v2 build; other boards need their own adapter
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
