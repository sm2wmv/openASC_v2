# SPDX-License-Identifier: GPL-3.0-or-later
"""Command descriptions from bus_commands.h; payloads from firmware handlers.

Unconfirmed/device-specific layouts stay raw. Payload warnings are deliberately
separate from wire corruption: an intact packet can carry an unfamiliar layout.
"""
import json
from pathlib import Path

COMMANDS = {int(k): v for k, v in json.loads(Path(__file__).with_name("commands.json").read_text(encoding="utf-8")).items()}
DEVICE_TYPES = {
    1: "Main box", 2: "Positive driver", 3: "Negative driver", 4: "Rotator",
    5: "Computer", 6: "Power meter pickup", 7: "General I/O", 8: "General I/O support",
    9: "Station control", 10: "Amplifier control",
}
OUTPUT_COMMANDS = set(range(0x12, 0x1D)) | {0x1E, 0x26, 0x27, 0x29, 0x2A, 0x2C, 0x2D, 0x2F, 0x30}
AMP_STATES = {0: "Ready", 1: "Error", 2: "Tuning", 3: "Off", 4: "Warming up", 5: "Cooling down", 6: "Standby"}


def describe(command, data, source, *, v2=False):
    if v2 and command == 0xA8:
        return {"name": "SEQUENCE_OPEN", "description": "Open a numbered WMV2 transaction sequence.",
                "summary": "Open transaction sequence", "fields": {}, "warnings": [], "known_command": True}
    entry = COMMANDS.get(command, {"name": f"UNKNOWN_0x{command:02X}", "description": "Command not defined in openASC_v2 bus_commands.h."})
    fields, warnings = {}, []
    summary = entry["description"].split(". ")[0]

    def need(count):
        if len(data) < count:
            warnings.append(f"This payload layout needs at least {count} bytes; captured {len(data)}")
            return False
        return True

    def word(index):
        return (data[index] << 8) | data[index + 1]

    if command == 1 and need(1):
        fields["Scheduled device count"] = data[0]
        summary = f"Synchronize bus: {data[0]} device slots"
    elif command == 2 and need(1):
        fields["Device type"] = DEVICE_TYPES.get(data[0], f"Unknown ({data[0]})")
        summary = f"{fields['Device type']} presence"
        if data[0] == 1 and need(5):
            fields.update({"PTT input (1-based; 0=none)": data[1], "Band ID": data[2],
                           "Antenna selection byte": data[3], "TX antenna selection": data[3] & 15,
                           "RX antenna combination": data[3] >> 4, "RX antenna selection": data[4] & 127,
                           "PTT": "On" if data[4] & 128 else "Off"})
            summary += f" · band {data[2]} · PTT {fields['PTT'].lower()}"
    elif command == 3 and need(2):
        fields.update({"Target selector byte": data[0], "PTT": "On" if data[1] else "Off"})
        if data[1] > 1:
            warnings.append("PTT state must be 0 or 1")
        summary = f"Set PTT {fields['PTT'].lower()}"
    elif command in OUTPUT_COMMANDS:
        fields.update({"Owner address": source, "Outputs (1-based)": list(data)})
        summary = entry["description"] + ": " + (", ".join(map(str, data)) or "empty output list")
        if any(value < 1 or value > 20 for value in data):
            warnings.append("Driver unit v2 accepts output numbers 1–20")
    elif command == 0x25 and need(2):
        fields.update({"Panel address (0=unmap)": data[0], "PTT input (0-based)": data[1], "Physical input (1-based)": data[1] + 1})
        summary = f"Map panel {data[0]} to PTT input {data[1] + 1}" if data[0] else f"Unmap PTT input {data[1] + 1}"
        if len(data) != 2 or data[0] == 255 or data[1] > 6:
            warnings.append("Driver unit v2 expects [panel address 0–254, input 0–6]")
    elif command == 0x60 and need(3):
        fields.update({"Rotator subaddress": data[0], "Target heading (degrees)": word(1)})
        summary = f"Rotator {data[0]}: move to {word(1)}°"
    elif command in (0x61, 0x62, 0x63, 0x64) and need(1):
        fields["Rotator subaddress"] = data[0]
        summary = f"Rotator {data[0]}: {entry['description']}"
    elif command == 0x66 and need(7):
        flags = data[6]
        states = [label for bit, label in ((1, "Stopped"), (2, "Rotation allowed"), (3, "CW"), (4, "CCW"), (5, "Over south")) if flags & (1 << bit)]
        fields.update({"Device type": DEVICE_TYPES.get(data[0], str(data[0])), "Rotator subaddress": data[1],
                       "Current heading (degrees)": word(2), "Target heading (degrees)": word(4),
                       "Status flags": f"0x{flags:02X}", "State": ", ".join(states) or "No flags"})
        summary = f"Rotator {data[1]}: {word(2)}° → {word(4)}° · {fields['State']}"
    elif command == 0x67 and need(2):
        fields.update({"Rotator subaddress": data[0], "Error active": bool(data[1])})
        if data[1] and need(3):
            fields["Error code"] = data[2]
        summary = f"Rotator {data[0]}: error {'active' if data[1] else 'cleared'}"
    elif command == 0x70:
        if len(data) not in (7, 9):
            warnings.append(f"Expected 7 or 9 bytes for power status, received {len(data)}")
        else:
            fields.update({"Pickup type": data[0], "Forward power (W)": word(1), "Reflected power (W)": word(3), "VSWR": word(5) / 100})
            summary = f"{word(1)} W forward · {word(3)} W reflected · SWR {word(5) / 100:.2f}"
            if len(data) == 9:
                fields["Forward peak (W)"] = word(7)
                summary += f" · {word(7)} W peak"
    elif command == 0x80:
        # repr escapes control bytes in terminal output; the UI also uses textContent.
        fields["ASCII fragment"] = data.decode("ascii", errors="backslashreplace")
        summary = repr(fields["ASCII fragment"])
    elif command == 0x46:
        if len(data) == 1:
            fields["Amplifier subaddress"] = data[0]
            summary = f"Request amplifier {data[0]} status"
        elif need(5):
            fields.update({"Amplifier subaddress": data[0], "Mains": "On" if data[1] & 1 else "Off",
                           "Operate": bool(data[1] & 2), "Operational state": AMP_STATES.get(data[2], str(data[2])),
                           "Band ID": data[3], "Band segment": data[4]})
            if len(data) >= 6:
                fields["Antenna combination"] = data[5]
            if v2 and len(data) == 7:
                fields["Confirmed Operate/Standby sequence"] = data[6] >> 1
            summary = f"Amplifier {data[0]}: {fields['Operational state']} · band {data[3]}"
    elif command in (0x40, 0x41, 0x42, 0x43, 0x47, 0x48) and need(1):
        fields["Amplifier subaddress"] = data[0]
        if command == 0x48 and need(3):
            fields.update({"Band ID": data[1], "Band segment": data[2]})
    elif v2 and command in (0xFA, 0xFB):
        if need(2):
            fields["Request CRC"] = f"0x{int.from_bytes(data[:2], 'little'):04X}"
        if command == 0xFA:
            summary = "ACK: transport acknowledgement (does not prove physical actuation)"
        elif need(3):
            fields["Error code"] = data[2]
            summary = "NACK: sequence open required" if data[2] == 1 else f"NACK: error {data[2]}"
    elif command == 0xFA:
        summary = "ACK: transport acknowledgement (does not prove physical actuation)"
    elif command == 0xFB and need(1):
        fields["Error code"] = data[0]
        summary = "NACK: checksum failure" if data[0] == 0 else f"NACK: error {data[0]}"
    return {"name": entry["name"], "description": entry["description"], "summary": summary,
            "fields": fields, "warnings": warnings, "known_command": command in COMMANDS}
