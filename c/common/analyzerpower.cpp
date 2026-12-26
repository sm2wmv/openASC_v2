// SPDX-License-Identifier: GPL-3.0-or-later
#include "analyzerpower.h"
#include "powermeter.h"
#include "../../uC/powermeter/report.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrlQuery>
#include <cmath>
#include <memory>
namespace PowerMeter {
static bool integer(const QJsonValue &v,qint64 &result) {
    const double n=v.toDouble(-1);
    if(!v.isDouble() || !std::isfinite(n) || n<0 || n>9007199254740991.0 || std::floor(n)!=n) return false;
    result=qint64(n); return true;
}
Analyzer::Analyzer(QObject *parent):QObject(parent),http(this) {
    clock.start(); tick.setInterval(100); connect(&tick,&QTimer::timeout,this,&Analyzer::poll);
}
Analyzer::~Analyzer() {
    // Cancel callbacks before members (including reply/clock/state) are destroyed.
    tick.stop(); ++generation;
    if(reply) { reply->disconnect(this); reply->abort(); }
}
void Analyzer::setStatus(const QString &text) { if(message!=text) { message=text; emit statusChanged(message); } }
void Analyzer::reset() {
    ++generation;
    const auto old=reply; reply.clear(); if(old) old->abort();
    apiReady=false; sampled=false; cursor=nextRequest=nextStation=0; lastSample=-1; backoff=1000;
    captureSource.clear(); emit readingsCleared();
}
void Analyzer::start(const QUrl &url,int pickup,int fullScale) {
    const bool validUrl=url.isValid() && !url.host().isEmpty() && (url.scheme()=="http" || url.scheme()=="https") && url.userInfo().isEmpty();
    const bool wanted=validUrl && pickup>0 && pickup<255 && fullScale>=0 && fullScale<=65535;
    if(base==url && source==pickup && scale==fullScale && wanted==running) return;
    tick.stop(); reset(); base=url; source=pickup; scale=fullScale; running=wanted;
    setStatus(!validUrl ? "Enter the analyzer HTTP or HTTPS address" : !wanted ? "No pickup mapped for this band" : "Waiting for analyzer");
    if(running) { tick.start(); poll(); }
}
void Analyzer::stop() {
    if(!running && !reply && !apiReady) return;
    running=false; tick.stop(); reset(); setStatus("Disconnected");
}
void Analyzer::poll() {
    const qint64 now=clock.elapsed();
    if(!running || reply || now<nextRequest) return;
    const bool stationRequest=!apiReady || now>=nextStation;
    QUrl url=base; url.setPath(stationRequest ? "/api/station" : "/api/records"); url.setQuery(QString()); url.setFragment(QString());
    if(!stationRequest) {
        QUrlQuery q; q.addQueryItem("after",QString::number(cursor)); q.addQueryItem("source",QString::number(source));
        q.addQueryItem("command","112"); q.addQueryItem("status","valid"); q.addQueryItem("limit","256"); url.setQuery(q);
    }
    QNetworkRequest request(url); request.setTransferTimeout(2000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    auto *r=http.get(request); reply=r; r->setReadBufferSize(262144);
    // Qt's transfer timeout measures inactivity. Occasional bytes from a
    // stalled analyzer must not occupy the only request slot indefinitely.
    QTimer::singleShot(2000,r,[r] { if(!r->isFinished()) r->abort(); });
    const quint64 requestGeneration=generation;
    auto body=std::make_shared<QByteArray>();
    connect(r,&QNetworkReply::readyRead,this,[r,body] {
        body->append(r->readAll()); if(body->size()>262144) r->abort();
    });
    connect(r,&QNetworkReply::finished,this,[this,r,body,requestGeneration,stationRequest] {
        if(reply==r) reply.clear();
        r->deleteLater(); if(requestGeneration!=generation) return;
        if(r->isOpen()) body->append(r->readAll());
        QJsonParseError error; const auto document=QJsonDocument::fromJson(*body,&error);
        if(r->error()!=QNetworkReply::NoError || r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200 ||
           body->size()>262144 || error.error!=QJsonParseError::NoError || !document.isObject()) {
            setStatus("Bus analyzer unavailable"); emit readingsCleared(); apiReady=false; sampled=false; lastSample=-1;
            nextRequest=clock.elapsed()+backoff; backoff=qMin(backoff*2,10000); return;
        }
        nextRequest=clock.elapsed()+100; backoff=1000;
        if(stationRequest) stationJson(document.object()); else recordsJson(document.object());
    });
}
void Analyzer::stationJson(const QJsonObject &o) {
    nextStation=clock.elapsed()+1000;
    qint64 total=0;
    const double asOf=o["as_of"].toDouble(-1);
    if(o["mode"].toString()!="live" || o["state"].toString()!="live" || !integer(o["total"],total) ||
       !o["as_of"].isDouble() || !std::isfinite(asOf) || asOf<0) {
        apiReady=false; emit readingsCleared(); sampled=false; lastSample=-1; nextRequest=nextStation;
        setStatus("Analyzer is not capturing live traffic"); return;
    }
    const auto origin=o["source"].toString();
    if(!apiReady || total<cursor || origin!=captureSource) { cursor=total; sampled=false; lastSample=-1; emit readingsCleared(); }
    apiReady=true; captureSource=origin; serverTime=asOf; anchor=clock.elapsed();
    if(!sampled || clock.elapsed()-lastSample>=2000) setStatus("Waiting for pickup samples");
}
void Analyzer::recordsJson(const QJsonObject &o) {
    qint64 next=0;
    if(!o["records"].isArray() || !integer(o["cursor"],next) || next<cursor || o["missed"].toDouble()>0 || o["records"].toArray().size()>256) {
        emit readingsCleared(); sampled=false; lastSample=-1; apiReady=false; nextStation=0; setStatus("Analyzer capture gap"); return;
    }
    const qint64 now=clock.elapsed();
    const double serverNow=serverTime+double(now-anchor)/1000.;
    qint64 previous=cursor;
    for(const auto &value:o["records"].toArray()) {
        const auto r=value.toObject(); const auto data=r["payload"].toArray();
        qint64 id=0; if(!integer(r["id"],id) || id<=previous || id>next) continue;
        previous=id;
        if(r["source"].toDouble(-1)!=source || r["command"].toDouble(-1)!=112 || r["status"].toString()!="valid" ||
           data.size()>METER_REPORT_SIZE || !r["timestamp"].isDouble()) continue;
        uint8_t bytes[METER_REPORT_SIZE];
        int length=0;
        for(const auto &b:data) {
            qint64 byte=0;
            if(!integer(b,byte) || byte>255) break;
            bytes[length++]=uint8_t(byte);
        }
        MeterReport report;
        if(length!=data.size() || !meter_decode_report(bytes,uint8_t(length),&report)) continue;
        const double age=(serverNow-r["timestamp"].toDouble())*1000.;
        const int range=scale ? scale : pickupScale(report.type);
        if(!std::isfinite(age) || age < -500 || age>=2000 || !range) continue;
        const qint64 sampleAge=qMax<qint64>(0,qint64(age));
        if(sampled && now-sampleAge<lastSample) continue;
        lastSample=now-sampleAge; sampled=true;
        emit sampleReceived(report.forward,report.reflected,report.vswr,range,source,sampleAge,report.peak);
    }
    cursor=next;
    setStatus(sampled && now-lastSample<2000 ? QString("Pickup %1 · sampled peak").arg(source) : "Waiting for fresh pickup data");
}
}
