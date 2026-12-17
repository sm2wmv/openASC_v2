// SPDX-License-Identifier: GPL-3.0-or-later
#include "tcpclass.h"
#include "commands.h"
#include "../../../uC/controller_protocol.h"

TCPClass::TCPClass(QObject *parent) : QObject(parent), client(new HostSocket(this))
{
    receiveContinuation.setSingleShot(true);
    connect(&receiveContinuation, &QTimer::timeout, this, &TCPClass::receiveMsg);
    connect(client, &HostSocket::connectionStatusChanged, this, &TCPClass::connectionStatusChanged);
    connect(client, &HostSocket::connectionError, this, [this](const QString &message) {
        clearQueues(); emit connectionError(message);
    });
    connect(client, &QTcpSocket::disconnected, this, &TCPClass::clearQueues);
    connect(client,&QTcpSocket::connected,this,&TCPClass::transportConnected);
    connect(client,&QTcpSocket::disconnected,this,&TCPClass::transportDisconnected);
    connect(client,&QTcpSocket::disconnected,this,[this] {
        if(finishing) { finishing=false; emit shutdownFinished(); }
    });
    connect(client, &QTcpSocket::readyRead, this, &TCPClass::receiveMsg);
}
void TCPClass::clearQueues() { receiveContinuation.stop(); decoder.reset(); txQueue.clear(); rxQueue.clear(); nativeReady=false; nativeSession.clear(); }
void TCPClass::setNativeControl(const QByteArray &session,quint16 context,bool ready) {
    if(nativeSession!=session) txQueue.clear();
    else if(nativeContext!=context || !ready) {
        // A release carries the original band context. The box verifies it
        // before stopping the rotator. AUX releases target the held button.
        // Finish a partially written frame to preserve stream boundaries.
        for(int i=txQueue.size()-1;i>=0;--i) {
            const auto &frame=txQueue.at(i);
            if(!frame.started && !frame.survivesContextChange) txQueue.removeAt(i);
        }
    }
    nativeSession=session; nativeContext=context; nativeReady=ready;
}
void TCPClass::connectToHost(QString address, unsigned int port)
{
    stopConnection();
    client->openHost(address, port);
}
bool TCPClass::isConnected() const { return client->state() == QAbstractSocket::ConnectedState; }
bool TCPClass::isConnecting() const
{ return client->isConnecting(); }
void TCPClass::stopConnection() { client->closeHost(); clearQueues(); }
void TCPClass::finishConnection() {
    if(finishing) return;
    if(!isConnected()) { stopConnection(); emit shutdownFinished(); return; }
    finishing=true;
    // Let the final manual-rotation STOP reach the socket before destroying it.
    while(transmitMsg()) {}
    client->disconnectFromHost();
    QTimer::singleShot(500,this,[this] {
        if(!finishing) return;
        finishing=false; stopConnection(); emit shutdownFinished();
    });
}
unsigned int TCPClass::rxQueueSize() const { return unsigned(rxQueue.size()); }
QByteArray TCPClass::getMessage() {
    if(rxQueue.isEmpty()) return {};
    const bool full=rxQueue.size()==64;
    const auto message=rxQueue.dequeue();
    if(full && !receiveContinuation.isActive()) receiveContinuation.start(0);
    return message;
}
void TCPClass::receiveMsg()
{
    receiveContinuation.stop();
    if (!isConnected()) return;
    // Drain existing parser data before reading another bounded chunk. A full
    // consumer queue applies backpressure instead of disconnecting a healthy
    // peer. getMessage() resumes work as soon as the GUI creates room.
    bool read=false;
    int budget=64;
    QByteArray message;
    while(rxQueue.size()<64 && budget) {
        if(!decoder.next(message)) {
            if(read || !client->bytesAvailable()) break;
            read=true;
            if(!decoder.append(client->read(4096))) {
                emit protocolError(QStringLiteral("Receive buffer limit exceeded")); stopConnection(); return;
            }
            continue;
        }
        --budget;
        if (quint8(message[0]) == REMOTE_COMMAND_DISPLAY_DATA) {
            // Stale images have no value; preserve ordered control/status messages.
            for (int i = int(rxQueue.size()) - 1; i >= 0; --i)
                if (quint8(rxQueue[i][0]) == REMOTE_COMMAND_DISPLAY_DATA) rxQueue.removeAt(i);
        }
        rxQueue.enqueue(message);
    }
    // Qt does not emit readyRead again merely because bytes remain unread.
    if(rxQueue.size()<64 && (client->bytesAvailable() || !budget)) receiveContinuation.start(0);
}
bool TCPClass::transmitMsg()
{
    if (!isConnected() || txQueue.isEmpty() || client->bytesToWrite() >= 16384) return false;
    auto &frame = txQueue.head();
    const qint64 written = client->write(frame.bytes);
    if (written < 0) { stopConnection(); return false; }
    if (!written) return false;
    frame.started=true;
    frame.bytes.remove(0, int(written));
    if (frame.bytes.isEmpty()) txQueue.dequeue();
    return true;
}
void TCPClass::addTXMessage(unsigned char cmd, unsigned char length, QByteArray data)
{
    if (!isConnected()) return;
    if (data.size() != length || length > 44) {
        emit protocolError(QStringLiteral("Invalid command payload length")); return;
    }
    const bool nativeProtocol=cmd==CONTROLLER_HELLO || cmd==CONTROLLER_READ || cmd==CONTROLLER_WRITE;
    const bool retain=cmd==REMOTE_COMMAND_ROTATOR_STOP ||
        (cmd==REMOTE_COMMAND_AUX_BUTTON && length==2 && !data[1]);
    if(nativeRequired && !nativeProtocol) {
        if(!nativeReady || nativeSession.size()!=4) return;
        // Terminal traffic is not band-dependent and can use all 44 bytes.
        if(cmd!=REMOTE_COMMAND_TERMINAL_DATA && cmd!=REMOTE_COMMAND_TERMINAL_CONNECT) {
            if(length>36) return;
            QByteArray envelope(1,char(CONTROLLER_VERSION)); envelope+=nativeSession;
            envelope+=char(nativeContext>>8); envelope+=char(nativeContext); envelope+=char(cmd); envelope+=data;
            data=envelope; length=quint8(data.size()); cmd=CONTROLLER_ACTION;
        }
    }
    if (txQueue.size() >= 128) {
        emit protocolError(QStringLiteral("Transmit queue limit exceeded")); stopConnection(); return;
    }
    QByteArray frame(2, char(0xfe));
    frame.append(char(cmd)); frame.append(char(length)); frame.append(data); frame.append(char(0xfd));
    txQueue.enqueue({frame,retain});
    if(cmd!=CONTROLLER_HELLO && cmd!=CONTROLLER_READ) emit userCommandQueued();
}
void TCPClass::addTXMessage(unsigned char cmd, unsigned char length, QString data)
{ addTXMessage(cmd, length, data.toLatin1()); }
void TCPClass::addTXMessage(unsigned char cmd, unsigned char data)
{ addTXMessage(cmd, 1, QByteArray(1, char(data))); }
void TCPClass::addTXMessage(unsigned char cmd) { addTXMessage(cmd, 0, QByteArray()); }
