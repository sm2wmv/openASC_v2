# openASC 2.0.7: Local mode startup default and Controller buttons

Source changes are under test. Final firmware/application builds and packaging
are deferred until requested by the operator.

Local mode only stops the Ethernet display stream. Connections, status messages
and remote commands, including the Controller's restart command, continue with
their normal PTT and setup guards.

Every restart now restores the Local mode setting saved by the Configurator.
Menu changes to Local mode apply to the current session only. For the contest workflow, leave
the configured default off, enable Local mode in the panel menu during the
contest, then use the Controller's restart command to restore display updates.
The saved runtime copy no longer overrides the configured startup value. Other
runtime settings keep the original behavior: power-off saves them; Restart
reloads the last saved values without saving recent edits first. The original
startup choices for power-meter AUTO and manual/automatic band control remain.

RX ANT now disables the selected receive antenna on the first press after a
keypad or remote selection. Knob focus no longer turns that first press into a
focus-only action. Pressing again restores the last receive antenna.

Changed RX selections now send Ethernet status promptly even when the RX ANT LED
stays on. The Controller map previously could wait for the five-second periodic
status update. Unchanged state sends no extra messages, and WMV bus traffic is
unchanged. Map clicks also send only the direct antenna-selection command; the
redundant preceding RX toggle is removed.

The menu's `Release PTT to apply` prompt also refreshes when the final sequencer
output releases. No additional knob turn is needed to clear a stale prompt, and
the pending edit still requires confirmation.

The Controller's Rotate, TX/RX and RX A1-A4 buttons now send their existing panel
commands; those buttons previously had no click handlers. Rotate selects the
panel's heading control, TX/RX toggles separate transmit/receive selections, and
RX A1-A4 select the receive combination. These fixes also work with the current
front-panel firmware. The main-window layout and 800-by-600 rotator window are
unchanged. Socket/UI tests check all 16 main controls, repeated clicks, exact
command bytes and that disconnected clicks are not replayed after reconnecting.

Update the Controller for the button fixes and the front panel for the startup
default/menu fixes. Keep the existing Configurator, motherboard and drivers.
EEPROM layout and bus formats are unchanged, so this update does not require
forced configuration. The 2.0.6 encoder behavior is retained.

The full host regression suite, AVR build and Controller Qt tests passed for
revision `e597c52`, before the subsequent RX toggle/status/map fixes. Tests cover both Local
mode startup defaults, opposing saved menu overrides, continued remote commands
and status while the display is hidden, resuming display traffic and menu refresh
after the last PTT tail. That measured image used 86,976 bytes of flash and
5,837 bytes of static RAM. The RX status source change adds three cached bytes;
its final AVR image and sizes have not been built/measured yet.
Focused RX routing/status regressions and the Controller UI/high-DPI tests pass,
including map status updates, selection clicks and the map RX button's purely
local editing role. Only test executables were rebuilt for these checks.

On the box, check the contest workflow above with the configured default off:
enable Local mode, verify the remote display stops updating, then restart from
the Controller and verify display updates resume. Hardware testing of this
release remains pending.
