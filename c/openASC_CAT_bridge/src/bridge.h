// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QIODevice>
#include <QObject>
#include <QSerialPort>
#include <QTimer>
#include <array>

struct BridgeSettings {
    QString boxPort,routerPort;
    int baud=38400,stopBits=1;
    QString validate() const;
};

// Raw bytes only: no CAT commands, line conversions, handshake forwarding,
// command replay or unbounded buffers. Both endpoints belong to this session.
class DuplexPump : public QObject {
    Q_OBJECT
public:
    static constexpr qint64 Limit=4096;
    DuplexPump(QIODevice *a,QIODevice *b,QObject *parent=nullptr);
    void start();
    void stop();
signals:
    void failed(const QString &reason);
private:
    void transfer(int from);
    bool active=false,pumping=false;
    std::array<QIODevice*,2> device;
    std::array<QByteArray,2> pending;
};

class SerialBridge : public QObject {
    Q_OBJECT
public:
    explicit SerialBridge(QObject *parent=nullptr);
    void start(const BridgeSettings &settings);
    void pause();
    bool isRunning() const { return running; }
    QString status() const { return state; }
signals:
    void statusChanged(const QString &status);
private:
    void connectPorts();
    void disconnectPorts();
    void fault(const QString &reason);
    void setStatus(const QString &message);
    BridgeSettings settings;
    QSerialPort box,router;
    DuplexPump pump;
    QTimer retry;
    QString state="Paused — serial ports are free";
    bool running=false,opening=false,closing=false;
};
