// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef HOSTSOCKET_H
#define HOSTSOCKET_H
#include <QTcpSocket>
#include <QTimer>

// Qt owns asynchronous DNS, address fallback and cancellation for both clients.
class HostSocket : public QTcpSocket {
    Q_OBJECT
public:
    explicit HostSocket(QObject *parent = nullptr);
    void openHost(const QString &host, unsigned int port);
    void closeHost();
    bool isConnecting() const;
signals:
    void connectionStatusChanged(const QString &message);
    void connectionError(const QString &message);
private:
    void fail(const QString &message);
    QTimer connectTimeout;
    QString host;
    quint16 port = 0;
    bool failed = false;
};
#endif
