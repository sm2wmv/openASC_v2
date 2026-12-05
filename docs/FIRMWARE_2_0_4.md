# Front-panel 2.0.4 test update

The amplifier Operate/Standby status field now checks the reported power flag
first. It shows `Amp: Power off` with mains off, `Amp: Standby` with power on
in standby, and `Amp: Operate` with power on in operate. It refreshes from the
existing amplifier status messages, including five-byte legacy replies.

This is a display-only change on top of 2.0.3. Per-band meter scales and the
5 ms relay-release interval remain included. The Configurator, Controller,
motherboard and driver binaries are unchanged from the 2.0.3 package.

Flash only the front-panel HEX for this update. No settings upload, forced
configuration, EEPROM-table change or other board update is needed.

For testing, use the amplifier Operate/Standby status field and check power off,
standby, operate and power off again. The displayed state follows the amplifier's
reported state; no extra polling, amplifier commands or changes to PTT protection
were introduced. The existing application/PTT and display integration tests and
the AVR build pass. Flash usage is 86,072 bytes; static RAM remains 5,821 bytes.
