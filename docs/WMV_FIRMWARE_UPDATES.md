# Updating followers on a live openASC bus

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

The live station hold covers gateway panels, Driver V2, the three General
I/O update builds and both generations of power meter pickups with current
ISP firmware. The standard SJ2W rotator, serial adapters and FinnPA still
block live bus programming. Their interlock tests run only on the host.
Use the [installation matrix](BUS_UPDATES.md) for deployment.

| Board or build profile | Configurator update path | WMV prototype coverage |
| --- | --- | --- |
| Front panel, ATmega2560 | Front USB port after initial ISP | Gateway, persistent hold and peer PTT inhibition |
| Motherboard, ATmega128 | Through the panel and private UART after initial ISP | Local outputs excluded from remote replay |
| Driver unit v2, ATmega128 | Bus unit after initial ISP | Page transfer and staged recovery from a session-bound snapshot |
| SJ2W General I/O and SK3W General I/O rotators | Bus unit after initial ISP | Separate WMV bootloaders, motion stop and brake hold |
| Standard SJ2W rotator | None | Common motion stop and brake hold |
| AlfaSpid, Prosistel and Green Heron serial adapters | None | Cancel pending moves, send STOP and check for idle feedback |
| FinnPA | None | Stop jog/tune and release PTT |
| SK3W General I/O PA controller | Bus unit after initial ISP | WMV bootloader, TX inhibit and six-channel power-off check |
| Power meter pickups V1 and V2 | None (ISP only) | Single and group holds, measurements continue while periodic telemetry pauses |

All results are software tests. Each bus target needs initial ISP installation
and hardware qualification. The General I/O loader accepts follower targets only.
The standalone support operator board has no WMV update path.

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
The gateway uses command `72` hex with version 2. OPEN carries a random
session, target address, profile, size, file checksum and 2–24 unique
addresses including the gateway. OPEN_GROUP (operation 4) uses FF as the
target field and inserts a little-endian 24-bit target mask before the
station list. Bit 0 selects address 2 and bit 23 selects address 25. Require
at least two selected followers from one profile. FF is a session marker.
The on-wire broadcast destination is still 0.

DATA carries one indexed 32-byte block. POLL reads the phase, requested
block, confirmations and errors. The 28-byte reply echoes the request CRC
and carries its own CRC. Bytes 20–23 echo the group mask until DONE, then
the installed image CRC. The gateway keeps one block in RAM. The persisted
session binds the file, target selection and ordered station list.

The [state machine](../uC/front_panel/gateway.c) starts each new single
session with up to three DISCOVER queries. Group sessions start with a
DISCOVER using a separate nonce to detect unlisted legacy devices, followed
by up to three GROUP_PROBE queries. Within 3.5 s each peer must confirm
the requested hold capability. Every selected follower must match the
profile and have a loader. For groups, also check the device family, B3
capability and manifest. The gateway saves its first checkpoint only after
these checks. No station hold survives a failed discovery.

Both [pickup generations](BUS_UPDATES.md#power-meter-pickups) report family
6 and profile 0. The updated applications advertise `UNIT_HOLD` and add
`UNIT_GROUP_HOLD` in response to GROUP_PROBE. They advertise no loader.
The gateway counts each pickup in the station list and requires HELD,
REPLAYED and RELEASED from it during a successful transfer. PING and SYNC
service continue. Older pickup applications without hold support block
admission.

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
and wait for the brake delay and idle state. Serial adapters finish the
current UART frame and prioritize STOP over any pending heading. Only a
fresh Prosistel idle response after a follow-up query qualifies in this
model. AlfaSpid and Green Heron return heading only, so they withhold HELD
until an independent way to confirm a stop is integrated. Static heading
alone is insufficient. FinnPA stops its motors, releases remote PTT and
consumes local switch edges while the hold is active.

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

Use unicast WMV frames with flags zero. The [page receiver](../uC/bootloader/bus_pages.c)
is shared by the simulator and General I/O loader. All integers are little
endian. Each payload starts with the same four-byte session and two-byte
page number. Page zero contains the reset vector.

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
for a simulated master. The installed bus loaders are followers only.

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

The actual follower loaders link at 0x1E000 with single-entry mailboxes,
the WMV2 ISR, real admission checks and boot records. With avr-gcc 5.4.0
and linker relaxation, the B3 builds use 6,724 bytes for Driver V2, 6,708 for
the PA and 6,706 for either rotator, including the eight-byte tag. Build
checks enforce the boot origin, tag and image boundaries.

Driver v2 derives the master role from address 1. When updating a master,
keep the **same** address and device count through handoff, continue
SYNC with physical echo, and avoid a second master. The simulation tests
the transfer in steady state. Block master upgrades until entry and reboot
gaps have been measured on the bench. Test UART overrun and worst-case ISR
time during real page erases, traffic from legacy nodes, missing echo, power
cuts at every write boundary, DIP changes and recovery after USB loss.

Other boards need separate qualification for their outputs, clocks,
calibration and boot capacity. In particular, the
[ATmega32 boot section](https://ww1.microchip.com/downloads/en/DeviceDoc/doc2503.pdf#page=255)
is at most 4 KiB. This prototype would need a smaller implementation there.
