// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "model.h"
#include "hostsocket.h"
#include "tcpframing.h"
#include "../../common/analyzerpower.h"
#include <QTimer>
#include <QUrl>
struct PanelSettings {
    QString host,label,rotatorIni,boxIni;
    int port=64336,hold=500,samples=1;
    QUrl analyzer;
    bool pinned=true;
    QString supportHost,supportLabel,supportRotatorIni;
    int supportPort=64336;
    bool supportEnabled=false,supportPinned=true;
    std::array<int,12> supportAliases=[] { std::array<int,12> a; a.fill(0xe4); return a; }();
};
class PanelClient : public QObject {
    Q_OBJECT
public:
    explicit PanelClient(QObject *parent=nullptr);
    Station station; Power power; Layout layout;
    std::array<QString,12> rxNames{};
    PanelSettings settings;
    QString connection="Disconnected",meterStatus="Analyzer not configured";
    bool demo=false;
    qint64 now() const { return clock.elapsed(); }
    bool ready() const { return !demo && socket.state()==QTcpSocket::ConnectedState && station.fresh(now()); }
    int commandContext() const { return generation; }
    void start(const PanelSettings &value);
    void stop();
    void sendCommand(quint8 command,const QByteArray &payload);
    void setDemo(bool transmitting=false);
signals:
    void changed();
private:
    HostSocket socket;
    TCPFrameDecoder decoder;
    QElapsedTimer clock;
    QTimer tick,retry,receiveContinuation;
    PowerMeter::Analyzer analyzer;
    QByteArray session;
    bool enabled=false;
    quint8 congestedStops=0;
    int retryDelay=1000,generation=0;
    qint64 connectedAt=0;
    void connectBox();
    void receive();
    void resetMeter();
    void pollAnalyzer();
};
