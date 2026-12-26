# SPDX-License-Identifier: GPL-3.0-or-later
"""Latest observed station state. All state is derived from received telemetry.

Call under Capture.lock. State survives eviction of the traffic history; a
heartbeat never refreshes the age of a heading or power measurement.
"""
import copy
import json
from pathlib import Path
import time

from .descriptors import AMP_STATES

BANDS = {i + 1: name for i, name in enumerate(
    ("160m", "80m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "60m", "6m"))}
STALE_SECONDS = 30
RX_ANTENNAS = 12


def validate_config(value):
    """Validate the public schema once, before the receiver/server starts."""
    def obj(item):
        if not isinstance(item, dict):
            raise ValueError("Station configuration entries must be objects")
        return item

    def integer(item, low, high):
        if type(item) is not int or not low <= item <= high:
            raise ValueError("Station configuration expects an integer from %s to %s" % (low, high))

    def label(item):
        if not isinstance(item, str) or len(item) > 160:
            raise ValueError("Station names must be strings of at most 160 characters")

    def key(item, sub=False):
        parts = str(item).split(":")
        if len(parts) != (2 if sub else 1) or any(not p.isdecimal() for p in parts):
            raise ValueError("Station device keys must be address or address:subaddress")
        integer(int(parts[0]), 1, 254)
        if sub:
            integer(int(parts[1]), 0, 255)
        if item != ":".join(str(int(p)) for p in parts):
            raise ValueError("Use canonical decimal station device keys (no leading zeros)")

    cfg = copy.deepcopy(obj(value))
    label(cfg.setdefault("title", "Station overview"))
    for group in ("radios", "rotators", "power_meters", "amplifiers"):
        for identity, entry in obj(cfg.setdefault(group, {})).items():
            key(identity, group in ("rotators", "amplifiers"))
            obj(entry)
            if "name" in entry:
                label(entry["name"])
            if group == "radios":
                if entry.get("amplifier") is not None:
                    key(entry["amplifier"], True)
                rx = entry.setdefault("rx_antennas", [])
                if not isinstance(rx, list) or len(rx) > RX_ANTENNAS:
                    raise ValueError(f"rx_antennas must contain up to {RX_ANTENNAS} names")
                for name in rx:
                    label(name)
                for band_id, band in obj(entry.setdefault("bands", {})).items():
                    if band_id not in {str(n) for n in BANDS}:
                        raise ValueError(f"Station band IDs must be 1 through {len(BANDS)}")
                    obj(band)
                    if band.get("power_meter") is not None:
                        key(band["power_meter"])
                    if "power_scale_w" in band:
                        integer(band["power_scale_w"], 1, 100000)
                    antennas = band.setdefault("antennas", [])
                    if not isinstance(antennas, list) or len(antennas) > 4:
                        raise ValueError("Each band can have up to four antenna slots")
                    for ant in antennas:
                        obj(ant)
                        label(ant.get("name", ""))
                        if ant.get("rotator") is not None:
                            key(ant["rotator"], True)
                        for field in ("beam_width", "fixed_heading"):
                            if field in ant:
                                integer(ant[field], 0, 360)
                        for field in ("vertical_array", "bidirectional"):
                            if field in ant and type(ant[field]) is not bool:
                                raise ValueError(field + " must be true or false")
            if group == "rotators":
                for field, upper in (("start_heading", 360), ("rotation_degrees", 720)):
                    if field in entry:
                        integer(entry[field], 0, upper)
            if group == "power_meters" and "scale_w" in entry:
                integer(entry["scale_w"], 1, 100000)
    return cfg


def load_config(path):
    try:
        return validate_config(json.loads(Path(path).read_text(encoding="utf-8-sig")))
    except (OSError, ValueError, TypeError) as exc:
        raise ValueError("Unable to load station configuration %s: %s" % (path, exc)) from exc


class StationState:
    def __init__(self, config=None):
        self.config = validate_config(config or {})
        self.radios, self.rotators, self.power_meters, self.amplifiers = {}, {}, {}, {}
        self.errors, self.shutdown = {}, {}
        self.last_timestamp = None
        self.ignored = 0

    def add(self, record):
        timestamp = record["timestamp"]
        self.last_timestamp = max(timestamp, self.last_timestamp or timestamp)
        if record["status"] != "valid" or record["source"] in (0, 255):
            return
        source, command, data = record["source"], record["command"], record["payload"]
        address = str(source)
        if command == 0xF0:
            self.shutdown[source] = max(timestamp, self.shutdown.get(source, timestamp))
            return
        word = lambda i: (data[i] << 8) | data[i + 1]
        target = None
        identity = address
        values = {}
        if command == 2 and data and data[0] == 1:
            if len(data) == 5 and data[1] <= 7 and data[2] <= len(BANDS) and (data[4] & 127) <= RX_ANTENNAS:
                target = self.radios
                values = {"band_id": data[2], "ptt_input": data[1], "ptt": bool(data[4] & 128),
                          "tx_mask": data[3] & 15, "rx_mask": data[3] >> 4, "rx_index": data[4] & 127}
        elif command == 0x66:
            if len(data) == 7 and data[0] == 4 and word(2) <= 360 and word(4) <= 360:
                target, identity = self.rotators, "%s:%s" % (source, data[1])
                values = {"heading": word(2), "target": word(4), "flags": data[6],
                          "stopped": bool(data[6] & 2), "allowed": bool(data[6] & 4),
                          "cw": bool(data[6] & 8), "ccw": bool(data[6] & 16),
                          "over_south": bool(data[6] & 32)}
        elif command == 0x67:
            if len(data) in (2, 3) and data[1] in (0, 1) and (not data[1] or len(data) == 3):
                target, identity = self.errors, "%s:%s" % (source, data[0])
                values = {"active": bool(data[1]), "code": data[2] if data[1] else None}
        elif command == 0x70:
            if len(data) in (7, 9):
                target = self.power_meters
                values = {"pickup_type": data[0], "forward_w": word(1), "reflected_w": word(3),
                          "peak_w": max(word(1), word(7)) if len(data) == 9 else word(1),
                          "swr": word(5) / 100 if word(1) and word(5) >= 100 else None}
        elif command == 0x46:
            if len(data) == 1:  # Request, not a status response.
                return
            confirmation = record.get("protocol") == "WMV2" and len(data) == 7
            if (len(data) in (5, 6) or confirmation) and data[2] in AMP_STATES and data[3] <= len(BANDS):
                target, identity = self.amplifiers, "%s:%s" % (source, data[0])
                values = {"mains": bool(data[1] & 1), "operate": bool(data[1] & 2),
                          "state": AMP_STATES[data[2]], "band_id": data[3], "segment": data[4],
                          "antenna_mask": data[5] if len(data) >= 6 else None}
        else:
            return
        if target is None:
            self.ignored += 1
        elif timestamp >= target.get(identity, {}).get("timestamp", -1):
            target[identity] = dict(values, timestamp=timestamp)

    def snapshot(self, state, mode="live", now=None):
        wall_time = time.time() if now is None else now
        clock = self.last_timestamp if mode == "replay" and self.last_timestamp is not None else wall_time
        connected = state in ("live", "demo", "replay") or (mode == "replay" and state == "complete")

        def telemetry(store, identity):
            value = store.get(identity)
            if value is None:
                return {"freshness": "unseen", "age_seconds": None, "timestamp": None}
            age = max(0, clock - value["timestamp"])
            address = int(identity.split(":")[0])
            offline = self.shutdown.get(address, -1) >= value["timestamp"]
            freshness = "offline" if offline else "current" if connected and age < STALE_SECONDS else "stale"
            return dict(value, age_seconds=round(age, 1), freshness=freshness)

        def entries(group, store, extra=()):
            configured = self.config[group]
            identities = set(configured) | set(store) | set(extra)
            result = []
            for identity in sorted(identities, key=lambda k: tuple(map(int, k.split(":")))):
                entry = dict(configured.get(identity, {}), key=identity, address=int(identity.split(":")[0]))
                if ":" in identity:
                    entry["subaddress"] = int(identity.split(":")[1])
                entry.update(telemetry(store, identity))
                result.append(entry)
            return result

        radios = entries("radios", self.radios)
        rotator_keys, meter_keys, amp_keys = set(), set(), set()
        for radio in radios:
            radio.setdefault("name", "Radio " + radio["key"])
            # Configured associations are useful even before a device speaks.
            for band in radio.get("bands", {}).values():
                for antenna in band["antennas"]:
                    if antenna.get("rotator"):
                        rotator_keys.add(antenna["rotator"])
                if band.get("power_meter"):
                    meter_keys.add(band["power_meter"])
            if radio.get("amplifier"):
                amp_keys.add(radio["amplifier"])
            band = radio.pop("bands", {}).get(str(radio.get("band_id")), {})
            antenna_config = band.get("antennas", [])

            def selected(mask):
                return [dict(antenna_config[i] if i < len(antenna_config) else {}, slot=i + 1,
                             name=(antenna_config[i].get("name") if i < len(antenna_config) else None)
                                  or "Antenna %s" % (i + 1))
                        for i in range(4) if mask & (1 << i)]

            radio["band"] = BANDS.get(radio.get("band_id"), "No band" if radio.get("band_id") == 0 else None)
            radio["tx_antennas"] = selected(radio.get("tx_mask", 0))
            radio["rx_combination"] = selected(radio.get("rx_mask", 0))
            names, rx = radio.pop("rx_antennas", []), radio.get("rx_index", 0)
            radio["rx_antenna"] = ((names[rx - 1] if rx <= len(names) else "") or "RX antenna %s" % rx) if rx else None
            radio["power_meter"] = band.get("power_meter")
            radio["power_scale_w"] = band.get("power_scale_w")

        rotators = entries("rotators", self.rotators, rotator_keys | set(self.errors))
        for item in rotators:
            item.setdefault("name", "Rotator " + item["key"])
            item["error"] = telemetry(self.errors, item["key"]) if item["key"] in self.errors else None
        meters = entries("power_meters", self.power_meters, meter_keys)
        for item in meters:
            item.setdefault("name", "Power meter " + item["key"])
        amps = entries("amplifiers", self.amplifiers, amp_keys)
        for item in amps:
            item.setdefault("name", "Amplifier " + item["key"])
            item["band"] = BANDS.get(item.get("band_id"))
        return {"title": self.config["title"], "state": state, "mode": mode, "as_of": clock,
                "stale_after_seconds": STALE_SECONDS, "ignored_telemetry": self.ignored,
                "radios": radios, "rotators": rotators, "power_meters": meters, "amplifiers": amps}
