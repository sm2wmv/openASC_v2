# 2.1.7-dev test package

This package combines SK3W antenna-button selection with the latest Controller
rotation display and Stop behavior. It also includes the current Configurator,
CAT Bridge and compact Status Panel, each with matching Qt 6.5 Windows runtimes.

## Test SK3W buttons

1. Update the front panel using `firmware/front_panel/front_panel.hex` (ATmega2560).
   No motherboard or driver update is required for this feature.
2. Open the included Configurator and load your existing INI, or read the box's
   settings into the GUI. Preserve a backup of the configuration.
3. Under **TX Antennas**, enable **SK3W buttons**. This applies to every band.
   Ensure the desired two-antenna combinations are allowed; existing combination
   restrictions still apply. Separate RX-row selection also needs TX/RX mode enabled.
4. Enter setup using Rotate + Sub for three seconds, connect the Configurator,
   send the complete settings, and exit setup normally. When using the USB CAT
   Bridge, wait for Setup in progress and pause the bridge before connecting.
5. With A1 selected, press A2: A1+A2 should be selected. Press A2 again: A2 alone.
   A1, A2, A3 in order should end at A2+A3. TX and RX rows keep separate histories.

There is no double-click timing limit: two consecutive accepted presses on the
same antenna select it alone. A forbidden pair falls back to the clicked antenna
alone when that selection is allowed. PTT guards and disabled antennas still apply.
The separate RX antenna selections 1–12 are unaffected.

SK3W mode defaults off. Existing layout-6 EEPROM settings remain valid; no force
configuration or layout migration is needed. Sending settings is needed to enable
the new option. Readback/setup capability version is now 9, INI format stays at 3,
and the existing six-byte button-policy record is reused. Use the Configurator and
front-panel firmware from this package together; older readbacks/INIs can be loaded.

## Controller changes to test

* The map smoothly interpolates between received rotator headings. This is a visual
  update; it does not increase polling or alter motor commands. First/stopped/stale
  readings snap into place, with shortest-path handling across north.
* Stop acts on the selected rotator, or the last rotator actually commanded if all
  rotation buttons have been deselected. Manual CW/CCW release retains its correct
  destination, including when selection changes during a press.
* Station labels shared by multiple selected antennas no longer repeat the same
  station name on the map. RX map selection and heading bounds are checked.
* The rotator window remains fixed at 800 x 600. The approved main-window layout
  and lack of a status bar are retained.

Extract the full ZIP to a new folder. Copy your existing Controller `settings.ini`
and `rotator_settings.ini` into its `Controller` folder if wanted. Keep all bundled
DLLs, plugins, maps and LEDs beside the executable. No private station settings
are included.

The optional Status Panel uses the second Ethernet socket (main port + 1), with
independent support-operator window, drag-to-move and right-click settings. Its
power readings come from the Raspberry Pi analyzer. See `STATUS_PANEL.md`.
The existing CAT Bridge remains a separate background application; see
`USB_CAT_BRIDGE.md` for the working microHAM Router setup.

## Firmware scope

The front-panel image includes the earlier 60 m/6 m, five-segment, CAT, power-meter
and secondary-Ethernet work. Motherboard and driver images are included as optional
updates, with their existing legacy-driver compatibility limits documented in
`DRIVER_UNIT_V2.md`. Other peripheral images are excluded from this test bundle
because they require the appropriate board/calibration profile.

QPN, FinnPA and the three retained wiring headers are unchanged by this release
preparation. The package identifies its exact source revision and hashes in
`BUILD_INFO.json` and `SHA256SUMS.txt`. Software checks do not replace testing on
the station; no hardware is programmed or controlled while preparing the package.
