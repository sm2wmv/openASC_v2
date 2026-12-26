// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QtGlobal>
#include <deque>
#include <optional>
namespace PowerMeter {
int pickupScale(int type);
struct Power {
    bool valid=false;
    double value=0,peak=0,average=0,reflected=0;
    int scale=0,source=0,hold=500,samples=1,swr=0;
    qint64 received=-1,peakUntil=0;
    std::deque<double> history;
    void clear();
    void sample(double watts,int range,int address,qint64 stamp,qint64 now,double reverse=0,int vswr=0,int intervalPeak=0);
    bool fresh(qint64 now) const { return valid && now>=received && now-received<2000; }
    double held(qint64 now) const { return hold>0 && now<peakUntil ? peak : value; }
    std::optional<int> displayedPeakWatts(qint64 now) const;
};
}
