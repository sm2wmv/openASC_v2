// SPDX-License-Identifier: GPL-3.0-or-later
#include "tcpclass.h"
#include "commands.h"

TCPClass::TCPClass(QObject *parent) : QObject(parent), client(new QTcpSocket(this))
{
    client->setReadBufferSize(8192);
    client->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    connectTimeout.setSingleShot(true);
    connect(&connectTimeout, &QTimer::timeout, this, &TCPClass::stopConnection);
    connect(client, &QTcpSocket::connected, this, [this] { connectTimeout.stop(); });
    connect(client, &QTcpSocket::disconnected, this, [this] { connectTimeout.stop(); clearQueues(); });
    connect(client, &QTcpSocket::readyRead, this, &TCPClass::receiveMsg);
}
void TCPClass::clearQueues() { decoder.reset(); txQueue.clear(); rxQueue.clear(); }
void TCPClass::connectToHost(QString address, unsigned int port)
{
    stopConnection();
    if (address.trimmed().isEmpty() || !port || port > 65535) {
        emit protocolError(QStringLiteral("Invalid host or TCP port")); return;
    }
    client->connectToHost(address.trimmed(), quint16(port));
    connectTimeout.start(10000);
}
bool TCPClass::isConnected() const { return client->state() == QAbstractSocket::ConnectedState; }
bool TCPClass::isConnecting() const
{ return client->state() == QAbstractSocket::ConnectingState || client->state() == QAbstractSocket::HostLookupState; }
void TCPClass::stopConnection() { connectTimeout.stop(); client->abort(); clearQueues(); }
unsigned int TCPClass::rxQueueSize() const { return unsigned(rxQueue.size()); }
QByteArray TCPClass::getMessage() { return rxQueue.isEmpty() ? QByteArray() : rxQueue.dequeue(); }
void TCPClass::receiveMsg()
{
    if (!isConnected()) return;
    // At most one bounded chunk per invocation. Leave the GUI event loop responsive.
    if (!decoder.append(client->read(4096))) {
        emit protocolError(QStringLiteral("Receive buffer limit exceeded")); stopConnection(); return;
    }
    QByteArray message;
    while (decoder.next(message)) {
        if (quint8(message[0]) == REMOTE_COMMAND_DISPLAY_DATA) {
            // Stale images have no value; preserve ordered control/status messages.
            for (int i = int(rxQueue.size()) - 1; i >= 0; --i)
                if (quint8(rxQueue[i][0]) == REMOTE_COMMAND_DISPLAY_DATA) rxQueue.removeAt(i);
        }
        if (rxQueue.size() >= 64) {
            emit protocolError(QStringLiteral("Receive queue limit exceeded")); stopConnection(); return;
        }
        rxQueue.enqueue(message);
    }
}
bool TCPClass::transmitMsg()
{
    if (!isConnected() || txQueue.isEmpty() || client->bytesToWrite() >= 16384) return false;
    QByteArray &frame = txQueue.head();
    const qint64 written = client->write(frame);
    if (written < 0) { stopConnection(); return false; }
    if (!written) return false;
    frame.remove(0, int(written));
    if (frame.isEmpty()) txQueue.dequeue();
    return true;
}
void TCPClass::addTXMessage(unsigned char cmd, unsigned char length, QByteArray data)
{
    if (!isConnected()) return;
    if (data.size() != length || length > 44) {
        emit protocolError(QStringLiteral("Invalid command payload length")); return;
    }
    if (txQueue.size() >= 128) {
        emit protocolError(QStringLiteral("Transmit queue limit exceeded")); stopConnection(); return;
    }
    QByteArray frame(2, char(0xfe));
    frame.append(char(cmd)); frame.append(char(length)); frame.append(data); frame.append(char(0xfd));
    txQueue.enqueue(frame);
}
void TCPClass::addTXMessage(unsigned char cmd, unsigned char length, QString data)
{ addTXMessage(cmd, length, data.toLatin1()); }
void TCPClass::addTXMessage(unsigned char cmd, unsigned char data)
{ addTXMessage(cmd, 1, QByteArray(1, char(data))); }
void TCPClass::addTXMessage(unsigned char cmd) { addTXMessage(cmd, 0, QByteArray()); }
