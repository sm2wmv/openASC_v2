// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "configdocument.h"
#include <QObject>

class SettingsReadback : public QObject {
    Q_OBJECT
public:
    explicit SettingsReadback(CommClass &port,QObject *parent=nullptr);
    bool start();
    bool isActive() const { return active; }
    const ConfigDocument &document() const { return result; }
signals:
    void completed();
    void progress(QString text);
private:
    CommClass &port;
    bool active=false;
    ConfigRecords records;
    QList<int> pending;
    QByteArray request,partial;
    ConfigDocument result;
    void receive(quint8 command,const QByteArray &payload);
    void nextChunk();
};
