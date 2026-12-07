// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QElapsedTimer>
#include <QStringList>
#include <array>
#include <deque>
struct Bearing { int kind=0,address=0,sub=0,value=0,flags=0,age=255; };
struct Station {
    int band=0,address=0,mask=0,ptt=0,mode=0,flags=0,rx=0,context=0,segment=0,meter=0;
    std::array<Bearing,4> bearings{};
    qint64 received=-1;
    bool decode(const QByteArray &data,const QByteArray &session,qint64 now);
    bool fresh(qint64 now) const { return received>=0 && now-received<3000; }
    int rxMask() const { return flags&2 ? mask>>4 : mask&15; }
    bool directionFresh(int index,qint64 now) const;
};
struct Antenna {
    QString name,tower;
    bool exists=true,fixed=false;
    int fixedHeading=0;
    QStringList directionNames;
    QList<int> directionAngles;
};
struct Layout {
    std::array<std::array<Antenna,4>,12> antennas{};
    std::array<QString,12> rxNames{};
    std::array<int,12> meter{},scale{};
    std::array<int,12> knownAntennas{};
    void load(const QString &rotatorIni,const QString &boxIni);
    // -1 means the layout does not fully describe this band's physical antennas.
    int supportMask(const Station &main,int aliases=0xe4) const;
};
QString bandName(int band);
struct Power {
    bool valid=false;
    double value=0,peak=0,average=0;
    int scale=0,source=0,hold=500,samples=1;
    qint64 received=-1,peakUntil=0;
    std::deque<double> history;
    void clear();
    void sample(double watts,int range,int address,qint64 sampleTime,qint64 now);
    bool fresh(qint64 now) const { return valid && now-received<2000; }
    double held(qint64 now) const { return now<peakUntil ? peak : value; }
};
