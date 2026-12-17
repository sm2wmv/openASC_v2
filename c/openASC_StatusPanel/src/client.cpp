// SPDX-License-Identifier: GPL-3.0-or-later
#include "client.h"
#include "../../../uC/panel_protocol.h"
#include "../../../uC/controller_protocol.h"
#include "../../../uC/remote_commands.h"
#include <QRandomGenerator>
PanelClient::PanelClient(QObject *parent):QObject(parent),socket(this),analyzer(this) {
    clock.start(); tick.setInterval(100); retry.setSingleShot(true);
    receiveContinuation.setSingleShot(true);
    connect(&receiveContinuation,&QTimer::timeout,this,&PanelClient::receive);
    connect(&analyzer,&PowerMeter::Analyzer::sampleReceived,this,[this](int f,int r,int swr,int scale,int source,qint64 age) {
        if(!ready()) return;
        const auto time=now();
        // Consume every sample for averaging and peak hold. The 100 ms display
        // tick presents the result once, even if an HTTP reply contains a batch.
        power.sample(f,scale,source,time-age,time,r,swr);
    });
    connect(&analyzer,&PowerMeter::Analyzer::readingsCleared,this,[this] { power.clear(); emit changed(); });
    connect(&analyzer,&PowerMeter::Analyzer::statusChanged,this,[this](const QString &text) { meterStatus=text; emit changed(); });
    connect(&retry,&QTimer::timeout,this,&PanelClient::connectBox);
    connect(&socket,&QTcpSocket::connected,this,[this] {
        retry.stop(); receiveContinuation.stop(); tick.start(); congestedStops=0;
        decoder.reset(); station=Station(); rxNames={}; resetMeter();
        session.clear(); const quint32 nonce=QRandomGenerator::global()->generate();
        for(int shift=24;shift>=0;shift-=8) session.append(char(nonce>>shift));
        QByteArray frame=QByteArray::fromHex("fefe")+char(CONTROLLER_HELLO)+char(5)+char(CONTROLLER_VERSION)+session+char(0xfd);
        socket.write(frame); connectedAt=now(); connection="Waiting for box status"; emit changed();
    });
    auto offline=[this] {
        tick.stop(); receiveContinuation.stop(); station=Station(); decoder.reset(); resetMeter();
        if(enabled && !retry.isActive()) { retry.start(retryDelay); retryDelay=qMin(retryDelay*2,10000); }
        emit changed();
    };
    connect(&socket,&QTcpSocket::disconnected,this,offline);
    connect(&socket,&HostSocket::connectionError,this,[offline](const QString &) { offline(); });
    connect(&socket,&HostSocket::connectionStatusChanged,this,[this](const QString &s) { connection=s; emit changed(); });
    connect(&socket,&QTcpSocket::readyRead,this,&PanelClient::receive);
    connect(&tick,&QTimer::timeout,this,[this] {
        if(demo) { emit changed(); return; }
        if(socket.state()==QTcpSocket::ConnectedState && !station.fresh(now())) {
            connection=station.received<0 ? "Waiting for panel firmware" : "Box status stale";
            if(station.received<0 && now()-connectedAt>3000) connection="Check TCP port / front-panel firmware";
            power.clear();
            if(now()-(station.received>=0 ? station.received : connectedAt)>10000) socket.closeHost();
        }
        if(enabled) pollAnalyzer();
        emit changed();
    });
}
void PanelClient::start(const PanelSettings &value) {
    stop(); settings=value; layout.load(value.rotatorIni,value.boxIni);
    power.hold=qBound(0,value.hold,10000); power.samples=qBound(1,value.samples,16);
    retryDelay=1000; enabled=!value.host.trimmed().isEmpty(); if(enabled) connectBox();
    emit changed();
}
void PanelClient::stop() {
    enabled=false; demo=false; tick.stop(); retry.stop(); receiveContinuation.stop();
    socket.closeHost(); station=Station(); decoder.reset(); resetMeter();
    emit changed();
}
void PanelClient::connectBox() { if(enabled) socket.openHost(settings.host,settings.port); }
void PanelClient::resetMeter() {
    ++generation; analyzer.stop(); power.clear();
    meterStatus=settings.analyzer.isEmpty() ? "Analyzer not configured" : "Waiting for analyzer";
}
void PanelClient::receive() {
    receiveContinuation.stop();
    if(socket.state()!=QTcpSocket::ConnectedState) return;
    // Drain parser leftovers before reading another chunk. Reading 4096 bytes
    // but handling only 64 short frames could otherwise overflow the decoder
    // during a valid burst. Keep each event-loop slice bounded in both units.
    bool read=false,updated=false;
    QByteArray frame; int budget=64;
    while(budget) {
        if(!decoder.next(frame)) {
            if(read || !socket.bytesAvailable()) break;
            read=true;
            if(!decoder.append(socket.read(4096))) { socket.closeHost(); return; }
            continue;
        }
        --budget;
        const auto cmd=quint8(frame[0]); const auto data=frame.mid(3);
        if(cmd==PANEL_STATUS) {
            const int oldBand=station.band,oldContext=station.context,oldMeter=station.meter;
            const auto time=now();
            const bool wasFresh=station.fresh(time);
            if(!station.decode(data,session,time)) continue;
            if(!wasFresh || oldBand!=station.band || oldContext!=station.context || oldMeter!=station.meter) resetMeter();
            // A successful TCP handshake alone does not establish a working
            // box connection. Back off if the peer keeps accepting and closing.
            retryDelay=1000;
            connection="Connected"; updated=true;
        } else if(cmd==REMOTE_COMMAND_RX_ANT_INFO && data.size()>=1 && data.size()<=25 && quint8(data[0])<12) {
            rxNames[quint8(data[0])]=QString::fromLatin1(data.mid(1)).trimmed();
            updated=true;
        }
    }
    if(socket.bytesAvailable() || !budget) receiveContinuation.start(0);
    if(updated) emit changed();
}
void PanelClient::sendCommand(quint8 cmd,const QByteArray &payload) {
    if(!ready() || payload.size()>36) return;
    const bool stopCommand=cmd==REMOTE_COMMAND_ROTATOR_STOP;
    if((station.flags&16) && !stopCommand) return;
    if(stopCommand && (payload.size()!=1 || quint8(payload[0])>=4)) return;
    // Keep room for one STOP per rotator even when ordinary clicks have
    // filled the socket buffer. Repeated taps must not fill that reserve.
    if(socket.bytesToWrite()<=256) congestedStops=0;
    else {
        if(!stopCommand) return;
        const quint8 target=quint8(1u<<quint8(payload[0]));
        if(congestedStops&target) return;
        congestedStops|=target;
    }
    QByteArray data(1,char(CONTROLLER_VERSION)); data+=session; data+=char(station.context>>8); data+=char(station.context); data+=char(cmd); data+=payload;
    QByteArray frame=QByteArray::fromHex("fefe"); frame+=char(CONTROLLER_ACTION); frame+=char(data.size()); frame+=data; frame+=char(0xfd);
    socket.write(frame); // Only a current click is sent. Never queue actions for a reconnect.
}
void PanelClient::pollAnalyzer() {
    if(ready() && !settings.analyzer.isEmpty()) analyzer.start(settings.analyzer,station.meter,layout.scale[station.band]);
    else analyzer.stop();
}
void PanelClient::setDemo(bool tx) {
    stop(); demo=true; tick.start(); connection="Demo · no connection";
    layout=Layout(); rxNames={};
    station.band=3; station.address=3; station.mask=0x43; station.mode=1; station.rx=7; station.flags=7;
    station.context=1; station.segment=1; station.ptt=tx ? 4 : 0; station.received=now();
    station.bearings[0]={1,8,0,278,8,0}; station.bearings[1]={1,9,0,310,2,0}; station.bearings[2]={2,0,0,1,0,0};
    layout.antennas[3][0].name="3/3el"; layout.antennas[3][0].tower="60m";
    layout.antennas[3][1].name="2/2el"; layout.antennas[3][1].tower="Military";
    auto &array=layout.antennas[3][2]; array.name="4-SQ"; array.directionNames={"SW","NW","NE","SE"}; array.directionAngles={225,315,45,135};
    layout.antennas[3][3].exists=false; layout.knownAntennas[3]=15;
    layout.rxNames[6]="RX 310";
    settings.label="B1"; power.sample(tx ? 1200 : 0,2000,12,now(),now());
    if(tx) { power.peak=1300; power.peakUntil=now()+500; }
    emit changed();
}
