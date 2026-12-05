# Front-panel 2.0.5 and Configurator test update

Hold **Rotate + Sub** together for three seconds during normal operation to
enter configuration mode without rebooting first. Releasing either button before
the hold completes cancels the gesture. The screen prompts **Release PTT** if
necessary, then shows **Preparing** while pending switching completes.

The box inhibits PTT, waits for held inputs and the full release sequence, selects
**None**, and clears its band and antenna routes. It waits for acknowledgements,
rotator stops and queued bus/internal/CAT transmissions before showing **Setup in
progress** and enabling the usual 115200 baud configuration interface. Settings
can then be read or sent with the Configurator as before.

Normal bus synchronization and no-band status PINGs continue during live setup,
including when this box is the master. Band/antenna commands and new PTT requests
are blocked. **Device > Exit conf mode** still performs a controlled restart to
load the new settings. No relay-delivery timeout bypasses setup entry. Holding
Sub at power-on and the physical power button remain available.

The Configurator now prepares INI data in the computer's temporary directory,
then safely replaces the destination file. This avoids creating a temporary
directory with an explicit Windows owner on a network drive. Failed saves report
the destination and error and preserve the existing INI. Windows tests cover a
folder that allows file writes but forbids subdirectories, repeated overwrites,
Unicode paths and preservation of a read-only destination. The actual network
share still needs the user's confirmation.

This package also includes the amplifier status correction: the Operate/Standby
field shows **Amp: Power off**, **Amp: Standby** or **Amp: Operate** according to
the reported power/mode flags. The per-band meter scales and 5 ms relay-release
interval from 2.0.3 remain included. Motherboard, driver and Controller binaries
are unchanged. No EEPROM-table change or forced configuration is needed.

Test the three-second hold while idle, an interrupted hold, entry with PTT held
and release afterwards, and reading/uploading settings followed by Exit conf
mode. Confirm other boxes still communicate while the master is in setup. Test
saving a new INI and overwriting it on the network drive. Firmware tests cover
held PTT, release tails, clock wrap, missing ACKs, UART draining and setup lockout.
