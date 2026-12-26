# Driver V2 and General I/O WMV2 bootloader bench builds

These are device-side prototypes for four 14.7456 MHz ATmega128 profiles.
Use **Device > Update firmware > Bus unit** with the matching
[front-panel gateway](BUS_UPDATES.md).
Every bus participant needs maintenance firmware. Hardware testing is pending.
Keep these builds on an isolated bench with the outputs disconnected.
No hardware has been programmed or qualified by the build or test scripts.

## Files

Run `python tools/build.py bus-updates` from the repository root for all four
profiles, or `python tools/build.py general-io-updates` for General I/O alone.
Files go in `build/bus-updates/`. The usual peripheral builds stay separate.

| Hardware | File stem | Profile byte | Supported target addresses |
| --- | --- | --- | --- |
| Driver V2, positive or negative | `driver_unit_v2` | `0x10` | 2–15 |
| SK3W six-channel amplifier controller | `general_io_sk3w` | `0x11` | 2–15 |
| SJ2W General I/O rotator | `rotator_sj2w_genio` | `0x12` | 10–25 |
| SK3W General I/O tower rotator | `rotator_sk3w` | `0x13` | 2–15 |

Each stem has two files. The combined `-isp.hex` contains the application,
manifest and boot section for initial ISP installation or recovery.
The `.ascfw` file contains a 16-byte header and the matching application only.
Offsets 6 and 7 contain 02 00 for WMV2. The current eight-byte loader tag
ends in **B3**. WMV2 protects every frame with CRC-16 in addition to the page
and image CRC-32 checks. The standard SJ2W rotator uses a separate ISP image.
Check the wiring and oscillator against the actual board before using ISP.
The profile check operates only after the correct initial installation.

The DIP address must be unique and lower than the active SYNC count.
The loader only follows an existing bus master. Address 0 is broadcast and
address 1 is reserved for the master. SJ2W adds 10 to the four DIP bits.
A board set to 25 requires a schedule that includes that address.

## Choosing single or group updates

* **One board.** A matching WMV2 B2 or B3 loader accepts individual updates.
  An existing B2 board can receive the current application this way. It can
  then participate in a group hold while other boards are programmed.
* **Several boards.** Install the matching combined `-isp.hex` once by ISP
  on each selected follower that lacks B3. An `.ascfw` transfer changes only
  the application. Use the updated Configurator and gateway. Every participant,
  including the master and other panels, must support the group hold.
  Each selected board needs a group-capable application and B3 loader.
  Ctrl-click the **Bus update** rows for one exact profile and choose its
  current `.ascfw`. Both Driver V2 polarities can share a transfer.

For either mode, keep [updated power meter pickups](BUS_UPDATES.md#power-meter-pickups)
in the station list. They confirm the hold and release. Their own firmware
uses ISP, so leave them out of the target list.

Record the gateway address, filename, image CRC, target addresses and complete
station list before starting. The gateway checks group support before the hold.
Keep the master running and outside the target list. A legacy B2 application
installed individually on B3 may fail to recognize the newer loader, requiring
ISP to restore bus updates.

## Installation constraints

Back up existing flash, EEPROM, fuses and lock bits first. Keep ISP recovery
available. The ATmega128 flash and boot fuse assumptions are the same as the
[ATmega128 USB build](FIRMWARE_UPDATES.md#before-the-first-update). Preserve
board-specific settings. The scripts do not program fuses, lock bits or EEPROM.
Check the installation using the programmer before testing any WMV traffic.

| Resource | Reserved region |
| --- | --- |
| Application | Below byte `0x1DF00`, at most 122,624 bytes |
| Manifest | `0x1DF00` through `0x1DFFF` |
| Boot section | `0x1E000` through `0x1FFFF`, including an eight-byte profile tag |
| SRAM | Last 16 bytes for watchdog handoff |
| EEPROM | Reserve the last 16 bytes on General I/O or 160 bytes on Driver V2 including its relay snapshot. Start with erased maintenance storage. |

## Update sequence

1. The gateway must enforce the [station hold](WMV_FIRMWARE_UPDATES.md#station-hold-and-relay-restoration)
   before admitting any target. The device stores the session, gateway, target,
   local address, profile and CRC in EEPROM. Repeat HOLD until every expected
   participant reports HELD. Silence, an ordinary ACK or a PING is insufficient.
2. General I/O rotators cancel pending moves and wait through the brake delay.
   The PA target requires all six TX inputs inactive and all six channels
   powered off, including completion of cooldown. Power down the channels
   before maintenance. If the check fails, cancel preflight and correct it.
3. The gateway identifies each selected board individually. ENTER requests
   a watchdog restart. The loader uses USART1 and Timer2 with boot vectors.
   The gateway waits for each BOOT_READY and sends BEGIN individually to
   invalidate each selected board's manifest.
4. For a group, the gateway broadcasts each 256-byte page as
   [32 fragments and a commit](WMV_FIRMWARE_UPDATES.md#page-transfer-under-test).
   It waits for a matching page CRC from every target before advancing. On a
   repeated page, boards that already wrote it confirm without another erase.
   The gateway sends FINISH individually. Each loader verifies the reset vector
   and whole-image CRC from flash. B3 also requires exactly one `OASCGP`
   marker followed by format byte 1 and the local profile for a group image.
   Only then does it commit the manifest.
5. RUN launches each verified application individually under hold. The gateway
   checks each APP_READY against the selected image, then requires RESTORE
   and REPLAYED from all participants before RELEASE. The PA stays
   off and a rotator stays stopped. Driver V2 uses a session-bound EEPROM
   snapshot. An application that restarted before RUN cannot claim success.

## Experimental frame details

Group HOLD_ALL carries version 1, target byte `0xFF`, a 32-bit session, a
profile, a 24-bit mask and a CRC-32. Bit 0 selects address 2 and bit 23
selects address 25. The EEPROM record protects local membership with its
CRC. Only admitted group members
accept broadcast fragments and commits from that gateway and session.

The following frames use unicast, zero flags and little-endian fields.
CRC-32 covers the source, destination, command and preceding payload bytes.
It detects corruption and provides no authentication.

| Commands in hex | Payload |
| --- | --- |
| 9C ENTER, 9D BOOT_READY, A1 RUN, A3 IDENTIFY, A4 IDENTIFIED | Version 1, profile, 32-bit session, CRC-32 |
| A2 APP_READY | 32-bit session, installed profile, length in 16-bit words, installed image CRC-32, frame CRC-32 |
| A5 RELEASED | Version 1, target address or `0xFF` for a group, 32-bit session, CRC-32 |
| 9E BEGIN, 9F FINISH | 32-bit session, profile, 16-bit image length in words, image CRC-32, frame CRC-32 |
| A0 IMAGE_RESULT | 32-bit session, profile, request command, status, image CRC-32, frame CRC-32 |

The image checksum covers the first 12 header bytes followed by the exact
application, without final-page padding. Never substitute the USB target ID.

## Recovery and testing

Before admission, CANCEL can release a failed preflight. After admission,
keep the station held. Restore power and SYNC, preserve every DIP address
and reconnect to the original gateway. Choose **Device > Scan bus > Recover
interrupted update**. Supply the original file, all original targets and the
complete station list, including silent boards. The gateway checks each
target again. Boards already running the verified image can confirm it.
Boards still awaiting programming restart at page zero. A damaged maintenance
record or invalid application without valid admission requires supervised ISP
recovery. Never treat a timeout as permission to transmit.

Run `python tools/test.py` for the host tests. They cover profile mismatch,
corrupt metadata, an interrupted upload, a repeated page commit, writes above
64 KiB, early restarts, invalid persisted records and release after verified
launch. Physical checks still needed include output levels at reset, actual
braking, PTT interlocks, EMI, EEPROM retention, serial timing during SPM,
and recovery after disconnects at every stage.

To reproduce the offline preview, build the Configurator's
`configurator_preview` CMake target and run it with the output directory
and `build/bus-updates/general_io_sk3w.ascfw` as arguments. It reads the
image size to calculate the page count. The station and progress are simulated.
