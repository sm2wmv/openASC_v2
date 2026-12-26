// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QElapsedTimer>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>
#include <QUrl>
namespace PowerMeter {
// Reads captured samples only; never sends commands to the WMV bus or radio box.
class Analyzer : public QObject {
    Q_OBJECT
public:
    explicit Analyzer(QObject *parent=nullptr);
    ~Analyzer() override;
    void start(const QUrl &url,int pickup,int fullScale=0);
    void stop();
    bool active() const { return running; }
    QString status() const { return message; }
signals:
    void sampleReceived(int forward,int reflected,int swr,int range,int pickup,qint64 age,int intervalPeak);
    void readingsCleared();
    void statusChanged(const QString &message);
private:
    QNetworkAccessManager http;
    QPointer<QNetworkReply> reply;
    QElapsedTimer clock;
    QTimer tick;
    QUrl base;
    int source=0,scale=0,backoff=1000;
    quint64 generation=0;
    bool running=false,apiReady=false,sampled=false;
    qint64 cursor=0,nextRequest=0,nextStation=0,anchor=0,lastSample=-1;
    double serverTime=0;
    QString captureSource,message="Analyzer not configured";
    void reset();
    void setStatus(const QString &text);
    void poll();
    void stationJson(const QJsonObject &object);
    void recordsJson(const QJsonObject &object);
};
}
