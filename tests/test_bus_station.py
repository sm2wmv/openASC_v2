# SPDX-License-Identifier: GPL-3.0-or-later
"""Station state checks using wire packets, synthetic INIs and the HTTP API."""
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from bus_monitor.app import Capture, make_server
from bus_monitor.protocol import inspect
from bus_monitor.station import StationState, load_config, validate_config
from bus_monitor.station_config import import_configs
from test_bus_debugger import frame, frame2


class StationTests(unittest.TestCase):
    def setUp(self):
        self.config = {"radios": {"7": {"name": "A", "rx_antennas": ["North"], "bands": {
            "9": {"antennas": [{"name": "Stack", "rotator": "19:1"}, {"name": "South"}, {"name": "West"}], "power_meter": "15"},
            "1": {"antennas": [{"name": "Vertical"}]}}}},
            "rotators": {"19:1": {"name": "Tower"}}}
        self.state = StationState(self.config)

    def put(self, source, command, payload, timestamp=100):
        record = inspect(frame(command, payload, source=source, destination=0), timestamp)
        self.assertEqual(record["status"], "valid")
        self.state.add(record)
        return record

    def snapshot(self, now=101, state="live", mode="live"):
        return self.state.snapshot(state, mode, now)

    def test_radio_masks_band_names_and_explicit_meter_mapping(self):
        record = self.put(7, 2, [1, 1, 9, 39, 129])
        radio = self.snapshot()["radios"][0]
        self.assertEqual(radio["band"], "10m")
        self.assertEqual([a["name"] for a in radio["tx_antennas"]], ["Stack", "South", "West"])
        self.assertEqual([a["name"] for a in radio["rx_combination"]], ["South"])
        self.assertEqual((radio["rx_antenna"], radio["ptt"], radio["power_meter"]), ("North", True, "15"))
        self.assertEqual(record["fields"]["TX antenna selection"], 7)
        self.assertEqual(record["fields"]["RX antenna combination"], 2)
        self.put(7, 2, [1, 0, 1, 1, 0], 102)
        radio = self.snapshot(103)["radios"][0]
        self.assertEqual(radio["tx_antennas"][0]["name"], "Vertical")
        self.assertIsNone(radio["power_meter"])
        self.assertIsNone(radio["rx_antenna"])

    def test_unseen_and_unconfigured_devices_are_honest(self):
        self.put(8, 2, [1, 0, 3, 5, 2])
        self.put(15, 0x70, [6, 3, 232, 0, 12, 0, 125])
        result = self.snapshot()
        self.assertEqual(result["radios"][0]["freshness"], "unseen")
        radio = result["radios"][1]
        self.assertEqual([a["name"] for a in radio["tx_antennas"]], ["Antenna 1", "Antenna 3"])
        self.assertIsNone(radio["power_meter"])
        self.assertEqual(radio["rx_antenna"], "RX antenna 2")
        self.assertEqual(result["rotators"][0]["freshness"], "unseen")

    def test_rotator_subaddresses_and_measurement_age_not_ping_age(self):
        self.put(19, 0x66, [4, 0, 1, 31, 0, 79, 6])
        self.put(19, 0x66, [4, 1, 1, 1, 0, 184, 12])
        self.put(19, 2, [7], 135)
        rotators = self.snapshot(136)["rotators"]
        self.assertEqual([(r["key"], r["heading"]) for r in rotators], [("19:0", 287), ("19:1", 257)])
        self.assertTrue(rotators[0]["stopped"])
        self.assertTrue(rotators[1]["cw"])
        self.assertEqual([r["freshness"] for r in rotators], ["stale", "stale"])
        self.assertEqual(rotators[1]["age_seconds"], 36)

    def test_power_scaling_and_idle_swr(self):
        self.put(15, 0x70, [6, 3, 232, 0, 12, 0, 125])
        meter = self.snapshot()["power_meters"][0]
        self.assertEqual((meter["forward_w"], meter["reflected_w"], meter["swr"]), (1000, 12, 1.25))
        self.assertEqual(meter["peak_w"], 1000)
        self.put(15, 0x70, [6, 0, 100, 0, 5, 0, 125, 5, 170], 101)
        meter = self.snapshot(102)["power_meters"][0]
        self.assertEqual((meter["forward_w"], meter["peak_w"], meter["reflected_w"], meter["swr"]),
                         (100, 1450, 5, 1.25))
        self.put(15, 0x70, [6, 0, 100, 0, 5, 0, 125, 5], 102)
        self.assertEqual(self.snapshot(103)["power_meters"][0]["peak_w"], 1450)
        self.put(15, 0x70, [6, 0, 0, 0, 0, 0, 0], 104)
        meter = self.snapshot(105)["power_meters"][0]
        self.assertIsNone(meter["swr"])
        self.assertEqual(meter["peak_w"], 0)

    def test_invalid_corrupt_and_old_status_cannot_overwrite_good_data(self):
        self.put(7, 2, [1, 0, 9, 7, 0])
        self.put(7, 2, [1, 0, 12, 7, 0], 101)  # Unknown band, valid checksum.
        self.put(7, 2, [1, 0, 1, 7], 102)  # Short status.
        self.put(19, 0x66, [4, 1, 255, 255, 0, 0, 6], 103)
        self.put(15, 0x70, [6, 0], 103)
        damaged = bytearray(frame(2, [1, 0, 1, 1, 0], source=7))
        damaged[4] ^= 1
        self.state.add(inspect(damaged, 104))
        self.put(7, 2, [1, 0, 1, 1, 0], 99)  # Out-of-order replay.
        data = self.snapshot(105)
        self.assertEqual(data["radios"][0]["band"], "10m")
        self.assertEqual(data["radios"][0]["timestamp"], 100)
        self.assertEqual(data["ignored_telemetry"], 4)
        self.assertEqual(data["rotators"][0]["freshness"], "unseen")

    def test_disconnect_shutdown_recovery_and_replay_timeline(self):
        self.put(7, 2, [1, 0, 9, 1, 0])
        self.assertEqual(self.snapshot(state="reconnecting")["radios"][0]["freshness"], "stale")
        self.put(7, 0xF0, [], 102)
        self.assertEqual(self.snapshot(103)["radios"][0]["freshness"], "offline")
        self.put(7, 2, [1, 0, 9, 1, 0], 104)
        self.assertEqual(self.snapshot(105)["radios"][0]["freshness"], "current")
        replay = self.snapshot(now=90000, mode="replay", state="complete")
        self.assertEqual(replay["as_of"], 104)
        self.assertEqual(replay["radios"][0]["age_seconds"], 0)
        self.assertEqual(replay["radios"][0]["freshness"], "current")
        self.assertEqual(self.snapshot(90000)["radios"][0]["freshness"], "stale")

    def test_wmv2_mainbox_and_directed_finnpa_status(self):
        for band, name in ((10, "60m"), (11, "6m")):
            ping = inspect(frame2(2, [1, 0, band, 1, 12], source=7, destination=0), 100)
            self.state.add(ping)
            radio = self.snapshot()["radios"][0]
            self.assertEqual((radio["band"], radio["rx_antenna"]), (name, "RX antenna 12"))
        status = inspect(frame2(0x46, [0, 3, 0, 5, 1, 3, 8], source=13, destination=7, flags=3), 101)
        self.state.add(status)
        self.assertEqual(status["fields"]["Confirmed Operate/Standby sequence"], 4)
        self.assertEqual(self.snapshot()["amplifiers"][0]["antenna_mask"], 3)

    def test_amplifier_requests_and_rotator_error_clear(self):
        self.put(13, 0x46, [0, 3, 2, 5, 1, 3])
        self.put(13, 0x46, [0], 101)
        amp = self.snapshot()["amplifiers"][0]
        self.assertEqual((amp["state"], amp["band"], amp["timestamp"]), ("Tuning", "20m", 100))
        self.put(19, 0x67, [1, 1, 4])
        self.assertTrue(self.snapshot()["rotators"][0]["error"]["active"])
        self.put(19, 0x67, [1, 0], 102)
        self.assertFalse(self.snapshot(103)["rotators"][0]["error"]["active"])

    def test_state_survives_history_eviction_and_serves_read_only_json(self):
        capture = Capture(capacity=1, station_config=self.config, mode="replay")
        capture.status("complete", "Replay complete")
        capture.add(inspect(frame(2, [1, 0, 9, 7, 0], source=7), 100))
        for i in range(10):
            capture.add(inspect(frame(1, [25], source=1), 101))
        self.assertEqual(len(capture.records), 1)
        server = make_server(capture, "127.0.0.1", 0)
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            base = "http://127.0.0.1:%s" % server.server_port
            with urlopen(base + "/api/station") as response:
                result = json.load(response)
            self.assertEqual(result["radios"][0]["tx_mask"], 7)
            for asset in ("/station", "/station/", "/station.js", "/station.css"):
                with urlopen(base + asset) as response:
                    self.assertGreater(len(response.read()), 100)
                    self.assertIn("default-src 'self'", response.headers["Content-Security-Policy"])
        finally:
            server.shutdown()
            server.server_close()
            thread.join()

    def test_configuration_rejects_bad_shapes_before_starting(self):
        for value in ([], {"radios": []}, {"radios": {"0": {}}}, {"rotators": {"7:x": {}}},
                      {"radios": {"7": {"bands": {"1": {"power_meter": 15}}}}},
                      {"radios": {"7": {"rx_antennas": "bad"}}},
                      {"rotators": {"19:0": {"rotation_degrees": "359"}}}):
            with self.assertRaises(ValueError):
                validate_config(value)
        config = load_config(ROOT / "tools/bus_monitor/demo_station.json")
        self.assertEqual(len(config["radios"]), 4)


class ImportTests(unittest.TestCase):
    def test_ini_addresses_override_old_controller_indexes_and_pickups(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            radio = root / "radio.ini"
            radio.write_text(r"""[Settings]
NetworkAddress=7
PowerMeterAddress%5B8%5D=15
PowerMeterRefPowerValue%5B8%5D=2000
AmpAddr=13
AmpSubAddr=0
[10M]
AntennaName1=Stack
AntennaFlags1=3
RotatorIndex1=4
RotatorAddress1=19
RotatorSubAddress1=1
[RXAntennas]
AntennaName1=North
[RotatorSettings]
Rotator\1\RotatorName=Tower
Rotator\1\RotatorAddress=19
Rotator\1\RotatorSubAddr=1
Rotator\1\RotatorIndex=4
Rotator\1\RotatorDegrees=359
""", encoding="utf-8")
            controller = root / "settings.ini"
            controller.write_text("[Settings]\nBoxAName=A\nBoxANetworkAddr=7\nPickupAddr0=15\n", encoding="utf-8")
            details = root / "rotator_settings.ini"
            details.write_text(r"""[10m]
Ant\1\Name=Stack
Ant\1\Exist=true
Ant\1\BeamWidth=50
Ant\1\HasRotor=true
Ant\1\RotatorIndex=99
[Towers]
Rotator99Name=Old wrong index
""", encoding="utf-8")
            cfg = import_configs([radio], controller, details)
            result = cfg["radios"]["7"]
            self.assertEqual((result["name"], result["amplifier"]), ("A", "13:0"))
            self.assertEqual(result["bands"]["9"]["antennas"][0]["rotator"], "19:1")
            self.assertEqual(result["bands"]["9"]["antennas"][0]["beam_width"], 50)
            self.assertEqual(cfg["rotators"]["19:1"]["name"], "Tower")
            self.assertNotIn("power_meter", result["bands"]["1"])
            self.assertEqual(result["bands"]["9"]["power_meter"], "15")
            with self.assertRaisesRegex(ValueError, "Duplicate radio address"):
                import_configs([radio, radio])


if __name__ == "__main__":
    unittest.main()
