# SPDX-License-Identifier: GPL-3.0-or-later
"""The same display filters are used by the browser, exports and terminal."""
import re


def byte_set(value):
    values = set()
    if not value.strip():
        return values
    for token in value.split(","):
        match = re.fullmatch(r"\s*(0[xX][0-9a-fA-F]+|[0-9]+)\s*(?:-\s*(0[xX][0-9a-fA-F]+|[0-9]+)\s*)?", token)
        if not match:
            raise ValueError(f"Invalid address/command list: {value!r}. Use 1,3-7,0x10.")
        def number(text):
            return int(text, 16 if text.lower().startswith("0x") else 10)
        first = number(match[1])
        last = number(match[2]) if match[2] else first
        if not 0 <= first <= last <= 255:
            raise ValueError("Address/command ranges must be ascending and between 0 and 255")
        values.update(range(first, last + 1))
    return values


class RecordFilter:
    def __init__(self, values=None):
        values = values or {}
        self.sets = {key: byte_set(values.get(key, "")) for key in ("address", "exclude", "source", "destination", "command")}
        self.status = values.get("status", "all")
        if self.status not in ("all", "valid", "corrupt", "noise", "warnings", "unknown", "nack"):
            raise ValueError("Unknown status filter")
        self.hide_routine = values.get("hide_routine") in ("1", "true")
        self.search = values.get("search", "").casefold()
        if len(self.search) > 200:
            raise ValueError("Search is limited to 200 characters")

    def matches(self, record):
        endpoints = {record["source"], record["destination"]}
        if self.sets["address"] and not endpoints & self.sets["address"]:
            return False
        if endpoints & self.sets["exclude"]:
            return False
        for key in ("source", "destination", "command"):
            if self.sets[key] and record[key] not in self.sets[key]:
                return False
        if self.hide_routine and record["command"] in (1, 2):
            return False
        if self.status in ("valid", "corrupt", "noise") and record["status"] != self.status:
            return False
        if self.status == "warnings" and not record["warnings"]:
            return False
        if self.status == "unknown" and (record["command"] is None or record.get("known_command", False)):
            return False
        if self.status == "nack" and record["command"] != 0xFB:
            return False
        searchable = " ".join(str(record.get(key, "")) for key in
                              ("name", "description", "summary", "raw_hex", "errors", "warnings", "fields"))
        return not self.search or self.search in searchable.casefold()
