# 2.1.8-dev test package

This package adds the no-band control fix and includes the approved dark
Controller and Configurator, CAT Bridge and compact Status Panel. The Windows
applications include their matching Qt 6.5 and MinGW runtimes.

## Front-panel changes

With band **None** selected, SUB, Rotate, TX/RX and the TX/RX A1-A4 buttons do
nothing. Loaded submenu or rotator data cannot open a band-specific editor or
activate its outputs. The same checks cover the box, keypad, Controller button
commands and direct map commands.

Independent **RX ANT** selections 1-12 still work without a band. The menu,
band selection, Rotate + Sub setup shortcut and rotator STOP remain available.
Once a band is selected, its normal antenna controls work as before.

Update `firmware/front_panel/front_panel.hex` (ATmega2560) to test this fix.
It identifies as **2.1.8-dev**. Neither the motherboard nor the driver board
needs updating for this change; their images are included as optional updates.
EEPROM layout 6, setup/readback capability 9 and INI format 3 are unchanged.
Existing layout-6 settings need no force configuration or resend for this fix.
SK3W button mode and the earlier firmware features remain included; see
[FIRMWARE_2_1_7.md](FIRMWARE_2_1_7.md) for SK3W setup and test steps.

## Controller and Configurator

The Controller includes the approved dark appearance, flat indicators, larger
bold main buttons and antenna labels, wider regular-weight menu buttons, and
the aligned larger radio-status text in the unchanged footer. The requested
heading marker is visible again. The main-window button proportions and LCD
area are retained; the rotator window remains 800 x 600 with matching map
surround, a divider and aligned controls.

The Configurator retains its compact dark appearance, wider antenna-name
fields, eight tabs and 860-pixel default width. The unused Multiband controls
and Debug tab are removed. Existing INI files remain compatible.

Extract the full ZIP into a new folder. Copy your Controller `settings.ini`
and `rotator_settings.ini` into its `Controller` folder to keep your setup.
Keep the supplied DLLs, plugins, maps and `qt.conf` alongside each executable.
No private station INIs are included.

## Validation and scope

Firmware regressions cover no-band physical/remote inputs, inactive submenu
and rotator outputs, working independent RX antennas, setup/menu access and
normal operation after selecting a band. Legacy bus/driver compatibility is
also checked. Packaging checks include AVR compilation, desktop application
tests, native startup with bundled DLLs, HEX validity and ZIP/file hashes.
Results and the exact source revision are in `validation/`, `BUILD_INFO.json`
and `SHA256SUMS.txt` in the package.

No hardware is flashed or controlled while building. QPN, FinnPA and the
retained wiring headers are unchanged. Other peripheral images are excluded
because they require the appropriate board and calibration profile.
