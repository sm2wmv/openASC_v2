// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <QQueue>
#include <QMap>
#include <array>
#include "tcpclass.h"
#include "../../../uC/controller_protocol.h"
struct BoxAntenna {
    QString name;
    QStringList options;
    int flags=0,type=0,count=0,direction=0;
    bool known=false;
};
class BoxClient : public QObject {
    Q_OBJECT
public:
    explicit BoxClient(TCPClass *transport,QObject *parent=nullptr);
    QByteArray panel,details,information,network;
    std::array<BoxAntenna,4> antennas;
    QMap<int,int> values;
    bool ready() const;
    int band() const { return byte(panel,5); }
    int context() const { return word(panel,12); }
    int address() const { return byte(panel,6); }
    bool receiving() const { return ready() && !byte(panel,8); }
    bool busy() const { return !ready() || (byte(panel,10)&16); }
    bool hasSubmenu() const {
        if(busy() || !band()) return false;
        for(const auto &antenna:antennas) if(antenna.known && antenna.count>0) return true;
        return false;
    }
    QString statusText() const;
    QString ampText() const;
    QString frequencyText() const;
    QString heading(int antenna) const;
    void receive(quint8 command,const QByteArray &payload);
    void read(int item,int index=0,int option=0);
    struct Edit { int item,expected,value,index=0; };
    bool write(const QList<Edit> &edits);
    void write(int item,int expected,int value,int index=0);
    void reset();
    static int byte(const QByteArray &data,int pos) { return pos>=0 && pos<data.size() ? quint8(data[pos]) : 0; }
    static int word(const QByteArray &data,int pos) { return (byte(data,pos)<<8)|byte(data,pos+1); }
signals:
    void changed();
    void contextChanged();
    void valueReceived(int item,int value);
    void writeFinished(int item,int result);
    void problem(const QString &message);
private:
    struct Request { int item,index,option,expected,value,attempts=0; bool write=false; };
    TCPClass *transport;
    QByteArray session;
    QElapsedTimer clock;
    QTimer tick;
    qint64 panelTime=-1,detailTime=-1,connectedTime=-1,sentTime=0,nextSend=0;
    bool wasReady=false,pending=false,reloadNeeded=true;
    quint16 requestId=0;
    QQueue<Request> requests;
    Request current{};
    void start();
    void poll();
    void sendNext();
    int availableRequests() const { return 64-int(requests.size())-int(pending); }
    void loadBand();
    void discardQueuedWrites();
    void updateReadiness();
};
