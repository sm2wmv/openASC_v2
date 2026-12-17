# General I/O WMV bootloader bench builds

These are device-side prototypes for three 14.7456 MHz ATmega128 boards.
Use **Device > Update firmware > Bus unit** with the matching
[front-panel gateway](BUS_UPDATES.md). The same gateway also supports Driver V2.
Every bus participant needs maintenance firmware. Hardware testing is pending.
Keep these builds on an isolated bench with the outputs disconnected.
No hardware has been programmed or qualified by the build or test scripts.

## Files

Run `python tools/build.py general-io-updates` from the repository root.
Files go in `build/bus-updates/`. The usual peripheral builds stay separate.

| Hardware | File stem | Profile byte | Supported target addresses |
| --- | --- | --- | --- |
| SK3W six-channel amplifier controller | `general_io_sk3w` | `0x11` | 2–15 |
| SJ2W General I/O rotator | `rotator_sj2w_genio` | `0x12` | 10–25 |
| SK3W General I/O tower rotator | `rotator_sk3w` | `0x13` | 2–15 |

Each stem has two files. The combined `-isp.hex` contains the application,
manifest and boot section for initial ISP installation or recovery.
The `.ascfw` file contains a 16-byte header and the matching application only.
Offsets 6 and 7 contain 02 00 for WMV2. The eight-byte loader tag ends in B2.
Earlier bus loaders require a fresh combined ISP installation. WMV2 protects
every frame with CRC-16 in addition to the page and image CRC-32 checks.
The standard SJ2W rotator, driver v2 and motherboard have different images.
Check the wiring and oscillator against the actual board before using ISP.
The profile check operates only after the correct initial installation.

The DIP address must be unique and lower than the active SYNC count.
The loader only follows an existing bus master. Address 0 is broadcast and
address 1 is reserved for the master. SJ2W adds 10 to the four DIP bits.
A board set to 25 requires a schedule that includes that address.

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
| EEPROM | Last 16 bytes for the maintenance record, initially erased |

## Update sequence

1. The gateway must enforce the [station hold](WMV_FIRMWARE_UPDATES.md#station-hold-and-relay-restoration)
   before admitting any target. The device stores the session, gateway, target,
   local address, profile and CRC in EEPROM. Repeat HOLD until every expected
   participant reports HELD. Silence, an ordinary ACK or a PING is insufficient.
2. General I/O rotators cancel pending moves and wait through the brake delay.
   The PA target requires all six TX inputs inactive and all six channels
   powered off, including completion of cooldown. Power down the channels
   before maintenance. If the check fails, cancel preflight and correct it.
3. A matching ENTER after HELD requests a watchdog restart. Repeat ENTER to
   obtain BOOT_READY. The loader uses USART1 and Timer2 with boot vectors.
   Schedule one firmware frame every second round. Keep SYNC running.
4. BEGIN invalidates the manifest. Stream sequential 256-byte pages using
   [32 fragments and a commit](WMV_FIRMWARE_UPDATES.md#page-transfer-under-test).
   FINISH validates the reset vector and whole-image CRC from flash, then
   writes and reads back the manifest. RUN marks the verified launch in
   EEPROM and transfers control to the application.
5. The application starts held. Repeat RUN until APP_READY, then require
   RESTORE and REPLAYED from all participants before RELEASE. The PA stays
   off and a rotator stays stopped. Driver V2 uses a session-bound EEPROM
   snapshot. An application that restarted before RUN cannot claim success.

## Experimental frame details

Use unicast, flags zero and little-endian fields. CRC-32 covers source,
destination, command and all preceding payload bytes for the frames below.
It detects corruption and provides no authentication.

| Commands in hex | Payload |
| --- | --- |
| 9C ENTER, 9D BOOT_READY, A1 RUN, A3 IDENTIFY, A4 IDENTIFIED | Version 1, profile, 32-bit session, CRC-32 |
| A2 APP_READY | 32-bit session, installed profile, length in 16-bit words, installed image CRC-32, frame CRC-32 |
| A5 RELEASED | Version 1, target address, 32-bit session, CRC-32 |
| 9E BEGIN, 9F FINISH | 32-bit session, profile, 16-bit image length in words, image CRC-32, frame CRC-32 |
| A0 IMAGE_RESULT | 32-bit session, profile, request command, status, image CRC-32, frame CRC-32 |

The image checksum covers the first 12 header bytes followed by the exact
application, without final-page padding. Never substitute the USB target ID.

## Recovery and testing

Before admission, CANCEL can release a failed preflight. After admission,
keep the station held. On lost SYNC, re-establish the schedule and restart
from BEGIN and page zero. After a power loss, use the same gateway, DIP
address and persisted session. If the old application is still intact,
repeat HOLD and ENTER. A damaged maintenance record or invalid application
without a valid admission requires supervised ISP recovery. Never assume
a timeout means the station can transmit.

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
