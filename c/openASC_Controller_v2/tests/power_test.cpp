#include "nativepeer.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QFontDatabase>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrlQuery>
#include <functional>
#include <memory>
#include "mainwindowimpl.h"
#include "appearance.h"
#include "commands.h"

struct WorkingDirectory {
    QTemporaryDir directory; QString previous=QDir::currentPath();
    WorkingDirectory() { QDir::setCurrent(directory.path()); }
    ~WorkingDirectory() { QDir::setCurrent(previous); }
};
struct AnalyzerServer : QObject {
    QTcpServer server; QElapsedTimer clock; int cursor=40,requests=0; QUrl last;
    std::function<QJsonObject(const QUrl &)> records;
    AnalyzerServer() {
        server.listen(QHostAddress::LocalHost); clock.start();
        connect(&server,&QTcpServer::newConnection,this,[this] {
            auto *peer=server.nextPendingConnection(); auto input=std::make_shared<QByteArray>();
            connect(peer,&QTcpSocket::disconnected,peer,&QObject::deleteLater);
            connect(peer,&QTcpSocket::readyRead,peer,[this,peer,input] {
                *input+=peer->readAll(); if(!input->contains("\r\n\r\n")) return;
                last=QUrl(QString::fromLatin1(input->split(' ').at(1))); ++requests;
                const QJsonObject body=last.path()=="/api/station" ? QJsonObject{{"mode","live"},{"state","live"},{"source","test adapter"},{"total",cursor},{"as_of",time()}} : records(last);
                const auto bytes=QJsonDocument(body).toJson(QJsonDocument::Compact);
                peer->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(bytes.size())+"\r\n\r\n"+bytes);
                peer->disconnectFromHost();
            });
        });
    }
    QUrl url() const { return QUrl(QString("http://127.0.0.1:%1").arg(server.serverPort())); }
    double time() const { return 1000.+clock.elapsed()/1000.; }
    QJsonObject record(int source,int watts,double stamp=-1,int type=3) {
        return {{"id",++cursor},{"source",source},{"command",112},{"status","valid"},{"timestamp",stamp<0 ? time() : stamp},
                {"payload",QJsonArray{type,watts>>8,watts&255,0,14,0,125}}};
    }
    QJsonObject batch(const QJsonArray &values={}) const { return {{"cursor",cursor},{"missed",0},{"records",values}}; }
};
static QByteArray frame(int command,const QByteArray &data) {
    QByteArray result=QByteArray::fromHex("fefe"); result+=char(command); result+=char(data.size()>>8); result+=char(data.size()); result+=data; result+=char(0xfd); return result;
}
static QByteArray bandStatus(int band) { QByteArray data(7,0); data[3]=char(band); data[6]=1; return frame(REMOTE_COMMAND_STATUS,data); }

class PowerTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeuib.ttf");
        ControllerAppearance::applyTheme();
    }
    void peakAndAveraging() {
        PowerMeter::Power p; p.samples=2;
        p.sample(1000,2000,12,100,100,20,125); p.sample(100,2000,12,200,200,2,110);
        QCOMPARE(p.value,100.); QCOMPARE(p.average,550.); QCOMPARE(p.held(300),1000.); QCOMPARE(p.reflected,2.); QCOMPARE(p.swr,110);
        QCOMPARE(p.held(601),100.); QVERIFY(!p.fresh(2200));
        p.sample(500,2000,12,2500,2500); QCOMPARE(p.average,500.); QCOMPARE(p.peak,500.);
        p.sample(999,2000,12,2499,2500); QCOMPARE(p.value,500.);
        p.sample(0,2000,13,2501,2501); QCOMPARE(p.average,0.); QCOMPARE(p.peak,0.);
        p.hold=0; p.sample(1000,2000,13,2502,2502); p.sample(100,2000,13,2503,2503); QCOMPARE(p.held(2503),100.);
        p.sample(100,0,13,2504,2504); QCOMPARE(p.received,qint64(2503));
    }
    void intervalPeak() {
        PowerMeter::Power p; p.samples=2;
        p.sample(100,2000,12,100,100,8,125,1450);
        QCOMPARE(p.held(100),1450.); QCOMPARE(p.value,100.); QCOMPARE(p.average,100.);
        QCOMPARE(p.reflected,8.); QCOMPARE(p.swr,125);
        p.sample(300,2000,12,300,300,6,110,400);
        QCOMPARE(p.average,200.); QCOMPARE(p.held(599),1450.); QCOMPARE(p.held(600),300.);
        p.sample(0,2000,12,700,700,0,0,850); QCOMPARE(p.held(701),850.);
        p.sample(50,2000,13,710,710); QCOMPARE(p.held(710),50.);
        p.hold=0; QCOMPARE(p.held(715),50.);
        p.sample(20,2000,13,720,720,1,125,1450); QCOMPARE(p.held(720),20.);
    }
    void meterWindowAndFreshness() {
        PowerMeterDialog a,b; a.configure(1000,2); a.setContext("40m",12); b.setContext("80m",13);
        a.setTimers(50,50); a.startTimers(); a.show(); b.show();
        a.sample(1300,14,125,2000,12); a.sample(300,14,125,2000,12);
        QTRY_COMPARE(a.findChild<QLabel*>("labelFwdValue")->text(),QString("1,300 W"));
        QCOMPARE(a.reading().average,800.); QVERIFY(!b.reading().valid);
        QCOMPARE(a.findChild<QLabel*>("labelSWRValue")->text(),QString("1.25:1"));
        a.sample(4000,0,100,5000,13); QCOMPARE(a.reading().value,300.);
        QTRY_COMPARE_WITH_TIMEOUT(a.findChild<QLabel*>("labelFwdValue")->text(),QString("300 W"),1500);
        QTRY_COMPARE_WITH_TIMEOUT(a.findChild<QLabel*>("labelFwdValue")->text(),QString::fromUtf8("— W"),2500);
        a.setContext("80m",13,5000); QVERIFY(!a.reading().valid);
        for(auto *label:a.findChildren<QLabel*>()) QVERIFY(label->visibleRegion().contains(label->rect()));
        QVERIFY(a.width()<=420); QVERIFY(a.height()<=250);
        a.sample(6000,65535,65535,5000,13); a.timerUpdateTextUpdate();
        QCOMPARE(a.findChild<QLabel*>("labelSWRValue")->text(),QString("655.35:1")); // No fixed-size sprintf buffer.
        a.stopTimers(); QVERIFY(!a.reading().valid);
    }
    void idlePickupDisplay() {
        PowerMeterDialog meter;
        meter.setContext("40m",12);
        auto *forward=meter.findChild<QLabel*>("labelFwdValue");
        auto *reflected=meter.findChild<QLabel*>("labelRefValue");
        meter.sample(0,0,0,2000,12,1800);
        meter.timerUpdateTextUpdate();
        QCOMPARE(forward->text(),QString("0 W"));
        QTest::qWait(300); // Just past the pickup's two-second idle interval.
        meter.timerUpdateTextUpdate();
        QCOMPARE(forward->text(),QString("0 W"));
        QCOMPARE(reflected->text(),QString("0 W"));
        meter.sample(350,2,110,2000,12);
        meter.timerUpdateTextUpdate();
        QCOMPARE(forward->text(),QString("350 W"));
        meter.setContext("80m",13);
        QCOMPARE(forward->text(),QStringLiteral("— W"));
    }
    void analyzerFilteringAndRecovery() {
        AnalyzerServer api; QVERIFY(api.server.isListening()); int batches=0;
        api.records=[&](const QUrl &url) {
            const QUrlQuery query(url); const int after=query.queryItemValue("after").toInt();
            if(++batches==1) {
                if(query.queryItemValue("source")!="12" || query.queryItemValue("command")!="112" || after!=40) return QJsonObject();
                QJsonArray values{api.record(12,1000)};
                auto extended=api.record(12,100);
                extended["payload"]=QJsonArray{3,0,100,0,14,0,125,5,170}; values.append(extended);
                for(const auto &tail:{QJsonArray{5},QJsonArray{5,256},QJsonArray{5,170,0}}) {
                    auto invalid=api.record(12,6000);
                    auto data=invalid["payload"].toArray();
                    for(const auto &b:tail) data.append(b);
                    invalid["payload"]=data; values.append(invalid);
                }
                values.append(api.record(13,2000)); values.append(api.record(12,3000,api.time()-3));
                values.append(api.record(12,4000,api.time()+2)); values.append(api.record(12,5000,-1,255));
                auto bad=api.record(12,6000); bad["payload"]=QJsonArray{3,0,1.5,0,0,0,100}; values.append(bad);
                return api.batch(values);
            }
            if(after>api.cursor) return QJsonObject();
            return api.batch();
        };
        PowerMeter::Analyzer client; QSignalSpy samples(&client,&PowerMeter::Analyzer::sampleReceived),cleared(&client,&PowerMeter::Analyzer::readingsCleared);
        client.start(api.url(),12); QTRY_COMPARE(samples.count(),2);
        QCOMPARE(samples[0][0].toInt(),1000); QCOMPARE(samples[1][0].toInt(),100);
        QCOMPARE(samples[0][6].toInt(),1000); QCOMPARE(samples[1][6].toInt(),1450);
        QCOMPARE(samples[0][1].toInt(),14); QCOMPARE(samples[0][2].toInt(),125); QCOMPARE(samples[0][3].toInt(),2000);
        QTest::qWait(250); QCOMPARE(samples.count(),2); // Empty HTTP heartbeats do not manufacture samples.
        api.records=[&](const QUrl &) { auto body=api.batch(); body["missed"]=1; return body; };
        const auto before=cleared.count(); QTRY_VERIFY(cleared.count()>before);
        api.records=[&](const QUrl &url) {
            const int source=QUrlQuery(url).queryItemValue("source").toInt(); return api.batch({api.record(source,700,-1,255)});
        };
        samples.clear(); client.start(api.url(),13,3000); QTRY_VERIFY(!samples.empty());
        for(const auto &sample:samples) { QCOMPARE(sample[3].toInt(),3000); QCOMPARE(sample[4].toInt(),13); }
        client.stop(); const int count=samples.count(); QTest::qWait(250); QCOMPARE(samples.count(),count); QVERIFY(!client.active());
    }
    void cancelPendingRequest() {
        QTcpServer stalled; QVERIFY(stalled.listen(QHostAddress::LocalHost));
        const QUrl url(QString("http://127.0.0.1:%1").arg(stalled.serverPort()));
        auto *closing=new PowerMeter::Analyzer;
        closing->start(url,12); QTRY_VERIFY(stalled.hasPendingConnections()); QScopedPointer<QTcpSocket> first(stalled.nextPendingConnection());
        QTRY_VERIFY(first->bytesAvailable()>0); delete closing;
        QTRY_COMPARE(first->state(),QAbstractSocket::UnconnectedState);

        PowerMeter::Analyzer client; client.start(url,12); QTRY_VERIFY(stalled.hasPendingConnections());
        QScopedPointer<QTcpSocket> previous(stalled.nextPendingConnection()); QTRY_VERIFY(previous->bytesAvailable()>0);
        AnalyzerServer next; next.records=[&](const QUrl &) { return next.batch({next.record(13,250)}); };
        QSignalSpy samples(&client,&PowerMeter::Analyzer::sampleReceived);
        client.start(next.url(),13); QTRY_VERIFY(!samples.empty());
        QTRY_COMPARE(previous->state(),QAbstractSocket::UnconnectedState);
        for(const auto &sample:samples) QCOMPARE(sample[4].toInt(),13);
        client.stop();
    }
    void settingsAndBandChanges() {
        WorkingDirectory dir; AnalyzerServer api; QTcpServer box; QVERIFY(box.listen(QHostAddress::LocalHost));
        api.records=[&](const QUrl &url) {
            const int source=QUrlQuery(url).queryItemValue("source").toInt();
            auto record=api.record(source,source==12 ? 800 : 400);
            if(source==12) record["payload"]=QJsonArray{3,3,32,0,14,0,125,5,170};
            return api.batch({record});
        };
        {
            QSettings s("settings.ini",QSettings::IniFormat); s.beginGroup("Settings"); s.setValue("mainWindowPosX",0);
            s.setValue("networkIPAddress","127.0.0.1"); s.setValue("networkPort",box.serverPort());
            s.setValue("powerMeterEnabled",true); s.setValue("PowerMeterSource","analyzer"); s.setValue("PowerMeterAnalyzerUrl",api.url().toString());
            s.setValue("PickupAddr2",12); s.setValue("PickupAddr1",13); s.setValue("PickupType1",6);
        }
        MainWindowImpl w; w.actionConnectTriggered();
        QTRY_VERIFY(box.hasPendingConnections()); QScopedPointer<QTcpSocket> peer(box.nextPendingConnection());
        QTest::qWait(150); QCOMPARE(api.requests,0); // Wait for the box's actual band, not the dropdown.
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(w)); QTRY_VERIFY(w.powerMeterWindow->reading().valid);
        QCOMPARE(w.powerMeterWindow->reading().source,12); QCOMPARE(w.powerMeterWindow->reading().value,800.);
        QCOMPARE(w.powerMeterWindow->reading().average,800.); QCOMPARE(w.powerMeterWindow->reading().peak,1450.);
        w.powerMeterWindow->timerUpdateTextUpdate();
        QCOMPARE(w.powerMeterWindow->findChild<QLabel*>("labelFwdValue")->text(),QString("1,450 W"));
        fake.legacy(bandStatus(2).mid(5,7)); QTRY_COMPARE(w.powerMeterWindow->reading().source,13);
        QCOMPARE(w.powerMeterWindow->reading().value,400.); QCOMPARE(w.powerMeterWindow->reading().scale,5000);
        QCOMPARE(w.powerMeterWindow->reading().peak,400.);
        fake.legacy(bandStatus(0).mid(5,7)); QTRY_VERIFY(!w.powerMeterWindow->reading().valid);
        QTest::qWait(150); const int stopped=api.requests; QTest::qWait(250); QCOMPARE(api.requests,stopped);
        fake.legacy(bandStatus(3).mid(5,7)); QTRY_VERIFY(w.powerMeterWindow->reading().valid);
        w.settingsDialog->findChild<QComboBox*>("comboBoxPowerMeterBand")->setCurrentIndex(2);
        auto *scale=w.settingsDialog->findChild<QComboBox*>("comboBoxPowerMeterScaling");
        scale->setCurrentIndex(scale->findData(9)); w.settingsDialog->saveSettings();
        QTRY_COMPARE(w.powerMeterWindow->reading().scale,100);
        scale->setCurrentIndex(scale->findData(1)); w.settingsDialog->saveSettings();
        QTRY_COMPARE(w.powerMeterWindow->reading().scale,200);
        w.settingsDialog->findChild<QSpinBox*>("powerMeterPeakHold")->setValue(1000);
        w.settingsDialog->findChild<QSpinBox*>("powerMeterAveraging")->setValue(4); w.settingsDialog->saveSettings();
        QTRY_VERIFY(w.powerMeterWindow->reading().valid); QCOMPARE(w.powerMeterWindow->reading().hold,1000); QCOMPARE(w.powerMeterWindow->reading().samples,4);
        w.settingsDialog->findChild<QGroupBox*>("groupBoxPowerMeterNetwork")->setChecked(false); w.settingsDialog->saveSettings();
        QVERIFY(!w.powerMeterWindow->reading().valid);
        w.actionDisconnectTriggered();
        SettingsDialog loaded; QCOMPARE(loaded.getPowerMeterSource(),SettingsDialog::AnalyzerSource); QCOMPARE(loaded.getPowerMeterPeakHold(),1000);
        loaded.findChild<QSpinBox*>("powerMeterPeakHold")->setValue(2000); loaded.reject(); loaded.saveSettings(); QCOMPARE(loaded.getPowerMeterPeakHold(),1000);
    }
    void legacyGatewayStream() {
        WorkingDirectory dir; QTcpServer box,gateway; QVERIFY(box.listen(QHostAddress::LocalHost)); QVERIFY(gateway.listen(QHostAddress::LocalHost));
        {
            QSettings s("settings.ini",QSettings::IniFormat); s.beginGroup("Settings"); s.setValue("mainWindowPosX",0);
            s.setValue("networkIPAddress","127.0.0.1"); s.setValue("networkPort",box.serverPort());
            s.setValue("powerMeterEnabled",true); s.setValue("powerMeterNetworkIPAddress","127.0.0.1"); s.setValue("powerMeterNetworkPort",gateway.serverPort());
            s.setValue("PickupAddr2",12); s.setValue("PickupType2",9); s.setValue("PowerMeterAveraging",2);
        }
        MainWindowImpl w; w.actionConnectTriggered(); QTRY_VERIFY(box.hasPendingConnections()); QScopedPointer<QTcpSocket> boxPeer(box.nextPendingConnection());
        NativePeer fake(boxPeer.data()); QVERIFY(fake.synchronize(w)); QTRY_VERIFY(gateway.hasPendingConnections()); QScopedPointer<QTcpSocket> meterPeer(gateway.nextPendingConnection());
        const auto packet=[](int source,int watts,int peak=-1) {
            QByteArray data=QByteArray::fromHex("fefe00ff00007007030000000e007d"); data[2]=char(source); data[9]=char(watts>>8); data[10]=char(watts);
            if(peak>=0) { data[7]=char(9); data+=char(peak>>8); data+=char(peak); }
            quint8 checksum=0; for(int i=2;i<data.size();++i) if(i!=4) checksum+=quint8(data[i]);
            data[4]=char(checksum); data+=char(0xfd); return data;
        };
        meterPeer->write(packet(13,5000)+packet(12,1000)+packet(12,100,1450));
        QTRY_VERIFY(w.powerMeterWindow->reading().valid);
        QCOMPARE(w.powerMeterWindow->reading().value,100.); QCOMPARE(w.powerMeterWindow->reading().average,550.); QCOMPARE(w.powerMeterWindow->reading().peak,1450.);
        QCOMPARE(w.powerMeterWindow->reading().reflected,14.); QCOMPARE(w.powerMeterWindow->reading().swr,125);
        QCOMPARE(w.powerMeterWindow->reading().scale,100);
        QCOMPARE(meterPeer->bytesAvailable(),qint64(0)); // Passive gateway: no bus commands.
        meterPeer->disconnectFromHost(); QTRY_VERIFY(!w.powerMeterWindow->reading().valid);
        w.actionDisconnectTriggered();
    }
    void legacySettingsRemainLegacy() {
        WorkingDirectory dir;
        { QSettings s("settings.ini",QSettings::IniFormat); s.setValue("Settings/mainWindowPosX",0); s.setValue("Settings/powerMeterEnabled",true); }
        SettingsDialog s; QCOMPARE(s.getPowerMeterSource(),SettingsDialog::LegacyGateway);
        s.show(); s.findChild<QTabWidget*>("tabWidget")->setCurrentIndex(1); QCoreApplication::processEvents();
        QVERIFY(s.findChild<QLineEdit*>("lineEditPowerMeterIP")->isVisible()); QVERIFY(!s.findChild<QLineEdit*>("powerMeterAnalyzerUrl")->isVisible());
        s.findChild<QComboBox*>("powerMeterSource")->setCurrentIndex(0); QCoreApplication::processEvents();
        QVERIFY(!s.findChild<QLineEdit*>("lineEditPowerMeterIP")->isVisible()); QVERIFY(s.findChild<QLineEdit*>("powerMeterAnalyzerUrl")->isVisible());
        s.findChild<QLineEdit*>("powerMeterAnalyzerUrl")->setText("http://localhost:8000"); s.saveSettings();
        QCOMPARE(s.getPowerMeterAnalyzerUrl(),QUrl("http://localhost:8000"));
        s.findChild<QSpinBox*>("spinBoxPowerMeterAddress")->setValue(42); QCOMPARE(s.getPowerMeterPickupAddr(0),0);
        s.reject(); s.saveSettings(); QCOMPARE(s.getPowerMeterPickupAddr(0),0);
    }
    void manualLowPowerScalesPersist() {
        WorkingDirectory dir;
        { QSettings s("settings.ini",QSettings::IniFormat); s.setValue("Settings/mainWindowPosX",0); s.setValue("Settings/PickupType0",1); s.setValue("Settings/PickupType1",6); }
        SettingsDialog s;
        QCOMPARE(s.getPowerMeterFullScale(0),200); QCOMPARE(s.getPowerMeterFullScale(1),5000);
        QCOMPARE(PowerMeter::pickupScale(0),150); // The physical pickup's automatic range is unchanged.
        auto *scales=s.findChild<QComboBox*>("comboBoxPowerMeterScaling"); QVERIFY(scales);
        QCOMPARE(scales->itemText(1),QString("100W")); QCOMPARE(scales->itemText(2),QString("200W"));
        s.findChild<QCheckBox*>("checkBoxPowerMeterAllBands")->setChecked(false);
        scales->setCurrentIndex(scales->findData(9)); s.saveSettings();
        SettingsDialog loaded; QCOMPARE(loaded.getPowerMeterFullScale(0),100); QCOMPARE(loaded.getPowerMeterFullScale(1),5000);
        loaded.findChild<QComboBox*>("comboBoxPowerMeterScaling")->setCurrentIndex(0); loaded.reject();
        QCOMPARE(loaded.getPowerMeterFullScale(0),100);
    }
};
QTEST_MAIN(PowerTest)
#include "power_test.moc"
