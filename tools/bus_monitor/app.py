# SPDX-License-Identifier: GPL-3.0-or-later
"""A receive-only serial monitor and a small, read-only local HTTP interface."""
import argparse
from collections import Counter, deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
from pathlib import Path
import threading
import time
import traceback
from urllib.parse import parse_qs, urlsplit

from .descriptors import COMMANDS, DEVICE_TYPES
from .filters import RecordFilter
from .protocol import StreamDecoder, inspect
from .station import StationState, load_config
from .utilization import BusUtilization


class Capture:
    def __init__(self, capacity=5000, writer=None, output=None, station_config=None, mode="live"):
        self.records = deque(maxlen=capacity)
        self.lock = threading.Lock()
        self.writer, self.output = writer, output
        self.total = self.bytes = 0
        self.counts = Counter()
        self.devices = {}
        self.state, self.message = "starting", "Starting capture"
        self.source = ""
        self.mode = mode
        self.station = StationState(station_config)
        self.utilization = BusUtilization()
        self.address_names = {}
        for group in ("radios", "rotators", "power_meters", "amplifiers"):
            for key, entry in self.station.config[group].items():
                name = entry.get("name")
                if name:
                    names = self.address_names.setdefault(int(key.split(":")[0]), [])
                    if name not in names:
                        names.append(name)

    def status(self, state, message):
        with self.lock:
            if state in ("live", "demo"):
                self.utilization.start()
            else:
                self.utilization.stop()
            self.state, self.message = state, message

    def receive_bytes(self, size):
        with self.lock:
            self.utilization.receive(size)

    def add(self, record):
        with self.lock:
            self.total += 1
            record = dict(record, id=self.total)
            self.bytes += record["size"]
            self.counts[record["status"]] += 1
            if record["warnings"]:
                self.counts["warnings"] += 1
            if record["command"] == 0xFB:
                self.counts["nack"] += 1
            if record["status"] == "valid":
                source = record["source"]
                device = self.devices.setdefault(source, {"address": source, "type": "Unknown", "frames": 0})
                device["last_seen"] = record["time"]
                device["frames"] += 1
                if record["command"] == 2 and record["payload"]:
                    device["type"] = DEVICE_TYPES.get(record["payload"][0], "Unknown")
            self.records.append(record)
            self.station.add(record)
            self.utilization.attribute(record)
        # A single producer owns recording/output; never block HTTP on disk I/O.
        if self.writer:
            try:
                self.writer.write(json.dumps(record, ensure_ascii=True) + "\n")
                self.writer.flush()
            except OSError as exc:
                raise RuntimeError(f"Capture recording failed: {exc}") from exc
        if self.output:
            try:
                self.output(record)
            except OSError as exc:
                raise RuntimeError(f"Terminal output failed: {exc}") from exc

    def snapshot(self):
        with self.lock:
            return {"state": self.state, "message": self.message, "source": self.source,
                    "total": self.total, "bytes": self.bytes, "counts": dict(self.counts),
                    "retained": len(self.records), "capacity": self.records.maxlen,
                    "evicted": self.total - len(self.records),
                    "utilization": self._utilization_snapshot(),
                    "devices": [dict(self.devices[k]) for k in sorted(self.devices)]}

    def station_snapshot(self):
        with self.lock:
            return dict(self.station.snapshot(self.state, self.mode), source=self.source,
                        message=self.message, total=self.total, counts=dict(self.counts),
                        utilization=self._utilization_snapshot())

    def _utilization_snapshot(self):
        # Caller holds the capture lock; names are display metadata, not evidence
        # that a configured device has sent anything during the measured window.
        result = self.utilization.snapshot(self.mode)
        for source in result["sources"]:
            address = source["address"]
            kind = self.devices.get(address, {}).get("type", "Unknown device")
            source["device_type"] = kind if address is not None else None
            source["name"] = (" · ".join(self.address_names.get(address, [])) or kind) if address is not None else "Unattributed"
        return result

    def query(self, record_filter, after=0, limit=500):
        with self.lock:
            records = list(self.records)
            latest = self.total
        result, cursor = [], after
        missed = max(0, records[0]["id"] - after - 1) if records else 0
        for record in records:
            if record["id"] <= after:
                continue
            cursor = record["id"]
            if record_filter.matches(record):
                result.append(record)
                if len(result) >= limit:
                    break
        return {"records": result, "cursor": cursor, "missed": missed, "more": cursor < latest}

    def export(self, record_filter):
        with self.lock:
            records = list(self.records)
        return [r for r in records if record_filter.matches(r)]


def publish(capture, records):
    for record in records:
        capture.add(record)


def monitor_serial(args, capture, stop, serial_module=None):
    if serial_module is None:
        try:
            import serial as serial_module
        except ImportError as exc:
            raise RuntimeError("Live capture needs pyserial: python3 -m pip install -r tools/bus_monitor/requirements.txt") from exc
    decoder = StreamDecoder()
    while not stop.is_set():
        port = None
        try:
            # Configure before opening. There is intentionally no serial write,
            # break, ACK or SYNC path. Disable every form of flow control.
            port = serial_module.Serial(port=None, baudrate=57600, bytesize=8, parity="N", stopbits=1,
                                        timeout=0.1, xonxoff=False, rtscts=False, dsrdtr=False)
            port.dtr = False
            port.rts = False
            port.port = args.port
            port.open()
            capture.status("live", f"Listening on {args.port} · 57600 baud · 8N1")
            last_data = time.monotonic()
            while not stop.is_set():
                data = port.read(min(max(port.in_waiting, 1), 4096))
                if data:
                    last_data = time.monotonic()
                    # Measure every byte at receipt, before framing/idle flush.
                    # Decoder buffering and display filters cannot alter usage.
                    capture.receive_bytes(len(data))
                    publish(capture, decoder.feed(data))
                elif args.idle_timeout and time.monotonic() - last_data >= args.idle_timeout:
                    publish(capture, decoder.flush("Host idle timeout before frame completed"))
        except (serial_module.SerialException, OSError) as exc:
            publish(capture, decoder.flush("Serial connection interrupted before frame completed"))
            capture.status("reconnecting", f"Serial connection unavailable: {exc}. Retrying in 2 seconds.")
        finally:
            if port:
                port.close()
        if not stop.is_set():
            stop.wait(2)
    publish(capture, decoder.flush())


def replay(args, capture, stop):
    path = Path(args.replay)
    capture.status("replay", f"Reading {path.name}")
    if path.suffix.lower() == ".bin":
        decoder = StreamDecoder()
        with path.open("rb") as handle:
            while not stop.is_set():
                chunk = handle.read(4096)
                if not chunk:
                    break
                publish(capture, decoder.feed(chunk))
        publish(capture, decoder.flush())
        return
    previous = None
    with path.open(encoding="utf-8") as handle:
        line_number = 0
        while not stop.is_set():
            line = handle.readline(65537)
            if not line:
                break
            line_number += 1
            try:
                if len(line) > 65536:
                    raise ValueError("capture line exceeds 64 KiB")
                if not line.strip():
                    continue
                item = json.loads(line)
                raw = bytes.fromhex(item["raw_hex"])
                timestamp = float(item["timestamp"])
                if not math.isfinite(timestamp) or not 0 <= timestamp <= 253402300799:
                    raise ValueError("timestamp is outside the supported range")
                errors = item.get("errors", [])
                if not isinstance(errors, list) or not all(isinstance(e, str) for e in errors):
                    raise ValueError("errors must be a list of strings")
                record = inspect(raw, timestamp, noise=item.get("status") == "noise")
                # Preserve boundary diagnostics such as idle timeout, while
                # recomputing checksums and descriptors using today's decoder.
                record["errors"] = list(dict.fromkeys(errors + record["errors"]))
                if record["errors"] and record["status"] != "noise":
                    record["status"] = "corrupt"
            except (ValueError, KeyError, TypeError, AttributeError, OverflowError, OSError) as exc:
                raise ValueError(f"{path.name}, line {line_number}: {exc}") from exc
            if args.speed and previous is not None:
                if stop.wait(max(0, timestamp - previous) / args.speed):
                    break
            previous = timestamp
            capture.add(record)


def demo(capture, stop):
    # Synthetic receive fixtures only. These bytes are never sent to a port.
    def frame(source, destination, command, payload=b"", flags=0):
        payload = bytes(payload)
        checksum = (source + destination + flags + command + len(payload) + sum(payload)) & 255
        return bytes((254, 254, source, destination, checksum, flags, command, len(payload))) + payload + b"\xfd"
    bad = bytearray(frame(3, 5, 0x16, [1, 4], 1))
    bad[4] ^= 0x20
    examples = [frame(1, 0, 1, [25]), frame(3, 0, 2, [1, 2, 4, 1, 130]),
                frame(5, 0, 2, [2]), frame(3, 5, 0x16, [1, 4], 1), frame(5, 3, 0xFA),
                frame(8, 0, 0x66, [4, 0, 0, 182, 0, 225, 12]),
                frame(12, 0, 0x70, [1, 3, 232, 0, 12, 0, 125]), bytes(bad),
                frame(5, 3, 0xFB, [0]), frame(8, 3, 0x80, b"ready\r\n"),
                frame(7, 3, 0x99, [254, 253]), b"\x00\x55\x80",
                frame(3, 5, 0x25, [3, 8], 1),
                frame(4, 0, 2, [1, 0, 5, 19, 0]), frame(6, 0, 2, [1, 0, 1, 1, 0]),
                frame(10, 0, 2, [1, 0, 0, 0, 0]),
                frame(9, 0, 0x66, [4, 0, 1, 31, 1, 31, 6]),
                frame(9, 0, 0x66, [4, 1, 0, 45, 0, 45, 6]),
                frame(11, 0, 0x66, [4, 0, 0, 92, 0, 92, 6]),
                frame(14, 0, 0x46, [0, 3, 0, 4, 0, 1])]
    decoder = StreamDecoder()
    capture.status("demo", "Synthetic example traffic · no serial connection")
    while not stop.is_set():
        for raw in examples:
            capture.receive_bytes(len(raw))
            publish(capture, decoder.feed(raw))
            if stop.wait(0.25):
                return


def make_server(capture, host, port):
    web = Path(__file__).with_name("web")
    assets = {"/": ("index.html", "text/html; charset=utf-8"),
              "/station": ("station.html", "text/html; charset=utf-8"),
              "/station/": ("station.html", "text/html; charset=utf-8"),
              "/station.js": ("station.js", "text/javascript; charset=utf-8"),
              "/station.css": ("station.css", "text/css; charset=utf-8"),
              "/utilization.js": ("utilization.js", "text/javascript; charset=utf-8"),
              "/utilization.css": ("utilization.css", "text/css; charset=utf-8"),
              "/app.js": ("app.js", "text/javascript; charset=utf-8"),
              "/style.css": ("style.css", "text/css; charset=utf-8")}

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_args):
            pass

        def respond(self, body, content_type="application/json", status=200, filename=None):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Security-Policy", "default-src 'self'; connect-src 'self'; object-src 'none'; frame-ancestors 'none'")
            if filename:
                self.send_header("Content-Disposition", f'attachment; filename="{filename}"')
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            try:
                if len(self.path) > 4096:
                    raise ValueError("Request is too long")
                url = urlsplit(self.path)
                params = {k: v[-1] for k, v in parse_qs(url.query, max_num_fields=20).items()}
                if url.path in assets:
                    filename, content_type = assets[url.path]
                    self.respond((web / filename).read_bytes(), content_type)
                    return
                if url.path == "/api/status":
                    result = capture.snapshot()
                elif url.path == "/api/station":
                    result = capture.station_snapshot()
                elif url.path == "/api/commands":
                    result = COMMANDS
                elif url.path == "/api/records":
                    after = int(params.get("after", 0))
                    limit = int(params.get("limit", 500))
                    if after < 0 or not 1 <= limit <= 1000:
                        raise ValueError("after must be nonnegative and limit must be 1–1000")
                    result = capture.query(RecordFilter(params), after, limit)
                elif url.path == "/api/export":
                    records = capture.export(RecordFilter(params))
                    body = "".join(json.dumps(r, ensure_ascii=True) + "\n" for r in records).encode()
                    self.respond(body, "application/x-ndjson", filename="openasc-capture.jsonl")
                    return
                else:
                    self.respond(b'{"error":"Not found"}', status=404)
                    return
                self.respond(json.dumps(result, ensure_ascii=True).encode())
            except ValueError as exc:
                self.respond(json.dumps({"error": str(exc)}).encode(), status=400)
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                pass

    return ThreadingHTTPServer((host, port), Handler)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Passive openASC WMV bus debugger. Never transmits on the serial port.")
    sources = parser.add_mutually_exclusive_group()
    sources.add_argument("--port", help="USB serial device, e.g. /dev/ttyUSB0 or COM3 (57600 8N1)")
    sources.add_argument("--demo", action="store_true", help="Show synthetic traffic without hardware or dependencies")
    sources.add_argument("--replay", help="Read a recorded .jsonl capture or raw .bin file")
    parser.add_argument("--list-ports", action="store_true", help="List USB serial ports and exit")
    parser.add_argument("--host", default="127.0.0.1", help="Web bind address; use 0.0.0.0 for trusted LAN access")
    parser.add_argument("--http-port", type=int, default=8765)
    parser.add_argument("--headless", action="store_true", help="Print matching records as JSON lines; no web server")
    parser.add_argument("--exit-on-error", action="store_true", help="Exit on a fatal capture error so a service manager can restart the monitor")
    parser.add_argument("--record", help="Write all traffic to a NEW JSONL file, regardless of display filters")
    parser.add_argument("--station-config", help="Station display mappings JSON (default: station.json in installation directory)")
    parser.add_argument("--capacity", type=int, default=5000, help="Number of recent records retained in memory")
    parser.add_argument("--idle-timeout", type=float, default=0.5, help="Host seconds before abandoning a partial frame; 0 disables")
    parser.add_argument("--speed", type=float, default=0, help="JSONL replay speed; 0=as fast as possible, 1=original timing")
    parser.add_argument("--duration", type=float, default=0, help="Stop after this many seconds; 0=until Ctrl+C")
    for key in ("address", "exclude", "source", "destination", "command"):
        parser.add_argument("--" + key, default="", help="Terminal filter: decimal/0x hex list or ranges, e.g. 1,3-7,0x10")
    parser.add_argument("--status", default="all", choices=("all", "valid", "corrupt", "noise", "warnings", "unknown", "nack"))
    parser.add_argument("--search", default="")
    parser.add_argument("--hide-routine", action="store_true", help="Terminal filter: hide SYNC and PING")
    args = parser.parse_args(argv)
    if args.list_ports:
        try:
            from serial.tools.list_ports import comports
        except ImportError:
            parser.error("Install pyserial to list ports: python3 -m pip install -r tools/bus_monitor/requirements.txt")
        ports = list(comports())
        for port in ports:
            print(f"{port.device}: {port.description}")
        if not ports:
            print("No serial ports found")
        return 0
    if not (args.port or args.demo or args.replay):
        parser.error("Choose --port DEVICE, --demo or --replay FILE")
    if not 1 <= args.capacity <= 100000 or not 0 <= args.http_port <= 65535:
        parser.error("capacity must be 1–100000; http-port must be 0–65535")
    if any(not math.isfinite(v) or v < 0 for v in (args.duration, args.speed, args.idle_timeout)):
        parser.error("duration, speed and idle-timeout must be finite and nonnegative")
    values = vars(args).copy()
    values["hide_routine"] = "1" if args.hide_routine else "0"
    try:
        record_filter = RecordFilter(values)
        config_path = Path(args.station_config) if args.station_config else (
            Path(__file__).with_name("demo_station.json") if args.demo else Path(__file__).resolve().parents[2] / "station.json")
        station_config = load_config(config_path) if args.station_config or config_path.exists() else None
    except ValueError as exc:
        parser.error(str(exc))
    def output(record):
        if record_filter.matches(record):
            print(json.dumps(record, ensure_ascii=True), flush=True)
    stop, done = threading.Event(), threading.Event()
    writer = server = None
    worker = None
    capture = Capture(args.capacity, output=output if args.headless else None, station_config=station_config,
                      mode="demo" if args.demo else "replay" if args.replay else "live")
    capture.source = args.port or args.replay or "Demo"
    failed = []
    try:
        if args.record:
            writer = Path(args.record).open("x", encoding="utf-8")
            capture.writer = writer
        if not args.headless:
            server = make_server(capture, args.host, args.http_port)
            server.timeout = 0.25
            print(f"openASC bus debugger: http://{args.host}:{server.server_port} (passive monitor)", flush=True)
        def run():
            try:
                if args.port:
                    monitor_serial(args, capture, stop)
                elif args.replay:
                    replay(args, capture, stop)
                else:
                    demo(capture, stop)
                capture.status("complete", "Replay complete" if args.replay else "Capture stopped")
            except Exception as exc:
                # This is the worker boundary: unexpected decoder failures must
                # also reach the UI/API, never leave a dead receiver marked live.
                message = f"{type(exc).__name__}: {exc}"
                failed.append(message)
                capture.status("error", message)
                import sys
                print(f"Capture error: {message}", file=sys.stderr, flush=True)
                traceback.print_exc()
            finally:
                done.set()
        worker = threading.Thread(target=run, daemon=True, name="wmv-receiver")
        worker.start()
        started = time.monotonic()
        while not args.duration or time.monotonic() - started < args.duration:
            if args.exit_on_error and done.is_set() and failed:
                break
            if server:
                server.handle_request()
            elif done.wait(0.1):
                break
    except KeyboardInterrupt:
        pass
    except OSError as exc:
        parser.exit(1, f"Unable to start monitor: {exc}\n")
    finally:
        stop.set()
        if worker:
            worker.join()
        if server:
            server.server_close()
        if writer:
            writer.close()
    return 1 if failed else 0
