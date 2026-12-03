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
    void passiveBusMonitor() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        WMVBusClient client; client.initClient(14, QStringLiteral("127.0.0.1"), server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        QByteArray stream("noise");
        for (int group=0; group<18; ++group) {
            QByteArray packet = QByteArray::fromHex("fefe01000001650f");
            quint8 checksum=1+1+0x65+15;
            for (int i=0; i<15; ++i) { const quint8 value=quint8(group*15+i); packet.append(char(value)); checksum+=value; }
            packet[4]=char(checksum); packet.append(char(0xfd)); stream+=packet;
        }
        peer->write(stream.left(7)); peer->flush(); QTest::qWait(10); client.receiveMsg();
        QVERIFY(!client.messageInRXQueue());
        peer->write(stream.mid(7)); peer->flush();
        QTRY_VERIFY((client.receiveMsg(),client.messageInRXQueue()));
        for (int group=0;group<18;++group) {
            QVERIFY(client.messageInRXQueue()); const auto message=client.getMessageInRXQueue();
            QCOMPARE(message.length,quint8(15));
            for(int i=0;i<15;++i) QCOMPARE(message.data[i],quint8(group*15+i));
        }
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
};
QTEST_GUILESS_MAIN(TCPTest)
#include "tcp_test.moc"
