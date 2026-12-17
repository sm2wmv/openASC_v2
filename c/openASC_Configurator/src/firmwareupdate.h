// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef OPENASC_FIRMWARE_UPDATE_H
#define OPENASC_FIRMWARE_UPDATE_H
#include "commclass.h"
#include "../../../uC/bootloader/protocol.h"

class FirmwareUpdate : public QObject {
    Q_OBJECT
public:
    explicit FirmwareUpdate(CommClass &connection);
    static QString validate(const QByteArray &image,quint8 target);
    bool start(const QByteArray &image,quint8 target);
    bool isActive() const { return !package.isEmpty(); }
signals:
    void progress(QString phase,int bytes,int total);
    void completed();
private:
    CommClass &port;
    QByteArray package,request;
    quint32 offset=0;
    void send(quint8 operation);
    void receive(quint8 command,const QByteArray &payload);
};
#endif
