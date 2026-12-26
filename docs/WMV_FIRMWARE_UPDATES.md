# Updating boards on a live openASC bus

## Decision

Keep the existing master and SYNC running at 57,600 baud. By default the
gateway sends one low-priority firmware frame **every second bus round**.
**Freeze normal commands throughout the station** before the first erase.
Every openASC box inhibits PTT, and each controlled board must report that
it is safe. Leave the bus running for SYNC, safety, status, firmware and
recovery messages. Relays on the target drop out during reset. Restore
them before allowing TX again. Never resume interrupted rotation or tuning.

The [gateway bench build](BUS_UPDATES.md) runs in the panel application
during live setup. The [local USB update](FIRMWARE_UPDATES.md) uses a separate
polled bootloader that pauses WMV service. Only the running panel application
coordinates remote units. Physical testing is still required.

## Board support

The current integration gateway supports 18 board profiles. Use the
[installation guide](BUS_UPDATES.md) for deployment and the
[build matrix](PERIPHERAL_FIRMWARE.md#bus-updates) for the exact rotator
and pickup filenames, calibrations, clocks and address ranges. All results
are software tests. Each board needs hardware qualification.

| Board | Configurator path after first ISP installation | Maintenance behaviour |
| --- | --- | --- |
| Front panel, ATmega2560 | Front USB port | Gateway, persistent hold and peer PTT inhibition |
| Motherboard, ATmega128 | Through the panel and private UART | Local outputs excluded from remote replay |
| Driver V2, profile `0x10` | Bus unit | Session-bound relay snapshot and staged recovery |
| SK3W General I/O PA, `0x11` | Bus unit | TX inhibit and six-channel power-off check |
| SJ2W and SK3W General I/O rotators, `0x12` and `0x13` | Bus unit | Motion stop and brake hold |
| Standard SJ2W rotator, `0x14` | Bus unit | Motion stop and brake hold |
| AlfaSpid, Prosistel and Green Heron, `0x15`–`0x17` | Bus unit | Motor isolation confirmation, STOP and fresh serial feedback |
| V1 pickups, `0x20`–`0x21` | Bus unit | Calibration-specific loader and application |
| V2 pickups, `0x22`–`0x29` | Bus unit | Calibration-specific loader and application |
| FinnPA | ISP only | Hold participant at 13 with amplifier mains off and controller powered |
| Bare RS-232 bench fixture and passive pickup builds | ISP only | Can join a hold without being targets |

Driver V2 at address 1 is the only supported master target. Its application
and master-capable B3 loader use the same fixed 25 slots. The attached
gateway must be a follower. All other targets must be followers. Profiles `0x10`–`0x13` support individual
updates of followers with an existing B2 loader. All groups and all newer profiles
require B3 on each selected board. Use one exact firmware file per
transfer. For example, V1 ID 2 and V2 ID 2 need separate transfers.
The standalone support operator board has no WMV update path.

Before converting an application-only board, finish any pending maintenance
session and back up flash, EEPROM and fuses. Install the matching combined
`-isp.hex`. Set and verify the boot fuses and lock bits separately.
Reserve the last 16 EEPROM bytes for the session on rotators
(`0x0FF0–0x0FFF`) and pickups (`0x03F0–0x03FF`). Initialize this region
to erased bytes on first installation and preserve other settings.
The earlier passive hold record has a different format. Never clear an
active record to bypass recovery.

## Why keep SYNC?

* The [wire contract](WMV_PROTOCOL.md) assigns **start times**. A maximum
  25-byte frame takes 4.34 ms and spans just over eight address starts. Filling
  every available slot at one address can keep its neighbours waiting.
* After 48,000 Timer2 ticks without SYNC (about 6.46 s at 14.7456 MHz),
  idle current nodes lose synchronization and discard queues. A pending
  critical relay command can leave a panel inhibited. The updater also
  loses permission to send. The [legacy comparison](../tests/legacy_test.c)
  shows that firmware from `6440242` can still send an ACK to a directed
  request after timeout.
* Broadcast a PTT hold. Keep the UART and slot scheduler running. Back off
  the firmware sender when the bus is busy. Keep the hold in place if a
  transfer fails after admission.

## Implemented gateway

The Configurator first uses setup command `73` hex to discover units and
populate the station list. See [WMV2 discovery](WMV_PROTOCOL.md#discovery-and-diagnostics).
The gateway uses command `72` hex with version 2. OPEN (operation 1)
carries a random session, target address, profile, size, file checksum
and 2–24 unique addresses including the gateway. OPEN_GROUP (operation 4)
uses FF as the target field and inserts a little-endian 24-bit target mask
before the station list. The profile determines how to interpret the mask.

| Target profile | Bit 0 selects | Permitted target bits | Addresses |
| --- | ---: | --- | --- |
| V1 pickups, `0x20` and `0x21` | 16 | 0–15 | 16–31 |
| SJ2W General I/O and standard SJ2W, all normal RS-232 adapters | 2 | 8–23 | 10–25 |
| Driver V2 | 2 | 0–13 and 23 | 2–15 and 1 |
| All other follower profiles | 2 | 0–13 | 2–15 |

Require at least two selected boards from one profile and zero all
unused bits. FF is a session marker. The on-wire broadcast destination
is still 0. Keep the roster complete even when selecting a subset.
The maximum roster size is independent of the highest address.

OPEN_ISOLATED (operation 5) and OPEN_GROUP_ISOLATED (operation 6) carry
the same fields as their respective open requests. They signal operator
confirmation of RF and motor isolation. The gateway requires this
confirmation when a normal RS-232 adapter is selected or discovered,
including updates to another board. The Configurator requests it again
during recovery, when the original inventory may be unavailable.
Physical isolation must remain in effect through release.

DATA carries one indexed 32-byte block. POLL reads the phase, requested
block, confirmations and errors. The 28-byte reply echoes the request CRC
and carries its own CRC. Bytes 20–23 echo the group mask until DONE, then
the installed image CRC. The gateway keeps one block in RAM. The persisted
session binds the file, target selection and ordered station list.

The [state machine](../uC/front_panel/gateway.c) starts a single transfer
to addresses 2–25 with up to three DISCOVER queries. Groups and
single targets at 1 or above 25 start with a DISCOVER using a separate nonce to
detect unlisted legacy devices, followed by up to three GROUP_PROBE
queries. Within 3.5 s each peer must confirm the requested hold capability.
Every selected board must match the profile and have a loader. For
groups, also check the device family, B3 capability and manifest.
The gateway saves its first checkpoint only after these checks. No station
hold survives a failed discovery.

On GROUP_PROBE, `UNIT_GROUP_HOLD` indicates group hold support and
`UNIT_GROUP_LOADER` identifies a B3 target. All peers must also advertise
`UNIT_GROUP_EXTENDED` (bit `0x40` in this reply only) for a group of new
rotators or pickups, a single V1 pickup at 26–31, or any update targeting
Driver V2 at 1. That driver must also report `UNIT_MASTER`, `UNIT_GROUP_MASTER`
(bit `0x80` on this probe), B3 and a valid manifest. Older applications
can reject the new group profiles or the higher target addresses. Update
these peers first. Keep every address below the SYNC slot count.

Both [pickup generations](BUS_UPDATES.md#power-meter-pickups) report family
6. A bus-programmable pickup reports its exact calibration profile.
A passive pickup reports profile zero and no loader. The gateway requires
HELD, REPLAYED and RELEASED from each pickup in the station list.
While their applications are running, held pickups continue measuring
and servicing PING and SYNC but suppress periodic power reports. A target
stops measuring while its loader writes flash. A V2 master keeps supplying
SYNC and cannot enter the loader.

After HELD from the entire station, identify every selected board before
admission. ENTER, BEGIN, FINISH and RUN are individually addressed. Only
the page fragments and page commit share a broadcast across the selected
loaders. The gateway checks each address once per page against its session,
page number and page CRC. A lost reply repeats the commit. A damaged or
incomplete page triggers up to three shared retries. A successful loader
reconfirms the previous page without rewriting it.

All targets must finish successfully before any RUN. Each restarted
application must confirm profile, length and CRC through APP_READY.
On recovery from the admitted checkpoint the gateway can encounter both
running applications and silent loaders. It rechecks each address, skips
verified running targets and starts unfinished writes at page zero.
See the [loader commands](GENERAL_IO_BOOTLOADER.md#experimental-frame-details).
RESTORE permits Driver V2 to validate and apply its saved state. All units
must confirm REPLAYED before the gateway broadcasts RELEASE and waits for RELEASED.
The gateway saves the decision to release or cancel before broadcasting it.
It requires RELEASED from the entire roster even when cancelling, since a
busy board may have stored HOLD before it could send HELD. A board that
missed HOLD can acknowledge CANCEL without changing any outputs.
Participants save replay readiness and the last released session in their
existing 16-byte EEPROM records. This lets them answer repeated RELEASE
after a reset. General I/O also records when its application has verified
the manifest for APP_READY.
The [driver](../uC/driver_unit_v2/update_state.c) uses a complete EEPROM
snapshot. The earlier owner-replay simulation below remains a separate test.

## Original feasibility model

1. Start with one idle, **non-master ATmega128 driver v2**. It needs one
   initial ISP installation of a WMV bootloader and an application with an
   entry command. Use the same USB port as Configurator. Enter setup on a
   **running** panel whose bus has already started. Cold setup or invalid
   settings can leave `bus_started` false. The panel application must remain
   running as gateway, with normal bus timing and PING service.
2. Select a single nonzero address in the Configurator. Require
   a unique address, a versioned capability response, matching board type,
   hardware variant, clock, flash layout and image, and explicit confirmation.
   A legacy ACK proves none of these. A motherboard image is incompatible
   even though it also uses an ATmega128. Use a distinct remote image ID.
   CRCs detect damage. They do not authenticate a programmer or image.
   Restrict the prototype to a trusted, isolated maintenance bus.
3. Isolate RF, choose a fresh nonzero session and run the hold handshake
   below. Require all seven driver PTT inputs idle with configured polarity
   and drain outstanding relay work before recording the receive state.
   The loader sends neither normal driver PINGs nor ACKs for relay requests.
4. Wait for a loader-specific
   READY naming the peer, session and image. On BEGIN, verify image identity,
   size and bounds and invalidate the old boot record before any application
   erase. Buffer a page in the gateway so USB round trips do not dictate
   bus timing. Keep at most one update frame ready, behind SYNC, replies,
   ordinary control and status traffic. Space outgoing firmware frames by
   two full rounds of the active schedule (about 27.2 ms at the default
   count of 25). Skip busy slots and never catch up with a burst. Three or
   four rounds remain slower options for congested installations.
5. Write and verify sequential pages as below. On FINISH, check the reset
   vector and full image CRC from flash, write the valid record last, then
   reboot. Require a fresh application identity and successful rediscovery
   before restoring the contacts. On interruption, a loader with no valid
   image must stay reachable at the same DIP address. Discard partial page
   data on SYNC loss, reset or inactivity. Keep PTT inhibited through recovery.
   Restart the transfer from page zero. Never jump into a partial image.

## Station hold and relay restoration

The [maintenance prototype](../tests/wmv_update/interlock.c) uses separate
commands for holding PTT and restoring routes. The gateway also processes
the broadcast locally. Control frames 95 through 9A contain version 1, the target
address, a four-byte session ID and CRC-32 covering both addresses, command
and first six payload bytes. WMV flags are zero. IDs below are experimental.

| Hex | Command | Behaviour |
| --- | --- | --- |
| 95 | HOLD_ALL | Broadcast before starting and repeat during maintenance. Freeze ordinary commands, stop motion and inhibit PTT. |
| 96 | HELD | Each box replies when PTT is idle, keys released and routes captured. Peripherals reply only after their local stop checks and queues are clear. |
| 97 | RESTORE | Broadcast only after the new application is ready with a blank driver and the same session. Replay each owner's target routes. |
| 98 | REPLAYED | Every participant confirms readiness again. Each owning box waits for its replay to drain. |
| 99 | RELEASE_ALL | Broadcast after readback and settling. Remove only the maintenance hold. The normal PTT checks still apply. |
| 9A | CANCEL_HOLD | Cancel a preflight that never authorized programming. Unavailable after admission. |
| 9B | RESTORE_DATA | Addressed replay with WMV ACK requested. Carry session, activation command, up to six data bytes and CRC-32. Only a listed owner can stage outputs on the target during restore. |

Use the full installation roster including the gateway, control boxes and
every peripheral. The six-entry display
list and a snapshot of recent PINGs cannot prove all boxes are accounted for.
A listed missing box blocks admission. An old-wire box can be invisible.
Check the station inventory before admission. Repeat HOLD because
unicast page traffic is invisible to other applications. A newly discovered
box requires recovery. A timeout, PING or ordinary ACK never releases PTT.
Only the selected driver's expected timeout is exempt during the hold.
Existing faults and missing unrelated drivers retain their normal effect.

The [shared WMV filter](../uC/wmv_bus/protocol.c) rejects ordinary sends
and incoming requests before automatic ACK. It removes queued work and
retries, retaining directed STOP and PTT release. Unknown extensions, ASCII,
transparent serial, new headings, mains toggles, band changes and normal
relay commands stay blocked. Allow protocol housekeeping, status, the two
safety releases, session-matched transfer and controlled recovery messages.
Do not grant an exception for arbitrary relay commands during restore.

Direct rotators cancel pending movement, stop through the QPN state machine
and wait for the brake delay and idle state.

[FinnPA](BUS_UPDATES.md#finnpa-at-address-13) reports family 10, profile
zero and no loader. The controller checks its idle state at discovery and
again before admitting a hold. When ready it supports single, group and
extended holds. The receipt binds the gateway, target, session and group
selection. During the hold the controller consumes button edges, keeps
reporting OFF, blocks tuning and keying and never restores amplifier power.
The gateway requires FinnPA's hold, restore and release replies even though
it is never a programming target. Existing revision 1 operation is unchanged.

For the [live RS-232 applications](../uC/rotator_rs232/main.c), disconnect
motor power and keep the controllers powered for feedback. The adapter
discards queued headings, finishes any active serial frame and sends STOP
before polling. Prosistel must return an explicit idle response. AlfaSpid
and Green Heron must return three identical headings on separate polls.
A steady heading cannot prove the motor is stopped. The adapter also
requires an idle UART and a sample less than one second old. Missing or
inconsistent feedback triggers a fresh stop and polling sequence.
A disconnected controller can prevent admission, cancellation or release. Keep
the station isolated, restore controller communication and recover via
the original gateway. The separate passive bare-board fixture has no
controller UART or motor control and must stay disconnected from a controller.

Each panel keeps its selections in RAM, including antenna, band, receive,
submenu and both TX/RX banks. It sends its original commands **from its own
address** only to the restarted driver. The gateway keeps a CRC-32 of the
driver's prior logical state, including all 20 owners and types, output masks,
both combination banks, PTT input mappings and TX/RX mode owners. A raw
relay bitmap alone loses the unenergized TX bank and ownership.

The driver stages the replay with its output pins off. Only a matching
state, all replies and idle PTT allow the pins to be driven. Check the
state again after the normal 200 ms settling interval before release.
A held key must be released and pressed again. The check covers software
state. The board has no relay contact feedback in this model.

The [three-box test](../tests/wmv_update/interlock_test.c) exercises two
owners, an unrelated box and a tower controller. It also checks a missed hold, an unknown owner,
an unexpected participant, a missing replay, stale release, corrupted routes,
a PTT pulse during restore and switching to the restored TX bank.

### Scope of the simulation

The host tests enable `WMV_UPDATE_PROTOTYPE` for the panel and driver hooks.
The maintenance and page-transfer tests run separately. Driver status
exchanges, the roster, delivery and reboot are simulated in this model.
The optional gateway builds use the independent implementation above.
Additional boards need live handlers and persistent startup interlocks.
If any participant loses its snapshot or communication fails after admission,
keep the station inhibited until a verified restore or supervised recovery.
Do not automatically re-energize a saved bitmap on an ordinary power-up.

## Page transfer under test

Use WMV frames with flags zero. Single transfers are unicast. Groups
broadcast fragments and commits and receive individual results.
The simulator and ATmega128 loaders share a
[page receiver](../uC/bootloader/bus_pages.c). The ATmega32 uses a
[compact receiver](../uC/bootloader/meter_avr.c) with the same wire format.
All integers are little endian. Each payload starts with the same
four-byte session and two-byte page number. Page zero contains the reset vector.

| Command | Remaining payload | Action |
| --- | --- | --- |
| `92` hex | Index 0–31, eight image bytes | Collect a 256-byte page, tracking received indices in a bitmap. Pad the last page with FF. |
| `93` hex | Page CRC-32, CRC-32 over the first ten payload bytes | Request verification and commit. |
| `94` hex | Status, four bytes of detail, CRC-32 over the first eleven payload bytes | Report verified CRC, missing bitmap, CRC error or write failure. |

Check the sender, recipient, length, session, page and limits before accepting
data. Ignore stale traffic. Resend only missing pieces, or the entire page on
CRC mismatch. A successful response follows full flash readback. Retry a lost
response by repeating COMMIT with the same CRC. The loader confirms the last
successful commit without erasing twice. The model waits 500 ms per response
and allows three repairs per page. A failed write invalidates the session.

## Timing results

Run `python tools/test.py`. With the station frozen for the 120-second
simulation, both roles rejected all 480 ordinary relay requests, verified all
41 pages and maintained a maximum SYNC gap of 1,021.92 ms with WMV2.
The two-round transfer completed at 37.77 s for a follower and 38.38 s
for a simulated master. The measurements below predate the master-capable Driver V2 build.

The following comparison deliberately leaves normal controls enabled to
measure contention. The [simulation](../tests/wmv_update/simulation.c)
uses the production WMV state machines and a restricted target transmitter.
Each case covers 120 s on a shared ideal clock, including receive echo,
Timer2 rephasing and a 12 ms foreground stall per successful page. Eight
nodes share the default 25-slot schedule. Address 4 uploads a synthetic
10,446-byte image (41 pages, matching the size of one driver v2 build).
As synthetic competing traffic, address 5 requests an acknowledged relay operation from 9 every 250 ms,
with at most one outstanding. There are also periodic PINGs and maximum-size
telemetry frames every 200 ms. Each transfer includes a missing fragment,
a balanced two-byte corruption and a lost page result.

| Gateway pacing | Target | Last page verified at | Control ACKs | Worst request to ACK |
| --- | --- | ---: | ---: | ---: |
| No update | None | — | 480 | 28.93 ms |
| Every available slot | 12 | 21.12 s | 475 | 546.29 ms |
| Two rounds (default) | 12 | 37.80 s | 480 | 32.72 ms |
| Three rounds | 12 | 56.44 s | 480 | 44.67 ms |
| Four rounds | 12 | 74.74 s | 480 | 44.80 ms |
| Two rounds (model only) | 1, master | 38.38 s | 480 | 35.39 ms |
| Three rounds | 1, master | 56.39 s | 480 | 41.58 ms |
| Four rounds | 1, master | 74.72 s | 480 | 44.80 ms |

In the same two-round follower test the old format took 38.59 s with a
worst ACK of 57.05 ms. WMV2 detects the balanced two-byte corruption on
the wire and asks for one missing fragment. The original additive checksum
passed that fault, which then required a page retry. Timing also depends
on the exact slot alignment. The result does not predict general throughput.

All WMV2 cases kept the maximum SYNC gap at 1,021.92 ms. Fewer ACKs in the greedy
case mean fewer opportunities to issue a fresh command. No ACK was exhausted.
The timing includes an initial 200 ms wait. It excludes entry, USB transfer,
final verification and restart. This workload gives a starting rate for
bench tests. It establishes no general latency bound.

## Can the loader run the bus?

Yes, in principle. The [ATmega128 datasheet, boot loader section and
Tables 107 and 112–113](https://ww1.microchip.com/downloads/en/DeviceDoc/doc2467.pdf#page=274)
allows execution from the non-read-while-write boot area while application
flash is being written. Select the full 8 KiB boot section at byte
`0x1E000`. Relocate vectors into it during boot and keep the UART, Timer2,
all interrupt paths, constants and helpers there. Keep interrupts enabled
through erase/write waits and long CRC scans. Protect the short SPM sequences
and shared state, including RAMPZ. Restore the vector location, UART, timers
and CPU state on exit. The current USB flash adapter assumes interrupts are
off and needs changes before use here.

The following flash and RAM figures are from the WMV2 build before transaction
numbers. Recheck sizes when building the next firmware release.
Run `python tools/measure_bus_loader.py` with WinAVR for an inert size study.
The probe links at 0x1C000 to measure even oversized combinations and never
produces a flashable file. It uses two-entry queues and 215 bytes static
RAM before update state and stack.

| Probe components | Flash bytes | Bytes left of 8,192 |
| --- | ---: | ---: |
| Standard WMV2 core, timer and UART | 6,564 | 1,628 |
| Same plus reference USB flash engine | 8,682 | −490 |
| Restricted WMV2 plus reference USB flash engine | 7,354 | 838 |
| Restricted WMV2, page receiver, SPM and boot record verification | 7,492 | 700 |

The ATmega128 loaders link at byte `0x1E000` with single-entry
mailboxes, the WMV2 ISR, admission checks and boot records. The manifest
page starts at `0x1DF00`. Build checks enforce the boot origin, tag and
image boundaries. Standard SJ2W and RS-232 profiles use a 7.3728 MHz
clock. Driver V2 and the General I/O profiles use 14.7456 MHz.

Driver V2 derives the master role from address 1. Install the master-capable
B3 image once by ISP. Its loader contains `MS01` just before the B3 tag.
The application has `OASCM1` after the profile marker. The loader verifies
this second marker before committing the new master application. Every
peer must understand the driver mask including bit 23 for address 1.

The group enters and restarts the master last. Across each restart there
can be a brief gap. Inside the loader, Timer2 generates SYNC on the usual
25-slot schedule during programming. The master must receive its own
valid physical echo before processing commands. Missing echo pauses
traffic and triggers another SYNC attempt. Do not start a second master.
On interruption use the identical gateway, file, target list and station
list, even if a loader no longer reports PING. Test reboot gaps on a bench
before station use. Test UART overrun and worst-case ISR
time during real page erases, traffic from legacy nodes, missing echo, power
cuts at every write boundary, DIP changes and recovery after USB loss.

### ATmega32 pickup loader

The [ATmega32 boot section](https://ww1.microchip.com/downloads/en/DeviceDoc/doc2503.pdf#page=255)
holds 4 KiB at byte `0x7000`, including an eight-byte B3 tag at `0x7FF8`.
The manifest occupies `0x6F00–0x6FFF`, leaving 28,416 application bytes.
The loader writes each 256-byte wire page as two 128-byte physical pages.
It reads back both halves before acknowledging the page. BEGIN invalidates
the old manifest. FINISH checks the reset vector, size, image CRC and a
single embedded `OASCGP` marker with format 1 and the exact pickup profile.
This applies to both single and group transfers. Only a verified image
receives a valid manifest.

The loader moves interrupt vectors into the boot section and keeps UART
receive and Timer2 active during flash waits and CRC verification. It
rephases on valid SYNC, waits for five idle ticks and replies in its own
slot. Losing the slot or going 48,000 ticks without SYNC invalidates the
transfer. Restart at BEGIN under the original hold. A successful RUN
restores the application vectors before jumping to the reset vector.

The [host tests](../tests/wmv_update/meter_loader_test.c) cover the wire
protocol and simulated flash faults. Check real interrupt latency, flash
timing, bus echo, power interruption and calibration on both generations
before station use. The simulated driver timings above do not predict
pickup update times.
