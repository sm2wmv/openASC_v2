# WMV compatibility contract

Updating the front-panel/motherboard box must not require updating its driver
boards. Normal output control continues to use commands understood by the original
driver. Driver-specific bug fixes and complete retained-TX/RX cleanup are optional
upgrade benefits, not prerequisites for testing the box. The mixed-version host
regression compiles the original receiver and driver handlers from `6440242` and
exercises them with the current panel's route worker and WMV sender.

The executable implementation in original commit `6440242` is the compatibility
reference. Some original comments disagree with its actual encoder and parser.

`FE FE FROM TO SUM FLAGS COMMAND LENGTH DATA... FD`

* UART: 57600 baud, 8 data bits, no parity, one stop bit.
* FROM is nonzero; TO=0 is broadcast. Payload is 0–15 bytes; frame is 9–24 bytes.
* SUM is FROM + TO + FLAGS + COMMAND + LENGTH + all payload bytes, modulo 256.
* FE/FD inside data are ordinary bytes. No escaping, CRC or new identifiers.
* Flag bit 0 requests an ACK for a unicast. Broadcasts never request/generate ACK.
* SYNC=01, broadcast, flags=0, one nonzero device-count byte.
* ACK=FA, unicast, flags=0, zero payload. NACK=FB, unicast, one error byte;
  error 0 means checksum failure. PING=02 begins with a device-type byte.
* Legacy ACK confirms receive-queue acceptance, not successful actuation. The new
  driver delays critical ACKs until its foreground can apply the command after
  checking PTT; neither implementation measures physical relay contacts.
* Dedicated receive-only commands 1A..1E and 24 retain their wire format and ACK
  requests but do not participate in transmit-path PTT interlocks. RX combinations
  14, 15 and 33 still share the transmit antenna bank and remain critical.
* Existing application command numbers and data encodings remain unchanged.

Timer2 uses the original OCR2A=30, prescaler 64. At 14.7456 MHz this is
134.548611 microseconds per tick. The legacy "130 us" comment is approximate.
Address A starts a frame at reference counters `[4*A+1, 4*A+3)`. A count N gives
`4*N+1` ticks in a cycle, including the legacy wrap tick. A frame extends beyond
its start slot; bus occupancy prevents another local transmission until it ends.

The slot counter and hardware timer rephase at the SYNC payload byte, as in old
firmware. A valid checksum and final FD are required before authorizing traffic
or changing the slot count. A damaged candidate can therefore rephase timing but
cannot grant permission to transmit. The master's own RX echo is required.
Configure exactly one master and addresses below its device count.

Retransmission waits five cycle wraparounds, with eight total attempts. Replies
have priority over ordinary TX; master SYNC has priority over both. Five idle
ticks abandon a partial receive. The SYNC watchdog expires after 6000 groups of
eight ticks. An incomplete physical TX is aborted after 100 ticks. SYNC loss
discards pending work; it does not replay stale relay requests on reconnection.

The protocol has no transaction ID. An old ACK from the same peer cannot be
distinguished from a new one, and a retransmitted request may be delivered twice.
Applications must use idempotent output commands. These limitations cannot be
removed while preserving the original wire format.

## Implementation boundaries

`protocol.c` owns framing, queues, scheduling and retries. It contains no register
access, allocation, waits or application callbacks. All access to an instance is
serialized by its adapter. Queues have fixed compile-time capacities.

An oversized frame is discarded through its declared payload and postamble.
Embedded frames cannot become relay requests, ACKs or early SYNC rephasing.
The existing five-idle-tick timeout also abandons an incomplete discard. This
changes malformed-stream recovery only; valid wire frames and timing are retained.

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

Recovery adds one clear/ACK exchange per receiver per panel boot, with the existing
bounded retries. Existing PINGs provide discovery; duplicate PINGs add no cleanup
traffic and normal PTT requires no new bus exchange. A late new driver waits until
the panel is no longer transmitting. The motherboard receives the same `0x21`
through the existing internal serial format. No new command numbers are required.

The driver enables deferred critical ACKs. The foreground peeks at the head,
checks PTT interlocks, and consumes that same message only when a reply slot is
available. Identical retries share the pending entry without receiving an early
ACK. A lost bus session discards the queued command. Other boards retain the
original ACK timing, and command bytes and retry windows are unchanged. A long
interlock can exhaust the sender's retries; the panel then remains inhibited.

TX/RX setup sends the existing acknowledged `SET_PTT_SETTINGS` command (`0x25`)
before enabling the mode. Its payload is `[panel address, zero-based input 0..6]`;
mainbox PINGs retain one-based inputs 1..7 (zero means none). Mode setup therefore
does not depend on reception of an unacknowledged PING. Local motherboard TX/RX
combination routes are rejected because that receiver has never implemented them.

`bus_ping.c` tracks up to 25 peers at any valid address 1..254, with initialized
status snapshots, individual timeout reports and reusable expired entries. A new
peer cannot evict a live entry or an unreported timeout. Capacity overflow latches
until initialization; the front panel reports it and inhibits PTT because its peer
state is incomplete. All tracked radios participate in band interlocks regardless
of the six-entry display limit. The display list is constructed only when requested,
sorting outside the short per-peer interrupt locks.

## Validation

The host suite covers all 16 payload lengths with every repeated byte value,
including FE and FD; queue pressure; wrong/unsolicited ACKs; NACKs and retry
exhaustion; broadcasts; partial/invalid frames; UART errors; SYNC validation,
timeout and physical TX abort. Deterministic random streams exercise parser
bounds. The AVR register model checks the actual adapter source. The original
firmware comparison checks encoded bytes, accepted payloads and slot counters.
Assertion totals include repeated byte/tick comparisons, not independent test
scenarios. These tests are not a silicon or electrical simulation.
