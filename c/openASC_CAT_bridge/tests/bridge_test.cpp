// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QComboBox>
#include <QTemporaryDir>
#include <QSettings>
#include <QFontDatabase>
#include "bridge.h"
#include "window.h"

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
        const auto capture=qEnvironmentVariable("OPENASC_BRIDGE_SCREENSHOT");
        if(!capture.isEmpty()) QVERIFY(window.grab().save(capture));
        QVERIFY(!bridge.isRunning());
    }
};
QTEST_MAIN(BridgeTest)
#include "bridge_test.moc"
