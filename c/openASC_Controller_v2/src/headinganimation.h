// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef OPENASC_HEADING_ANIMATION_H
#define OPENASC_HEADING_ANIMATION_H
#include <QtGlobal>
#include <cmath>

// Presentation only: interpolate toward received bearings, never predict motion
// beyond them. Explicit monotonic timestamps make wraparound and packet timing
// testable without sleeping or connecting to a physical rotator.
class HeadingAnimation {
public:
    double value(qint64 now) const {
        if (!active(now)) return target;
        return from + (target-from) * qBound(0.0, double(now-start)/duration, 1.0);
    }
    bool active(qint64 now) const { return duration > 0 && now < start+duration; }
    void finish() { from = target; duration = 0; }
    void reset() { *this = HeadingAnimation{}; }
    void sample(unsigned heading, qint64 now, bool smooth) {
        const qint64 elapsed = now-lastReport;
        if (!initialized || !smooth || elapsed > 3000) {
            from = target = heading;
            duration = 0;
        } else if (heading != reported) {
            from = value(now);
            // Both wrapped (359 -> 1) and overlapping (359 -> 361) encoders
            // travel through north, rather than making an almost full turn.
            target = from + std::remainder(double(heading)-from, 360.0);
            if (elapsed >= 100 && elapsed <= 2000) interval = elapsed;
            duration = qBound(qint64(100), interval, qint64(1500));
            if (qAbs(target-from) < 0.001) duration = 0;
        }
        // Duplicate reports do not restart an unfinished movement.
        if (!initialized || heading != reported || !smooth || elapsed > 3000) start = now;
        initialized = true;
        reported = heading;
        lastReport = now;
    }
private:
    bool initialized = false;
    unsigned reported = 0;
    double from = 0, target = 0;
    qint64 start = 0, duration = 0, lastReport = 0, interval = 1000;
};
#endif
