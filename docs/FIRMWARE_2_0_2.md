# Front-panel 2.0.2 test update

This update addresses the resend errors and receive-antenna switching delay
reported during the first hardware test. The WMV wire format, bus timing and
EEPROM layout remain unchanged. The front panel can be tested with the original
motherboard and drivers; their updates are optional for this test.

- Dedicated RX antennas 1..12 and RX band outputs no longer lock PTT or add the
  TX relay settling delay. Their reliable clear/set ordering is retained, and
  RX selection works during transmission. Main TX/RX antenna combinations still
  use the transmitter interlocks and settling delay.
- Band/default-antenna and antenna changes no longer send the amplifier's `0x43`
  notification. In the original FinnPA this also requests tuning, even with band
  and segment set to `99`. Only explicit segment buttons send tuning commands,
  including the current selected antenna. The old generic tune assignment keeps
  its numeric value but is labelled unused in the Configurator.
- Every addressed application command to the configured amplifier is blocked
  while its reported mains state is OFF, except the mains-toggle used to power
  it on. This includes local/remote controls and terminal traffic. Queued work is
  checked again before transmission/retry; an active UART frame finishes first.
  No new amplifier polling or bus messages are added.
- The amplifier in Operate on a different band still inhibits PTT. Standby and
  Off do not create that mismatch inhibit. Configured automatic band control
  remains available while the amplifier is ON.
- Bus errors retain the first failed destination, command and reason until
  initialization/restart. `Resend A13 C43 x8` means address 13, command `0x43`,
  eight attempts. Other messages distinguish queue-full, loss of synchronization
  and a stalled UART transmission. Diagnostics add six bytes of static RAM and
  no bus traffic.
- The Configurator lists short port names such as `COM5`; hovering a list entry
  shows its description and full path. Saved port selection and Linux device
  names are preserved. The Controller layout and 800x600 rotator are unchanged.

## First checks

1. Update only the front panel if desired, preserving its EEPROM and fuses. Use
   the existing ISP workflow. For retained TX/RX driver combinations, keep the
   original-driver restart limitation in [DRIVER_UNIT_V2.md](DRIVER_UNIT_V2.md).
2. With the amplifier OFF, select 80 m or 15 m and change TX antennas. There
   should be no addressed amplifier command. Try a segment, standby/reset or
   terminal command while OFF: it must not be sent. Power-on remains available.
3. While ON, antenna changes must not initiate tuning. Press a segment button
   and confirm the intended band, segment and antenna are used. Confirm the
   band-mismatch PTT lock in Operate.
4. Change dedicated RX antennas and confirm no PTT interruption or TX settling
   delay. Main TX-path changes must remain inhibited during TX.
5. If a resend remains, note the complete new error line before restarting.

Host regressions include the original driver handlers, real bus-adapter power
policy, queued-command cancellation, amplifier mismatch inhibition and diagnostic
formatting. AVR builds use warnings as errors; the Configurator's Qt tests pass.
Physical hardware testing is still pending. See the package's BUILD_INFO.json
for exact image sizes, source revision and hashes.
