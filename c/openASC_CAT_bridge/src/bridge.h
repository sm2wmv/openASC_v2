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
    void setTrafficCaptureEnabled(bool enabled) { capture=enabled; }
    bool trafficCaptureEnabled() const { return capture; }
signals:
    void failed(const QString &reason);
    // Bytes received from endpoint 0 (openASC) or 1 (radio/Router), not a
    // claim that the destination has physically transmitted them yet.
    void trafficReceived(int from,const QByteArray &bytes);
private:
    void transfer(int from);
    bool active=false,pumping=false,capture=false;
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
    void setTrafficCaptureEnabled(bool enabled) { pump.setTrafficCaptureEnabled(enabled); }
    bool trafficCaptureEnabled() const { return pump.trafficCaptureEnabled(); }
signals:
    void statusChanged(const QString &status);
    void trafficReceived(int from,const QByteArray &bytes);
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
