// SPDX-License-Identifier: GPL-3.0-or-later
#include "model.h"
#include "../../../uC/panel_protocol.h"
#include <QSettings>
#include <QtMath>
#include <algorithm>
#include <numeric>
static int byte(const QByteArray &d,int i) { return quint8(d[i]); }
static int word(const QByteArray &d,int i) { return (byte(d,i)<<8)|byte(d,i+1); }
QString bandName(int b) {
    static const char *names[]={"None","160m","80m","40m","30m","20m","17m","15m","12m","10m","60m","6m"};
    return b>=0 && b<12 ? QString::fromLatin1(names[b]) : QStringLiteral("Unknown");
}
bool Station::decode(const QByteArray &d,const QByteArray &session,qint64 now) {
    if(d.size()!=PANEL_STATUS_SIZE || byte(d,0)!=PANEL_VERSION || session.size()!=4 || d.mid(1,4)!=session ||
       byte(d,5)>11 || !byte(d,6) || byte(d,6)==255 || byte(d,8)>7 || byte(d,9)>1 || byte(d,10)>63 || byte(d,11)>12 || byte(d,14)>5 || byte(d,15)==255) return false;
    Station next;
    next.band=byte(d,5); next.address=byte(d,6); next.mask=byte(d,7); next.ptt=byte(d,8);
    next.mode=byte(d,9); next.flags=byte(d,10); next.rx=byte(d,11); next.context=word(d,12); next.segment=byte(d,14); next.meter=byte(d,15);
    for(int i=0;i<4;++i) {
        int o=16+7*i;
        auto &b=next.bearings[i];
        b={byte(d,o),byte(d,o+1),byte(d,o+2),word(d,o+3),byte(d,o+5),byte(d,o+6)};
        if(b.kind>2 || (b.kind==1 && (!b.address || b.address==255 || b.value>450)) || (b.kind==2 && b.value>7)) return false;
    }
    next.received=now; *this=next; return true;
}
bool Station::directionFresh(int i,qint64 now) const {
    const auto &b=bearings.at(i);
    return fresh(now) && (b.kind==2 || (b.kind==1 && b.age!=255 && qint64(b.age)*100+now-received<5000));
}
void Layout::load(const QString &rotatorIni,const QString &boxIni) {
    *this=Layout();
    if(!rotatorIni.isEmpty()) {
        QSettings ini(rotatorIni,QSettings::IniFormat);
        for(int b=1;b<12;++b) for(int i=0;i<4;++i) {
            auto &a=antennas[b][i]; const auto prefix=bandName(b)+"/Ant/"+QString::number(i+1)+"/";
            a.name=ini.value(prefix+"Name").toString(); a.exists=ini.value(prefix+"Exist",true).toBool();
            if(ini.contains(prefix+"Exist")) knownAntennas[b]|=1<<i;
            a.fixed=ini.value(prefix+"AntennaFixed",false).toBool(); a.fixedHeading=ini.value(prefix+"AntennaFixedAngle",0).toInt();
            const int tower=ini.value(prefix+"RotatorIndex",0).toInt();
            if(tower>0) a.tower=ini.value("Towers/Rotator"+QString::number(tower)+"Name").toString();
            const int count=qBound(0,ini.value(prefix+"VerticalArrayNrDirs",0).toInt(),8);
            for(int j=1;j<=count;++j) {
                a.directionNames<<ini.value(prefix+"VerticalArrayDir"+QString::number(j)+"Name",QString::number(j)).toString();
                a.directionAngles<<ini.value(prefix+"VerticalArrayDir"+QString::number(j)+"Angle",0).toInt();
            }
        }
        for(int i=0;i<12;++i) {
            const auto prefix="RXAntennas/RXAnt"+QString::number(i+1);
            rxNames[i]=ini.value(prefix+"Name").toString();
        }
    }
    if(!boxIni.isEmpty()) {
        QSettings ini(boxIni,QSettings::IniFormat);
        // Historical INIs vary in capitalization, but retain the same keys.
        for(const auto &key:ini.allKeys()) for(int b=1;b<12;++b) {
            const auto tail=key.section('/',-1).toLower();
            if(tail==QString("powermeteraddress[%1]").arg(b-1)) meter[b]=qBound(0,ini.value(key).toInt(),254);
            if(tail==QString("powermeterfullscale[%1]").arg(b-1)) scale[b]=qBound(0,ini.value(key).toInt(),65535);
        }
    }
}
int Layout::supportMask(const Station &main,int aliases) const {
    if(main.band==0) return 0;
    if(main.band<0 || main.band>=12 || knownAntennas[main.band]!=15 || aliases<0 || aliases>255) return -1;
    // Equivalence groups handle alternate phasing/switch settings of one feed.
    // Merge the whole group, so chains and reciprocal choices are also safe.
    std::array<int,4> group{0,1,2,3},representative{-1,-1,-1,-1};
    for(int i=0;i<4;++i) {
        const int from=group[i],to=group[(aliases>>(2*i))&3];
        for(auto &g:group) if(g==from) g=to;
    }
    for(int i=0;i<4;++i) if(antennas[main.band][i].exists && representative[group[i]]<0) representative[group[i]]=i;
    int used=0,result=0;
    for(int i=0;i<4;++i) if(main.rxMask()&(1<<i)) {
        if(representative[group[i]]<0) return -1;
        used|=1<<group[i];
    }
    for(int g=0;g<4;++g) if(representative[g]>=0 && !(used&(1<<g))) result|=1<<representative[g];
    return result;
}
void Power::clear() { valid=false; received=-1; peakUntil=0; value=peak=average=0; history.clear(); }
void Power::sample(double watts,int range,int address,qint64 stamp,qint64 now) {
    if(!qIsFinite(watts) || watts<0 || watts>65535 || range<=0 || address<=0 || address>=255 || stamp>now || now-stamp>=2000) return;
    if(source!=address || scale!=range || !fresh(now)) { clear(); source=address; scale=range; }
    if(received>=0 && stamp<received) return;
    if(!valid || watts>=peak || stamp>=peakUntil) { peak=watts; peakUntil=stamp+hold; }
    value=watts; received=stamp; valid=true;
    history.push_back(watts); while(history.size()>size_t(qBound(1,samples,16))) history.pop_front();
    average=std::accumulate(history.begin(),history.end(),0.0)/history.size();
}
