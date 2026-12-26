# openASC v2

## Choose the firmware for your bus

* **Stations using the original WMV protocol** can use the
  [9A DX prerelease from December 17, 2026](https://github.com/sm2wmv/openASC_v2/releases/tag/v2.2.3-9adx.20261217).
  It includes the Windows applications, front panel and motherboard. Existing
  driver boards and FinnPA can stay on their original firmware. Leave **Antenna
  presets** unchecked for manual amplifier preset selection. Review the
  amplifier limitations in the release notes.
* **This development branch uses numbered WMV2.** All transmitting devices
  on a physical WMV bus must use the same protocol. Plan a coordinated
  [bus migration](docs/BUS_UPDATES.md) before connecting new firmware.
  The passive debugger can inspect either format. It does not translate
  traffic between devices.

## Project overview

Rewrite of SM2WMV's openASC AVR firmware, based on `sm2wmv/openasc` commit
`6440242`. The original Git history is retained. Development belongs in
`sm2wmv/openASC_v2`; the original repository and amplifier-control are reference
projects and are not modified.

This is a software-tested rewrite candidate awaiting hardware qualification. The bus, serial
links, display state/rendering, Ethernet service, PTT timing, storage access and
motherboard application have been replaced, along with antenna/band routing,
menus, the setup dispatcher and radio/CAT service. Application policy, input
handling and shutdown now have separate foreground services and integration tests.
The Qt Controller v2 supports Qt 5/6; it builds with Qt 6.5 and has socket and UI
regression tests, including DNS lookup and cancellation.
Its [power meter](docs/CONTROLLER_POWER_METER.md) reads the Raspberry Pi bus
analyzer and shares the Status Panel's segmented display, peak hold and averaging.
The Qt 6 Configurator supports repeat programming, serial-port discovery and
reading stored front-panel settings into its GUI for saving to INI files. See
[Configurator usage, protocol and builds](docs/CONFIGURATOR.md).
The optional [front-panel and motherboard bootloaders](docs/FIRMWARE_UPDATES.md)
let the Configurator update either application through the front USB port
after one ISP installation per board. Build the pair with `python tools/build.py updates`.
The [WMV2 gateway bench kit](docs/BUS_UPDATES.md) adds **Device > Scan bus**
and automatic station lists. Build all 18 bus profiles with
`python tools/build.py bus-updates`. They cover Driver V2, three General I/O
boards, the standard SJ2W rotator, three serial adapters and ten distinct
V1/V2 power meter calibrations. Install each new loader once by ISP.
Select one board or several using the exact same firmware file. Driver V2
at address 1 can supply SYNC while receiving a single or group update after
one ISP install of the master-capable B3 loader. Other masters are excluded.
B2 remains usable for individual follower updates on the original four profiles. Groups require B3 on selected followers
and compatible hold support throughout the station. For serial rotators,
isolate motor power and leave the controller powered for feedback.
WMV2 changes framing, CRC, acknowledgements and SYNC. Upgrade every bus participant
together, including bus bootloaders. The USB and private
motherboard protocols retain their original framing. Hardware qualification is pending.
The standalone [CAT Bridge](docs/USB_CAT_BRIDGE.md) connects the front-panel USB
port to microHAM Router's second CAT port in the background. FTDX101D/MP and K3
can apply a MAIN preamp setting while RX ANT is enabled and restore it afterward.
Radio support includes verified per-band power,
frequency status, AUX segment selection and BCD bands with independent CAT.
See [radio band features](docs/RADIO_BAND_FEATURES.md) for setup and limits.
See [rewrite status](docs/REWRITE_STATUS.md), [wire contract](docs/WMV_PROTOCOL.md),
[behavior and validation](docs/BEHAVIOR_AND_VALIDATION.md), and
[requested future features](docs/FUTURE_WORK.md).
See [radio CAT and TX-frequency support](docs/RADIO_CAT.md) for FT-1000MP/MKV,
FT-2000, FTDX101D/MP, Elecraft K3, Kenwood TS-590S/SG and Icom CI-V TX profiles,
logger-isolated polling, the configurable TX polling pause, missing-radio timeout,
and the status of the older radio choices.

## Bus debugger

The passive [bus debugger](docs/BUS_DEBUGGER.md) runs on a Raspberry Pi or PC
with a raw USB serial bus adapter. It provides browser-based address/command
filters, command and payload descriptions, corrupt-frame inspection, and
capture/replay. It never transmits. Try `python tools/bus_debugger.py --demo`
without hardware, or use `tools/deploy_bus_debugger.ps1` to copy it to a Pi.

## Targets

* Front panel: ATmega2560, 14.7456 MHz, WMV USART2 and timer2.
* Motherboard: ATmega128, internal USART0 link, computer USART1 link, twelve relay
  outputs, AUX outputs, BCD input, power latch and PS/2 keyboard.
* Driver unit v2: ATmega128, 14.7456 MHz, WMV USART1/timer2, twenty outputs and
  seven PTT inputs. See [driver review and qualification](docs/DRIVER_UNIT_V2.md).

* Rotator boards: ATmega128, SJ2W, SJ2W general-I/O and SK3W variants.
* Serial rotator interface: ATmega128, AlfaSpid, Prosistel and Green Heron variants.
* SK3W amplifier power controller: ATmega128 general-I/O board.
* Power-meter pickup units 1/2: ATmega32. V2 requires an explicit calibration profile.
* FinnPA control board: ATmega2560. Build with `python tools/build.py finnpa` for ISP.

These peripheral targets now use the same WMV bus core. See
[peripheral firmware changes and validation](docs/PERIPHERAL_FIRMWARE.md) and
[files outside the supported builds](docs/UNUSED_UC_FILES.md).
The QPN framework and model files are retained.

## Build and test

Python 3 and a host C compiler are needed for tests. An AVR GCC toolchain with
ATmega32/128/2560 headers is needed for firmware builds. No Python packages are needed.

```text
python tools/test.py
python tools/build.py all
python -m unittest discover -s tests -p "test_bus*.py"
```

`all` retains its existing meaning: front panel, motherboard and driver.
Use `peripherals` for the additional boards, or `everything` for both sets.
Both groups require `--calibration` for the V2 pickup and build V1 with ID 2.
See the [peripheral build instructions](docs/PERIPHERAL_FIRMWARE.md#builds)
to select a different V1 calibration.

Set `CC` / `AVR_CC`, or pass `--compiler`, to select toolchains. On this Windows
workstation the scripts discover Qt MinGW GCC and WinAVR. Output is confined to
ignored `build/`; no command flashes hardware. The test runner retrieves the
original WMV source from this repository's history and compiles it unchanged with
host UART/register shims for differential checks.

Legacy wire comparisons run with the historical codec. WMV2 tests exercise the
new framing, timing, discovery and station hold. Before release, measure
interrupt latency, oscillator drift and simultaneous traffic on the bench.

New firmware code is GPL-3.0-or-later, following the original WMV/openASC source.
Retained third-party files keep their original license notices.

## Qt Controller v2

For phone and tablet operation, the [Phone Controller](tools/phone_controller/README.md)
runs a browser UI and local TCP bridge on a Raspberry Pi or PC. It supports
named box profiles, antenna/band selection, RX modes, box-reported rotators and
array/stack choices, acknowledged native settings, and passive power readings from
the Pi analyzer (forward/reflected power, SWR and sampled peak). It uses the native
protocol in front-panel firmware 2.2.0-dev or newer on either TCP port, with no LCD
stream. Try
`node tools/phone_controller/server.mjs --demo`
without hardware (Node.js 22+; no npm dependencies). This is a software-tested
addition awaiting hardware and real-phone qualification.

Install Qt Widgets, Network and Test plus CMake and a C++17 compiler. Select the
Qt installation with `CMAKE_PREFIX_PATH` if CMake cannot discover it.

```text
cmake -S c/openASC_Controller_v2 -B build/controller -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<Qt installation>
cmake --build build/controller
ctest --test-dir build/controller --output-on-failure
```

The qmake project is retained. The configurable user-inactivity disconnect is
preserved: user commands renew the timer, display/status traffic does not.
A separate hard-coded 15-second packet-idle disconnect was removed because an
unchanging logo/menu legitimately produces no display frames.

The Controller shares the Configurator's dark theme, with larger bold primary
buttons and antenna/band labels, wider regular-weight menu controls, and flat
indicators: filled means on, outlined means off. PTT is red when inhibited,
green when transmitting and a grey outline when idle. The original main-window
button proportions and LCD footprint are retained. The rotator keeps its 800x600
touch layout, with aligned controls and equal spacing around a subtle divider.
The bundled map background follows the theme; custom map artwork is unchanged.
Requested heading markers remain visible while waiting for rotation to start.
Controller windows have native borders by default. **Settings > Edit > Windows**
lets you independently choose borders for the main window, rotator, power meter,
keypad, terminal and settings. The background's right-click **Show window border**
option changes just that window immediately. Preferences are saved in the
Controller INI; existing explicit rotator-border preferences are retained.
Hold the left mouse button for two seconds before dragging the background, LCD,
meter or an ordinary button to move a window. An early drag cancels the gesture;
dragging never clicks a button. The map area cannot move the window. Map taps
select a heading on release. Text fields, dropdowns and CW/CCW retain their
normal interactions. A press-and-hold context menu takes priority over movement
and Close timers. Native title bars retain normal operating-system behavior.
The rotator stays 800x600. Its **Close** button closes that window on a normal
click; a continuous three-second hold quits the Controller. Moving off Close,
hiding or deactivating the window, or opening a menu cancels the hold.
Auxiliary windows offer **Close** in their background's right-click menu; reopen
them from Windows. There are no small in-window X buttons. Use **Quit** beside
Windows on the menu bar, Ctrl+Q or the background's right-click **Quit** menu to
exit the application. The power meter omits the band/pickup header to save height;
source details remain available in its tooltip. Closing settings
discards unconfirmed edits. Quit releases manual rotation and allows its final
STOP to leave the TCP socket before shutdown. Saved window positions and
visibility remain in the Controller INI.
Radio status uses 10-point bold text in shared rows and columns; the bottom panel
retains its 56-pixel height and band changes do not move the labels sideways.

The optional `controller_preview` build target captures the real UI with synthetic
station settings and a loopback-only fake box; it does not connect to a station.
Run `controller_preview <output-directory>` to save screenshots of each window.

Both connection settings accept a DNS hostname or a numeric IP address. Lookup
runs asynchronously. Hover over the Connected indicator for connection details
or errors; the main window has no status bar. Disconnect cancels a pending
attempt. Lookup plus connection is limited to ten seconds; the station protocol
and stored settings keys are unchanged.

For a portable Windows x64 package, build in `build/controller-release`, then run:

```text
python tools/package_controller.py --qt-bin C:/Qt/6.5.0/mingw_64/bin --compiler-bin C:/Qt/Tools/mingw1120_64/bin
```

Use the Qt and MinGW versions matching the build. The script runs `windeployqt`
and includes Qt DLLs, the Windows platform plugin, compiler runtime, LED images
and maps. It creates `build/openASC_Controller_v2_windows_x64/` and a matching ZIP,
with a source revision and file hashes. It refuses to overwrite an existing
package. Extract the whole ZIP and run `openASC_Controller_v2.exe`; no separate
Qt installation is needed. Station INI files are not included.
