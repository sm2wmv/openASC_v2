# WMV2 B3 bootloaders for drivers, General I/O, rotators and power meters

Use **Device > Update firmware > Bus unit** with the matching
[front-panel gateway](BUS_UPDATES.md). Every bus participant needs
maintenance firmware. These are software-tested bench builds.
Keep RF and motor power isolated. Hardware qualification is pending.

## Files

Run `python tools/build.py bus-updates` from the repository root for all
18 profiles, or `python tools/build.py general-io-updates` for profiles
`0x11–0x13` only. Files go in `build/bus-updates/`. The usual peripheral
builds stay separate.

| Hardware | File stem | Profile byte | Target addresses |
| --- | --- | --- | --- |
| Driver V2, positive or negative | `driver_unit_v2` | `0x10` | 1 (master), 2–15 (followers) |
| SK3W six-channel amplifier controller | `general_io_sk3w` | `0x11` | 2–15 |
| SJ2W General I/O rotator | `rotator_sj2w_genio` | `0x12` | 10–25 |
| SK3W General I/O tower rotator | `rotator_sk3w` | `0x13` | 2–15 |
| Standard SJ2W rotator | `rotator_sj2w` | `0x14` | 10–25 |
| AlfaSpid RS-232 | `rotator_rs232_alfaspid` | `0x15` | 10–25 |
| Prosistel RS-232 | `rotator_rs232_prosistel` | `0x16` | 10–25 |
| Green Heron RS-232 | `rotator_rs232_green_heron` | `0x17` | 10–25 |
| V1 pickup, small FT140-61 | `sensor_unit_PICKUP_UNIT_ID_1` | `0x20` | 16–31 |
| V1 pickup, large FT240-61 | `sensor_unit_PICKUP_UNIT_ID_2` | `0x21` | 16–31 |
| V2 pickup, ID 1 | `sensor_unit_v2_PICKUP_UNIT_ID_1` | `0x22` | 2–15 |
| V2 pickup, ID 2 | `sensor_unit_v2_PICKUP_UNIT_ID_2` | `0x23` | 2–15 |
| V2 pickup, SK3W 160 m | `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_160M` | `0x24` | 2–15 |
| V2 pickup, SK3W 80 m | `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_80M` | `0x25` | 2–15 |
| V2 pickup, SK3W 40 m | `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_40M` | `0x26` | 2–15 |
| V2 pickup, SK3W 20 m | `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_20M` | `0x27` | 2–15 |
| V2 pickup, SK3W 15 m | `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_15M` | `0x28` | 2–15 |
| V2 pickup, SK3W 10 m | `sensor_unit_v2_PICKUP_UNIT_ID_SK3W_10M` | `0x29` | 2–15 |

Each stem has two files. The combined `-isp.hex` contains the application,
manifest and boot section for initial ISP installation or recovery.
The `.ascfw` file contains a 16-byte header and the matching application only.
Offsets 6 and 7 contain 02 00 for WMV2. The eight-byte loader tag ends in
**B3**. The loader tag, manifest and application marker carry the exact
profile byte. Check the wiring, oscillator and pickup calibration before ISP.
These checks cannot detect a wrong initial installation.

Each DIP address must be unique and below the active slot count.
A follower loader waits for the existing SYNC master. Address 0 is
broadcast and address 1 is reserved for the master. SJ2W and RS-232
rotators add 10 to the four DIP bits. V1 pickups add 16. The other
targets use the decoded DIP value.
A V1 pickup at 31 needs at least 32 slots. The complete station list
still holds 2–24 addresses including the gateway and the master.

## Choosing single or group updates

* **One follower.** A matching WMV2 B2 or B3 loader accepts individual updates
  on profiles `0x10–0x13`. All other targets require B3. An existing B2 board
  can receive the current application individually and then participate in a
  group hold while other boards are programmed.
* **Several boards.** Install the matching combined `-isp.hex` once by ISP
  on each selected target that lacks B3. An `.ascfw` transfer changes only
  the application. Ctrl-click **Bus update** rows for one exact profile and
  select its current `.ascfw`. Both Driver V2 polarities can share a transfer.
  Different rotator types or pickup calibrations require separate transfers.

Record the gateway address, filename, image CRC, target addresses and complete
station list before starting. Only the Driver V2 master described below
can be selected at address 1. An older B2-only application installed on B3
may fail to recognize the loader, requiring ISP to restore bus updates.

### Driver V2 at address 1

Install the current `driver_unit_v2-isp.hex` once by ISP, even on a driver
with a previous follower-only B3 loader. The four ASCII bytes `MS01` at
`0x1FFF4–0x1FFF7` precede the usual eight-byte B3 tag. The application
contains `OASCGP`, format byte 1, profile `0x10` and immediately afterwards
the six ASCII bytes `OASCM1`. The Configurator and the master loader both
check this sequence before accepting a new application for address 1.

Use a separate USB panel as a follower. The driver at address 1 must be
the only master. Both application and loader use a fixed 25-slot schedule
(addresses 1–24). Its loader starts SYNC only with valid saved admission,
address and boot configuration. SYNC takes priority over a pending reply.
A valid receive echo establishes synchronization. The loader waits for
the bus and transmitter to be idle before launching the application.
See the [bench setup and selection](BUS_UPDATES.md#updating-the-driver-v2-sync-master).

## Installation constraints

Back up existing flash, EEPROM, fuses and lock bits first. Preserve board
settings and keep ISP recovery available. The scripts do not program fuses,
lock bits or EEPROM. Verify the complete flash image, boot reset, largest
boot section (`BOOTRST=0`, `BOOTSZ1=0`, `BOOTSZ0=0`) and boot locks as
described in the [ISP checklist](FIRMWARE_UPDATES.md#isp-installation-checklist).
Program locks last and preserve the loader's access to application flash.
The ATmega128 must use native mode. Keep JTAG disabled on pickups for the DIP.

| Profiles | MCU | Crystal | Application limit | Manifest bytes | Boot bytes |
| --- | --- | --- | --- | --- | --- |
| `0x10–0x13` | ATmega128 | 14.7456 MHz | 122,624 bytes | `0x1DF00–0x1DFFF` | `0x1E000–0x1FFFF` |
| `0x14–0x17` | ATmega128 | 7.3728 MHz | 122,624 bytes | `0x1DF00–0x1DFFF` | `0x1E000–0x1FFFF` |
| `0x20–0x29` | ATmega32 | 14.7456 MHz | 28,416 bytes | `0x6F00–0x6FFF` | `0x7000–0x7FFF` |

Both layouts reserve the last eight flash bytes for the loader tag and
the last 16 SRAM bytes for the watchdog handoff. Follow the
[EEPROM preparation](BUS_UPDATES.md#before-first-isp-installation) for
the 160-byte Driver V2 region or the 16-byte region on other participants.
Complete any active session before changing images. A passive pickup or
[bare RS-232 bench adapter](BUS_UPDATES.md#bare-rs-232-adapter-on-an-isolated-bench)
uses a different receipt format. Back up, verify release and prepare
erased maintenance storage when switching to B3. The bench image starts
at application reset, disables the controller UART and has no loader.
Leave the controller physically unplugged while that image is installed.

## Gateway preflight

USB setup command `0x72` uses version 2. A single OPEN carries a nonce,
target address, profile, byte count, image CRC and complete station list.
A group OPEN uses target `0xFF` and inserts a 24-bit target mask immediately
before the list. The request CRC-32 covers the operation and remaining
fields including the ordered station list. DATA (2) and POLL (3) are
unchanged.

| Selection | Standard operation | Operator confirmed RF and motor isolation |
| --- | --- | --- |
| One target | `GW_OPEN` (1) | `GW_OPEN_ISOLATED` (5) |
| Several targets | `GW_OPEN_GROUP` (4) | `GW_OPEN_GROUP_ISOLATED` (6) |

Use the protected operations after confirming isolation whenever a live
RS-232 adapter is present, even as an unselected peer. The Configurator
also prompts on recovery because the original scan can be unavailable.
The gateway rejects an ordinary OPEN for a serial target or a newly
discovered serial peer with `GW_ISOLATION_REQUIRED`. If an older gateway
rejects an isolated operation, keep the motors disconnected and check
the gateway version. Never retry with the ordinary operation to skip
the check. The confirmation cannot detect actual motor power.

For a new single target at 2–25 the gateway uses DISCOVER (`0xA6`).
For groups or a single target at 1 or above 25 it first sends DISCOVER
with a separate nonce to detect unlisted legacy devices. It then uses GROUP_PROBE
(`0xAA`). Only the matching probe replies can confirm these capabilities.

| UNIT_INFO flags in a GROUP_PROBE reply | Meaning |
| --- | --- |
| `UNIT_GROUP_LOADER` (`0x10`) | Matching B3 tag |
| `UNIT_GROUP_HOLD` (`0x20`) | Can participate in group maintenance |
| `UNIT_GROUP_EXTENDED` (`0x40`) | Supports extended holds, including Driver V2 at 1 and V1 pickups at 26–31 |
| `UNIT_GROUP_MASTER` (`0x80`) | Driver V2 at 1 can supply SYNC while its loader runs |

The high bits have different local meanings on ordinary scans. Every peer
must support `UNIT_HOLD`. All groups additionally require `UNIT_GROUP_HOLD`
from every peer and `UNIT_GROUP_LOADER` plus `UNIT_IMAGE` from each target.
Groups for profiles `0x14–0x17` or `0x20–0x29` and single targets at
26–31 require `UNIT_GROUP_EXTENDED` on every peer.

Every selection containing **Driver V2 at 1** also requires
`UNIT_GROUP_EXTENDED` from all peers. Only address 1 may report
`UNIT_MASTER`, and it must also report `UNIT_GROUP_MASTER`,
`UNIT_GROUP_LOADER`, `UNIT_LOADER` and `UNIT_IMAGE`. A missing capability
blocks admission before the gateway saves a hold. Update every peer
application first, including panels, unselected boards and bench adapters.

## Update sequence

1. The gateway must enforce the [station hold](WMV_FIRMWARE_UPDATES.md#station-hold-and-relay-restoration)
   before admitting any target. The device saves the session, gateway, target,
   local address, profile, membership and CRC in EEPROM. Repeat HOLD until
   every expected participant reports HELD. Silence, an ordinary ACK or a
   PING is insufficient.
2. Direct rotators cancel moves and wait through the brake delay. RS-232
   adapters send STOP and require fresh controller feedback as detailed in
   [rotator precautions](BUS_UPDATES.md#rotator-precautions). A busy
   Prosistel or a changing heading restarts that check. Loss of feedback
   can block cancellation and release. Pickups mute periodic readings.
   The PA target requires all six TX inputs inactive and all six channels
   powered off, including completion of cooldown.
3. The gateway identifies each selected board individually. ENTER requests
   a watchdog restart. Both loaders use Timer2 and boot vectors. ATmega128
   uses USART1 and ATmega32 uses its single USART. The gateway waits for
   each BOOT_READY and sends BEGIN individually to invalidate each manifest.
   In mixed driver groups the gateway addresses the master last for each
   directed step, including ENTER and RUN.
4. For a group, the gateway broadcasts each 256-byte page as
   [32 fragments and a commit](WMV_FIRMWARE_UPDATES.md#page-transfer-under-test).
   The ATmega32 loader writes and verifies two 128-byte physical pages per
   commit. The ATmega128 writes one 256-byte physical page. The gateway
   waits for a matching page CRC from every target before advancing. On a
   repeated commit, boards that already wrote it confirm without another erase.
5. The gateway sends FINISH individually. Each loader verifies the reset
   vector and whole-image CRC from flash. B3 requires exactly one `OASCGP`
   marker followed by format byte 1 and the local profile for all groups
   and for single targets with profiles `0x14–0x17` or `0x20–0x29`. Driver
   1 requires this marker and its `OASCM1` suffix even on a single update.
   Only then does the loader commit the manifest.
6. RUN launches each verified application individually under hold. The gateway
   checks each APP_READY against the selected image, then requires RESTORE
   and REPLAYED from all participants before RELEASE. The PA stays off and a
   rotator stays stopped. Driver V2 uses a session-bound EEPROM snapshot.
   An application that restarted before RUN cannot claim success.

## Experimental frame details

Group HOLD_ALL carries version 1, target byte `0xFF`, a 32-bit session, a
profile, a 24-bit mask and a CRC-32. The same profile-specific mapping
applies to the USB request, WMV hold and recovery. Use at least two valid
target addresses, with all other bits clear.

| Profiles | Bit mapping | Allowed mask |
| --- | --- | --- |
| V1 pickups (`0x20–0x21`) | Bits 0–15 select addresses 16–31 | `0x00FFFF` |
| SJ2W and RS-232 rotators (`0x12`, `0x14–0x17`) | Bits 8–23 select addresses 10–25 | `0xFFFF00` |
| Driver V2 (`0x10`) | Bits 0–13 select addresses 2–15, bit 23 selects address 1 | `0x803FFF` |
| SK3W PA and tower, V2 pickups | Bits 0–13 select addresses 2–15 | `0x003FFF` |

For example, the mask for Driver V2 at addresses 1 and 2 is `0x800001`.
Bit 23 selects address 25 only for the SJ2W and RS-232 rotator profiles.

The EEPROM record protects local membership with its CRC. Only admitted
group members accept broadcast fragments and commits from that gateway
and session. The WMV broadcast address stays 0. WMV2 protects every
frame with CRC-16 in addition to page and image CRC-32 checks.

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
Boards still awaiting programming restart at page zero. If Driver 1 was
selected, wait for its SYNC and keep it in both lists even if only its
loader is running. Leave the USB gateway in follower mode. A damaged maintenance
record or invalid application without valid admission requires supervised ISP
recovery. Never treat a timeout as permission to transmit.

Run `python tools/test.py` for the host tests. They cover profile mismatch,
corrupt metadata, an interrupted upload, a repeated page commit, writes above
64 KiB, early restarts, invalid persisted records and release after verified
launch. The driver master tests cover both single transfers and mixed
recovery after a follower has restarted with the master still in its loader.
Also test serial feedback loss through cancellation and reconnection,
pickup page writes and the highest V1 addresses. Physical checks still
needed include output levels at reset, actual braking, PTT interlocks,
pickup calibration, EMI, EEPROM retention, serial timing during SPM and
recovery after disconnects at every stage.

To reproduce the offline preview, build the Configurator's
`configurator_preview` CMake target and run it with the output directory
and `build/bus-updates/general_io_sk3w.ascfw` as arguments. It reads the
image size to calculate the page count. The station and progress are simulated.
