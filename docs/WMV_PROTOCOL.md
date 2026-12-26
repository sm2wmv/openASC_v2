# WMV2 bus protocol and timing review

Use one wire version across the entire physical bus. All WMV targets built by
`tools/build.py` use `OPENASC_WMV_V2`, including the B3 bus loaders.
The old additive format is retained for comparison tests. There is no live
fallback. Keep a mixed installation isolated during migration. The passive
Qt Controller TCP monitor can also read historical captures. An external
analyzer or bridge decoding raw frames needs the WMV2 format below.

## Wire format

`FE FC FROM TO FLAGS COMMAND LENGTH DATA[0..15] CRC_LO CRC_HI FD`

* 57,600 baud, 8N1 with receive echo. One character takes 173.61 µs.
  Length counts data bytes only. A complete frame has 10–25 bytes. The
  receiver consumes exactly that many bytes, including any FE, FC or FD in data.
* Source addresses run from 1 through 254. Destination 0 broadcasts. Addresses
  must be below the SYNC count. Flag bit 0 requests an ACK for a unicast.
  Broadcasts never request an ACK. Ordinary application command IDs stay in place.
* CRC-16/IBM-3740 (CCITT-FALSE) covers FROM through the last payload byte,
  including LENGTH. Polynomial 0x1021, start 0xFFFF, no reflection or final XOR.
  The check value for ASCII `123456789` is 0x29B1. Send low byte first.
  A SYNC from master 1 for 25 slots is `FE FC 01 00 00 01 01 19 A9 CC FD`.
* Drop damaged frames without a response. The source address may itself be
  corrupt. A missing ACK causes a retry after five round wraps. The limit
  remains eight total attempts per exchange. A reply must match the peer,
  sequence and request CRC. The CRC of the request occupies the first two
  data bytes. ACK (FA) uses two bytes, NACK (FB) adds an error byte. Both
  carry their own frame CRC. The receiver reserves response and queue space
  before ACK. The driver additionally checks PTT readiness for critical work.
* CRCs detect corruption and provide no sender authentication. Use an isolated,
  trusted bus.

## Transaction sequence numbers

Upgrade all communicating WMV applications together. Earlier WMV2 applications
use unnumbered acknowledgements. The new sender checks sequence support before
sending the first reliable command. SYNC, broadcasts, unacknowledged telemetry,
discovery and the firmware page protocol keep their previous formats.

The sender assigns a 7-bit number per destination when a reliable command enters
the queue. It counts from 1 through 127 and wraps to 1. Bits 7 through 1 of
FLAGS hold the number. Bit 0 requests an acknowledgement. Two deliberate sends
of the same payload receive different numbers. Retries reuse the exact queued
bytes including the number and frame CRC. For example, the first two reliable
requests use FLAGS 03 and 05 hex. Their ACKs use 02 and 04 hex. The length and
wire time of ordinary frames stay the same.

* On first use in a direction, the sender issues A8 hex (SEQUENCE_OPEN) to
  the destination with no payload, the starting number and bit 0 clear.
  This prevents auto-acknowledgement by an old receiver. A matching ACK with
  sequence zero and the OPEN CRC establishes the link. The application
  command stays queued until then. This adds a 10-byte request and a 12-byte
  reply once per direction, about 3.82 ms of wire time plus slot waits.
* Each sender waits for the current transaction before transmitting the next.
  The receiver admits the expected sequence only. It remembers the accepted
  number and CRC for that sender. A matching retry gets an ACK even when
  the receive queue is full. It never adds a second command. A conflicting
  payload with the same number is discarded. A new command rejected for lack
  of queue space still has its original number available on retry.
* Driver V2 commits a critical transaction when the foreground clears the PTT
  interlock and consumes the queued command. While pending, duplicates and
  OPEN requests from that source cannot bypass the interlock. Other commands
  are acknowledged at queue admission. An ACK provides no contact feedback.
* The table keeps up to 25 distinct reliable peers per board in RAM, including
  sparse addresses. Each direction has its own state. There is no timer-based
  eviction. An additional peer cannot evict an active transaction. Routine
  SYNCs, SYNC loss and station holds preserve the numbers of commands already
  consumed. Discarding an unconsumed request invalidates its matching receive
  state so a retry cannot get a success ACK for vanished work. Cancelling a
  queued reliable transmission forces the next transaction to reopen the link.
  A smaller SYNC removes traffic for excluded addresses. A follower that loses
  its own slot discards pending traffic and waits for a valid schedule.
* A restarted sender begins with OPEN. A receiver missing its state, or
  expecting a different number after a queue cancellation, can return NACK
  code 01 (NEED_OPEN). On the first attempt the sender may reopen once.
  A refusal after a retry means delivery is uncertain. The sender fails
  the command and latches the normal inhibit for critical relay work.
  Never assume a lost ACK means an output stayed unchanged.

This handles lost replies on an ordered, single-master bus with unique addresses.
The finite sequence and CRC cannot provide protection against malicious replay,
arbitrarily delayed packets from a previous cycle or power loss during physical
actuation. No sequence state is written to EEPROM.

### FinnPA Operate and Standby

The Main box saves the sequence assigned to its one-byte `0x41` toggle at
successful queue admission. After FinnPA applies the change, it queues a
reliable `0x46` status reply to the requesting box. The first six bytes keep
their normal meaning. Byte 6 echoes the toggle's `FLAGS & 0xFE`, exactly as
in the request ACK. The reply's own FLAGS carry FinnPA's independent outbound
sequence. For example, a toggle with FLAGS `0x05` gets `0x04` in byte 6, even
if the returning status frame uses FLAGS `0x11`.

The Main box checks the source, subaddress, local destination, echoed sequence
and requested mode. A queued toggle waiting for an OPEN cannot be confirmed.
Once the toggle has gone out, a matching reply can confirm execution even
when the toggle ACK was lost or the reply ACK is still queued. A transport
ACK by itself never confirms an amplifier mode change.

Only the successful toggle response carries the extra byte. Ordinary status
and broadcasts remain six bytes. If FinnPA cannot enqueue the reply, it
continues ordinary reporting without attaching the sequence to a later state.
The Main box ignores unmatched or repeated seven-byte replies, including for
status freshness, and retains the timed fallback for five- and six-byte reports.

## Arbitration and synchronization

Configure one master. A broadcast SYNC (01) has flags zero and one slot-count
byte N greater than the master address. SYNC has priority over replies, then
queued traffic. The master expects its own physical echo. It rejects a foreign
master or a different count in its echo. A follower waits for valid SYNC
before accepting ordinary traffic. A mismatched or missing SYNC cannot admit
an update. A 48,000-tick timeout (6.46 s) discards pending traffic. The master
requests SYNC every 7,433 ticks (about 1 s) and may force it on an idle bus
after 32,008 ticks. Five idle ticks clear a partial frame. A stalled physical
transmission times out after 100 ticks.

The UART accumulates CRC as each byte arrives. The high CRC byte prequalifies
SYNC. On a clean final FD the RX interrupt immediately zeros TCNT2 and clears
the pending compare flag, before the general parser and queue handling.
This preserves a common timing reference across board roles. A wrong CRC,
wrong terminator, timeout or UART error leaves the clock alone. Residual skew
comes from oscillator tolerance, UART sampling and time spent waiting for an
interrupt to run. The TX CRC is prepared outside the interrupt lock for
queued messages. Retries reuse it.

| Board clock | Timer2 divisor | Compare | Tick |
| --- | ---: | ---: | ---: |
| 14.7456 MHz | 64 | 30 | 134.5486 µs |
| 7.3728 MHz SJ2W and serial adapters | 8 | 123 | 134.5486 µs |

The original slow-clock setting of 64 and 15 gave 138.8889 µs, a 3.23%
longer tick. The corrected divider uses the
[ATmega128 Timer2 clock selections](https://ww1.microchip.com/downloads/en/DeviceDoc/doc2467.pdf#page=157).
Timer compare counts from zero through the compare value inclusive.

A node at address A may **start** a frame in the two-tick window where the
phase counter is in `[4*A+1, 4*A+3)`. The round takes `4*N+1` ticks including
the wrap. N=25 gives 13.59 ms. Adjacent start windows are 538.19 µs apart.
After the latest possible start in one window, the next opens about 269 µs
later. Occupancy becomes visible after the first UART character, leaving
about **95 µs nominal margin** for relative drift, ISR latency and transmitter
startup. Hardware measurements must confirm that margin. A maximum frame
lasts 4.34 ms and occupies several other addresses’ start opportunities.
A short CRC-protected ACK takes 2.08 ms. Keep firmware pacing at one frame
per two rounds. The update hold blocks ordinary commands during programming.

## Discovery and diagnostics

* A6 DISCOVER is a flags-zero broadcast with a fresh nonzero 32-bit nonce.
  A7 UNIT_INFO is a flags-zero unicast to the requester with the same nonce,
  address, PING family, board profile, capabilities and 32-bit manifest CRC.
  All multibyte values use little endian. Capability bits 0–3 indicate master,
  station hold, installed loader and valid manifest. The CRC comes from the
  installed manifest. The update path separately verifies flash contents.
* AA GROUP_PROBE uses the A6 format. Only its 12-byte A7 reply adds group
  loader (bit 4), group hold (bit 5), extended hold (bit 6) and Driver V2
  master loader (bit 7). The ordinary USB scan table uses those bits for
  local status. Before a group transfer, a single target above address 25
  or a Driver V2 master update, the gateway sends A6 with a separate nonce
  to catch unlisted older units, then requires AA replies. Every group
  transfer requires group holds across the station, plus B3 and a valid
  manifest on each target. Groups of standard or serial rotators or pickups,
  single targets at 26–31 and any selection including the Driver V2 master
  require bit 6 (`UNIT_GROUP_EXTENDED`, 0x40) from every peer. Driver 1
  must additionally report bit 7 (`UNIT_GROUP_MASTER`, 0x80) when selected.
* The panel sends two queries 1.5 s apart, observes normal PINGs (02) and
  collects replies for 3.5 s. Responses use ordinary slots without ACKs.
  Recent PING cache entries that did not respond remain visible. Another
  panel's replies and stale nonces cannot satisfy a scan. Discovery never
  initiates a hold, touches outputs or sends flash commands.
* Setup command 73 hex carries a CRC-32 protected START or READ request.
  The panel returns two eight-byte rows per 39-byte response from a frozen
  snapshot. Rows add fresh, identified, local and conflict bits. The response
  also reports saturating counts of bad CRCs, UART errors, full receive queues
  and lost SYNCs since panel bus initialization. Compare consecutive scans
  to identify growing counters. Field offsets are in
  [scan_protocol.h](../uC/bootloader/scan_protocol.h).
* The panel can list itself and 25 peers. The update roster allows 2–24 total
  units. Overflow, out-of-range addresses, differing identities at an address,
  missing confirmation, absent or multiple masters and unsupported holds
  block normal programming. A silent unit, an old-wire unit or two identical
  devices sharing an address can evade discovery. Verify against the station
  inventory. The gateway rechecks the list and requires each participant to
  confirm HOLD before programming.

### Firmware compatibility before a box update

The Configurator uses START_CHECK (3) and READ_CHECK (4) on setup command
73 hex. The panel interleaves the normal A6 queries with two A9 QUERY_VERSION
broadcasts at 750 and 2250 ms. A9 has the same addressing, flags and nonce
rules as A6. Only A9 elicits a 13-byte A7 payload. Byte 12 adds the unit's
WMV compatibility revision. The original A6 reply remains 12 bytes, including
during gateway maintenance. There is no extra traffic outside the check.

In CHECK responses only, bytes 33 and 34 replace the lost-SYNC counter with
the two corresponding revision bytes. Zero means unknown. A duplicate with
different identity, CRC, capabilities or revision flags a conflict. An older
panel's intact unsupported-operation reply triggers an ordinary scan without
revision data. Malformed or stale replies cannot satisfy the check.

The update build links [requirements.c](../uC/wmv_bus/requirements.c) into
both USB applications. The image CRC covers the seven ASCII bytes `OASCWMV`,
format byte 1 and eight one-byte requirements. The order and mapping from
PING family and profile are defined in [compatibility.h](../uC/wmv_bus/compatibility.h).
Each application reports the entry for its own type. Compatible builds share
a revision. **When a change breaks interoperability, bump the affected entries
in WMV_COMPAT_REVISIONS and rebuild the box pair and the affected applications.**
For example, a new incompatible power report needs a bump to `WMV_PICKUP_REV`
for both pickup generations. Standard and RS-232 rotators share `WMV_ROTATOR_REV`.
The SJ2W and SK3W General I/O rotators have separate `WMV_SJ2W_GENIO_REV` and
`WMV_SK3W_GENIO_REV` entries. Bump all three for a common rotator change.
For a station-wide change, bump all affected families together. Leave values
unchanged for compatible changes. Equality is required in both directions.
Reserve zero for unknown and never reuse a revision for incompatible behavior.
Change the table format before reordering or extending it.

## Recommended next steps

1. Measure the slowest board next to a busy panel with a logic analyzer.
   Observe RX, TX start and a test pin at Timer2 reset under long packets,
   ADC and display activity, PTT changes and flash writes. Check both ends of
   a SYNC interval and deliberately drop a SYNC. If combined skew and startup
   approach 95 µs, first test a 500 ms SYNC period. One extra 11-byte SYNC
   costs about 0.19% of link time per second. It cannot fix long interrupt masking.
2. Consider a stable per-board ID for showing address collisions and remembering
   expected stations, plus explicit set-state commands for existing toggles.
   Exchange identity at discovery time so ordinary traffic stays the same.

## Implementation boundaries

`protocol.c` owns framing, queues, scheduling and retries. It contains no register
access, allocation, waits or application callbacks. All access to an instance is
serialized by its adapter. Queues have fixed compile-time capacities.

An oversized frame is discarded through its declared payload and postamble.
Embedded frames cannot become relay requests, ACKs or early SYNC rephasing.
The existing five-idle-tick timeout also abandons an incomplete discard. This
bounds recovery without interpreting payload bytes as commands.

`bus_usart.c` owns USART2/timer2 on the ATmega2560 front panel and USART1/timer2
on the ATmega128 driver unit v2. TX uses the
data-register-empty interrupt; only final transmit-complete releases the frame.
RX remains enabled for echo. There is no invented RS485 direction pin.

`bus.c` adapts the legacy API, saves/restores interrupt state and reports faults
in foreground context through `front_panel/bus_service.c`. A rejected critical
relay command latches an inhibit until reinitialization: silently ignoring a
failed enqueue would let application and physical output states diverge.

Exhausted critical retries, SYNC loss that discards relay work, and a physical TX
abort that discards relay work also latch delivery uncertainty. Harvesting fault
flags or clearing the menu errors cannot clear that latch. The internal UART has
the same rule. Startup recovery explicitly queues an owner-specific `0x21` clear
for each discovered/used receiver and waits for critical ACKs and settling before
new routes. It requires the updated driver's owner-specific combination cleanup;
clearing fault flags or merely receiving a PING is not evidence of cleared outputs.

Recovery adds one clear/ACK exchange per receiver per panel boot after
the initial sequence handshake, with bounded retries. Existing PINGs provide discovery; duplicate PINGs add no cleanup
traffic and normal PTT requires no new bus exchange. A late new driver waits until
the panel is no longer transmitting. The motherboard receives the same `0x21`
through the existing internal serial format. No new command numbers are required.

The driver enables deferred critical ACKs. The foreground peeks at the head,
checks PTT interlocks, and consumes that same message only when a reply slot is
available. Identical retries share a pending entry without receiving an early
ACK. A deferred WMV2 driver request expires at the second slot-round wrap
after receipt, including time spent behind another request. A fresh retry
can then use the same number. Malformed reliable relay commands expire without
an ACK. This prevents a blocked command from operating a relay much later when
PTT is released. The sender still waits five wraps between attempts and remains
inhibited if it exhausts its retries. Other boards retain their ACK timing.

TX/RX setup sends the existing acknowledged `SET_PTT_SETTINGS` command (`0x25`)
before enabling the mode. Its payload is `[panel address, zero-based input 0..6]`;
mainbox PINGs retain one-based inputs 1..7 (zero means none). Mode setup therefore
does not depend on reception of an unacknowledged PING. Local motherboard TX/RX
combination routes are rejected because that receiver has never implemented them.

The front panel reports TX in bit 7 of the RX antenna byte in its existing
five-byte mainbox PING (`0x02`). It queues a report when the first PTT output
activates and another when the last output releases, including any configured
release delay. The foreground loop waits for the local transmit queue to be
idle for these extra reports. During congestion or loss of sync it keeps checking
the current state, so a short pulse can disappear before a report is queued.
Each accepted PING restarts the 1.5 s heartbeat timer. A due heartbeat can use
any free queue slot and refreshes peers after a missed broadcast.

`bus_ping.c` tracks up to 25 peers at any valid address 1..254, with initialized
status snapshots, individual timeout reports and reusable expired entries. A new
peer cannot evict a live entry or an unreported timeout. Capacity overflow latches
until initialization; the front panel reports it and inhibits PTT because its peer
state is incomplete. All tracked radios participate in band interlocks regardless
of the six-entry display limit. The display list is constructed only when requested,
sorting outside the short per-peer interrupt locks.

## Bus firmware updates

The [gateway and target builds](BUS_UPDATES.md) support individual and
same-image group transfers. Driver V2 at address 1 is the only supported
SYNC master target. Other masters can participate in the hold or serve as
a gateway where supported. A compatible bus revision alone does not qualify
a target. The Configurator checks the family, profile, address, hold support,
loader and installed manifest. The gateway checks the live roster before
requesting the hold.

| PING family | Firmware profile (hex) | Board | Target addresses |
| --- | --- | --- | --- |
| 2 or 3 | 10 | Driver V2, either polarity | 1 as master, 2–15 as followers |
| 7 | 11 | SK3W General I/O PA | 2–15 |
| 4 | 12 | SJ2W General I/O rotator | 10–25 |
| 4 | 13 | SK3W General I/O tower rotator | 2–15 |
| 4 | 14 | Standard SJ2W rotator | 10–25 |
| 4 | 15, 16, 17 | RS-232 AlfaSpid, Prosistel, Green Heron respectively | 10–25 |
| 6 | 20, 21 | Pickup V1, ID 1 or 2 respectively | 16–31 |
| 6 | 22, 23 | Pickup V2, ID 1 or 2 respectively | 2–15 |
| 6 | 24–29 | Pickup V2, SK3W 160, 80, 40, 20, 15, 10 m in order | 2–15 |

Each profile identifies a separate file. The application marker is the six
ASCII bytes `OASCGP`, format byte 1 and the profile. The Configurator checks
for exactly one matching marker in every group image and in individual
images for profiles 0x14–0x17 and 0x20–0x29. The B3 loader and application
must match the board and, for pickups, the calibration. A conventional
profile-zero application cannot become a target by changing the filename.

An individual HOLD uses the target address. A group HOLD broadcasts a
14-byte payload with version, target 0xFF, session32, profile, mask24 and
CRC32. Interpret the mask using the transmitted profile on every peer.
Bit 0 selects address 2 except for V1 pickups, where it selects 16. Only
for Driver V2, bit 23 (0x800000) selects address 1. Bits 0–13 still select
drivers 2–15. Address 25 does not alias driver 1. Rotators with a 10–25
range still use bit 23 for address 25. Driver addresses 1, 2 and 15 give
the wire bytes `01 20 80`. V1 addresses 16, 25 and 31 give `01 82 00`.
Unused bits must be zero. The gateway broadcasts fragments and page commits
once for the group. Admission, startup and image confirmation stay individually
addressed. The gateway waits for all required replies before release. See
[update frames](../uC/wmv_bus/update_frames.h) and the
[transfer sequence](WMV_FIRMWARE_UPDATES.md#implemented-gateway).

### Updating the Driver V2 SYNC master

Select driver 1 alone or with drivers 2–15 using one `driver_unit_v2.ascfw`.
The Configurator requires the normal scan flags, a matching driver family
and the master flag at 1. The file must have the six ASCII bytes `OASCM1`
immediately after the eight-byte group marker (`OASCGP`, 0x01, 0x10).
The master loader also checks this application marker. Existing follower
images remain usable on followers under their normal loader requirements.

The ordinary scan cannot distinguish an older B3 driver loader. During AA
preflight, only a driver at 1 running as master with the default 25 slots
and the `MS01` tag immediately before the B3 loader tag advertises bit 7.
Even for single updates, the gateway checks this capability, group loader
support and the installed manifest on driver 1, plus extended holds on all
peers. A missing capability returns `GW_GROUP_UNSUPPORTED` before HOLD.
The gateway also checks that no other peer claims to be master. The USB
OPEN operations and single-target HOLD layout stay unchanged.

The gateway admits the master after the other selected drivers and restarts
it last. Its loader supplies SYNC while the application is being replaced.
With this schedule all station addresses must be below 25. After interruption
the loader may be the only source of SYNC and the master can be absent from
normal discovery. Recover the held transfer with the original gateway,
image, target list and roster, including driver 1. Never add a second master.

### RS-232 maintenance hold

For any bus transfer with a production RS-232 adapter present, isolate RF
and physically disconnect motor power while keeping controller electronics
powered. The Configurator requires an explicit confirmation, including
during recovery when the original inventory may be unavailable. USB setup
command `0x72` uses `GW_OPEN_ISOLATED` (5) or `GW_OPEN_GROUP_ISOLATED` (6)
after that confirmation. They carry the same body as OPEN (1) or OPEN_GROUP
(4). The request CRC covers the operation. The persisted transfer identity
covers the target, profile, size, image CRC, optional mask and roster so a
recovery can repeat the confirmation. The gateway rejects an ordinary open
with `GW_ISOLATION_REQUIRED` (14) if the target or a responding peer is an
RS-232 adapter. The Configurator never retries a rejected protected request
as an ordinary open.

The adapter stops pending motion and issues STOP. Prosistel must return idle.
AlfaSpid and Green Heron must return three identical headings on separate
polls. The adapter requires fresh feedback and an idle UART to confirm the
hold and release. A steady heading cannot prove that a motor has stopped.
The USB confirmation records the operator's action. It cannot sense motor
power. A bare production adapter with no controller cannot complete this
handshake. The separate bench fixture cannot drive a rotor or receive a bus
update.

## Validation

Run `python tools/test.py`. The WMV2 tests flip every bit of every frame
length, check a reference CRC, damaged SYNC and timer edges, exercise deferred
ACKs, simulate two generations of traffic, and test discovery and the
gateway. The original protocol comparisons exercise the legacy codec only.
The mock AVR adapter runs the real ISR source with simulated registers.
Hardware qualification remains necessary.
