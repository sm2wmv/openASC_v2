// SPDX-License-Identifier: GPL-3.0-or-later
#include "powermeter.h"
#include <numeric>
namespace PowerMeter {
int pickupScale(int type) {
    static const int ranges[]{150,1000,1500,2000,3000,5000,10000,15000};
    return type>=0 && type<8 ? ranges[type] : 0;
}
void Power::clear() {
    valid=false; received=-1; peakUntil=0; value=peak=average=reflected=0; swr=0; history.clear();
}
std::optional<int> Power::displayedPeakWatts(qint64 now) const {
    if(fresh(now)) return qRound(held(now));
    // Both pickups send every two seconds at idle. Allow one missed report
    // plus delivery jitter, using only the zero measured by this pickup.
    if(valid && value==0 && now>=received && now-received<5000) return 0;
    return std::nullopt;
}
void Power::sample(double watts,int range,int address,qint64 stamp,qint64 now,double reverse,int vswr,int intervalPeak) {
    if(!qIsFinite(watts) || watts<0 || watts>65535 || !qIsFinite(reverse) || reverse<0 || reverse>65535 ||
       intervalPeak<0 || intervalPeak>65535 || vswr<0 || vswr>65535 || range<=0 || address<=0 || address>=255 || stamp>now || now-stamp>=2000) return;
    if(source!=address || scale!=range || !fresh(now)) { clear(); source=address; scale=range; }
    if(valid && stamp<received) return;
    // Match the sensor's report time even when several samples arrived together.
    const double measured=hold>0 ? qMax(watts,double(intervalPeak)) : watts;
    if(hold<=0 || !valid || measured>=peak || stamp>=peakUntil) { peak=measured; peakUntil=stamp+qBound(0,hold,10000); }
    value=watts; received=stamp; valid=true; reflected=reverse; swr=vswr;
    history.push_back(watts); while(history.size()>size_t(qBound(1,samples,16))) history.pop_front();
    average=std::accumulate(history.begin(),history.end(),0.0)/history.size();
}
}
