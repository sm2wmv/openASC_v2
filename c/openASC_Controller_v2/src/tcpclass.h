// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TCPCLASS_H
#define TCPCLASS_H
#include <QObject>
#include <QQueue>
#include "hostsocket.h"
#include "tcpframing.h"

class TCPClass : public QObject {
    Q_OBJECT
public:
    explicit TCPClass(QObject *parent = nullptr);
    void connectToHost(QString address, unsigned int port);
    bool isConnected() const;
    bool isConnecting() const;
    QByteArray getMessage();
    unsigned int rxQueueSize() const;
    void addTXMessage(unsigned char cmd, unsigned char length, QByteArray data);
    void addTXMessage(unsigned char cmd, unsigned char length, QString data);
    void addTXMessage(unsigned char cmd, unsigned char data);
    void addTXMessage(unsigned char cmd);
    void stopConnection();
    void finishConnection();
    void receiveMsg();
    bool transmitMsg();
signals:
    void shutdownFinished();
    void protocolError(const QString &message);
    void connectionStatusChanged(const QString &message);
    void connectionError(const QString &message);
private:
    void clearQueues();
    HostSocket *client;
    TCPFrameDecoder decoder;
    QQueue<QByteArray> txQueue, rxQueue;
    bool finishing=false;
};
#endif
