// SPDX-License-Identifier: GPL-3.0-or-later
#include "client.h"
#include "../../../uC/panel_protocol.h"
#include "../../../uC/remote_commands.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QUrlQuery>
#include <cmath>
#include <memory>
PanelClient::PanelClient(QObject *parent):QObject(parent),socket(this),http(this) {
    clock.start(); tick.setInterval(100); retry.setSingleShot(true);
    connect(&retry,&QTimer::timeout,this,&PanelClient::connectBox);
    connect(&socket,&QTcpSocket::connected,this,[this] {
        retry.stop(); retryDelay=1000; decoder.reset(); station=Station(); rxNames={}; resetMeter();
        session.clear(); const quint32 nonce=QRandomGenerator::global()->generate();
        for(int shift=24;shift>=0;shift-=8) session.append(char(nonce>>shift));
        QByteArray frame=QByteArray::fromHex("fefec10501")+session+char(0xfd);
        socket.write(frame); connectedAt=now(); connection="Waiting for box status"; emit changed();
    });
    auto offline=[this] {
        station=Station(); decoder.reset(); resetMeter();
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
            if(station.received<0 && now()-connectedAt>3000) connection="Check second port / panel firmware";
            power.clear();
            if(now()-(station.received>=0 ? station.received : connectedAt)>10000) socket.closeHost();
        }
        if(enabled) pollAnalyzer();
        emit changed();
    });
    tick.start();
}
void PanelClient::start(const PanelSettings &value) {
    stop(); settings=value; layout.load(value.rotatorIni,value.boxIni);
    power.hold=qBound(0,value.hold,10000); power.samples=qBound(1,value.samples,16);
    enabled=!value.host.trimmed().isEmpty(); if(enabled) connectBox();
    emit changed();
}
void PanelClient::stop() {
    enabled=false; demo=false; retry.stop(); socket.closeHost(); station=Station(); decoder.reset(); resetMeter();
}
void PanelClient::connectBox() { if(enabled) socket.openHost(settings.host,settings.port); }
void PanelClient::resetMeter() {
    ++generation; if(reply) { reply->abort(); reply.clear(); }
    power.clear(); apiReady=false; cursor=0; nextStation=nextApi=0; apiDelay=1000;
    meterStatus=settings.analyzer.isEmpty() ? "Analyzer not configured" : "Waiting for analyzer";
}
void PanelClient::receive() {
    // Both the Qt socket and parser have fixed bounds. Never accumulate an unbounded stream.
    const auto incoming=socket.read(4096);
    if(!decoder.append(incoming)) { socket.closeHost(); return; }
    QByteArray frame; int frames=0;
    while(frames++<64 && decoder.next(frame)) {
        const auto cmd=quint8(frame[0]); const auto data=frame.mid(3);
        if(cmd==PANEL_STATUS) {
            const int oldBand=station.band,oldContext=station.context,oldMeter=station.meter;
            if(!station.decode(data,session,now())) continue;
            if(oldBand!=station.band || oldContext!=station.context || oldMeter!=station.meter) resetMeter();
            connection="Connected"; emit changed();
        } else if(cmd==REMOTE_COMMAND_RX_ANT_INFO && data.size()>=1 && data.size()<=25 && quint8(data[0])<12) {
            rxNames[quint8(data[0])]=QString::fromLatin1(data.mid(1)).trimmed();
        }
    }
    if(socket.bytesAvailable() || frames>64) QTimer::singleShot(0,this,&PanelClient::receive);
}
void PanelClient::sendCommand(quint8 cmd,const QByteArray &payload) {
    if(!ready() || payload.size()>44 || socket.bytesToWrite()>256) return;
    const bool stopCommand=cmd==REMOTE_COMMAND_ROTATOR_STOP;
    if((station.flags&16) && !stopCommand) return;
    QByteArray frame=QByteArray::fromHex("fefe"); frame+=char(cmd); frame+=char(payload.size()); frame+=payload; frame+=char(0xfd);
    socket.write(frame); // Only a current click is sent. Never queue actions for a reconnect.
}
void PanelClient::pollAnalyzer() {
    if(reply || !ready() || settings.analyzer.isEmpty() || now()<nextApi) return;
    const bool stationRequest=!apiReady || now()>=nextStation;
    const int source=station.meter;
    const int scale=layout.scale[station.band];
    if(!stationRequest && !source) { meterStatus="No pickup mapped for this band"; return; }
    QUrl url=settings.analyzer;
    url.setPath(stationRequest ? "/api/station" : "/api/records"); url.setQuery(QString());
    if(!stationRequest) {
        QUrlQuery q; q.addQueryItem("after",QString::number(cursor)); q.addQueryItem("source",QString::number(source));
        q.addQueryItem("command","112"); q.addQueryItem("status","valid"); q.addQueryItem("limit","256"); url.setQuery(q);
    }
    QNetworkRequest request(url); request.setTransferTimeout(2000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    auto *r=http.get(request); reply=r; r->setReadBufferSize(262144);
    const int requestGeneration=generation;
    auto body=std::make_shared<QByteArray>();
    connect(r,&QNetworkReply::readyRead,this,[r,body] {
        body->append(r->readAll()); if(body->size()>262144) r->abort();
    });
    connect(r,&QNetworkReply::finished,this,[this,r,body,requestGeneration,stationRequest,source,scale] {
        if(reply==r) reply.clear();
        r->deleteLater();
        if(requestGeneration!=generation) return;
        body->append(r->readAll()); QJsonParseError error; const auto document=QJsonDocument::fromJson(*body,&error);
        if(r->error()!=QNetworkReply::NoError || r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200 ||
           body->size()>262144 || error.error!=QJsonParseError::NoError || !document.isObject()) {
            meterStatus="Bus analyzer unavailable"; power.clear(); apiReady=false;
            nextApi=now()+apiDelay; apiDelay=qMin(apiDelay*2,10000); return;
        }
        nextApi=now()+100; apiDelay=1000;
        if(stationRequest) stationJson(document.object()); else recordsJson(document.object(),source,scale);
        emit changed();
    });
}
void PanelClient::stationJson(const QJsonObject &o) {
    nextStation=now()+1000;
    if(o["mode"].toString()!="live" || o["state"].toString()!="live" || !o["as_of"].isDouble() || !o["total"].isDouble()) {
        apiReady=false; power.clear(); nextApi=now()+1000; meterStatus="Analyzer is not capturing live traffic"; return;
    }
    const auto total=qint64(o["total"].toDouble()); const auto source=o["source"].toString();
    if(!apiReady || total<cursor || source!=apiSource) { cursor=total; power.clear(); }
    apiReady=true; apiSource=source; serverTime=o["as_of"].toDouble(); anchor=now();
    meterStatus="Waiting for pickup samples";
}
void PanelClient::recordsJson(const QJsonObject &o,int source,int scale) {
    if(!o["records"].isArray() || !o["cursor"].isDouble()) { apiReady=false; power.clear(); return; }
    const auto next=qint64(o["cursor"].toDouble());
    if(next<cursor || o["missed"].toDouble()>0) { power.clear(); apiReady=false; nextStation=0; meterStatus="Analyzer capture gap"; return; }
    static const int ranges[]={150,1000,1500,2000,3000,5000,10000,15000};
    const double serverNow=serverTime+double(now()-anchor)/1000.;
    qint64 previous=cursor;
    for(const auto &value:o["records"].toArray()) {
        const auto r=value.toObject(); const auto data=r["payload"].toArray();
        const auto id=qint64(r["id"].toDouble());
        if(id<=previous || id>next) continue;
        previous=id;
        if(r["source"].toInt()!=source || r["command"].toInt()!=112 || r["status"].toString()!="valid" || data.size()!=7 || !r["timestamp"].isDouble()) continue;
        bool valid=true; for(const auto &b:data) if(!b.isDouble() || b.toInt(-1)<0 || b.toInt()>255 || b.toDouble()!=b.toInt()) valid=false;
        const int type=data[0].toInt(); const double age=(serverNow-r["timestamp"].toDouble())*1000.;
        if(!valid || age < -500 || age>=2000 || (!scale && type>=8)) continue;
        const int watts=(data[1].toInt()<<8)|data[2].toInt();
        power.sample(watts,scale ? scale : ranges[type],source,now()-qMax<qint64>(0,qint64(age)),now());
    }
    cursor=next; meterStatus=power.fresh(now()) ? QString("Pickup %1 · sampled peak").arg(source) : "Waiting for fresh pickup data";
}
void PanelClient::setDemo(bool tx) {
    stop(); demo=true; connection="Demo · no connection";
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
