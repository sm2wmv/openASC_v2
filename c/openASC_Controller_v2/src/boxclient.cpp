// SPDX-License-Identifier: GPL-3.0-or-later
#include "boxclient.h"
#include "../../../uC/panel_protocol.h"
#include "../../../uC/band_plan.h"
#include <QRandomGenerator>
static void appendWord(QByteArray &data,int value) { data+=char(value>>8); data+=char(value); }
BoxClient::BoxClient(TCPClass *transport,QObject *parent):QObject(parent),transport(transport) {
    clock.start(); transport->requireNativeControl();
    connect(transport,&TCPClass::transportConnected,this,&BoxClient::start);
    connect(transport,&TCPClass::transportDisconnected,this,&BoxClient::reset);
    connect(&tick,&QTimer::timeout,this,&BoxClient::poll); tick.start(50);
}
void BoxClient::reset() {
    panel.clear(); details.clear(); information.clear(); network.clear(); values.clear(); antennas={};
    panelTime=detailTime=connectedTime=-1; pending=wasReady=false; reloadNeeded=true; requests.clear(); session.clear();
    transport->setNativeControl({},0,false); emit contextChanged(); emit changed();
}
void BoxClient::start() {
    reset(); const auto nonce=QRandomGenerator::global()->generate();
    for(int shift=24;shift>=0;shift-=8) session+=char(nonce>>shift);
    connectedTime=clock.elapsed(); QByteArray data(1,char(CONTROLLER_VERSION)); data+=session;
    transport->addTXMessage(CONTROLLER_HELLO,quint8(data.size()),data);
}
bool BoxClient::ready() const {
    return transport->isConnected() && panelTime>=0 && detailTime>=0 &&
        clock.elapsed()-panelTime<3000 && clock.elapsed()-detailTime<3000 && context()==word(details,5);
}
QString BoxClient::statusText() const {
    if(ready()) return busy() ? tr("Box setup / shutdown in progress") : tr("Connected");
    if(!transport->isConnected()) return tr("Disconnected");
    if(panelTime>=0 || detailTime>=0) return tr("Waiting for current box state");
    return connectedTime>=0 && clock.elapsed()-connectedTime>3000 ? tr("Update front-panel firmware for native control") : tr("Waiting for box status");
}
void BoxClient::loadBand() {
    const bool unconfirmed=pending && current.write;
    requests.clear(); pending=false; antennas={}; values.clear(); information.clear(); network.clear(); reloadNeeded=true;
    emit contextChanged();
    if(unconfirmed) emit problem(tr("No confirmation for pending edits. Check the current settings before applying again."));
}
void BoxClient::updateReadiness() {
    const bool valid=ready();
    // Both halves of a snapshot must be current. A pause can interrupt a write
    // or the initial metadata reads without closing TCP or changing the band.
    if(wasReady && !valid && !reloadNeeded) loadBand();
    // Do not repeatedly flush the transport while waiting for the first pair:
    // its one-shot HELLO may still be queued for transmission.
    const bool usable=valid && !(byte(panel,10)&16);
    if(valid || wasReady) transport->setNativeControl(session,quint16(context()),usable);
    wasReady=valid;
    if(usable && reloadNeeded) {
        reloadNeeded=false; read(CTRL_INFO,0,CTRL_INFO_ROTATOR_TARGETS);
        if(band()) for(int i=0;i<4;i++) read(CTRL_ANTENNA,i);
        emit contextChanged(); // Reload visible editors too; never replay writes.
    }
}
void BoxClient::receive(quint8 command,const QByteArray &data) {
    if(session.size()!=4 || data.size()<5 || byte(data,0)!=CONTROLLER_VERSION || data.mid(1,4)!=session) return;
    if(command==PANEL_STATUS && data.size()==PANEL_STATUS_SIZE && byte(data,5)<=BAND_MAX && byte(data,9)<=1 && byte(data,11)<=12) {
        const bool changedContext=panel.isEmpty() || word(data,12)!=context() || byte(data,5)!=band();
        const bool enteringSetup=!(byte(panel,10)&16) && (byte(data,10)&16);
        panel=data; panelTime=clock.elapsed();
        if(changedContext || enteringSetup) loadBand();
    } else if(command==CONTROLLER_STATUS &&
              (data.size()==CONTROLLER_STATUS_SIZE || data.size()==CONTROLLER_STATUS_WITH_TARGETS)) {
        details=data; detailTime=clock.elapsed();
    } else if(command==CONTROLLER_REPLY && data.size()>=13 && pending && word(data,5)==requestId &&
              word(data,7)==context() && byte(data,9)==current.item && byte(data,10)==current.index && byte(data,11)==current.option) {
        pending=false; const int result=byte(data,12),item=current.item;
        if(result==CTRL_OK) {
            if(item==CTRL_ANTENNA && current.index<4 && data.size()>=18) {
                auto &a=antennas[current.index]; a.flags=byte(data,13); a.type=byte(data,14); a.count=qMin(byte(data,15),8);
                a.direction=word(data,16); a.name=QString::fromLatin1(data.mid(18)).trimmed(); a.known=true;
                a.options=QStringList(); for(int i=0;i<a.count;i++) { a.options.append(QString()); read(CTRL_SUB_NAME,current.index,i); }
            } else if(item==CTRL_SUB_NAME && current.index<4 && current.option<antennas[current.index].options.size())
                antennas[current.index].options[current.option]=QString::fromLatin1(data.mid(13)).trimmed();
            else if(item==CTRL_INFO) information=data.mid(13);
            else if(item==CTRL_NETWORK) network=data.mid(13);
            else if(data.size()==15) { values[item]=word(data,13); emit valueReceived(item,values[item]); }
        }
        if(current.write) {
            // Slots may immediately request fresh values after a failed edit.
            // Drop old queued edits before emitting, preserving those new reads.
            if(result!=CTRL_OK) discardQueuedWrites();
            emit writeFinished(item,result);
            if(result!=CTRL_OK) {
                const QStringList errors{tr("Applied"),tr("Invalid value"),tr("Band changed; reload settings"),tr("Release PTT before applying"),
                    tr("Box is busy"),tr("Changed on the box or another Controller; reload settings"),tr("Not supported by this configuration")};
                emit problem(result<errors.size() ? errors[result] : tr("Box rejected the change"));
            }
        }
        nextSend=clock.elapsed()+40;
    } else return;
    updateReadiness();
    emit changed();
}
void BoxClient::read(int item,int index,int option) {
    if(pending && !current.write && current.item==item && current.index==index && current.option==option) return;
    for(const auto &r:requests) if(!r.write && r.item==item && r.index==index && r.option==option) return;
    if(availableRequests()>0) requests.enqueue({item,index,option,0,0,0,false});
}
void BoxClient::write(int item,int expected,int value,int index) {
    write(QList<Edit>{{item,expected,value,index}});
}
bool BoxClient::write(const QList<Edit> &edits) {
    if(busy()) return false;
    if(edits.size()>availableRequests()) {
        emit problem(tr("Command queue is full. Try again when pending requests finish."));
        return false;
    }
    // Reserve room for the entire Apply and preserve the operator's ordering.
    int i=0;
    while(i<requests.size() && requests[i].write) ++i;
    for(const auto &edit:edits)
        requests.insert(i++,{edit.item,edit.index,0,edit.expected,edit.value,0,true});
    return true;
}
void BoxClient::discardQueuedWrites() {
    // A conflicting edit cancels the rest of that Apply. Keep independent
    // reads, including antenna names needed to enable the main controls.
    for(int i=requests.size()-1;i>=0;--i)
        if(requests.at(i).write) requests.removeAt(i);
}
void BoxClient::sendNext() {
    if(pending || busy() || requests.isEmpty() || clock.elapsed()<nextSend) return;
    current=requests.dequeue(); ++requestId; if(!requestId) ++requestId;
    QByteArray data(1,char(CONTROLLER_VERSION)); data+=session; appendWord(data,requestId); appendWord(data,context());
    data+=char(current.item); data+=char(current.index); data+=char(current.option);
    if(current.write) { appendWord(data,current.expected); appendWord(data,current.value); }
    pending=true; sentTime=clock.elapsed();
    transport->addTXMessage(current.write ? CONTROLLER_WRITE : CONTROLLER_READ,quint8(data.size()),data);
}
void BoxClient::poll() {
    const bool previouslyReady=wasReady;
    updateReadiness();
    if(previouslyReady!=wasReady) emit changed();
    if(pending && clock.elapsed()-sentTime>1500) {
        pending=false;
        if(!current.write && ++current.attempts<3) requests.prepend(current);
        else if(current.write) { discardQueuedWrites(); emit writeFinished(current.item,CTRL_BUSY); emit problem(tr("No confirmation received. Reload settings before trying again.")); }
    }
    sendNext();
    if(connectedTime>=0 && !ready()) emit changed();
}
QString BoxClient::frequencyText() const {
    quint32 hz=0; for(int i=7;i<11;i++) hz=(hz<<8)|quint32(byte(details,i));
    if(!ready()) return {};
    if(!hz) return "--.---.--";
    return QString("%1.%2.%3").arg(hz/1000000).arg((hz/1000)%1000,3,10,QChar('0')).arg((hz/10)%100,2,10,QChar('0'));
}
QString BoxClient::ampText() const {
    if(!ready()) return {};
    if(information.size()<4 || !byte(information,3)) return tr("Amp: Disabled");
    if(!(byte(details,11)&1)) return tr("Amp: Power off");
    const int state=byte(details,12);
    if(state==1) return tr("Amp: Error");
    if(state==2) return tr("Amp: Tuning");
    if(state==4) return tr("Amp: Warmup");
    if(state==5) return tr("Amp: Cooldown");
    return byte(details,11)&2 ? tr("Amp: Operate") : tr("Amp: Standby");
}
QString BoxClient::heading(int index) const {
    if(!ready() || index<0 || index>=4) return {};
    const auto &a=antennas[index];
    if(a.count) { const int pos=byte(details,24+index); return a.options.value(pos); }
    const int p=16+index*7;
    if(byte(panel,p)==1) return byte(panel,p+6)>=50 ? tr("Unknown") : QString::number(word(panel,p+3))+QChar(0xb0);
    return a.known && a.direction<=359 ? QString::number(a.direction)+QChar(0xb0) : QString();
}
