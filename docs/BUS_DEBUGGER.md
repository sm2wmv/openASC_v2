# Passive openASC bus debugger

Run the monitor on a Raspberry Pi connected to the bus adapter's USB serial
port. Open its interface from a browser on the Pi or another computer. Python
3.7.2+ is sufficient; only live serial capture needs the `pyserial` dependency.
The interface has no external assets, build step or cloud service.

The monitor reads **raw binary at 57600 baud, 8N1**. It detects legacy WMV
and numbered WMV2 frames automatically during live capture and replay.
All devices on the physical bus still need to use the same protocol.
The monitor never writes serial data, requests ACKs, sends SYNC, or joins
the bus time slots.

## Install and run on the Pi

From the repository root, or the directory extracted from the portable package:

```sh
sudo apt-get install python3 python3-venv
python3 -m venv .venv
.venv/bin/python -m pip install -r tools/bus_monitor/requirements.txt
.venv/bin/python tools/bus_debugger.py --list-ports
.venv/bin/python tools/bus_debugger.py --port /dev/ttyUSB0 --host 0.0.0.0
```

Open `http://<pi-hostname-or-IP>:8765` on your computer. Replace `/dev/ttyUSB0`
with the actual port. A stable `/dev/serial/by-id/...` path is preferable when
several USB devices are attached. Stop the monitor with Ctrl+C.

If the port reports permission denied, add your Pi login to `dialout`, then
log out and back in:

```sh
sudo usermod -a -G dialout "$USER"
```

The default bind address is `127.0.0.1`; `--host 0.0.0.0` permits access from your
LAN. The read-only HTTP interface has no authentication and is intended for a
trusted local network. For access through SSH instead, leave the default bind
address, run `ssh -L 8765:127.0.0.1:8765 user@pi-hostname` on your computer and
open `http://127.0.0.1:8765` there. Use `--http-port` if that port is occupied.

Windows capture also works: install the same requirement with your Python
interpreter and use `--port COM3` (or the detected port name).

## Copy directly from a Windows computer

The deployment script needs Windows OpenSSH (`ssh`, `scp`), `tar`, and an
SSH-enabled Pi. It copies only the debugger and its guide, creates a virtual
environment on the Pi, and installs pyserial. No local Python installation is
needed. Your normal SSH key/password and host-key verification are used.

```powershell
powershell -ExecutionPolicy Bypass -File tools/deploy_bus_debugger.ps1 -Target mike@raspberrypi.local
```

To install and start it in the foreground over SSH:

```powershell
powershell -ExecutionPolicy Bypass -File tools/deploy_bus_debugger.ps1 -Target mike@raspberrypi.local -Start -SerialPort /dev/ttyUSB0
```

Use your actual Pi login and hostname. The default destination is
`~/openasc-bus-debugger`; override with `-Destination relative/path`. Use
`-SshPort` or `-HttpPort` for non-default ports. Re-running updates the debugger
files; restart an already running monitor to load the update. The optional
`-InstallService` mode below uses sudo to install and restart a boot service.

`-PackageOnly` makes a `.tar.gz` under `build/bus-debugger/` without contacting
a Pi. `python tools/package_bus_debugger.py` produces a portable ZIP there too.
Extract either archive, then follow the installation commands above.

## Start automatically when the Pi boots

Stop any foreground monitor with Ctrl+C first. From Windows, copy the latest
files and enable the startup service in one command:

```powershell
powershell -ExecutionPolicy Bypass -File tools/deploy_bus_debugger.ps1 -Target pi@192.168.1.85 -InstallService
```

The defaults are `/dev/ttyUSB0` and TCP port `8765`. SSH prompts for your normal
Pi login; sudo may also request your password to install the service. When setup
succeeds, the monitor is running immediately and will start on subsequent boots.
You can close the SSH session. Repeating `-InstallService` updates and restarts it.

If the files and virtual environment are already on the Pi, run there instead:

```sh
cd ~/openasc-bus-debugger
.venv/bin/python tools/install_bus_debugger_service.py
```

The installer selects your login user (or `SUDO_USER`), runs the monitor as that
user with the `dialout` group, and installs
`/etc/systemd/system/openasc-bus-debugger.service`. `--user`, `--port` and
`--http-port` can override the defaults. `--print-unit` previews the service
definition without changing anything. Installation refuses an occupied HTTP
port unless the existing service is already running; it does not kill a
foreground process or unrelated application.

The service listens on all network interfaces. It starts even when the USB
adapter is absent and keeps reconnecting until it appears. Fatal capture errors
exit the process with `--exit-on-error`, allowing systemd to restart it after
three seconds. A manual browser session without that flag keeps the error
visible instead. A service stop sends SIGINT for a graceful capture shutdown.

```sh
sudo systemctl status openasc-bus-debugger --no-pager
sudo journalctl -u openasc-bus-debugger -n 50 --no-pager
sudo systemctl restart openasc-bus-debugger
sudo systemctl disable --now openasc-bus-debugger  # Stop and disable boot startup
```

Re-enable later with `sudo systemctl enable --now openasc-bus-debugger`.
The installer checks that the HTTP API becomes ready after starting. If the
serial device is unavailable it reports that state; hardware connection is not
required to enable boot startup.

## Try it without hardware

```sh
python3 tools/bus_debugger.py --demo
```

Open `http://127.0.0.1:8765`. The demo includes presence announcements, relay
commands, ACK/NACK, rotator and power data, a bad checksum, an unknown command,
unframed bytes and a payload warning. It never opens a serial port.

## Filtering and inspection

* **Address** matches either source or destination. **Exclude addresses** hides
  either endpoint. Source and destination filters further narrow results.
  Accepts decimal/hex lists and ranges, e.g. `3,5-8,0x10`. Destination `0` is
  broadcast. All active filters are combined.
* Filter by command, corrupted frames, warnings, unframed bytes, NACKs, unknown
  commands or valid frames. Hide routine SYNC/PING traffic with one checkbox.
* Search command names, descriptions, decoded fields, diagnostics and raw hex.
* Select a message for its wire format, checksum or CRC, sequence, flags, payload
  fields and original bytes. Decoded values from corrupt frames are tentative.
* Pause freezes the view while capture and recording continue. Clear view hides
  current history without deleting it. Changing filters searches retained
  history again. Observed devices come only from wire-valid traffic; their
  last-seen timestamps do not establish that they are still online.

All 59 commands in `uC/wmv_bus/bus_commands.h` have a name and description in
the command reference. Detailed payload decoding covers main-box PING/PTT,
driver output lists and PTT mapping, amplifier status, rotator headings and
flags, power meter values, ASCII fragments, SYNC and ACK/NACK. Unconfirmed
device-specific formats stay raw; an unknown command is not itself corruption.

A valid NACK reports a peer error. On WMV2, both ACK and NACK carry the
original request CRC in their first two payload bytes. The third NACK byte
holds the error code. Error 1 requests a fresh sequence handshake.
To identify a reply, check the reversed addresses, sequence and request CRC.
The reply to `SEQUENCE_OPEN` uses sequence zero. Ordinary retries repeat
the same number and CRC. Legacy WMV has no sequence or request CRC.
Neither format confirms physical relay actuation.

## Record, export and replay

The default memory buffer holds the latest 5,000 records. The browser shows
the latest 500 matches, with explicit counts of evicted history. Set
`--capacity` to change retention. These are capture records, including unframed
byte runs; they are not all valid packets.

For a complete session, record to a **new** file. Recording is independent of
display filters and includes raw bytes, UTC receive timestamps and diagnostics:

```sh
.venv/bin/python tools/bus_debugger.py --port /dev/ttyUSB0 --host 0.0.0.0 --record session.jsonl
python3 tools/bus_debugger.py --replay session.jsonl
python3 tools/bus_debugger.py --replay session.jsonl --speed 1
```

Replay defaults to as fast as possible; `--speed 1` follows the recorded host
timestamps. The web interface remains available after replay finishes. The
**Save filtered capture** button downloads the matching records currently in
the memory buffer. Files can be shared for investigating a rewrite failure.

Raw `.bin` captures also replay. Their frame timestamps are assigned during
import because a raw byte file has no timing metadata.

```sh
python3 tools/bus_debugger.py --replay capture.bin
```

For SSH/terminal use, `--headless` prints matching records as JSON lines:

```sh
.venv/bin/python tools/bus_debugger.py --port /dev/ttyUSB0 --headless --address 3 --hide-routine
python3 tools/bus_debugger.py --replay session.jsonl --headless --status corrupt
```

The CLI filter options affect terminal output. Browser filters are per viewer.
Use `--duration 3600` for a one-hour capture. Recording is flushed after each
record and refuses to overwrite an existing file. There is no automatic file
rotation; a disk error stops capture and is shown in the interface/stderr.
The serial reader reconnects every two seconds after a USB disconnection.

## Live station overview

Open **`http://PI_ADDRESS:8765/station`**, or select **Station overview** in the
bus inspector. The overview shows each radio's band, reported PTT, transmit
antenna combination, separate receive combination and receive antenna input.
It also shows rotator headings and last targets, forward/reflected power, SWR,
and amplifier status where those messages are present on the bus.

Headings and power come from received status packets. The monitor never polls
or commands equipment. Values without updates for 30 seconds are marked stale;
capture disconnection also marks them stale. Configured equipment that has not
reported is marked **Not seen**, with no invented zero readings. SWR is blank
when no forward power is present. A stopped rotator's target is labelled
**Last target**, since firmware can retain a previous target. PTT is the state
reported by the main box, not proof that RF is being transmitted.

The latest station state survives traffic-buffer eviction but resets when the
service restarts. Replay ages use the recorded timeline; the page explicitly
labels replay and demo data. Every bus address links back to filtered traffic.

### Antenna names and equipment mappings

Without configuration, radios, rotators and power meters appear as they are
observed, with generic names. To associate antenna names, rotators and power
meters with particular radios, import local Configurator INIs:

```sh
python3 tools/import_station_config.py radio1.ini radio2.ini radio3.ini radio4.ini --controller-settings settings.ini --rotator-settings rotator_settings.ini --output station.json
```

The two Controller files are optional. `settings.ini` supplies radio display
names. `rotator_settings.ini` adds beam width, fixed bearing and array details
only when band and antenna name match. Its older tower index numbers are **not**
used to select rotator bus addresses: the current radio INIs supply those.
Array direction selection and CAT frequency are not inferred from PING packets.
Global Controller pickup settings are not treated as radio-to-meter wiring.

The importer creates a new file and refuses to overwrite an existing one.
The default configuration location is `station.json` at the installation root,
next to `tools/`. Alternatively pass `--station-config /path/to/station.json`.
After changing it, restart the monitor. For an existing Pi service:

```sh
scp station.json pi@PI_ADDRESS:openasc-bus-debugger/station.json
ssh pi@PI_ADDRESS sudo systemctl restart openasc-bus-debugger
```

Keep the station JSON and original INIs private. The root `station.json` is
git-ignored and excluded from debugger packages; code-only deployments preserve
the Pi's copy. `tools/bus_monitor/demo_station.json` is a synthetic schema example
used by `--demo`. JSON keys identify decimal bus addresses; rotators/amplifiers
use `address:subaddress`. Radio band IDs 1–9 are 160/80/40/30/20/17/15/12/10m.
IDs 10 and 11 are 60m and 6m. Each band has up to four antenna slots, and
the radio can have up to 12 separate RX antennas.

## Bus utilization

The bus inspector shows a **Bus utilization** panel. The station overview
focuses on radio paths, antenna bearings and RF power.

The utilization panel shows:

- **Current · 1s:** bytes in the latest completed one-second interval, as a
  percentage of raw UART capacity, with bytes/second underneath.
- **Average:** average of the last 60 completed one-second intervals.
- **Peak · 1s:** highest one-second utilization in that same window.
- **Peak since monitor start:** highest completed one-second reading since
  this monitor process started, retained across USB reconnections.
- **History:** up to 60 one-second bars. The dashed line is the average; the
  vertical scale adjusts to the observed range and is labelled in percent.

The firmware uses 57,600 baud, 8N1: each byte occupies ten wire bits, so
**100% corresponds to 5,760 bytes/second**. For example, 576 received bytes in
one second corresponds to 10%. Every received byte counts, including headers,
checksums, SYNC/PING, ACK/NACK, corrupted frames and unframed bytes. Counting
happens before decoding, so partial frames, filters, paused views and traffic
history eviction cannot change the measured usage.

Rates use a monotonic host clock. A new connection waits for its first complete
second; averages initially use only the completed seconds, with their duration
shown underneath. Connected intervals without bytes count as zero. A serial
disconnection marks the current rate unavailable and preserves the last observed
window. Reconnection starts a new window, excluding the disconnected period.
Restarting the service resets all utilization history and peaks.

### Traffic by sender

The table below the history graph ranks sending addresses by bytes received in
the same window. Names come from the local station mappings where available;
otherwise the observed device type is shown. Select an address to open the bus
inspector filtered to that source. The table shows:

- **Traffic share:** percentage of all received bytes contributed by this sender.
- **Now / Avg / Peak B/s:** latest complete second, average over the window,
  and highest one-second byte rate in the window.
- **Bus avg:** this sender's average percentage of the total UART capacity.

For example, a sender responsible for half the bytes when overall utilization
is 4% has a 50% traffic share and 2% average bus load. The source address is
counted once, regardless of destination: broadcast traffic is not assigned to
address zero, and replies are assigned to the device sending the reply. Frame
overhead is included. Each sender's peak can occur in a different second, so
their individual peaks should not be added together to get the overall peak.

Only valid frames identify a sender. **Unattributed** includes corrupted frames,
unframed bytes and data still awaiting decoding; a corrupted source field must
not implicate an innocent address. If a valid frame spans multiple USB reads or
seconds, each part remains assigned to its original receive interval. Completing
the frame can therefore refine an earlier interval's attribution without
changing the overall usage. All source rows, including Unattributed, sum to the
received-byte total for the window. Filters do not change this table, and silent
configured devices do not appear as senders. On disconnect, current rates become
unavailable and the last observed average/peak remain visible.

This is **estimated observed wire occupancy**, not time-slot occupancy or a
promise of remaining sending capacity. Guard time and reserved/unused slots
are not reconstructed. USB buffering can move bytes between adjacent seconds;
an estimate above 100% is shown with an explanation rather than silently
clipped. Bytes lost before reaching the monitor cannot be counted. Demo rates
are labelled synthetic; utilization is unavailable during replay because the
capture format does not preserve raw serial receive timing. File playback speed
must not be mistaken for bus speed.

## Read-only API for debugging and tools

The same HTTP service can be inspected without driving the browser:

| Endpoint | Returns |
| --- | --- |
| `GET /api/status` | Source state/errors, lifetime counters, retention, devices and bus utilization |
| `GET /api/station` | Latest station equipment with names/freshness, plus bus utilization |
| `GET /api/records?after=0&limit=500` | Records, next cursor, history gaps and whether more remain |
| `GET /api/export?source=3&status=corrupt` | Filtered retained records as downloadable JSONL |
| `GET /api/commands` | Command names and descriptions |

Record/export filters are `address`, `exclude`, `source`, `destination`,
`command`, `status`, `hide_routine=1` and `search`. Poll using the returned
`cursor` as `after`, including when there are no matches. `missed` means records
were evicted from the memory buffer, not proof of packet loss on the bus.
No endpoint transmits or changes hardware state. A saved trace can be replayed
on the development computer and reduced to a regression test in
`tests/test_bus_debugger.py`.

Station entries include `timestamp`, `age_seconds`, and `freshness` (`current`,
`stale`, `offline`, `unseen`). Main-box PING provides band and antenna masks;
`0x66` provides rotator status, `0x67` rotator errors, `0x70` RF measurements,
and `0x46` amplifier responses. Requests, corrupted frames and unsupported
status layouts cannot replace good readings. Heartbeats do not refresh the age
of other measurements. `ignored_telemetry` counts unsupported status payloads;
the corresponding raw records remain available in the inspector.

Power-meter records (`0x70`) accept seven or nine bytes. For nine bytes,
the final big-endian word gives the interval peak in watts. The station API
exposes it as `peak_w`, falling back to `forward_w` on older pickups.
The gauge follows `forward_w`. The inspector retains the original payload.

Both status endpoints include a `utilization` object: `current_percent`,
`current_bytes_per_second`, `average_percent`, `peak_percent`,
`session_peak_percent`, `observed_seconds`, and up to 60 `history` samples with
`bytes` and `percent`. `state` is `measuring`, `active`, or `unavailable`; null
rates mean unavailable, while zero is a measured idle interval. During serial
disconnection the last window's average/peak remain available, but current is
null. `received_bytes` counts raw receive bytes before framing, so it can exceed
the decoded `bytes` counter while a partial frame is still buffered.

`utilization.sources` contains the ranked sender rows. Each row has `address`
(null for Unattributed), `name`, `device_type`, `bytes` in the window,
`traffic_share_percent`, `current_bytes_per_second`, `average_bytes_per_second`,
`peak_bytes_per_second` and the corresponding `current_percent`,
`average_percent`, `peak_percent` of raw UART capacity. `window_bytes` is the
sum of these rows' `bytes`, including unattributed data. Percentage/rate fields
are rounded; use the integer byte totals for exact accounting.

## Capture limits and protocol details

The decoder follows `uC/wmv_bus/protocol.c` and
[the WMV wire contract](WMV_PROTOCOL.md).

**WMV2** uses CRC-16/IBM-3740 (CCITT-FALSE) over FROM through the last
payload byte. The CRC starts at 0xFFFF and arrives low byte first. Flags
bit 0 requests an ACK. Bits 7 through 1 carry the sequence number.

```text
FE FC FROM TO FLAGS COMMAND LENGTH DATA[0..15] CRC_LO CRC_HI FD
```

**Legacy WMV** uses an additive checksum.

```text
FE FE FROM TO SUM FLAGS COMMAND LENGTH DATA[0..15] FD
SUM = (FROM + TO + FLAGS + COMMAND + LENGTH + sum(DATA)) modulo 256
```

FE/FD within payloads are normal data. USB read boundaries do not split frames.
**Unframed bytes** are bytes received outside a recognizable frame candidate.
A small amount can occur when capture starts halfway through a message; a
continuous stream may indicate lost data, noise, or incompatible serial output.
It does not alone identify a bad sender. A recognized but incomplete frame is
reported separately as corrupted. Unframed records retain the original bytes.
Malformed packets and noise are kept instead of discarded. Oversize candidates
are consumed through their declared end, so embedded bytes are not silently
promoted to independent frames. A corrupted length can therefore hide following
frames inside one corrupt candidate; recovery from arbitrary corruption is
inherently ambiguous without wire timing. All captured bytes are retained.

An unfinished candidate is reported after 0.5 seconds of host idle time or at
capture end. Set `--idle-timeout` for unusually slow adapters, or `0` to disable.
This timeout is deliberately different from the firmware's five timer ticks:
USB buffering and OS scheduling cannot reproduce that wire timing.

Timestamps describe receipt by the host, not arrival at the UART. The monitor
cannot measure physical slot timing, prove that all bus bytes were captured,
detect every collision, or recover parity/framing error flags that an adapter
does not expose. It detects checksum, byte/framing and known-layout problems
in the data actually received. A logic analyzer is still needed for electrical
or precise timing investigations.

RTS/DTR are requested inactive before opening the port; software and hardware
flow control are disabled. OS drivers may briefly change modem control lines
when opening a port; if those lines control your adapter's transmitter, verify
the adapter stays receive-only. See the [pySerial API documentation](https://pyserial.readthedocs.io/en/latest/pyserial_api.html#serial.Serial.open).

## Development checks

```sh
python3 -m unittest discover -s tests -p 'test_bus*.py' -v
```

The suite checks arbitrary USB fragmentation, embedded delimiters, corrupted
and oversized frames, byte preservation, command catalog consistency, payload
decoding, filtering, bounded retention, recording/replay, HTTP endpoints and
receive-only serial settings. With a C compiler available (`CC` can select it),
it also checks 4,096 frames per protocol generated by the production
firmware encoder, covering all 16 payload lengths and all 256 repeated
byte values. No device is flashed.

Optional browser checks use Playwright and a local Chromium/Edge installation:

```sh
OPENASC_TEST_PYTHON=python3 node tests/bus_debugger_browser.cjs
```

Set `PLAYWRIGHT_CHANNEL=msedge` for installed Edge, and `NODE_PATH` if Playwright
is installed outside the normal module search path. The browser test starts
and stops its own demo server and writes previews under `build/bus-debugger/`.

Software validation does not replace testing with the actual USB adapter and
Raspberry Pi. License: GPL-3.0-or-later, consistent with the WMV source.
