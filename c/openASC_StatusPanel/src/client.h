// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "model.h"
#include "hostsocket.h"
#include "tcpframing.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QJsonObject>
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
    QTimer tick,retry;
    QNetworkAccessManager http;
    QPointer<QNetworkReply> reply;
    QByteArray session;
    bool enabled=false,apiReady=false;
    int retryDelay=1000,apiDelay=1000,generation=0;
    qint64 connectedAt=0,nextApi=0,nextStation=0,cursor=0,anchor=0;
    double serverTime=0;
    QString apiSource;
    void connectBox();
    void receive();
    void resetMeter();
    void pollAnalyzer();
    void stationJson(const QJsonObject &object);
    void recordsJson(const QJsonObject &object,int source,int scale);
};
