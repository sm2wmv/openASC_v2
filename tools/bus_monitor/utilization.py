# SPDX-License-Identifier: GPL-3.0-or-later
"""Observed UART occupancy, from raw receive bytes and a monotonic clock.

One start bit + eight data bits + one stop bit at 57600 baud = 5760 B/s.
Only completed one-second intervals contribute to rates. Keep at most sixty
intervals; history is independent of decoded records and browser polling.
Call under Capture.lock, as with the station state.
"""
from collections import deque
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
        self.index = self.pending_bytes = self.received_bytes = 0
        self.session_peak_bytes = None

    def start(self):
        if self.active:
            return
        self.started = self.clock()
        self.index = self.pending_bytes = 0
        self.samples.clear()
        self.active = True

    def stop(self):
        if self.active:
            self._advance(self.clock())
            self.active = False
            # A partial final interval cannot be compared to complete seconds.
            self.pending_bytes = 0

    def _advance(self, now):
        if not self.active:
            return
        index = int(max(0, now - self.started))
        if index <= self.index:
            return
        self.session_peak_bytes = max(self.session_peak_bytes or 0, self.pending_bytes)
        # A long idle gap takes at most 60 iterations, not one per missed second.
        for slot in range(max(self.index, index - WINDOW_SECONDS), index):
            self.samples.append((slot + 1, self.pending_bytes if slot == self.index else 0))
        self.index = index
        self.pending_bytes = 0

    def receive(self, size):
        if not self.active:
            return
        self._advance(self.clock())
        self.pending_bytes += size
        self.received_bytes += size

    def snapshot(self, mode="live"):
        now = self.clock()
        self._advance(now)
        supported = mode != "replay"
        samples = list(self.samples) if supported else []
        values = [size for _, size in samples]

        def percent(size):
            return round(size * 100 / CAPACITY, 3) if size is not None else None

        status = ("unavailable" if not supported or not self.active else
                  "measuring" if not values else "active")
        latest = values[-1] if values and self.active else None
        return {"state": status, "mode": mode, "baud": BAUD, "bits_per_byte": BITS_PER_BYTE,
                "capacity_bytes_per_second": int(CAPACITY), "sample_seconds": 1,
                "window_seconds": WINDOW_SECONDS, "observed_seconds": len(values),
                "current_percent": percent(latest),
                "current_bytes_per_second": latest,
                "average_percent": percent(sum(values) / len(values)) if values else None,
                "peak_percent": percent(max(values)) if values else None,
                "session_peak_percent": percent(self.session_peak_bytes) if supported else None,
                "received_bytes": self.received_bytes,
                "last_sample_age_seconds": round(max(0, now - self.started - samples[-1][0]), 3) if samples else None,
                "history": [{"bytes": size, "percent": percent(size)} for _, size in samples],
                "reason": "Replay does not contain raw serial receive timing" if not supported else
                          "Capture is not connected" if not self.active else
                          "Waiting for a complete one-second sample" if not values else None}
