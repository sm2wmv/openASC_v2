// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "commclass.h"
#include "../../../uC/bootloader/gateway_protocol.h"

class BusUpdate : public QObject {
    Q_OBJECT
public:
    explicit BusUpdate(CommClass &connection);
    static QString boardName(quint8 profile);
    static QString firmwareName(quint8 profile);
    static QString validate(const QByteArray &image);
    static QByteArray addresses(const QString &list,int minimum=2);
    static QString addressText(const QByteArray &entries);
    static QString selectionError(const QByteArray &image,const QByteArray &targets,const QByteArray &roster);
    bool start(const QByteArray &image,const QByteArray &targets,const QByteArray &roster,bool isolated=false);
    bool start(const QByteArray &image,quint8 address,const QByteArray &roster,bool isolated=false) {
        return start(image,QByteArray(1,char(address)),roster,isolated);
    }
    bool isActive() const { return !package.isEmpty(); }
signals:
    void progress(int phase,int confirmed,int participants,int pages,int total,bool probing);
    void completed(quint32 installedCrc);
private:
    CommClass &port;
    QTimer poll;
    QByteArray package,request;
    quint32 session=0,groupMask=0;
    quint8 target=0,participants=0;
    void send(quint8 operation,const QByteArray &body={});
    void receive(quint8 command,const QByteArray &payload);
};
