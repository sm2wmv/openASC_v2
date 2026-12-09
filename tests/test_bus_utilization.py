# SPDX-License-Identifier: GPL-3.0-or-later
"""Deterministic UART rate checks, independent of OS timing and USB hardware."""
import json
from pathlib import Path
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from bus_monitor.app import Capture, make_server, monitor_serial, replay
from bus_monitor.filters import RecordFilter
from bus_monitor.protocol import StreamDecoder, inspect
from bus_monitor.utilization import BusUtilization
from test_bus_debugger import ACK, OUTPUT, SYNC, frame


class UtilizationTests(unittest.TestCase):
    def setUp(self):
        self.now = 100.0
        self.usage = BusUtilization(clock=lambda: self.now)
        self.usage.start()

    def test_wire_bits_and_completed_seconds(self):
        self.now = 100.4
        self.usage.receive(576)  # 576 bytes * 10 bits / 57600 = 10% of a second.
        self.assertIsNone(self.usage.snapshot()["current_percent"])
        self.now = 101
        first = self.usage.snapshot()
        self.assertEqual((first["current_percent"], first["average_percent"], first["peak_percent"]), (10, 10, 10))
        self.assertEqual(first["current_bytes_per_second"], 576)
        self.usage.receive(1152)  # Boundary byte belongs to the new second.
        self.now = 102
        second = self.usage.snapshot()
        self.assertEqual((second["current_percent"], second["average_percent"], second["peak_percent"]), (20, 15, 20))
        self.assertEqual(second["observed_seconds"], 2)

    def test_idle_time_and_rolling_peak_expire_but_session_peak_remains(self):
        self.usage.receive(2880)
        self.now = 102
        data = self.usage.snapshot()
        self.assertEqual((data["current_percent"], data["average_percent"], data["peak_percent"]), (0, 25, 50))
        self.now = 160
        self.assertEqual(self.usage.snapshot()["peak_percent"], 50)
        self.now = 161
        data = self.usage.snapshot()
        self.assertEqual(data["observed_seconds"], 60)
        self.assertEqual((data["current_percent"], data["average_percent"], data["peak_percent"]), (0, 0, 0))
        self.assertEqual(data["session_peak_percent"], 50)

    def test_unobserved_startup_is_not_a_zero_and_idle_connected_is(self):
        self.assertEqual(self.usage.snapshot()["state"], "measuring")
        self.now = 100.9
        self.assertIsNone(self.usage.snapshot()["average_percent"])
        self.now = 101
        data = self.usage.snapshot()
        self.assertEqual(data["state"], "active")
        self.assertEqual(data["current_percent"], 0)

    def test_sampling_and_peaks_do_not_depend_on_http_polling(self):
        sparse = BusUtilization(clock=lambda: self.now)
        sparse.start()
        for i in range(125):
            self.now = 100 + i + 0.1
            size = 100 + i * 10
            for meter in (self.usage, sparse):
                meter.receive(size)
            self.now += 0.7
            self.usage.snapshot()  # Only one is polled between receives.
        self.now = 226
        self.assertEqual(self.usage.snapshot(), sparse.snapshot())
        self.assertEqual(len(self.usage.samples), 60)

    def test_long_idle_gap_is_bounded_and_keeps_old_peak(self):
        self.usage.receive(5760)
        self.now = 1000000
        data = self.usage.snapshot()
        self.assertEqual(len(data["history"]), 60)
        self.assertTrue(all(point["bytes"] == 0 for point in data["history"]))
        self.assertEqual(data["session_peak_percent"], 100)
        self.assertEqual(data["received_bytes"], 5760)

    def test_disconnect_freezes_history_and_reconnect_starts_a_new_window(self):
        self.usage.receive(576)
        self.now = 101.2
        self.usage.stop()
        self.now = 1000
        data = self.usage.snapshot()
        self.assertEqual(data["state"], "unavailable")
        self.assertIsNone(data["current_percent"])
        self.assertEqual((data["average_percent"], data["observed_seconds"]), (10, 1))
        self.usage.start()
        self.assertEqual(self.usage.snapshot()["state"], "measuring")
        self.now = 1001
        data = self.usage.snapshot()
        self.assertEqual((data["current_percent"], data["observed_seconds"]), (0, 1))
        self.assertEqual(data["session_peak_percent"], 10)

    def test_usb_bursts_over_100_percent_are_not_silently_clipped(self):
        self.usage.receive(11520)
        self.now = 101
        data = self.usage.snapshot()
        self.assertEqual((data["current_percent"], data["peak_percent"]), (200, 200))

    def test_decoder_buffer_and_filters_do_not_change_received_usage(self):
        capture = Capture(capacity=1)
        capture.utilization = self.usage
        capture.status("live", "Test")
        decoder = StreamDecoder()
        # Noise and a partial header count even before the decoder emits them.
        raw = SYNC + OUTPUT + b"\x00\xfe"
        for chunk in (raw[:5], raw[5:12], raw[12:]):
            capture.receive_bytes(len(chunk))
            for record in decoder.feed(chunk, 100):
                capture.add(record)
        self.now = 101
        before = capture.snapshot()["utilization"]
        self.assertEqual(before["current_bytes_per_second"], len(raw))
        self.assertEqual(before["received_bytes"], len(raw))
        for record in decoder.flush():
            capture.add(record)
        capture.query(RecordFilter({"source": "255"}))
        self.assertEqual(before, capture.snapshot()["utilization"])
        self.assertEqual(len(capture.records), 1)

    def test_actual_serial_path_counts_every_chunk_once(self):
        capture, stop = Capture(), threading.Event()
        capture.utilization = self.usage
        chunks = [OUTPUT[:4], OUTPUT[4:], b"\x00\xfe"]
        expected = sum(map(len, chunks))
        class Serial:
            in_waiting = 4096
            def __init__(self, **_kwargs):
                pass
            def open(self):
                pass
            def read(self, _):
                chunk = chunks.pop(0)
                if not chunks:
                    stop.set()
                return chunk
            def write(self, _):
                raise AssertionError("Utilization monitor must never transmit")
            def close(self):
                pass
        monitor_serial(SimpleNamespace(port="TEST", idle_timeout=0.5), capture, stop,
                       SimpleNamespace(Serial=Serial, SerialException=OSError))
        self.now = 101
        self.assertEqual(capture.snapshot()["utilization"]["current_bytes_per_second"], expected)

    def test_replay_never_reports_file_read_speed_as_bus_usage(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.bin"
            path.write_bytes(SYNC * 100)
            capture = Capture(mode="replay")
            replay(SimpleNamespace(replay=str(path), speed=0), capture, threading.Event())
            data = capture.snapshot()["utilization"]
            self.assertEqual(data["state"], "unavailable")
            self.assertEqual(data["history"], [])
            self.assertIsNone(data["average_percent"])
            self.assertEqual(capture.total, 100)

    def test_both_apis_publish_full_capture_usage_and_assets(self):
        capture = Capture()
        capture.utilization = self.usage
        capture.status("live", "Test")
        capture.receive_bytes(1440)
        self.now = 101
        server = make_server(capture, "127.0.0.1", 0)
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            base = "http://127.0.0.1:%s" % server.server_port
            for endpoint in ("/api/status?source=255", "/api/station"):
                with urlopen(base + endpoint) as response:
                    data = json.load(response)["utilization"]
                self.assertEqual(data["current_percent"], 25)
                self.assertEqual(data["history"], [{"bytes": 1440, "percent": 25}])
            for path in ("/utilization.js", "/utilization.css"):
                with urlopen(base + path) as response:
                    self.assertGreater(len(response.read()), 100)
        finally:
            server.shutdown()
            server.server_close()
            worker.join()


class SenderUtilizationTests(unittest.TestCase):
    def setUp(self):
        self.now = 100.0
        self.capture = Capture(capacity=1, station_config={"radios": {
            "7": {"name": "North radio"}, "8": {"name": "Silent radio"}}})
        self.capture.utilization.clock = lambda: self.now
        self.capture.status("live", "Test")
        self.decoder = StreamDecoder()

    def receive(self, raw, when):
        self.now = when
        self.capture.receive_bytes(len(raw))
        for record in self.decoder.feed(raw, when):
            self.capture.add(record)

    def snapshot(self, when):
        self.now = when
        result = self.capture.snapshot()["utilization"]
        self.assertEqual(sum(row["bytes"] for row in result["sources"]), result["window_bytes"])
        self.assertEqual(result["window_bytes"], sum(p["bytes"] for p in result["history"]))
        return result

    def test_ranks_senders_includes_overhead_and_does_not_count_destinations(self):
        self.receive(OUTPUT * 3 + SYNC + ACK, 100.1)
        data = self.snapshot(101)
        self.assertEqual([row["address"] for row in data["sources"]], [3, 1, 5])
        self.assertEqual([row["bytes"] for row in data["sources"]], [33, 10, 9])
        row = data["sources"][0]
        self.assertEqual((row["current_bytes_per_second"], row["average_bytes_per_second"], row["peak_bytes_per_second"]), (33, 33, 33))
        self.assertAlmostEqual(row["traffic_share_percent"], 33 / 52 * 100, places=2)
        self.assertAlmostEqual(row["average_percent"], 33 / 5760 * 100, places=2)
        self.assertNotIn(0, [r["address"] for r in data["sources"]])

    def test_noise_and_corruption_do_not_blame_a_damaged_source_field(self):
        corrupt = bytearray(OUTPUT)
        corrupt[2] = 4  # Source field is damaged; checksum does not match.
        self.receive(b"\x00\x55\x80" + corrupt + ACK, 100.1)
        data = self.snapshot(101)
        rows = {r["address"]: r for r in data["sources"]}
        self.assertEqual(set(rows), {None, 5})
        self.assertEqual(rows[None]["bytes"], 14)
        self.assertEqual(rows[None]["name"], "Unattributed")
        self.assertEqual(rows[5]["bytes"], 9)  # Consumption stays aligned after corrupt/noise records.
        self.assertAlmostEqual(rows[None]["traffic_share_percent"], 14 / 23 * 100, places=2)

    def test_fragmented_frame_keeps_each_bytes_original_receive_second(self):
        self.receive(OUTPUT[:4], 100.9)
        before = self.snapshot(101)
        self.assertEqual(before["sources"][0]["address"], None)
        self.receive(OUTPUT[4:], 101.1)
        # Completion reclassifies the old four bytes, not their receive time.
        updated = self.snapshot(101.2)
        self.assertEqual(updated["sources"][0]["address"], 3)
        self.assertEqual(updated["sources"][0]["bytes"], 4)
        self.assertEqual(before["history"], updated["history"])
        data = self.snapshot(102)
        row, = data["sources"]
        self.assertEqual([p["bytes"] for p in data["history"]], [4, 7])
        self.assertEqual((row["bytes"], row["current_bytes_per_second"], row["average_bytes_per_second"], row["peak_bytes_per_second"]), (11, 7, 5.5, 7))

    def test_attribution_does_not_double_count_decoded_records(self):
        self.capture.receive_bytes(len(OUTPUT))
        data = self.snapshot(101)
        self.capture.add(inspect(OUTPUT, 100))
        updated = self.snapshot(101)
        self.assertEqual(updated["window_bytes"], data["window_bytes"])
        self.assertEqual(updated["current_percent"], data["current_percent"])
        self.assertEqual(updated["sources"][0]["address"], 3)
        # An independently-added record has no raw receipt to attribute.
        self.capture.add(inspect(OUTPUT, 100))
        self.assertEqual(updated, self.snapshot(101))

    def test_late_frame_completion_skips_expired_bytes_without_crediting_fresh_ones_twice(self):
        self.receive(OUTPUT[:4], 100.1)
        self.receive(OUTPUT[4:], 200.1)
        row, = self.snapshot(201)["sources"]
        self.assertEqual((row["address"], row["bytes"]), (3, 7))
        self.assertEqual(row["peak_bytes_per_second"], 7)
        self.assertAlmostEqual(row["average_bytes_per_second"], 7 / 60, places=2)

    def test_idle_zeros_and_window_eviction_apply_to_each_sender(self):
        self.receive(OUTPUT, 100.1)
        self.receive(ACK, 101.1)
        data = self.snapshot(102)
        rows = {r["address"]: r for r in data["sources"]}
        self.assertEqual(rows[3]["current_bytes_per_second"], 0)
        self.assertEqual(rows[3]["average_bytes_per_second"], 5.5)
        self.assertEqual(rows[3]["peak_bytes_per_second"], 11)
        self.assertEqual([r["address"] for r in self.snapshot(161)["sources"]], [5])
        self.assertEqual(self.snapshot(162)["sources"], [])

    def test_disconnect_freezes_rows_and_reconnection_clears_the_window(self):
        self.receive(OUTPUT, 100.1)
        self.now = 101.5
        self.capture.status("reconnecting", "Test disconnect")
        row, = self.snapshot(110)["sources"]
        self.assertIsNone(row["current_bytes_per_second"])
        self.assertEqual(row["bytes"], 11)
        self.capture.status("live", "Reconnected")
        self.assertEqual(self.snapshot(111)["sources"], [])
        self.receive(ACK, 111.2)
        self.assertEqual([r["address"] for r in self.snapshot(112)["sources"]], [5])

    def test_receive_metadata_is_bounded_even_without_decoder_progress(self):
        for second in range(500):
            self.now = 100 + second
            self.capture.receive_bytes(1)
        self.snapshot(601)
        self.assertLessEqual(len(self.capture.utilization.receipts), 60)
        self.assertGreater(self.capture.utilization.expired_bytes, 0)

    def test_names_and_filters_do_not_create_or_remove_senders(self):
        ping = frame(2, [1, 1, 9, 39, 0], source=7, destination=0)
        self.receive(ping + OUTPUT, 100.1)
        before = self.snapshot(101)
        rows = {r["address"]: r for r in before["sources"]}
        self.assertEqual(rows[7]["name"], "North radio")
        self.assertEqual(rows[7]["device_type"], "Main box")
        self.assertNotIn(8, rows)  # Configured but silent.
        self.capture.query(RecordFilter({"source": "255"}))
        self.assertEqual(before, self.snapshot(101))
        self.assertEqual(len(self.capture.records), 1)
        self.assertEqual(before["sources"], self.capture.station_snapshot()["utilization"]["sources"])


if __name__ == "__main__":
    unittest.main()
