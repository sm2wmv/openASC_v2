# Updating drivers, General I/O, rotators and power meters from the Configurator

This is a **bench build**. The [Driver V2 master test](DRIVER_TIMING.md)
covered a single driver, a box and a bare adapter. FinnPA, powered
equipment and group transfers still need bench testing. Qualify it with
dummy loads and isolated outputs before station use. Keep independent RF
and movement inhibits in place. The maintenance protocol assumes a trusted,
isolated bus. CRCs protect against errors and do not authenticate a sender.

## WMV2 migration

**Upgrade the whole bus before reconnecting it.** Old WMV frames and WMV2
frames are incompatible. An old-wire board may be invisible to the scan even
while powered. Keep the station disconnected from RF and motion while
converting it. Update every panel and bus peripheral. Replace pre-WMV2
loaders by ISP. Install the matching combined image on each board that
lacks a bus loader, including the standard SJ2W rotator, RS-232 adapters
and V1 and V2 power meters. A working USB loader pair can install the new
panel application. Use the Configurator and gateway from the same kit.

The [ISP checklist](FIRMWARE_UPDATES.md#isp-installation-checklist) lists
the combined images and the expected fuse and lock-bit readbacks. Keep outputs
isolated until all communicating applications support numbered WMV2 commands.

## One board or several

Select one board or several that use **one exact firmware file**.
Both Driver V2 polarities can share a transfer. Each rotator model and
each pickup generation and calibration has its own file. Only selected
boards write application flash. **Driver V2 at address 1** is the only
SYNC master that can be a target. Its new loader supplies SYNC while
the application is being replaced.

* **One follower** needs the matching B3 loader. The four original profiles
  (Driver V2, SK3W PA and both General I/O rotators) also accept WMV2 B2
  for individual updates.
* **A group** needs B3 on every selected board and group hold
  support on every participant. An unselected B2 board can participate
  with the current application.
* **Driver V2 at 1**, alone or in a group, requires a
  [master-capable B3 installation](#updating-the-driver-v2-sync-master)
  and extended hold support on every peer.
* **Groups of standard SJ2W rotators, RS-232 adapters or pickups** and
  **single pickups above address 25** also require extended hold support.
  Upgrade older peer applications first. The gateway checks support before
  starting the hold.
  See [peer capabilities](GENERAL_IO_BOOTLOADER.md#gateway-preflight).

Install B3 once by ISP using the combined image. A bus update replaces
the application only. Keep the matching application with B3, as an older
B2-only application can lose the ability to recognize a B3 loader.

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
| Driver V2, positive or negative | `driver_unit_v2` | Bus unit | 1 (master), 2–15 (followers) |
| SK3W General I/O PA | `general_io_sk3w` | Bus unit | 2–15 |
| SJ2W General I/O rotator | `rotator_sj2w_genio` | Bus unit | 10–25 |
| SK3W General I/O tower rotator | `rotator_sk3w` | Bus unit | 2–15 |
| Standard SJ2W rotator | `rotator_sj2w` | Bus unit | 10–25 |
| AlfaSpid RS-232 | `rotator_rs232_alfaspid` | Bus unit | 10–25 |
| Prosistel RS-232 | `rotator_rs232_prosistel` | Bus unit | 10–25 |
| Green Heron RS-232 | `rotator_rs232_green_heron` | Bus unit | 10–25 |
| Power meter V1 | `sensor_unit_PICKUP_UNIT_ID_` + calibration | Bus unit | 16–31 |
| Power meter V2 | `sensor_unit_v2_PICKUP_UNIT_ID_` + calibration | Bus unit | 2–15 |

The standard SJ2W rotator and all three RS-232 adapters use a 7.3728 MHz
ATmega128. Both General I/O rotators, the SK3W PA and Driver V2 use a
14.7456 MHz ATmega128. The pickups use a 14.7456 MHz ATmega32. Confirm
the MCU, crystal, board wiring and calibration before ISP installation.
The [FinnPA controller](#finnpa-at-address-13) stays connected during
other boards' updates. Its own firmware uses ISP.

Both the loader and application add 10 to the DIP value on SJ2W rotators
and RS-232 adapters, 16 on V1 pickups and zero on the other bus targets.
Keep one master. Every address must be unique and below the SYNC slot
count. For example, 25 slots allow addresses 1–24. V1 address 31 needs at
least 32 slots. The 24-unit station limit includes the gateway and master.
Use the working USB loader pair to install this kit's `front_panel.ascfw`
on **every** control box. A panel providing SYNC can serve as the gateway
when all targets are followers.

### Before first ISP installation

Back up flash, EEPROM, fuses and lock bits. Reserve the following bytes
of **internal EEPROM**. After backup, verify that the reserved region is
erased (`FF`) when first installing maintenance support or switching from
a passive hold image to B3. Preserve unrelated settings. A passive pickup
or bench adapter stores its receipt in a different format, even after
release. Complete any active session with the original firmware first.
Never clear a record to bypass a hold.

| Hardware | Reserved bytes | Size |
| --- | --- | --- |
| Driver V2 including relay snapshot | `0x0F60–0x0FFF` | 160 bytes |
| Panel, General I/O, standard SJ2W, RS-232 including bench, FinnPA | `0x0FF0–0x0FFF` | 16 bytes |
| V1 and V2 pickups | `0x03F0–0x03FF` | 16 bytes |

Check [boot section sizes and locks](GENERAL_IO_BOOTLOADER.md#installation-constraints)
and verify the complete installation with ISP. Firmware files omit
EEPROM, fuses and lock bits. Keep the programmer available for recovery.

## Updating the Driver V2 SYNC master

Install this build's **`driver_unit_v2-isp.hex`** once by ISP on the
driver at address 1. Earlier B3 loaders only operate as followers.
They need the new combined image to maintain SYNC during programming.
Use current applications on every peer, including unselected drivers,
panels, pickups and any bare adapter. The ordinary scan cannot distinguish
the B3 revisions. The gateway checks the master capability before HOLD.

The driver supplies a fixed **25-slot** schedule in both its application
and loader. Keep all addresses within 1–24. If converting the bench
from panel master to driver master, set the panel to follower mode
**before** connecting Driver 1. This example uses a USB panel at 4.

| Address | Board | Role |
| --- | --- | --- |
| 1 | Driver V2, DIP 1 | Only SYNC master and update target |
| 2 | Optional second Driver V2, DIP 2 | Follower with B3 for the group test |
| 4 | openASC box connected by USB1 | Follower and gateway |
| 10 | Bare RS-232 adapter, DIP 0 | Rebuilt [bench-only HEX](#bare-rs-232-adapter-on-an-isolated-bench), controller unplugged |

Use the [normal update steps](#start-a-bus-update) with
`driver_unit_v2.ascfw`. For the three-board test select only **1** and
check the station list **1, 4, 10**. With the optional second driver,
select **1 and 2** for a group and check **1, 2, 4, 10**. In a group,
the gateway starts the follower loader first and restarts the master last.
The gateway and bare adapter stay on the station list throughout.

If interrupted, keep the same panel as a follower. **Do not start a
second SYNC master.** Driver 1 can supply SYNC from the loader without
answering a normal scan. Keep it powered and include address 1 in both
original lists during [recovery](#holds-restart-and-interruption).

## FinnPA at address 13

1. Back up the ATmega2560 flash, EEPROM, fuses and lock bits. On first
   installation confirm the last 16 EEPROM bytes are erased (FF). Preserve
   the preset data. Use ISP with `Firmware/ISP-only/finnpa.hex` and the
   existing application-reset configuration. The HEX contains only flash.
   An ISP chip erase may erase EEPROM. Verify or restore it before first boot.
2. Isolate RF and keying. Shut the amplifier down normally and let cooldown
   finish. Leave the low-voltage controller powered and on the WMV2 bus.
   Standby still has mains on. Release both PTT inputs and the local keys,
   stop the motors and wait for any preset write to finish.
3. Use **Device > Scan bus**. Check **FinnPA** at **13** shows **Hold only**.
   Include 13 in the station list and select only the boards being updated.
   The prior dc686f8 Configurator may show **Check loader** for a ready
   participant. **No hold** blocks programming. Check the controls, firmware
   and reserved EEPROM and rescan.
4. Keep FinnPA connected and off through verification, restart and release.
   An interrupted hold survives a controller reset. Recover it from the
   same gateway. Release leaves mains and HV off. Verify the amplifier
   controls and presets with RF isolated before returning to service.

FinnPA checks its own commands and output latches. It cannot measure
external HV, verify contact position or confirm physical cooldown.
The firmware never switches off a running amplifier to start maintenance.

## Power meter pickups

Match the existing calibration to the physical pickup. Calibration is
independent of the DIP address. Append one of the following suffixes to
the generation-specific stem in the table above.

| Pickup | Calibration suffix |
| --- | --- |
| V1 small FT140-61 | `1` |
| V1 large FT240-61 | `2` |
| V2 | `1`, `2`, `SK3W_160M`, `SK3W_80M`, `SK3W_40M`, `SK3W_20M`, `SK3W_15M` or `SK3W_10M` |

For example, install `sensor_unit_PICKUP_UNIT_ID_1-isp.hex` on a small
V1 pickup. Use `sensor_unit_PICKUP_UNIT_ID_1.ascfw` for later updates.
A change of calibration requires ISP. See the [complete profile list](GENERAL_IO_BOOTLOADER.md#files).

Keep all pickups in the station list. A B3 follower can be selected for
**Bus update**. A V2 pickup at address 1 supplies SYNC and shows **Master
only**. A passive pickup with hold support can show **Check loader** and
needs ISP to become a target. Investigate **No hold** before proceeding.

While held, a running pickup continues sampling and sending PINGs.
A master continues sending SYNC. Periodic readings pause and any selected
pickup stops sampling while in its loader. Keep RF isolated until normal
measurements have resumed and you have checked them independently.

## Rotator precautions

Stop all motion and physically disconnect motor power before maintenance.
Leave the controller logic and serial connections powered for feedback.
This applies to **every RS-232 adapter on the bus**, even when updating
a different board. Confirm RF and motor isolation in the Configurator
when prompted. Keep the motors disconnected throughout recovery too.

* The direct rotator boards cancel pending moves and check their idle
  state after the brake delay.
* An RS-232 adapter cancels queued moves, sends STOP, waits for serial
  transmission to finish and polls its controller. Prosistel must report
  idle. AlfaSpid and Green Heron must return three identical headings on
  consecutive polls about a second apart. **A steady heading cannot prove
  the motor has stopped.** The checkbox records operator confirmation.
  The gateway cannot sense disconnection of the motor supply.

Loss of controller feedback can prevent the hold **and its cancellation**
from completing. Restore power to the controller logic and check its
serial connection while keeping motor power isolated. The adapter retries
STOP and polls again. If the gateway times out, follow
[interrupted update recovery](#holds-restart-and-interruption) to finish
the original session. Never use bench firmware to bypass a missing reply.

## Bare RS-232 adapter on an isolated bench

For the three-board test in [START-HERE.txt](START-HERE.txt), use
`python tools/build.py rotator_rs232_bench`. The output is
`build/rotator_rs232_bench/rotator_rs232_bench.hex`. This separate,
ISP-only ATmega128 fixture uses the 7.3728 MHz crystal and the usual
address offset of 10. It listens to broadcasts and responds to discovery
and holds. It never enables USART0 or acknowledges directed movement
commands. It has no controller feedback and cannot stop a motor. **Leave
the controller unplugged** until the correct normal application has been
restored by ISP. The fixture is excluded from aggregate station builds.
It can participate in a hold but cannot be a programming target. Keep the
current three-board bench test separate from live controller testing.

To convert the bench adapter, first complete any pending update and verify
release. Follow the [EEPROM preparation](#before-first-isp-installation)
above. Install the matched B3 combined image, for example
`rotator_rs232_alfaspid-isp.hex`, and switch from application reset to
boot reset. Verify the installation before connecting the controller
with motor power still disconnected.

## Start a bus update

1. Take the station off air, isolate keying, release PTT and stop all motion.
   Isolate motor power and leave serial controllers powered for feedback.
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
4. Select a board marked **Bus update**. Ctrl-click to add or remove
   targets, or Shift-click for a range. Click **Choose firmware…** and
   select one matching WMV2 `.ascfw`. Check the target addresses separately
   from the full station list. Record both lists and the file for recovery.
   Compare all 2–24 station addresses against the actual
   installation. A powered-off, silent or incompatible device can be missing.
   Duplicate addresses can also hide devices. Correct any discrepancy and
   rescan before continuing.
5. Confirm both lists and any isolation prompt. Start the update.
   Keep power and USB connected through image
   verification, restart, restoration and release. Verify contact operation,
   routes and PTT independently before returning to service. Use **Device >
   Exit setup** to resume normal panel operation.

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
It checks extended hold support for the new groups, single pickups
above address 25 and any update targeting Driver V2 at 1. It also checks
for operator confirmation on serial stations. The ordinary scan alone
does not distinguish B2, B3 and the master-capable B3 loader.
A missing or incompatible reply at this stage leaves the station unheld.
It then waits for all listed units to confirm the hold and for a matching
identity from each target before admitting any loader. It paces firmware
frames at most once per two bus rounds. A follower loader waits for SYNC.
Only the Driver V2 loader at address 1 sends SYNC. Motion and ordinary switching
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
Reconfirm RF and motor isolation, as the original scan may be unavailable.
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
as the USB kit. The bus build includes all 18 profiles, including all ten
pickup calibrations. Build the [bare adapter](#bare-rs-232-adapter-on-an-isolated-bench)
separately if needed. The build and tests never program a board.

The gateway tests exercise missing participants, wrong profile, dropped
fragments, lost page replies, USB interruption and session recovery. The Qt
test connects the real serial queue to a simulated panel and flash receiver.
Physical qualification must cover supply loss, reset levels, switching and
PTT timing, SYNC on the wire, DIP settings, UART loading, EEPROM and bench
recovery. See [WMV_FIRMWARE_UPDATES.md](WMV_FIRMWARE_UPDATES.md) for wire details.
