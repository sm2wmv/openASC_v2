# SPDX-License-Identifier: GPL-3.0-or-later
"""Observed UART occupancy, from raw receive bytes and a monotonic clock.

One start bit + eight data bits + one stop bit at 57600 baud = 5760 B/s.
Only completed one-second intervals contribute to rates. Keep at most sixty
intervals; history is independent of decoded records and browser polling.
Call under Capture.lock, as with the station state.
"""
from collections import Counter, deque
import time

BAUD = 57600
BITS_PER_BYTE = 10
CAPACITY = BAUD / BITS_PER_BYTE
WINDOW_SECONDS = 60


class BusUtilization:
    def __init__(self, clock=None):
        self.clock = clock or time.monotonic
        self.samples = deque(maxlen=WINDOW_SECONDS)
        self.active = False
        self.started = None
        self.index = self.received_bytes = 0
        self.pending = self._bucket(1)
        self.receipts = deque()
        self.expired_bytes = 0
        self.session_peak_bytes = None

    @staticmethod
    def _bucket(end):
        return {"end": end, "bytes": 0, "sources": Counter()}

    def start(self):
        if self.active:
            return
        self.started = self.clock()
        self.index = 0
        self.pending = self._bucket(1)
        self.receipts.clear()
        self.expired_bytes = 0
        self.samples.clear()
        self.active = True

    def stop(self):
        if self.active:
            self._advance(self.clock())
            self.active = False
            # A partial final interval cannot be compared to complete seconds.
            self.pending = self._bucket(self.index + 1)
            self.receipts.clear()
            self.expired_bytes = 0

    def _advance(self, now):
        if not self.active:
            return
        index = int(max(0, now - self.started))
        if index <= self.index:
            return
        self.session_peak_bytes = max(self.session_peak_bytes or 0, self.pending["bytes"])
        # A long idle gap takes at most 60 iterations, not one per missed second.
        for slot in range(max(self.index, index - WINDOW_SECONDS), index):
            self.samples.append(self.pending if slot == self.index else self._bucket(slot + 1))
        self.index = index
        self.pending = self._bucket(index + 1)
        # A partial frame can survive an arbitrarily long idle gap when the
        # host timeout is disabled. Preserve its byte position, not old buckets.
        while self.receipts and self.receipts[0][0]["end"] <= index - WINDOW_SECONDS:
            self.expired_bytes += self.receipts.popleft()[1]

    def receive(self, size):
        if not self.active:
            return
        self._advance(self.clock())
        self.pending["bytes"] += size
        self.received_bytes += size
        if size:
            if self.receipts and self.receipts[-1][0] is self.pending:
                self.receipts[-1][1] += size
            else:
                self.receipts.append([self.pending, size])

    def attribute(self, record):
        """Consume decoded bytes in order, assigning only trusted source fields.

        Keep the original receive interval for EACH part of a fragmented frame.
        Until a frame validates, its bytes remain in the unattributed remainder.
        This never changes the raw-byte utilization totals.
        """
        if not self.active:
            return
        source = record["source"]
        trusted = record["status"] == "valid" and isinstance(source, int) and 1 <= source <= 255
        size = record["size"]
        expired = min(size, self.expired_bytes)
        self.expired_bytes -= expired
        size -= expired
        while size and self.receipts:
            bucket, available = self.receipts[0]
            count = min(size, available)
            if trusted:
                bucket["sources"][source] += count
            size -= count
            if count == available:
                self.receipts.popleft()
            else:
                self.receipts[0][1] -= count

    def snapshot(self, mode="live"):
        now = self.clock()
        self._advance(now)
        supported = mode != "replay"
        samples = list(self.samples) if supported else []
        values = [sample["bytes"] for sample in samples]

        def percent(size):
            return round(size * 100 / CAPACITY, 3) if size is not None else None

        status = ("unavailable" if not supported or not self.active else
                  "measuring" if not values else "active")
        latest = values[-1] if values and self.active else None
        window_bytes = sum(values)
        totals, peaks = Counter(), Counter()
        latest_sources = Counter()
        for sample in samples:
            counts = sample["sources"].copy()
            unknown = sample["bytes"] - sum(counts.values())
            if unknown:
                counts[None] = unknown
            totals.update(counts)
            for source, count in counts.items():
                peaks[source] = max(peaks[source], count)
            latest_sources = counts
        sources = []
        for source, count in sorted(totals.items(), key=lambda item: (-item[1], item[0] if item[0] is not None else 256)):
            rate = count / len(samples)
            current = latest_sources[source] if self.active else None
            sources.append({"address": source, "bytes": count,
                            "current_bytes_per_second": current,
                            "average_bytes_per_second": round(rate, 3),
                            "peak_bytes_per_second": peaks[source],
                            "current_percent": percent(current),
                            "average_percent": percent(rate),
                            "peak_percent": percent(peaks[source]),
                            "traffic_share_percent": round(count * 100 / window_bytes, 3)})
        return {"state": status, "mode": mode, "baud": BAUD, "bits_per_byte": BITS_PER_BYTE,
                "capacity_bytes_per_second": int(CAPACITY), "sample_seconds": 1,
                "window_seconds": WINDOW_SECONDS, "observed_seconds": len(values),
                "current_percent": percent(latest),
                "current_bytes_per_second": latest,
                "average_percent": percent(sum(values) / len(values)) if values else None,
                "peak_percent": percent(max(values)) if values else None,
                "session_peak_percent": percent(self.session_peak_bytes) if supported else None,
                "received_bytes": self.received_bytes,
                "window_bytes": window_bytes, "sources": sources,
                "last_sample_age_seconds": round(max(0, now - self.started - samples[-1]["end"]), 3) if samples else None,
                "history": [{"bytes": sample["bytes"], "percent": percent(sample["bytes"])} for sample in samples],
                "reason": "Replay does not contain raw serial receive timing" if not supported else
                          "Capture is not connected" if not self.active else
                          "Waiting for a complete one-second sample" if not values else None}
