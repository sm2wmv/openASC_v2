# SPDX-License-Identifier: GPL-3.0-or-later
"""Loss-preserving stream decoder for uC/wmv_bus/protocol.c's wire format.

USB read boundaries are not bus frame boundaries. FE and FD in a payload are
ordinary bytes; only the declared length locates the terminator. Oversize
frames are quarantined through their declared end, as in the firmware.
"""
from datetime import datetime, timezone
import time

from .descriptors import describe


def inspect(raw, timestamp=None, *, noise=False, extra_errors=()):
    timestamp = time.time() if timestamp is None else timestamp
    result = {
        "timestamp": timestamp,
        "time": datetime.fromtimestamp(timestamp, timezone.utc).isoformat(timespec="milliseconds"),
        # bytes.hex(separator) only exists in Python 3.8+. Older Pi images
        # still run Python 3.7, including on the live serial capture path.
        "raw_hex": " ".join(f"{value:02X}" for value in raw), "size": len(raw),
        "source": None, "destination": None, "checksum": None,
        "expected_checksum": None, "flags": None, "command": None,
        "length": None, "payload": [], "errors": list(extra_errors), "warnings": [],
        "status": "noise" if noise else "corrupt",
        "name": "UNFRAMED" if noise else "INCOMPLETE_HEADER",
        "description": "Bytes outside a WMV frame." if noise else "Incomplete WMV frame header.",
        "summary": "Unframed bytes" if noise else "Incomplete header", "fields": {}, "known_command": False,
    }
    if noise:
        return result
    errors = result["errors"]
    if raw[:2] != b"\xfe\xfe":
        errors.append("Missing FE FE preamble")
    for index, key in enumerate(("source", "destination", "checksum", "flags", "command", "length"), 2):
        if len(raw) > index:
            result[key] = raw[index]
    if len(raw) < 8:
        errors.append("Incomplete header: expected 8 bytes before payload")
        return result
    source, dest, checksum, flags, command, length = raw[2:8]
    payload = raw[8:8 + length]
    result["payload"] = list(payload)
    if length > 15:
        errors.append(f"Payload length {length} exceeds the 15-byte WMV limit")
    if len(raw) != length + 9:
        errors.append(f"Frame length mismatch: expected {length + 9} bytes, captured {len(raw)}")
    if len(raw) <= 8 + length or raw[8 + length] != 0xFD:
        errors.append("Missing or invalid FD terminator")
    if len(payload) == length:
        expected = (source + dest + flags + command + length + sum(payload)) & 255
        result["expected_checksum"] = expected
        if checksum != expected:
            errors.append(f"Checksum mismatch: received {checksum:02X}, expected {expected:02X}")
    if source == 0:
        errors.append("Source address 0 is invalid (0 is the broadcast destination)")
    if command == 1 and (dest != 0 or flags != 0 or length != 1 or payload == b"\0"):
        errors.append("SYNC requires broadcast, flags=0 and one nonzero device-count byte")
    if command in (0xFA, 0xFB) and (dest == 0 or flags != 0 or length != (command == 0xFB)):
        errors.append("ACK/NACK requires unicast, flags=0 and respectively 0/1 payload bytes")
    if command == 2 and length == 0:
        errors.append("PING requires a device-type byte")
    if flags & ~1:
        result["warnings"].append(f"Unassigned flag bits set: 0x{flags & ~1:02X}")
    if dest == 0 and flags & 1:
        result["warnings"].append("Broadcast requests ACK; receivers will not acknowledge it")
    description = describe(command, payload, source)
    result.update({k: v for k, v in description.items() if k != "warnings"})
    result["warnings"].extend(description["warnings"])
    result["status"] = "corrupt" if errors else "valid"
    return result


class StreamDecoder:
    """Never discard input silently; flush only at EOF or an explicit idle gap.

    The application chooses a generous host idle timeout, not the AVR's
    sub-millisecond wire timeout: USB buffering cannot preserve that timing.
    """

    def __init__(self):
        self.buffer = bytearray()
        self.started = None

    def feed(self, data, timestamp=None):
        now = time.time() if timestamp is None else timestamp
        if not self.buffer:
            self.started = now
        self.buffer.extend(data)
        records = []
        while self.buffer:
            start = self.buffer.find(b"\xfe\xfe")
            if start < 0:
                # Retain a possible first preamble byte across USB reads.
                count = len(self.buffer) - (self.buffer[-1] == 0xFE)
                if count:
                    records.append(inspect(bytes(self.buffer[:count]), self.started, noise=True))
                    del self.buffer[:count]
                    self.started = now
                break
            if start:
                records.append(inspect(bytes(self.buffer[:start]), self.started, noise=True))
                del self.buffer[:start]
                self.started = now
            if len(self.buffer) < 8:
                break
            total = self.buffer[7] + 9
            if len(self.buffer) < total:
                break
            # A missing FD may put the next preamble exactly at this position.
            # Leave its FE available, without duplicating any captured byte.
            if self.buffer[total - 1] == 0xFE:
                total -= 1
            records.append(inspect(bytes(self.buffer[:total]), self.started))
            del self.buffer[:total]
            self.started = now
        if not self.buffer:
            self.started = None
        return records

    def flush(self, reason="End of capture before frame completed"):
        if not self.buffer:
            return []
        raw = bytes(self.buffer)
        result = inspect(raw, self.started, extra_errors=(reason,))
        self.buffer.clear()
        self.started = None
        return [result]
