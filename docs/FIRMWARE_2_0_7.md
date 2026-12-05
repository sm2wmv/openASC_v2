# openASC 2.0.7: band control, RX selection and per-box TX/RX mode

This test update includes front-panel firmware, Controller and Configurator
changes. The main-window layout and 800-by-600 rotator window are unchanged.
The 2.0.6 encoder behavior is retained. Physical testing of this release is pending.

## Band control from the Controller

Choosing a numbered band switches the box to Manual, so the next radio poll
cannot undo that selection. Choosing Auto restores radio-controlled selection;
the dropdown shows the actual band as, for example, `Auto (80m)`. Selecting None
or restarting restores the startup mode configured through the radio interface
setting: Manual for a manual interface, Auto otherwise. Re-selecting None also
restores that default when the box is already on None.

While a manually selected band is active, configured BCD and CAT polling still
monitor whether the radio is present. BCD None or the existing ten-window CAT
timeout clears the selection and restores the default mode. A different live
frequency/band does not override Manual. TX polling suppression still applies,
and radio-off cleanup waits for all PTT outputs and tails to release. Passive CAT
monitoring cannot reliably infer radio power-off from silence.

Rejected band changes return status to correct the Controller's displayed
selection. Changing mode does not bypass the normal band/PTT/routing guards.

## TX/RX enable setting

The Configurator's **TX Antennas** section now contains **Enable TX/RX mode**.
This is a box-wide setting for all bands. When unchecked, the firmware rejects
entry from the panel, keypad and remote controls, and the Controller greys out
its TX/RX button. The separate RX antennas 1–12 and RX ANT remain available.
Existing INIs and absent EEPROM extensions default to enabled.

Save/load and box readback include this option. Its six-byte EEPROM extension
uses previously unused space; existing tables and records do not move. Forced
configuration is not required. Update the front panel before uploading with the
new Configurator; unsupported firmware rejects the new option before station
records are sent. See [Configurator protocol](CONFIGURATOR.md).

## RX selection, map controls and panel buttons

RX ANT disables the selected receive antenna on the first press after a keypad
or remote selection, regardless of knob focus. Pressing again restores the last
receive antenna. Dedicated RX switching retains its non-PTT-locking behavior.

Changed RX selections send Ethernet status promptly even when the RX ANT LED
stays on; the map no longer waits for the five-second heartbeat. Idle state
creates no additional status traffic. Map clicks send just the direct selection
command, which can enable RX ANT. The map window's RX button only selects what
map clicks edit and never sends an RX ANT toggle.

The Controller's Rotate, TX/RX and RX A1–A4 buttons now send their existing panel
commands; those controls previously lacked click handlers. Rotate selects the
panel's heading control, TX/RX toggles separate transmit/receive combinations,
and RX A1–A4 select the receive combination.

## Local mode and menu refresh

Local mode only stops the Ethernet display stream. Connections, status and
remote commands, including Restart, continue with their normal guards. Every
restart restores the Configurator's Local mode value; menu changes last for the
session. For contests, configure Local mode off, enable it in the box menu, then
restart remotely when display updates are needed again.

Other runtime settings keep their original persistence: power-off saves them;
Restart reloads the last saved values without saving recent edits first. The
menu's `Release PTT to apply` prompt refreshes when the final sequencer output
releases; its pending edit still requires confirmation.

## Compatibility and validation

The WMV and motherboard/front-panel bus formats are unchanged. Existing
motherboard and driver firmware can still be used for testing, subject to the
previously documented legacy-driver restart limits. No amplifier firmware is
changed.

Ethernet command `0xC0` takes one byte: 0=Manual, 1=Auto. It is additive; older
panels ignore it. Status `0xB4` retains its first six bytes and adds an optional
seventh byte, bit 0 = TX/RX enabled. Older clients ignore the extra byte; new
clients default to enabled when receiving the old status length. Serial setup
readback is version 5 with twelve record kinds; versions 1–4 remain readable.

Software validation covers mode changes and rejection, BCD/CAT radio-off handling
under Manual, TX polling policy, EEPROM default/CRC/bounds, TX/RX action guards,
INI/upload/readback round-trips, repeat uploads, Local mode persistence, RX
routes/status and map behavior. Qt UI checks include the preserved rotator size
and high-DPI layout. Build results and measured sizes are recorded in
[rewrite status](REWRITE_STATUS.md) and the test package.

For hardware testing, exercise manual/Auto/None and radio power-off, verify one
press disables a keypad-selected RX antenna, try the map's RX editing selector,
and check TX/RX enabled/disabled after sending each setting. Verify the Local
mode contest/restart workflow as well.
