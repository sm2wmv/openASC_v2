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
    bool canSendActions() const { return isConnected() && (!nativeRequired || nativeReady); }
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
    void requireNativeControl() { nativeRequired=true; nativeReady=false; }
    void setNativeControl(const QByteArray &session,quint16 context,bool ready);
signals:
    void transportConnected();
    void transportDisconnected();
    void userCommandQueued();
    void shutdownFinished();
    void protocolError(const QString &message);
    void connectionStatusChanged(const QString &message);
    void connectionError(const QString &message);
private:
    void clearQueues();
    HostSocket *client;
    TCPFrameDecoder decoder;
    QTimer receiveContinuation;
    struct PendingFrame {
        QByteArray bytes;
        bool survivesContextChange;
        bool started=false;
    };
    QQueue<PendingFrame> txQueue;
    QQueue<QByteArray> rxQueue;
    bool finishing=false;
    bool nativeRequired=false,nativeReady=false;
    QByteArray nativeSession;
    quint16 nativeContext=0;
};
#endif
