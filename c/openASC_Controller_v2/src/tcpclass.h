// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TCPCLASS_H
#define TCPCLASS_H
#include <QObject>
#include <QQueue>
#include <QTcpSocket>
#include <QTimer>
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
    void receiveMsg();
    bool transmitMsg();
signals:
    void protocolError(const QString &message);
private:
    void clearQueues();
    QTcpSocket *client;
    QTimer connectTimeout;
    TCPFrameDecoder decoder;
    QQueue<QByteArray> txQueue, rxQueue;
};
#endif
