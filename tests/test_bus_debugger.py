# SPDX-License-Identifier: GPL-3.0-or-later
"""Protocol, capture, serial and HTTP regression checks. No serial hardware needed."""
from binascii import crc_hqx
import io
import json
import os
from pathlib import Path
import random
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from bus_monitor.app import Capture, main, make_server, monitor_serial, replay
from bus_monitor.descriptors import COMMANDS
from bus_monitor.filters import RecordFilter, byte_set
from bus_monitor.protocol import StreamDecoder, inspect
from install_bus_debugger_service import render_unit

SYNC = bytes.fromhex("FE FE 01 00 1C 00 01 01 19 FD")
OUTPUT = bytes.fromhex("FE FE 03 05 26 01 16 02 01 04 FD")
ACK = bytes.fromhex("FE FE 05 03 02 00 FA 00 FD")
NACK = bytes.fromhex("FE FE 05 03 04 00 FB 01 00 FD")
SYNC2 = bytes.fromhex("FE FC 01 00 00 01 01 19 A9 CC FD")
OPEN2 = bytes.fromhex("FE FC 03 05 02 A8 00 2C B9 FD")
OPEN_ACK2 = bytes.fromhex("FE FC 05 03 00 FA 02 2C B9 76 AA FD")
OUTPUT2 = bytes.fromhex("FE FC 03 05 03 16 02 01 04 74 A5 FD")
ACK2 = bytes.fromhex("FE FC 05 03 02 FA 02 74 A5 5E BA FD")
NACK2 = bytes.fromhex("FE FC 05 03 02 FB 03 74 A5 01 55 94 FD")


def frame2(command, payload=b"", source=3, destination=5, flags=0):
    body = bytes((source, destination, flags, command, len(payload))) + bytes(payload)
    return b"\xfe\xfc" + body + crc_hqx(body, 0xffff).to_bytes(2, "little") + b"\xfd"


def frame(command, payload=b"", source=3, destination=5, flags=0):
    data = bytes(payload)
    checksum = (source + destination + flags + command + len(data) + sum(data)) & 255
    return bytes((254, 254, source, destination, checksum, flags, command, len(data))) + data + b"\xfd"


class DecoderTests(unittest.TestCase):
    def test_numbered_wmv2_transactions(self):
        records = StreamDecoder().feed(SYNC2 + OPEN2 + OPEN_ACK2 + OUTPUT2 + ACK2 + NACK2)
        self.assertTrue(all(r["status"] == "valid" and not r["warnings"] for r in records))
        self.assertEqual([r["sequence"] for r in records], [None, 1, 0, 1, 1, 1])
        self.assertEqual(records[0]["checksum"], 0xCCA9)
        self.assertEqual(records[1]["name"], "SEQUENCE_OPEN")
        self.assertTrue(records[1]["known_command"])
        self.assertEqual(records[2]["fields"]["Request CRC"], "0xB92C")
        self.assertEqual(records[3]["fields"]["Outputs (1-based)"], [1, 4])
        self.assertEqual(records[4]["fields"]["Request CRC"], "0xA574")
        self.assertEqual(records[5]["fields"]["Error code"], 1)
        self.assertIn("sequence open", records[5]["summary"])

    def test_mixed_formats_and_delimiters_every_split(self):
        wire = SYNC + frame2(0x80, b"\xfe\xfe\xfc\xfd\xfe\xfc") + ACK2 + NACK
        for split in range(len(wire) + 1):
            decoder = StreamDecoder()
            records = decoder.feed(wire[:split]) + decoder.feed(wire[split:]) + decoder.flush()
            self.assertEqual([r["protocol"] for r in records], ["WMV", "WMV2", "WMV2", "WMV"])
            self.assertTrue(all(r["status"] == "valid" for r in records))
            self.assertEqual(b"".join(bytes.fromhex(r["raw_hex"]) for r in records), wire)

    def test_wmv2_crc_and_truncation(self):
        for index in (2, 4, 5, 7, -3, -2):
            broken = bytearray(OUTPUT2)
            broken[index] ^= 1
            corrupt, good = StreamDecoder().feed(broken + SYNC2)
            self.assertEqual(corrupt["status"], "corrupt")
            self.assertIn("CRC-16 mismatch", corrupt["errors"][0])
            self.assertEqual(good["status"], "valid")
        for end in range(1, len(OUTPUT2)):
            decoder = StreamDecoder()
            self.assertEqual(decoder.feed(OUTPUT2[:end], 100), [])
            record, = decoder.flush()
            self.assertEqual(record["status"], "corrupt")
            self.assertEqual(bytes.fromhex(record["raw_hex"]), OUTPUT2[:end])
        for broken in (OUTPUT2[:-1], frame2(0x80, SYNC2 + OUTPUT)):
            corrupt, good = StreamDecoder().feed(broken + ACK)
            self.assertEqual(corrupt["status"], "corrupt")
            self.assertEqual(good["status"], "valid")

    def test_wmv2_malformed_control_and_sequence(self):
        invalid = [frame2(0xFA), frame2(0xFB, [1, 2]), frame2(0xFA, [1, 2], flags=3),
                   frame2(0xA8), frame2(0xA8, [2], flags=2), frame2(0xA8, flags=3),
                   frame2(0x80, flags=1), frame2(0x80, flags=2), frame2(0x80, flags=3, destination=0),
                   frame2(0x80, source=255), frame2(0x80, destination=255),
                   frame2(1, [0], destination=0), frame2(2)]
        for raw in invalid:
            self.assertEqual(inspect(raw)["status"], "corrupt", raw)

    def test_hex_output_supports_python37_bytes_api(self):
        class Python37Bytes(bytes):
            def hex(self):
                return super().hex()
        record = inspect(Python37Bytes(OUTPUT), 100)
        self.assertEqual(record["raw_hex"], "FE FE 03 05 26 01 16 02 01 04 FD")
        noise = inspect(Python37Bytes(b"\x00\x80\xff"), 100, noise=True)
        self.assertEqual(noise["raw_hex"], "00 80 FF")

    def test_known_wire_examples(self):
        records = StreamDecoder().feed(SYNC + OUTPUT + ACK + NACK, 100)
        self.assertEqual([r["status"] for r in records], ["valid"] * 4)
        self.assertEqual([r["name"] for r in records], ["SYNC", "DRIVER_ACTIVATE_ANT_OUTPUT", "ACK", "NACK"])
        self.assertEqual(records[1]["fields"]["Outputs (1-based)"], [1, 4])
        self.assertEqual(records[3]["summary"], "NACK: checksum failure")

    def test_every_usb_split_and_embedded_delimiters(self):
        raw = frame(0x80, [254, 254, 253, 0, 10, 13, 253]) + OUTPUT
        for split in range(len(raw) + 1):
            decoder = StreamDecoder()
            records = decoder.feed(raw[:split], 100) + decoder.feed(raw[split:], 101)
            self.assertEqual(len(records), 2)
            self.assertTrue(all(r["status"] == "valid" for r in records))
            self.assertEqual(records[0]["payload"], [254, 254, 253, 0, 10, 13, 253])

    def test_bad_checksum_retained_and_following_frame_recovers(self):
        raw = bytearray(OUTPUT)
        raw[4] ^= 1
        records = StreamDecoder().feed(raw + ACK)
        self.assertEqual(records[0]["status"], "corrupt")
        self.assertIn("Checksum mismatch", records[0]["errors"][0])
        self.assertEqual(records[1]["name"], "ACK")

    def test_oversize_payload_is_quarantined(self):
        raw = frame(0x80, SYNC + bytes(10))
        decoder = StreamDecoder()
        self.assertEqual(decoder.feed(raw[:20]), [])
        records = decoder.feed(raw[20:] + ACK)
        self.assertEqual(len(records), 2)
        self.assertIn("15-byte", records[0]["errors"][0])
        self.assertEqual(records[1]["name"], "ACK")

    def test_missing_and_invalid_terminator_recovery(self):
        for broken in (OUTPUT[:-1], OUTPUT[:-1] + b"\x7f"):
            records = StreamDecoder().feed(broken + ACK)
            self.assertEqual(len(records), 2)
            self.assertEqual(records[0]["status"], "corrupt")
            self.assertEqual(records[1]["status"], "valid")
            self.assertEqual(b"".join(bytes.fromhex(r["raw_hex"]) for r in records), broken + ACK)

    def test_truncated_frame_and_first_receive_timestamp(self):
        decoder = StreamDecoder()
        self.assertEqual(decoder.feed(OUTPUT[:4], 100), [])
        self.assertEqual(decoder.feed(OUTPUT[4:-2], 101), [])
        record, = decoder.flush("Host idle timeout")
        self.assertEqual(record["timestamp"], 100)
        self.assertEqual(record["status"], "corrupt")
        self.assertIn("Host idle timeout", record["errors"])
        self.assertIsNone(record["expected_checksum"])
        self.assertEqual(decoder.flush(), [])

    def test_invalid_control_frames(self):
        invalid = [frame(1, [0], destination=0), frame(1, [25]), frame(0xFA, destination=0),
                   frame(0xFB), frame(2), frame(0x80, source=0)]
        self.assertTrue(all(inspect(raw)["status"] == "corrupt" for raw in invalid))

    def test_unknown_commands_and_flags_are_not_checksum_errors(self):
        record = inspect(frame(0x99, [1], flags=128))
        self.assertEqual(record["status"], "valid")
        self.assertFalse(record["known_command"])
        self.assertTrue(record["warnings"])
        self.assertTrue(inspect(frame(0x80, destination=0, flags=1))["warnings"])

    def test_noise_and_incomplete_preamble_are_preserved(self):
        decoder = StreamDecoder()
        records = decoder.feed(b"\x00\xfd\x01\xfe", 100)
        self.assertEqual(records[0]["status"], "noise")
        final, = decoder.flush()
        self.assertEqual(final["status"], "corrupt")
        self.assertEqual(final["raw_hex"], "FE")

    def test_random_stream_is_lossless_and_bounded(self):
        rng = random.Random(1776)
        raw = bytes(rng.randrange(256) for _ in range(30000))
        decoder, records = StreamDecoder(), []
        for offset in range(0, len(raw), 17):
            records.extend(decoder.feed(raw[offset:offset + 17], 100))
            self.assertLessEqual(len(decoder.buffer), 264)  # 255 bytes plus WMV2 overhead minus FD
        records.extend(decoder.flush())
        self.assertEqual(b"".join(bytes.fromhex(r["raw_hex"]) for r in records), raw)

    def test_production_c_encoder_all_lengths_and_byte_values(self):
        compiler = os.environ.get("CC") or shutil.which("gcc")
        if not compiler and Path("C:/Qt/Tools/mingw1120_64/bin/gcc.exe").exists():
            compiler = "C:/Qt/Tools/mingw1120_64/bin/gcc.exe"
        if not compiler:
            self.skipTest("Host C compiler unavailable; set CC for production-encoder differential check")
        for v2 in (False, True):
            with self.subTest(v2=v2):
                self.check_vectors(compiler, v2)

    def check_vectors(self, compiler, v2):
        output = ROOT / "build/tests"
        output.mkdir(parents=True, exist_ok=True)
        executable = output / ("bus_debugger_vectors.exe" if os.name == "nt" else "bus_debugger_vectors")
        env = dict(os.environ)
        env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
        flags = ["-DOPENASC_WMV_V2"] if v2 else []
        build = subprocess.run([compiler, *flags, "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2", "-I", str(ROOT / "uC"),
                                str(ROOT / "uC/wmv_bus/protocol.c"), str(ROOT / "tests/bus_debugger_vectors.c"),
                                "-o", str(executable)], capture_output=True, env=env)
        self.assertEqual(build.returncode, 0, build.stderr.decode(errors="replace"))
        lines = subprocess.check_output([str(executable)], env=env).splitlines()
        self.assertEqual(len(lines), 4096)
        decoder = StreamDecoder()
        for index, line in enumerate(lines):
            records = []
            for byte in bytes.fromhex(line.decode()):
                records.extend(decoder.feed(bytes((byte,)), 100))
            record, = records
            self.assertEqual(record["status"], "valid")
            self.assertEqual(record["protocol"], "WMV2" if v2 else "WMV")
            self.assertEqual(record["sequence"], (index % 256) % 127 + 1 if v2 else None)
            self.assertEqual(record["payload"], [index % 256] * (index // 256))


class DescriptionTests(unittest.TestCase):
    def test_catalog_matches_every_current_command(self):
        header = (ROOT / "uC/wmv_bus/bus_commands.h").read_text()
        expected = {int(code, 16): name for name, code in re.findall(r"#define\s+BUS_CMD_(\w+)\s+(0x[0-9A-Fa-f]+)", header)}
        self.assertEqual({code: value["name"] for code, value in COMMANDS.items()}, expected)

    def test_mainbox_ping_and_short_payload_warning(self):
        record = inspect(frame(2, [1, 7, 4, 3, 0x82]))
        self.assertEqual(record["fields"]["PTT"], "On")
        self.assertEqual(record["fields"]["RX antenna selection"], 2)
        short = inspect(frame(2, [1]))
        self.assertEqual(short["status"], "valid")
        self.assertTrue(short["warnings"])

    def test_big_endian_heading_and_power(self):
        rotator = inspect(frame(0x66, [4, 2, 1, 14, 1, 44, 8]))
        self.assertEqual(rotator["fields"]["Current heading (degrees)"], 270)
        self.assertEqual(rotator["fields"]["Target heading (degrees)"], 300)
        power = inspect(frame(0x70, [0, 3, 232, 0, 12, 0, 125]))
        self.assertEqual(power["fields"]["Forward power (W)"], 1000)
        self.assertEqual(power["fields"]["VSWR"], 1.25)
        self.assertNotIn("Forward peak (W)", power["fields"])
        extended = inspect(frame2(0x70, [3, 0, 100, 0, 5, 0, 125, 5, 170]))
        self.assertEqual(extended["fields"]["Forward power (W)"], 100)
        self.assertEqual(extended["fields"]["Forward peak (W)"], 1450)
        self.assertIn("1450 W peak", extended["summary"])
        for length in (6, 8, 10):
            self.assertTrue(inspect(frame2(0x70, [0] * length))["warnings"])

    def test_ptt_mapping_and_ascii_controls(self):
        mapping = inspect(frame(0x25, [3, 0]))
        self.assertEqual(mapping["fields"]["Physical input (1-based)"], 1)
        self.assertTrue(inspect(frame(0x25, [3, 7]))["warnings"])
        ascii_record = inspect(frame(0x80, b"\x1b[2J\n"))
        self.assertNotIn("\x1b", ascii_record["summary"])
        self.assertIn("\\x1b", ascii_record["summary"])


class FilterTests(unittest.TestCase):
    def test_lists_ranges_and_invalid_input(self):
        self.assertEqual(byte_set("1,3-5,0x10,0xFD-0xFF"), {1, 3, 4, 5, 16, 253, 254, 255})
        self.assertEqual(byte_set("08"), {8})
        for bad in ("1,", "2-1", "256", "-1", "0xGG", "one", "1-999999"):
            with self.assertRaises(ValueError):
                byte_set(bad)

    def test_combined_address_direction_exclusion_and_search(self):
        record = inspect(OUTPUT)
        self.assertTrue(RecordFilter({"address": "5", "source": "3", "search": "output"}).matches(record))
        self.assertFalse(RecordFilter({"address": "3", "exclude": "5"}).matches(record))
        self.assertFalse(RecordFilter({"destination": "3"}).matches(record))
        self.assertTrue(RecordFilter({"address": "0"}).matches(inspect(SYNC)))
        self.assertFalse(RecordFilter({"hide_routine": "1"}).matches(inspect(SYNC)))

    def test_nack_unknown_warnings_and_corrupt_are_distinct(self):
        self.assertTrue(RecordFilter({"status": "nack"}).matches(inspect(NACK)))
        self.assertFalse(RecordFilter({"status": "corrupt"}).matches(inspect(NACK)))
        self.assertTrue(RecordFilter({"status": "unknown"}).matches(inspect(frame(0x99))))
        self.assertTrue(RecordFilter({"status": "warnings"}).matches(inspect(frame(0x25, [3, 7]))))


class CaptureTests(unittest.TestCase):
    def test_service_mode_exits_on_fatal_capture_error(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "broken.jsonl"
            path.write_text("invalid capture\n")
            result = subprocess.run([sys.executable, str(ROOT / "tools/bus_debugger.py"),
                                     "--replay", str(path), "--http-port", "0", "--exit-on-error"],
                                    capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"Capture error:", result.stderr)

    def test_unexpected_receiver_error_is_visible_and_returns_failure(self):
        capture = Capture()
        stderr = io.StringIO()
        with patch("bus_monitor.app.Capture", return_value=capture), \
                patch("bus_monitor.app.demo", side_effect=TypeError("decoder failed")), \
                patch("sys.stderr", stderr):
            result = main(["--demo", "--headless"])
        self.assertEqual(result, 1)
        self.assertEqual(capture.snapshot()["state"], "error")
        self.assertEqual(capture.snapshot()["message"], "TypeError: decoder failed")
        self.assertIn("Traceback", stderr.getvalue())

    def test_ring_eviction_and_filtered_cursor(self):
        capture = Capture(capacity=2)
        for raw in (SYNC, OUTPUT, ACK, NACK):
            capture.add(inspect(raw, 100))
        result = capture.query(RecordFilter({"status": "nack"}))
        self.assertEqual([r["id"] for r in result["records"]], [4])
        self.assertEqual((result["cursor"], result["missed"], result["more"]), (4, 2, False))
        self.assertEqual(capture.snapshot()["evicted"], 2)
        first = capture.query(RecordFilter(), limit=1)
        self.assertTrue(first["more"])
        self.assertEqual(first["cursor"], 3)

    def test_noise_and_corruption_do_not_create_devices(self):
        capture = Capture()
        capture.add(inspect(OUTPUT[:-2], 100))
        capture.add(inspect(b"noise", 100, noise=True))
        self.assertEqual(capture.snapshot()["devices"], [])
        capture.add(inspect(frame(2, [2], source=5), 100))
        self.assertEqual(capture.snapshot()["devices"][0]["type"], "Positive driver")

    def test_record_replay_round_trip_including_corrupt_and_noise(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.jsonl"
            with path.open("w", encoding="utf-8") as handle:
                capture = Capture(writer=handle)
                decoder = StreamDecoder()
                for record in decoder.feed(b"noise" + SYNC + OUTPUT[:-1], 100) + decoder.flush("Host idle timeout"):
                    capture.add(record)
            target = Capture()
            replay(SimpleNamespace(replay=str(path), speed=0), target, threading.Event())
            for actual, expected in zip(target.records, capture.records):
                for key in ("raw_hex", "timestamp", "status", "errors", "fields"):
                    self.assertEqual(actual[key], expected[key])
            self.assertEqual(len(target.records), len(capture.records))

    def test_raw_binary_replay_and_invalid_jsonl(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.bin"
            path.write_bytes(SYNC + OUTPUT)
            target = Capture()
            replay(SimpleNamespace(replay=str(path), speed=0), target, threading.Event())
            self.assertEqual(len(target.records), 2)
            path = path.with_suffix(".jsonl")
            path.write_text('{"raw_hex": "NOT HEX"}\n')
            with self.assertRaisesRegex(ValueError, "line 1"):
                replay(SimpleNamespace(replay=str(path), speed=0), target, threading.Event())

    def test_recording_failure_is_fatal_not_a_serial_reconnect(self):
        class BadWriter:
            def write(self, _):
                raise OSError("disk full")
        with self.assertRaisesRegex(RuntimeError, "recording failed"):
            Capture(writer=BadWriter()).add(inspect(SYNC))

    def test_serial_receiver_never_writes_or_enables_flow_control(self):
        stop, capture = threading.Event(), Capture()
        class Serial:
            def __init__(self, **kwargs):
                self.options = kwargs
                self.in_waiting = 10
                self.parts = [OUTPUT[:4], OUTPUT[4:]]
                self.closed = False
                created.append(self)
            def open(self):
                self.open_state = (self.dtr, self.rts, self.port)
            def read(self, _):
                result = self.parts.pop(0)
                if not self.parts:
                    stop.set()
                return result
            def write(self, _):
                raise AssertionError("Passive monitor attempted transmission")
            def close(self):
                self.closed = True
        created = []
        monitor_serial(SimpleNamespace(port="TEST", idle_timeout=0.5), capture, stop,
                       SimpleNamespace(Serial=Serial, SerialException=OSError))
        port, = created
        self.assertEqual(port.open_state, (False, False, "TEST"))
        self.assertTrue(port.closed)
        self.assertEqual(port.options["baudrate"], 57600)
        self.assertEqual((port.options["bytesize"], port.options["parity"], port.options["stopbits"]), (8, "N", 1))
        self.assertFalse(any(port.options[key] for key in ("xonxoff", "rtscts", "dsrdtr")))
        self.assertEqual(capture.records[0]["raw_hex"], "FE FE 03 05 26 01 16 02 01 04 FD")


class ServiceTests(unittest.TestCase):
    def test_pi_defaults_and_boot_restart_configuration(self):
        unit = render_unit("/home/pi/openasc-bus-debugger", "pi")
        self.assertIn("User=pi\nSupplementaryGroups=dialout", unit)
        self.assertIn("ExecStart=/home/pi/openasc-bus-debugger/.venv/bin/python /home/pi/openasc-bus-debugger/tools/bus_debugger.py --port /dev/ttyUSB0 --host 0.0.0.0 --http-port 8765 --exit-on-error", unit)
        self.assertIn("WantedBy=multi-user.target", unit)
        self.assertIn("Restart=on-failure\nRestartSec=3", unit)
        self.assertIn("KillSignal=SIGINT", unit)
        self.assertNotIn("Requires=dev-", unit)  # USB may appear after startup.

    def test_unit_rejects_directives_and_expansion_in_inputs(self):
        for directory in ("relative/path", "/home/pi/test\nUser=root", "/home/pi/%n", "/home/pi/$USER", "/home/pi/../root"):
            with self.assertRaises(ValueError):
                render_unit(directory, "pi")
        for user in ("root", "pi\nUser=root", "-root"):
            with self.assertRaises(ValueError):
                render_unit("/home/pi/debugger", user)
        for port in ("/dev/ttyUSB0 --demo", "/dev/../etc/passwd"):
            with self.assertRaises(ValueError):
                render_unit("/home/pi/debugger", "pi", port)


class HTTPTests(unittest.TestCase):
    def setUp(self):
        self.capture = Capture()
        for raw in (SYNC, OUTPUT, NACK):
            self.capture.add(inspect(raw, 100))
        self.server = make_server(self.capture, "127.0.0.1", 0)
        self.worker = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.worker.start()
        self.base = f"http://127.0.0.1:{self.server.server_port}"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.worker.join()

    def test_assets_and_api_filters_and_export(self):
        with urlopen(self.base + "/") as response:
            self.assertIn(b"PASSIVE / RX ONLY", response.read())
            self.assertIn("default-src 'self'", response.headers["Content-Security-Policy"])
        with urlopen(self.base + "/api/records?source=3") as response:
            data = json.load(response)
        self.assertEqual([r["command"] for r in data["records"]], [0x16])
        with urlopen(self.base + "/api/export?status=nack") as response:
            self.assertIn("attachment", response.headers["Content-Disposition"])
            self.assertEqual(json.loads(response.read())["raw_hex"], "FE FE 05 03 04 00 FB 01 00 FD")

    def test_invalid_filters_and_no_mutation_endpoint(self):
        for path, code in (("/api/records?address=999", 400), ("/api/records?limit=0", 400),
                           ("/api/records?after=-1", 400), ("/../../README.md", 404)):
            with self.assertRaises(HTTPError) as raised:
                urlopen(self.base + path)
            self.assertEqual(raised.exception.code, code)
        with self.assertRaises(HTTPError) as raised:
            urlopen(Request(self.base + "/api/send", data=b"", method="POST"))
        self.assertEqual(raised.exception.code, 501)

    def test_cli_capture_is_unfiltered_and_existing_file_is_not_overwritten(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.jsonl"
            command = [sys.executable, str(ROOT / "tools/bus_debugger.py"), "--demo", "--headless",
                       "--duration", "0.1", "--exclude", "0-255", "--record", str(path)]
            result = subprocess.run(command, capture_output=True, check=True)
            self.assertEqual(result.stdout, b"")
            original = path.read_bytes()
            self.assertIn(b'"command": 1', original)
            result = subprocess.run(command, capture_output=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(path.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
