# Native Controller and identical TCP ports

Front-panel firmware **2.2.0-dev** serves two identical TCP endpoints on the
existing W5100 and IP address. Each accepts one client. Use the configured port
(normally **64335**) and the next port (**64336**) for two Controllers, or a
Controller and a Status Panel. For configured port 65535, the other port is 65534.
The physical Ethernet menu retains its `Main` and `Control` labels.

Both endpoints provide status, commands, antenna names, submenu choices and menu
settings. **Neither transmits LCD frames**, even while the physical menu or
screensaver is open. The physical display continues normally. Local mode has
been removed from the physical menu and Configurator; legacy stored values are
ignored and their EEPROM bytes are reserved to preserve record offsets.

Update the Controller and front-panel firmware together. An old display-based
Controller will lack its display with this firmware. The new Controller disables
station controls and shows an update message if the native handshake fails.
No EEPROM layout change, force configuration, motherboard, driver or amplifier
firmware update is required. WMV bus frames remain unchanged.

## Wire contract

Framing remains `FE FE command length8 payload FD` towards the box and
`FE FE command length16BE payload FD` towards the PC. Payloads are at most 44 bytes.
TCP reads may split or combine frames. Shared definitions are in
[`controller_protocol.h`](../uC/controller_protocol.h) and
[`panel_protocol.h`](../uC/panel_protocol.h).

| Command | Payload |
| --- | --- |
| D0 HELLO | Version 1, four client-selected session bytes |
| C2 PANEL_STATUS | Existing 44-byte selection/direction snapshot, with session and band context |
| D1 CONTROLLER_STATUS | 32-byte frequency, amplifier, error, LED and submenu snapshot with an optional 8-byte rotator suffix |
| D2 READ | Version, session[4], request ID[2], band context[2], item, index, option |
| D4 WRITE | READ header, expected old value[2], desired value[2] |
| D3 REPLY | READ header, result, up to 31 data bytes |
| D5 ACTION | Version, session[4], band context[2], existing remote command, its payload |

All multibyte integers are big endian. C1, the earlier panel subscription, is an
alias for D0 on either endpoint. Initial CONNECTED, RX names, peer occupancy and
legacy status/direction records remain available. Terminal destinations and
reply queues are independent per connection and reset on disconnect.

D1 fields after version/session: band context[2], CAT frequency in Hz[4]
(zero means unavailable), amplifier flags/state/band/segment/antenna/known[6],
error bits[2], blocking band/address[2], LED bits[2], PTT indication, four submenu
positions, and bus-failure reason/address/command/attempts[4]. Submenu positions
and amplifier preset segments are zero based; panel band segments are one based.

Scalar item IDs match physical menu positions. Additional items provide firmware
information, IP settings, antenna names/flags, submenu names/positions, segment
limits and error clearing. See the shared header for IDs and result codes. Names
are read once per band context, directly from the box. Rotator INIs still provide
map geometry and tower relationships. Native menu pages read settings on opening
and refresh unedited values on the visible page every two seconds.

### Shared rotator destinations

Set option bit 0 (`CTRL_INFO_ROTATOR_TARGETS`) on a D2 read of `CTRL_INFO`
to request the 40-byte D1 format for this connection. The first 32 bytes
are unchanged. Bytes 32 through 39 hold four big-endian target bearings
in A1 through A4 order. Values 0 through 359 are degrees clockwise from
north. The value `0xffff` means no automatic target. Older firmware ignores
the option and keeps sending 32 bytes, so the Controller retains its local
click marker. A new connection always starts with the 32-byte format.

The front panel uses the existing seven-byte WMV `0x66` broadcasts. It
matches the reporting address and subaddress against the selected band's
antenna slots. Different boxes can assign a tower to different slots.
Pair the D1 destination with C2 for the same session and band context.
Show it only on a visible mechanical rotator with a fresh report (age
under five seconds) and a CW or CCW flag. A manual turn reports its
current heading as its target. No extra bus queries are required.

The Controller draws a solid line in the color of the local antenna sector.
Your own clicks appear immediately. For up to two seconds the map ignores
conflicting reports still in transit, ending that wait on a matching report.
Incoming targets never change the selected antenna or the local Stop button's
remembered antenna.

SJ2W and SK3W rotator firmware already provides the necessary fields. The
original RS-232 adapter firmware only repeated the current heading and sent
zero motion flags. Use the integration adapter firmware for these rotators.
It reports a destination only after accepting the serial command and clears
it on arrival or Stop. AlfaSpid positions above 359 degrees are wrapped for
display after checking physical travel.

## Concurrent operators

The box owns the actual state. An edit includes its original value, so changes
made by another Controller or the physical menu are detected instead of silently
overwritten. A physical editor has priority while editing the same setting.
Band/context changes discard obsolete edits. Invalid, stale, busy or PTT-blocked
requests return explicit results. Native edits use the same validated setters as
the physical menu, retaining the existing persistence rules.

One bounded reply is reserved per client before applying an edit, then drained
ahead of status traffic. Further requests cannot overwrite an outstanding reply.
The Controller sends one request at a time; it retries reads only, never writes.
A missing write acknowledgement requires a fresh read. Commands are never
replayed on reconnect. State expires after three seconds.
If status expires during a request, the Controller releases the pending editor
and reloads metadata and visible settings after both status packets recover,
including when TCP stays connected and the band context is unchanged. Submenu
and error-clear acknowledgements do not discard unrelated unapplied menu edits.

Each native client retains the physical destination of a held CW/CCW command.
A band change or disconnect stops that destination, rather than looking up its
old antenna index in the new band. Stops that cannot yet enter the bus queue are
retained independently of Ethernet queue space. Absolute-heading commands keep
their existing behavior.

`D5` also accepts `C1, auxIndex, pressed` (index 0/1, state 0/1). Each client
tracks its own AUX press and suppresses duplicate non-motion actions. CW/CCW
assignments retain the physical target until release, context change, disconnect
or a three-second lease expiry. The Controller renews a held press once per
second; an expired press cannot restart until released and pressed again.
Different clients cannot simultaneously hold CW/CCW on the same target. AUX
release remains accepted during setup or after a context change. The Controller
also releases held AUX buttons on window deactivation/hide and before quitting.

Main-window AUX1/AUX2 sit below **Box menu…**. The frequency is shown as
`S2 - 7.085.00`, or `S2 - --.---.--` without fresh CAT. Rotate's indicator is off
with no band. A lone physical rotator requires an explicit antenna-button
selection; only a lone array is selected automatically. Rotator selection expires
even with one yagi, while Stop continues to remember the last rotated antenna.

Native antenna buttons bypass the physical knob's submenu/rotation focus while
retaining antenna-combination, PTT and routing checks. Native Sub opens named
array/stack controls. Rotate opens the unchanged 800x600 map. A PC menu does not
open, close or take control of the physical LCD menu. Explicit amplifier preset
buttons retain amplifier-off/PTT checks.

## Local priority and bounded traffic

Local input, relay/PTT state, bus/CAT and the physical display run before Ethernet.
The service alternates sockets at most once per millisecond, sharing a **64-byte
payload SPI budget** and at most one decoded command per slice. Adding a second
client does not double that allowance. Nothing waits for a network peer.

Native snapshots are checked at most ten times per second per client, publishing
changed state plus a one-second heartbeat. Unsent snapshots are coalesced. The
per-client four-packet queues, parsers and timeout recovery remain bounded.
From 2.2.2-dev, a full outgoing queue defers legacy status, station occupancy,
direction and RX-name snapshots instead of disconnecting. A four-byte pending
mask per socket regenerates the latest values when room becomes available;
ordered command replies and terminal data keep their existing handling. Native
clients no longer receive duplicate legacy LED/direction packets already covered
by C2/D1. This fixes normal first-action bursts during band, antenna and submenu
changes, including with only one client connected.
Both an uncompleted send and waiting for hardware TX space time out after five
seconds on the affected socket; recovery leaves the other socket running.
Names and menu reads do not trigger extra WMV polling. Power-meter measurements
still come from the separate Raspberry Pi bus analyzer.

Host tests cover independent sessions, two-port subscriptions, stale-context and
concurrent-edit rejection, malformed requests, backpressure, PTT, amplifier-off
checks, shared SPI limits and absence of LCD traffic. Qt tests exercise the real
TCP/native decoder, two live loopback clients with concurrent edits, one-client
reconnects, split band snapshots, interrupted writes/metadata, menu edits, peer
removal, stale status and window geometry. Firmware tests also cover retained
manual-rotation stops across band changes, disconnects and bus backpressure.
The Ethernet service regression reproduces the first-action disconnect with a
delayed TCP acknowledgement, then checks one client, two clients and legacy
consumers for uninterrupted connections, reply delivery and the final selection.
Actual hardware latency and stack headroom under simultaneous local/CAT/bus and
two-client use still need bench testing.

The ATmega2560 test build with these improvements uses approximately 109 KiB of
program space and 6,722 bytes of static RAM, leaving 1,470 bytes for stack and
transient use. AUX adds no EEPROM state. The independent AMP TUNE configuration
uses a 16-byte extension described in [CONFIGURATOR.md](CONFIGURATOR.md).
