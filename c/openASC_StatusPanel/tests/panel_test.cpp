// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include <QtTest>
#include <QDir>
#include <QFontDatabase>
#include <QTcpServer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSettings>
#include <QTemporaryDir>
#include <memory>
#include "../../../uC/panel_protocol.h"
static QByteArray sampleState(const QByteArray &session,int band=3,int context=1,int meter=12) {
    QByteArray d(PANEL_STATUS_SIZE,0); d[0]=1; d.replace(1,4,session);
    d[5]=char(band); d[6]=3; d[7]=char(0x43); d[9]=1; d[10]=7; d[11]=7;
    d[12]=char(context>>8); d[13]=char(context); d[14]=1; d[15]=char(meter);
    for(int i=0;i<4;++i) d[22+7*i]=char(255);
    return d;
}
static QByteArray framed(const QByteArray &data) { return QByteArray::fromHex("fefec200")+char(data.size())+data+char(0xfd); }
static QJsonObject sampleRecord(int id,int watts,int source,double stamp) {
    return {{"id",id},{"source",source},{"command",112},{"status","valid"},{"timestamp",stamp},
            {"payload",QJsonArray{3,watts>>8,watts&255,0,0,0,100}}};
}
class PanelTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        for(const auto &name:{"segoeui.ttf","segoeuib.ttf"})
            QVERIFY(QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/"+name)>=0);
        QApplication::setFont(QFont("Segoe UI",10));
#endif
    }
    void powerCapture() {
        Power p; p.samples=2; p.hold=500;
        p.sample(1000,2000,12,100,100); p.sample(100,2000,12,110,110);
        QCOMPARE(p.value,100.0); QCOMPARE(p.average,550.0); QCOMPARE(p.held(500),1000.0);
        QCOMPARE(p.held(601),100.0); QVERIFY(!p.fresh(2110));
        p.sample(50,3000,13,2200,2200); QCOMPARE(p.peak,50.0); QCOMPARE(p.average,50.0);
        p.clear(); QVERIFY(!p.fresh(2200));
    }
    void snapshotValidation() {
        QByteArray d(PANEL_STATUS_SIZE,0),session=QByteArray::fromHex("01020304");
        d[0]=1; d.replace(1,4,session); d[5]=3; d[6]=3; d[7]=char(0x43); d[9]=1; d[10]=7; d[11]=7;
        d[16]=1; d[17]=8; d[19]=1; d[20]=22; d[21]=8;
        Station s; QVERIFY(s.decode(d,session,100)); QCOMPARE(s.rxMask(),4); QVERIFY(s.directionFresh(0,200));
        QVERIFY(!s.directionFresh(0,5100)); QVERIFY(!s.decode(d, QByteArray(4,0),300));
        auto bad=d; bad[5]=100; QVERIFY(!s.decode(bad,session,300)); QCOMPARE(s.band,3);
        bad=d; bad[16]=5; QVERIFY(!s.decode(bad,session,300));
        QVERIFY(!s.decode(d.left(43),session,300));
    }
    void iniMapping() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto rot=dir.filePath("rotator.ini"),box=dir.filePath("box.ini");
        { QSettings r(rot,QSettings::IniFormat); r.setValue("40m/Ant/1/Name","3/3el"); r.setValue("40m/Ant/1/RotatorIndex",1); r.setValue("Towers/Rotator1Name","60m");
          r.setValue("40m/Ant/3/VerticalArrayNrDirs",2); r.setValue("40m/Ant/3/VerticalArrayDir2Name","NW"); r.setValue("40m/Ant/3/VerticalArrayDir2Angle",315);
          r.setValue("RXAntennas/RXAnt12Name","North"); r.setValue("RXAntennas/RXAnt12StartDir",330); r.setValue("RXAntennas/RXAnt12StopDir",30); }
        { QSettings b(box,QSettings::IniFormat); b.setValue("Settings/powermeterAddress[9]",42); b.setValue("Settings/PowerMeterFullScale[9]",10000); b.setValue("Settings/PowerMeterRefPowerValue[8]",75); }
        Layout l; l.load(rot,box); QCOMPARE(l.antennas[3][0].name,QString("3/3el")); QCOMPARE(l.antennas[3][0].tower,QString("60m"));
        QCOMPARE(l.antennas[3][2].directionAngles[1],315); QCOMPARE(l.rxNames[11],QString("North")); QCOMPARE(l.meter[10],42); QCOMPARE(l.scale[10],10000);
        QCOMPARE(l.scale[9],0); // A reflected-power protection limit is never a display scale.
    }
    void socketAndAnalyzer() {
        QTcpServer box,analyzer; QVERIFY(box.listen(QHostAddress::LocalHost)); QVERIFY(analyzer.listen(QHostAddress::LocalHost));
        bool delivered=false; int recordQueries=0; QByteArray lastRequest;
        connect(&analyzer,&QTcpServer::newConnection,this,[&] {
            auto *peer=analyzer.nextPendingConnection(); auto incoming=std::make_shared<QByteArray>();
            connect(peer,&QTcpSocket::disconnected,peer,&QObject::deleteLater);
            connect(peer,&QTcpSocket::readyRead,peer,[&,peer,incoming] {
                *incoming+=peer->readAll(); if(!incoming->contains("\r\n\r\n")) return;
                lastRequest=*incoming; QJsonObject body;
                if(incoming->startsWith("GET /api/station")) {
                    body={{"state","live"},{"mode","live"},{"as_of",1000.0},{"total",delivered ? 52 : 50},{"source","test adapter"},
                          {"radios",QJsonArray{QJsonObject{{"address",3},{"band_id",3},{"power_meter","12"},{"power_scale_w",2000}}}}};
                } else {
                    ++recordQueries;
                    QJsonArray records;
                    if(!delivered && incoming->contains("source=12")) { records={sampleRecord(51,1000,12,1000.0),sampleRecord(52,100,12,1000.01)}; delivered=true; }
                    // A late/wrong-source reading must not be assigned to the newly selected pickup.
                    const bool wrongSource=incoming->contains("source=13");
                    if(wrongSource) records={sampleRecord(53,1500,12,1000.5)};
                    body={{"cursor",wrongSource ? 53 : 52},{"missed",0},{"more",false},{"records",records}};
                }
                const auto bytes=QJsonDocument(body).toJson(QJsonDocument::Compact);
                peer->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(bytes.size())+"\r\n\r\n"+bytes);
                peer->disconnectFromHost();
            });
        });
        PanelClient c; PanelSettings cfg; cfg.host="127.0.0.1"; cfg.port=box.serverPort(); cfg.samples=2;
        cfg.analyzer=QUrl(QString("http://127.0.0.1:%1").arg(analyzer.serverPort())); c.start(cfg);
        QTRY_VERIFY(box.hasPendingConnections()); QScopedPointer<QTcpSocket> peer(box.nextPendingConnection());
        QTRY_COMPARE(peer->bytesAvailable(),qint64(10)); const auto subscription=peer->readAll();
        QCOMPARE(subscription.left(5),QByteArray::fromHex("fefec10501")); const auto session=subscription.mid(5,4);
        const auto frame=framed(sampleState(session)); peer->write(frame.left(8)); QTest::qWait(20); QVERIFY(!c.ready());
        peer->write(frame.mid(8)); QTRY_VERIFY(c.ready());
        QTRY_VERIFY(c.power.valid); QCOMPARE(c.power.value,100.0); QCOMPARE(c.power.average,550.0); QCOMPARE(c.power.peak,1000.0);
        QCOMPARE(c.power.source,12); QVERIFY(recordQueries>=1); QVERIFY(lastRequest.contains("command=112"));
        c.power.received=c.now()-2100;
        peer->write(frame); QTest::qWait(150);
        QVERIFY(c.ready()); QVERIFY(!c.power.fresh(c.now())); // Neither HTTP nor box heartbeats renew sample age.
        c.sendCommand(0xb5,QByteArray(1,char(10))); QTRY_COMPARE(peer->bytesAvailable(),qint64(6)); QCOMPARE(peer->readAll(),QByteArray::fromHex("fefeb5010afd"));
        const auto oldContext=c.commandContext(); peer->write(framed(sampleState(session,10,2,13))); QTRY_COMPARE(c.station.band,10);
        QVERIFY(c.commandContext()!=oldContext); QVERIFY(!c.power.valid);
        QTest::qWait(250); QVERIFY(!c.power.valid); // Wrong source / previous-band samples cannot revive the meter.
        c.station.received=c.now()-3000; c.sendCommand(0xb5,QByteArray(1,char(3))); QTest::qWait(25); QCOMPARE(peer->bytesAvailable(),qint64(0));
        c.stop(); QVERIFY(!c.ready()); c.sendCommand(0xb5,QByteArray(1,char(3))); QVERIFY(!c.power.valid);
    }
    void reconnectDoesNotReplayActions() {
        QTcpServer box; QVERIFY(box.listen(QHostAddress::LocalHost)); PanelClient c; PanelSettings cfg;
        cfg.host="127.0.0.1"; cfg.port=box.serverPort(); c.start(cfg);
        QTRY_VERIFY(box.hasPendingConnections()); QScopedPointer<QTcpSocket> first(box.nextPendingConnection());
        QTRY_COMPARE(first->bytesAvailable(),qint64(10)); auto oldSession=first->readAll().mid(5,4);
        first->write(framed(sampleState(oldSession))); QTRY_VERIFY(c.ready());
        const auto oldContext=c.commandContext(); first->disconnectFromHost(); QTRY_VERIFY(!c.ready());
        c.sendCommand(0xb5,QByteArray(1,char(10)));
        QTRY_VERIFY_WITH_TIMEOUT(box.hasPendingConnections(),3000); QScopedPointer<QTcpSocket> second(box.nextPendingConnection());
        QTRY_COMPARE(second->bytesAvailable(),qint64(10)); const auto subscription=second->readAll(); const auto newSession=subscription.mid(5,4);
        QVERIFY(newSession!=oldSession); QVERIFY(c.commandContext()!=oldContext);
        second->write(framed(sampleState(oldSession))); QTest::qWait(50); QVERIFY(!c.ready());
        second->write(framed(sampleState(newSession))); QTRY_VERIFY(c.ready());
        QTest::qWait(50); QCOMPARE(second->bytesAvailable(),qint64(0)); c.stop();
    }
    void preview() {
        PanelClient c; PanelWindow w(&c); c.setDemo(); w.show(); QTest::qWait(100);
        QVERIFY(w.width()>=370); QVERIFY(w.height()>=440);
        const auto dir=QCoreApplication::applicationDirPath()+"/screenshots"+(qEnvironmentVariableIsSet("QT_SCALE_FACTOR") ? "/hidpi" : ""); QDir().mkpath(dir);
        QVERIFY(w.grab().save(dir+"/status-panel-rx.png"));
        c.setDemo(true); QTest::qWait(100); QVERIFY(w.grab().save(dir+"/status-panel-tx.png"));
        c.stop(); w.refresh(); QTest::qWait(50); QVERIFY(w.grab().save(dir+"/status-panel-offline.png"));
    }
};
QTEST_MAIN(PanelTest)
#include "panel_test.moc"
