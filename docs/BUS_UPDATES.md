# Updating Driver V2 and General I/O from the Configurator

This is a software-tested **bench build**. No controller, radio, amplifier,
rotator or relay bank was connected during development. Qualify it with
dummy loads and isolated outputs before station use. Keep independent RF
and movement inhibits in place. The maintenance protocol assumes a trusted,
isolated bus. CRCs protect against errors and do not authenticate a sender.

## WMV2 migration

**Upgrade the whole bus before reconnecting it.** Old WMV frames and WMV2
frames are incompatible. An old-wire board may be invisible to the scan even
while powered. Keep the station disconnected from RF and motion while
converting it. Update every panel and bus peripheral. Replace each
pre-WMV2 Driver V2 or General I/O loader by ISP using its matching combined
image. The USB loader and private motherboard link keep their existing formats.
A working USB loader pair can install the new panel application.

The [ISP checklist](FIRMWARE_UPDATES.md#isp-installation-checklist) lists
the combined images and the expected fuse and lock-bit readbacks. Keep outputs
isolated until all communicating applications support numbered WMV2 commands.

## One board or several

Select one follower to program it individually with an existing **B2** or
new **B3** loader. For a group, install the matching **B3** combined image
once by ISP on each target. Do this during the initial WMV2 conversion.
An application update over the bus cannot replace an older loader.

The updated Configurator can program any subset of followers that use
**one exact firmware file**. For example, both Driver V2 polarities can
share a transfer. The two General I/O rotator models require separate files.
Only the selected boards write flash. Every station participant, including
the gateway and the SYNC master, needs an application that supports group
holds. A B2 board with the new application can participate unselected.

USB box updates automatically [check the other boards' compatibility](FIRMWARE_UPDATES.md#checking-the-bus).
Connect to each control box directly to update its panel or motherboard.
A scan cannot program a remote panel.

In the [25-slot simulation](DRIVER_TIMING.md), six Driver V2 followers
took about 2 minutes together and 11 minutes individually. Allow extra
time for scans, setup and operator checks. The Configurator reports elapsed
time after all targets restart and the station confirms release.

## Which files go where

The Windows kit has the Configurator and a Firmware folder. Each remotely
updatable board needs the matching application and loader. Use the complete `-isp.hex` with
an ISP programmer for a first installation. Subsequent transfers use
`.ascfw` files. The two formats cannot be interchanged.

| Unit | File stem | Configurator menu under Device > Update firmware | Address |
| --- | --- | --- | --- |
| Front panel, including peer boxes | `front_panel` | Front panel | USB1 |
| Motherboard | `motherboard` | Motherboard | Through panel |
| Driver V2, positive or negative | `driver_unit_v2` | Bus unit | 2–15 |
| SK3W General I/O PA | `general_io_sk3w` | Bus unit | 2–15 |
| SJ2W General I/O rotator | `rotator_sj2w_genio` | Bus unit | 10–25 |
| SK3W General I/O tower rotator | `rotator_sk3w` | Bus unit | 2–15 |

The standard SJ2W rotator is a different board. The three General I/O
profiles and Driver V2 use distinct IDs on 14.7456 MHz ATmega128 hardware.
Use the ATmega128 boot configuration and backup procedure in
[FIRMWARE_UPDATES.md](FIRMWARE_UPDATES.md). Reserve the last 16 internal
EEPROM bytes on panels and General I/O boards. Reserve the last 160 bytes
on Driver V2, including its relay snapshot. Start with erased maintenance
storage, preserve unrelated settings and verify the flash, fuses and lock
bits with ISP. A firmware upload never changes fuses.

If the USB loader pair is already installed, use the existing USB update
path to install this kit's `front_panel.ascfw` on **every** control box.
Keep ISP available for recovery. Use the current application with B3.
An older B2-only application can lose the ability to recognize the B3 loader.
The existing master can be the gateway. A running bus master cannot be a
programming target. Every address must be unique and below the SYNC slot count.

The optional `Firmware/ISP-only` folder contains conventional application
images for the standard SJ2W rotator, the three RS-232 rotator variants,
FinnPA and the two power meter generations. Select the matching sensor v2
calibration by the full pickup ID. These boards support WMV2 discovery.
They have no remote loader or live station hold in this build. Their
presence blocks bus programming. Keep existing hardware settings and
application-start fuse arrangements for these conventional builds.

## Start a bus update

1. Take the station off air, isolate keying, release PTT and stop all motion.
   Power down all six amplifier channels and let cooldown finish before
   updating their controller. Keep the controller itself powered.
2. Start the panel normally and wait for the station to settle. Close CAT or
   bridge software using USB1. Select the front USB port and **Device > Connect**.
   Choose **Device > Enter setup remotely**, or hold **Rotate + Sub** on the
   running box. Cold setup has no running bus. The normal setup transition
   clears the gateway box's band selection and its own routes before programming.
3. Choose **Device > Scan bus** or **Device > Update firmware > Bus unit**.
   Allow about four seconds. The list includes the Main box, the SYNC master
   and responding peers. The last column shows how each unit can be updated.
   Check the installed firmware CRC-32 and the Main box error counters.
   Scanning alone creates no maintenance hold.
4. Select a follower marked **Bus update**. Ctrl-click to add or remove
   followers, or Shift-click for a range. Click **Choose firmware…** and
   select one matching WMV2 `.ascfw`. Check the target addresses separately
   from the full station list. Record both lists and the file for recovery.
   Compare all 2–24 station addresses against the actual
   installation. A powered-off, silent or incompatible device can be missing.
   Duplicate addresses can also hide devices. Correct any discrepancy and
   rescan before continuing.
5. Confirm the list and start. Keep power and USB connected through image
   verification, restart, restoration and release. Verify contact operation,
   routes and PTT independently before returning to service. Use **Device >
   Exit conf mode** to resume normal panel operation.

Normal programming requires a complete response from each listed unit,
one master and hold support throughout the station. Cached or PING-only
contacts, conflicting identities and table overflow require investigation.
The gateway also checks for newly seen unlisted participants. Read
[WMV2 protocol and timing](WMV_PROTOCOL.md) for precise limits.

## Transfer verification

The Configurator validates the target, reset vector, file length and CRC-32
before opening a session. A bus image carries 02 00 at offsets 6 and 7.
USB images retain 00 00. The file checksum covers the first 12 header bytes
and the exact application bytes. The last page is padded with FF for writing.
USB requests and replies carry CRC-32. The gateway checks each page response
against its own CRC-32 over all 256 bytes. Missing or damaged pages are sent
again, up to three repairs. A repeated commit can recover a lost reply.

For a group the gateway sends each page once to the bus. It waits for the
correct page number and checksum from every selected address before advancing.
A board that already verified a repeated page confirms it without erasing it
again. The gateway handles loader entry, final verification and launch
individually. All targets must report the installed image before restoration.

Each target checks each page before erasing and compares every byte read back
from flash. It verifies the complete application CRC from flash before
committing the manifest and again at launch. The restarted application reads
its installed profile, length and checksum from that manifest. The gateway
compares all three with the selected file before any RESTORE. A mismatch
leaves the station held. On success the Configurator checks the final CRC
against the file and displays it. CRC detects accidental errors. Use a
trusted source for firmware because this format has no digital signature.

## Holds, restart and interruption

The gateway checks the roster again before it asks the station to stop.
For groups it also probes every unit for group hold support and checks
each target for a B3 loader, valid manifest and matching hardware profile.
The ordinary scan alone does not distinguish B2 and B3.
A missing or incompatible reply at this stage leaves the station unheld.
It then waits for all listed units to confirm the hold and for a matching
identity from each target before admitting any loader. It keeps SYNC and PING service
running and paces firmware frames at most once per two bus rounds. A follower
bootloader does not become a second master. Motion and ordinary switching
requests are blocked during the hold. A held key must be released before use.

Driver V2 freezes its logical receive state with all seven PTT inputs idle.
It saves the contact mask, owners, types, both TX/RX banks and PTT mappings
in EEPROM, bound to this session, address, polarity and driver type. Contacts
drop during reboot. Only the matching held application can restore the snapshot.
It checks the CRC, samples PTT again before applying the pins and waits 200 ms
before confirming restoration. This checks software state. There is no physical
contact feedback. An ordinary cold start never restores an old snapshot.
Amplifiers stay off and interrupted motion never resumes automatically.

If preflight fails after the hold starts, the gateway cancels and waits for
every listed unit to confirm release. A Driver V2 that restarted while held
must validate and restore its saved state even during cancellation. A lost connection,
missing SYNC or verification failure after admission leaves the maintenance
session held. Keep the installation off air. Correct the fault and reconnect
to **the same gateway**. Choose **Device > Scan bus** and then **Recover
interrupted update…**. Use the same file, target addresses and complete
station list, including silent loaders. The saved session checks all three.
A partial write starts again at page zero. The gateway skips boards that
already restarted and confirmed the requested image. A
pending release or cancellation is retried and checked. After cancellation
completes, start a new update to program the board. Never change DIP addresses mid-update.
If a record is corrupt, a peer lost its state or the gateway cannot recover,
keep outputs isolated and use supervised ISP recovery. A reset is not a
general release command.

## Building and checking

Run `python tools/build.py updates`, then `python tools/build.py bus-updates`.
Build the Qt Configurator CMake project. Run `python tools/test.py` and the
CMake build's CTest suite. Use `tools/package_configurator.py --bus-updates`
with the same Qt runtime, licenses, compiler and build-directory arguments
as the USB kit. To include the conventional ISP-only firmware, build the
peripherals and every sensor v2 calibration listed in `tools/build.py`,
then use `--bus-peripherals`. The build and tests never program a board.

The gateway tests exercise missing participants, wrong profile, dropped
fragments, lost page replies, USB interruption and session recovery. The Qt
test connects the real serial queue to a simulated panel and flash receiver.
Physical qualification must cover supply loss, reset levels, switching and
PTT timing, SYNC on the wire, DIP settings, UART loading, EEPROM and bench
recovery. See [WMV_FIRMWARE_UPDATES.md](WMV_FIRMWARE_UPDATES.md) for wire details.
