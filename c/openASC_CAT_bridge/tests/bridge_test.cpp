// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QComboBox>
#include <QTemporaryDir>
#include <QSettings>
#include <QFontDatabase>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QAbstractItemModelTester>
#include "bridge.h"
#include "window.h"
#include "traffic.h"

class Port : public QIODevice {
public:
    QByteArray input,output;
    qint64 capacity=4096,queued=0,chunk=4096;
    bool fail=false;
    Port() { open(ReadWrite|Unbuffered); }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return input.size(); }
    qint64 bytesToWrite() const override { return queued; }
    void receive(const QByteArray &bytes) { input+=bytes; emit readyRead(); }
    void drain() { const auto n=queued; queued=0; emit bytesWritten(n); }
protected:
    qint64 readData(char *data,qint64 count) override {
        count=qMin(count,input.size()); memcpy(data,input.constData(),count); input.remove(0,count); return count;
    }
    qint64 writeData(const char *data,qint64 count) override {
        if(fail) return -1;
        count=qMin(count,qMin(chunk,capacity-queued)); output.append(data,count); queued+=count; return count;
    }
};
class BridgeTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        const int font=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        if(font>=0) QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(),9));
#endif
    }
    void duplexPreservesBytes() {
        Port usb,router; DuplexPump pump(&usb,&router); QSignalSpy failure(&pump,&DuplexPump::failed); pump.start();
        const auto binary=QByteArray::fromHex("00fefefd0a0dff801b")+QByteArray("PA02;PA0;");
        usb.receive(binary.left(4)); usb.receive(binary.mid(4)); QCOMPARE(router.output,binary);
        router.receive("PA02;FA003600000;"); QCOMPARE(usb.output,QByteArray("PA02;FA003600000;"));
        QCOMPARE(usb.input.size(),0); QCOMPARE(router.input.size(),0); QCOMPARE(failure.size(),0);
    }
    void partialWritesAndBackpressure() {
        Port usb,router; router.chunk=2; router.capacity=3;
        DuplexPump pump(&usb,&router); pump.start(); usb.receive("PA02;PA0;");
        QCOMPARE(router.output,QByteArray("PA0"));
        router.drain(); QCOMPARE(router.output,QByteArray("PA02;P"));
        router.drain(); QCOMPARE(router.output,QByteArray("PA02;PA0;"));
        // The opposite direction remains independent while one output is full.
        router.receive("PA01;"); QCOMPARE(usb.output,QByteArray("PA01;"));
    }
    void boundedAndNoReplay() {
        Port usb,router; DuplexPump pump(&usb,&router); QSignalSpy failure(&pump,&DuplexPump::failed); pump.start();
        usb.receive(QByteArray(DuplexPump::Limit,'x')); QCOMPARE(router.output.size(),DuplexPump::Limit);
        usb.receive("PA02;"); QCOMPARE(failure.size(),1);
        router.drain(); QCOMPARE(router.output.size(),DuplexPump::Limit);
        // A new connection clears OS input and pending output before starting.
        usb.input.clear(); router.output.clear(); pump.start(); usb.receive("FA;"); QCOMPARE(router.output,QByteArray("FA;"));
    }
    void pauseDropsUnsentCommands() {
        Port usb,router; router.capacity=0;
        DuplexPump pump(&usb,&router); pump.start(); usb.receive("PA02;"); QVERIFY(router.output.isEmpty());
        pump.stop(); router.capacity=4096; router.drain(); QVERIFY(router.output.isEmpty());
        pump.start(); usb.receive("PA0;"); QCOMPARE(router.output,QByteArray("PA0;"));
    }
    void writeFailureStopsBothDirections() {
        Port usb,router; router.fail=true;
        DuplexPump pump(&usb,&router); QSignalSpy failure(&pump,&DuplexPump::failed); pump.start();
        usb.receive("FA;"); QCOMPARE(failure.size(),1);
        router.receive("FA003600000;"); QVERIFY(usb.output.isEmpty());
    }
    void captureDoesNotChangeForwarding() {
        Port usb,router; DuplexPump pump(&usb,&router); QSignalSpy traffic(&pump,&DuplexPump::trafficReceived);
        pump.start(); usb.receive("FT;"); QCOMPARE(router.output,QByteArray("FT;")); QVERIFY(traffic.isEmpty());
        pump.setTrafficCaptureEnabled(true); router.drain();
        const auto raw=QByteArray::fromHex("00fefd0a0dff801b")+QByteArray("IF;\\");
        usb.receive(raw); QCOMPARE(traffic.size(),1); QCOMPARE(traffic[0][0].toInt(),0); QCOMPARE(traffic[0][1].toByteArray(),raw);
        router.receive("FT0;"); QCOMPARE(traffic.size(),2); QCOMPARE(traffic[1][0].toInt(),1);
        QCOMPARE(usb.output,QByteArray("FT0;"));
        router.drain(); QCOMPARE(traffic.size(),2); // Output progress is not another incoming packet.
        pump.setTrafficCaptureEnabled(false); usb.receive("FA;"); QCOMPARE(traffic.size(),2);
        QCOMPARE(router.output,QByteArray("FT;")+raw+"FA;");
        pump.stop(); usb.receive("PC050;"); QCOMPARE(traffic.size(),2);
    }
    void captureWithPartialAndFailedWrites() {
        Port usb,router; router.chunk=2; router.capacity=3;
        DuplexPump pump(&usb,&router); pump.setTrafficCaptureEnabled(true);
        QSignalSpy traffic(&pump,&DuplexPump::trafficReceived); QSignalSpy failures(&pump,&DuplexPump::failed);
        pump.start(); usb.receive("PA02;PA0;"); QCOMPARE(traffic.size(),1);
        router.drain(); router.drain(); QCOMPARE(router.output,QByteArray("PA02;PA0;")); QCOMPARE(traffic.size(),1);
        router.fail=true; usb.receive("FA;"); QCOMPARE(traffic.size(),2); QCOMPARE(failures.size(),1);
        QCOMPARE(traffic[1][1].toByteArray(),QByteArray("FA;")); // Shows the request preceding the write error.
        router.receive("FA003600000;"); QCOMPARE(traffic.size(),2); QVERIFY(usb.output.isEmpty());
    }
    void trafficTextAndBounds() {
        TrafficLog log; QAbstractItemModelTester contract(&log,QAbstractItemModelTester::FailureReportingMode::QtTest);
        const auto raw=QByteArray::fromHex("00fefd0a0d09ff7f")+QByteArray("PA02;\\");
        log.appendTraffic(0,raw); log.appendTraffic(1,"FT0;");
        QCOMPARE(log.rowCount(),2); QCOMPARE(log.byteCount(0),quint64(raw.size())); QCOMPARE(log.byteCount(1),quint64(4));
        QVERIFY(log.lastSeen(0).isValid()); QVERIFY(log.data(log.index(0,1)).toString().startsWith("openASC ->"));
        QCOMPARE(log.data(log.index(0,2)).toString(),QString("\\x00\\xFE\\xFD\\n\\r\\t\\xFF\\x7FPA02;\\\\"));
        QCOMPARE(log.data(log.index(0,3)).toString(),QString::fromLatin1(raw.toHex(' ').toUpper()));
        log.appendStatus("Waiting to reconnect — test port closed");
        const auto exported=log.exportText(); QVERIFY(exported.contains("Radio/Router -> openASC"));
        QVERIFY(exported.contains("HEX: 46 54 30 3B")); QVERIFY(exported.contains("Waiting to reconnect"));
        log.appendTraffic(-1,"bad"); log.appendTraffic(2,"bad"); log.appendTraffic(0,{}); QCOMPARE(log.rowCount(),3);
        log.appendTraffic(0,QByteArray((TrafficLog::MaxRows+2)*TrafficLog::BytesPerRow,'X'));
        QCOMPARE(log.rowCount(),TrafficLog::MaxRows); QCOMPARE(log.discardedRows(),quint64(5));
        log.appendTraffic(1,"last;"); QCOMPARE(log.rowCount(),TrafficLog::MaxRows); QCOMPARE(log.discardedRows(),quint64(6));
        QCOMPARE(log.data(log.index(log.rowCount()-1,2)).toString(),QString("last;"));
        QVERIFY(log.exportText().size()<1024*1024);
        log.clear(); QCOMPARE(log.rowCount(),0); QCOMPARE(log.byteCount(0),quint64(0)); QCOMPARE(log.discardedRows(),quint64(0));
        QVERIFY(!log.lastSeen(1).isValid());
    }
    void trafficWindowCaptureAndPause() {
        SerialBridge bridge; TrafficWindow window(&bridge);
        auto *log=window.findChild<TrafficLog*>(); QVERIFY(log);
        auto *capture=window.findChild<QCheckBox*>("captureTraffic"); QVERIFY(capture);
        auto *hex=window.findChild<QCheckBox*>("showHex"); QVERIFY(hex);
        auto *table=window.findChild<QTableView*>("trafficTable"); QVERIFY(table);
        // Capture follows widget visibility, including when a native test
        // process was launched hidden and has no exposed desktop surface.
        QVERIFY(!bridge.trafficCaptureEnabled()); window.show(); QVERIFY(window.isVisible());
        QVERIFY(bridge.trafficCaptureEnabled()); QVERIFY(!bridge.isRunning());
        bridge.statusChanged("Connected — COM5 ↔ COM17 (38400 baud, 8N1) [example]");
        bridge.trafficReceived(0,"FT;IF;OI;");
        bridge.trafficReceived(1,"FT0;IF001003650000+000000200000;OI001007100000+000000200000;");
        QCOMPARE(log->byteCount(0),quint64(9));
        QVERIFY(window.findChild<QLabel*>("trafficCounters")->text().contains("9 bytes"));
        QVERIFY(table->isColumnHidden(3)); hex->setChecked(true); QVERIFY(!table->isColumnHidden(3)); hex->setChecked(false);
        const auto screenshot=qEnvironmentVariable("OPENASC_TRAFFIC_SCREENSHOT");
        if(!screenshot.isEmpty()) { QTest::qWait(50); QVERIFY(window.grab().save(screenshot)); }
        capture->setChecked(false); const auto count=log->rowCount();
        QVERIFY(!bridge.trafficCaptureEnabled()); bridge.trafficReceived(0,"FA;"); QCOMPARE(log->rowCount(),count);
        window.hide(); window.show(); QVERIFY(!bridge.trafficCaptureEnabled()); // Keep the user's pause selection.
        capture->setChecked(true); QVERIFY(bridge.trafficCaptureEnabled());
        window.hide(); QVERIFY(!bridge.trafficCaptureEnabled()); window.show(); QVERIFY(bridge.trafficCaptureEnabled());
        QTest::mouseClick(window.findChild<QPushButton*>("clearTraffic"),Qt::LeftButton);
        QCOMPARE(log->rowCount(),0); QCOMPARE(log->byteCount(1),quint64(0));
        window.close(); QVERIFY(!bridge.trafficCaptureEnabled()); QVERIFY(!bridge.isRunning());
    }
    void settingsAndMissingPorts() {
        QVERIFY(!BridgeSettings{}.validate().isEmpty());
        QVERIFY((!BridgeSettings{"same","same"}.validate().isEmpty()));
#ifdef Q_OS_WIN
        QVERIFY((!BridgeSettings{"COM5","\\\\.\\com5"}.validate().isEmpty()));
#endif
        QVERIFY((BridgeSettings{"COM5","COM6",38400,2}.validate().isEmpty()));
        QVERIFY(!(BridgeSettings{"COM5","COM6",115200,2}.validate().isEmpty()));
        SerialBridge bridge;
        bridge.start({"openasc-nonexistent-box","openasc-nonexistent-router",38400,1});
        QVERIFY(bridge.isRunning()); QVERIFY(bridge.status().startsWith("Waiting to reconnect"));
        bridge.pause(); QVERIFY(!bridge.isRunning()); QVERIFY(bridge.status().startsWith("Paused"));
    }
    void settingsWindow() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,directory.path());
        SerialBridge bridge; BridgeWindow window(&bridge); window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.findChild<QComboBox*>("boxPort")); QVERIFY(window.findChild<QComboBox*>("routerPort"));
        auto *traffic=window.findChild<QPushButton*>("trafficButton"); QVERIFY(traffic);
        QTest::mouseClick(traffic,Qt::LeftButton); QVERIFY(window.findChild<TrafficWindow*>()->isVisible());
        window.findChild<TrafficWindow*>()->close(); QVERIFY(!bridge.trafficCaptureEnabled());
        const auto capture=qEnvironmentVariable("OPENASC_BRIDGE_SCREENSHOT");
        if(!capture.isEmpty()) QVERIFY(window.grab().save(capture));
        QVERIFY(!bridge.isRunning());
    }
};
QTEST_MAIN(BridgeTest)
#include "bridge_test.moc"
