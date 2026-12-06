# Second Ethernet control connection

Two simultaneous TCP clients can use the existing W5100, IP address and cable.
Both can read status and send the existing openASC control commands.

| Connection | Port | Data |
| --- | --- | --- |
| Socket 0 | Existing configured port, e.g. 64335 | Existing Controller and LCD stream |
| Socket 1 | Primary port + 1, e.g. 64336 | Status and control, no LCD frames |

For primary port 65535, the second port is 65534. The Ethernet menu shows
`Main` and `Control` ports beneath the IP/gateway. EEPROM settings remain valid;
no configuration resend or motherboard/driver update is required. The current
Controller stays on its existing port. Future movable panels or a DXLog adapter
can use the second connection; the desktop panel rewrite is later work.

## Protocol and behavior

Framing and command identifiers in `uC/remote_commands.h` are unchanged:
client-to-box is `FE FE command length8 payload FD`; box-to-client uses a two-byte
big-endian length. Control payloads are bounded to 44 bytes. TCP reads may split
or combine frames. Button/keypad actions are defined in `uC/ext_events.h`.

Band/Auto selection, antenna/RX actions, rotators, array directions, controlled
restart and terminal commands pass through the same dispatcher and existing
PTT, band-lock, setup and shutdown checks. Clients' commands are serviced
serially; newer accepted selections follow the existing routing rules.

Each client receives its own initial CONNECTED, RX names, station status,
peer-band/antenna information and cached rotator/array directions. Changes
are published to both clients. Status heartbeats use five seconds on socket 0
and one second on socket 1. Local mode hides the primary LCD stream while
commands and status remain available on both connections.

Terminal destinations are separate per client and reset on that client's
disconnect. Responses are routed by bus source address. Clients explicitly
selecting the same board share its responses; the bus has no per-client terminal
transaction identifiers. Disconnection discards that client's queues/parser.

These are the existing status records, including cached direction data. TCP
heartbeats do not prove a pickup/rotator recently reported. A richer versioned
telemetry contract with freshness and session identity is
available through the opt-in Status Panel extension described in
[STATUS_PANEL.md](STATUS_PANEL.md). Power for that application comes from the
Raspberry Pi bus analyzer, independently of box status and Ethernet heartbeats.

## Local operation takes priority

Local input, relay/PTT state, bus/CAT work and display servicing precede Ethernet.
The service runs at most once per millisecond and alternates the sockets. There
is one shared allowance of **64 payload bytes per work slice**, down from 128,
and at most one decoded remote command per slice. Chip setup has its own slice.
Adding a client does not double the SPI allowance or allocate another framebuffer.

Each client has a fixed four-packet queue, parser, deadlines and recovery.
Superseded unsent status of the same kind is coalesced. Queue overflow, command
stalls and missing SEND_OK recover only the affected socket. A shared SPI/chip
failure necessarily restarts both. Network buffer space and client responses
are never waited for in the foreground loop.

The independent register blocks and 2 KiB TX/RX rings follow the
[WIZnet datasheet](https://docs.wiznet.io/assets/files/W5100_DS_V128E-68b8612e5ec92bb4cdf8f53cf6bfb8a9.pdf).
Shared hardware initialization is separate from connection service and recovery.

## Validation

Tests cover independent streams/terminals, initial snapshots, broadcasts,
partial/combined packets, no secondary LCD, flood fairness, stalled sends,
disconnects/reconnects, stuck commands and shared SPI faults. Each simulated
slice checks its SPI/payload and command limits. The full firmware suite passes,
including mixed-version bus and Configurator interoperability tests.

The AVR build passes with warnings as errors: **103,868 bytes flash** and
**6,366 bytes static RAM**, 290 more RAM bytes than the preceding warning/map
fix. This leaves 1,826 bytes for the stack/interrupt frames. Actual hardware
latency and stack headroom under simultaneous local/CAT/bus/network use still
need measurement. The 2.1.5 test package includes this update; its
`BUILD_INFO.json` records the packaging and desktop startup checks.
