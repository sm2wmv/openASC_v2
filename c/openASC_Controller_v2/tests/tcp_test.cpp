// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTcpServer>
#include "tcpclass.h"
#include "commands.h"
#include "wmvbusclient.h"

static QByteArray frame(quint8 command, const QByteArray &data)
{
    QByteArray result(2, char(0xfe));
    result.append(char(command)); result.append(char(data.size() >> 8)); result.append(char(data.size()));
    result.append(data); result.append(char(0xfd)); return result;
}
class TCPTest : public QObject {
    Q_OBJECT
private slots:
    void hostnameLookupAndCancellation() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client;
        QSignalSpy progress(&client, &TCPClass::connectionStatusChanged);
        QSignalSpy errors(&client, &TCPClass::connectionError);
        client.connectToHost(QStringLiteral("  localhost  "), server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        QVERIFY(progress.last()[0].toString().contains("Connected to localhost ("));
        auto *timeout = client.findChild<QTimer*>("hostConnectTimeout");
        QVERIFY(timeout); QVERIFY(!timeout->isActive());
        QCOMPARE(errors.count(), 0);
        client.stopConnection();

        // Cancel before asynchronous lookup completes; no delayed connection.
        client.connectToHost(QStringLiteral("localhost"), server.serverPort());
        client.stopConnection(); QTest::qWait(100);
        QVERIFY(!client.isConnected()); QVERIFY(!client.isConnecting());
        QVERIFY(!timeout->isActive()); QCOMPARE(errors.count(), 0);
        while (server.hasPendingConnections()) delete server.nextPendingConnection();

        // Supersede an outstanding lookup with a new endpoint.
        client.connectToHost(QStringLiteral("cancelled.openasc.invalid."), server.serverPort());
        client.connectToHost(QStringLiteral("127.0.0.1"), server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> next(server.nextPendingConnection());
        QTest::qWait(100); QVERIFY(client.isConnected()); QCOMPARE(errors.count(), 0);
    }
    void hostnameFailuresAndTimeout() {
        TCPClass client; QSignalSpy errors(&client, &TCPClass::connectionError);
        QSignalSpy progress(&client, &TCPClass::connectionStatusChanged);
        client.connectToHost(QStringLiteral("not-a-host.openasc.invalid."), 34554);
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 15000);
        QVERIFY(!client.isConnected()); QVERIFY(!client.isConnecting());
        QVERIFY(errors[0][0].toString().contains("resolve"));
        const QString failure = progress.last()[0].toString();
        client.stopConnection(); QCOMPARE(progress.last()[0].toString(), failure);

        client.connectToHost(QStringLiteral("pending.openasc.invalid."), 34554);
        auto *timeout = client.findChild<QTimer*>("hostConnectTimeout");
        QVERIFY(timeout && timeout->isActive());
        QVERIFY(QMetaObject::invokeMethod(timeout, "timeout", Qt::DirectConnection));
        QCOMPARE(errors.count(), 2); QVERIFY(!client.isConnecting());
        QVERIFY(errors[1][0].toString().contains("timed out"));
        QTest::qWait(100); QCOMPARE(errors.count(), 2);

        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        client.connectToHost(QStringLiteral("localhost"), server.serverPort());
        QTRY_VERIFY(client.isConnected()); QVERIFY(!timeout->isActive());
        QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        client.stopConnection();
        for (const auto port : {0u, 65536u}) {
            const auto before = errors.count();
            client.connectToHost(QStringLiteral("localhost"), port);
            QCOMPARE(errors.count(), before + 1); QVERIFY(!client.isConnecting());
        }
        client.connectToHost(QStringLiteral("   "), 34554); QVERIFY(!client.isConnecting());
    }
    void passiveBusMonitor() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        WMVBusClient client; client.initClient(14, QStringLiteral(" localhost "), server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        QByteArray stream("noise");
        for (int group=0; group<240; ++group) {
            QByteArray packet = QByteArray::fromHex("fefe01000001650f");
            quint8 checksum=1+1+0x65+15;
            for (int i=0; i<15; ++i) { const quint8 value=quint8(group*15+i); packet.append(char(value)); checksum+=value; }
            packet[4]=char(checksum); packet.append(char(0xfd)); stream+=packet;
        }
        peer->write(stream.left(7)); peer->flush(); QTest::qWait(10); client.receiveMsg();
        QVERIFY(!client.messageInRXQueue());
        peer->write(stream.mid(7)); peer->flush();
        QTRY_VERIFY((client.receiveMsg(),client.messageInRXQueue()));
        QTest::qWait(1100); // Full queue while the application temporarily stops consuming.
        for (int group=0;group<240;++group) {
            if(!client.messageInRXQueue()) QTRY_VERIFY((client.receiveMsg(),client.messageInRXQueue()));
            QVERIFY(client.messageInRXQueue()); const auto message=client.getMessageInRXQueue();
            QCOMPARE(message.length,quint8(15));
            for(int i=0;i<15;++i) QCOMPARE(message.data[i],quint8(group*15+i));
        }
        QVERIFY(!client.messageInRXQueue());
        const auto v2=QByteArray::fromHex("fefc010000010119a9ccfd");
        auto damaged=v2;
        damaged[7]=char(24);
        peer->write(damaged+v2.left(9)); peer->flush();
        QTest::qWait(10); client.receiveMsg();
        QVERIFY(!client.messageInRXQueue());
        peer->write(v2.right(2)); peer->flush();
        QTRY_VERIFY((client.receiveMsg(),client.messageInRXQueue()));
        const auto sync=client.getMessageInRXQueue();
        QCOMPARE(sync.cmd,quint8(WMV_SYNC));
        QCOMPARE(sync.checksum,quint16(0xcca9));
        QCOMPARE(sync.data[0],quint8(25));
        QVERIFY(!client.messageInRXQueue());
        QCOMPARE(peer->bytesAvailable(),qint64(0)); // Monitoring never injects ACKs onto the bus.
        client.stopProcess(); QVERIFY(!client.isConnected());
    }
    void splitAndCoalescedFrames() {
        QByteArray image;
        for (int i=0;i<1024;++i) image.append(char(i));
        const QByteArray wire=frame(REMOTE_COMMAND_DISPLAY_DATA,image);
        for (int split=0;split<=wire.size();++split) {
            TCPFrameDecoder decoder; QByteArray message;
            QVERIFY(decoder.append(wire.left(split)));
            if (split<wire.size()) QVERIFY(!decoder.next(message));
            QVERIFY(decoder.append(wire.mid(split)));
            QVERIFY(decoder.next(message)); QCOMPARE(message,wire.mid(2,1027));
            QVERIFY(!decoder.next(message));
        }
        TCPFrameDecoder decoder; QByteArray message;
        QVERIFY(decoder.append(QByteArray("noise")+wire+frame(REMOTE_COMMAND_CONNECTED,{})));
        QVERIFY(decoder.next(message)); QCOMPARE(message,wire.mid(2,1027));
        QVERIFY(decoder.next(message)); QCOMPARE(message,frame(REMOTE_COMMAND_CONNECTED,{}).mid(2,3));
        QVERIFY(!decoder.next(message));
        QVERIFY(decoder.append(QByteArray::fromHex("fefe00ffff")+wire));
        QVERIFY(decoder.next(message)); QCOMPARE(message,wire.mid(2,1027));
    }
    void socketAndReconnect() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; QSignalSpy errors(&client,&TCPClass::protocolError);
        client.connectToHost(QStringLiteral("127.0.0.1"),server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        const QByteArray wire=frame(REMOTE_COMMAND_STATUS,QByteArray::fromHex("010203040506"));
        peer->write(wire.left(3)); peer->flush(); QTest::qWait(10); QCOMPARE(client.rxQueueSize(),0u);
        peer->write(wire.mid(3)); peer->flush(); QTRY_COMPARE(client.rxQueueSize(),1u);
        QCOMPARE(client.getMessage(),wire.mid(2,9)); QVERIFY(client.getMessage().isEmpty());
        client.addTXMessage(REMOTE_COMMAND_SET_NEW_BAND,quint8(4)); QVERIFY(client.transmitMsg());
        QTRY_COMPARE(peer->bytesAvailable(),qint64(6));
        QByteArray outgoing=peer->readAll(); QCOMPARE(quint8(outgoing[3]),quint8(1)); QCOMPARE(quint8(outgoing[4]),quint8(4));
        client.addTXMessage(0x10,3,QByteArray("x")); QCOMPARE(errors.count(),1);
        client.addTXMessage(REMOTE_COMMAND_FORCE_RESET); client.stopConnection();
        QVERIFY(!client.isConnected()); QVERIFY(!client.transmitMsg());
        client.connectToHost(QStringLiteral("127.0.0.1"),server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> next(server.nextPendingConnection());
        QVERIFY(!client.transmitMsg()); QCOMPARE(next->bytesAvailable(),qint64(0));
    }
    void boundedBurstAndUnreadTail() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; QSignalSpy errors(&client,&TCPClass::protocolError);
        client.connectToHost(QStringLiteral("127.0.0.1"),server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        QByteArray burst;
        for(int i=0;i<200;++i) burst+=frame(REMOTE_COMMAND_STATUS,QByteArray(20,char(i)));
        peer->write(burst); peer->flush();
        QTRY_COMPARE(client.rxQueueSize(),64u);
        QTest::qWait(50); QVERIFY(client.isConnected()); QCOMPARE(client.rxQueueSize(),64u);
        for(int i=0;i<200;++i) {
            QTRY_VERIFY(client.rxQueueSize()>0);
            QVERIFY(client.rxQueueSize()<=64);
            QCOMPARE(client.getMessage(),frame(REMOTE_COMMAND_STATUS,QByteArray(20,char(i))).mid(2,23));
        }
        // There is no polling timer or subsequent write to wake this client.
        const auto final=frame(REMOTE_COMMAND_CONNECTED,{});
        peer->write(QByteArray(6000,'x')+final); peer->flush();
        QTRY_COMPARE(client.rxQueueSize(),1u);
        QCOMPARE(client.getMessage(),final.mid(2,3));
        QCOMPARE(errors.count(),0); QVERIFY(client.isConnected());

        peer->write(burst); peer->flush(); QTRY_COMPARE(client.rxQueueSize(),64u);
        client.getMessage(); // A continuation is pending when the session ends.
        client.stopConnection(); QTest::qWait(20);
        QCOMPARE(client.rxQueueSize(),0u); QVERIFY(!client.isConnected());
    }
};
QTEST_GUILESS_MAIN(TCPTest)
#include "tcp_test.moc"
