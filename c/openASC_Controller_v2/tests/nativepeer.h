// Test-only station simulator. Loopback sockets; never discovers a real box.
#pragma once
#include <QtTest>
#include <QTcpSocket>
#include "mainwindowimpl.h"
#include "../../../uC/panel_protocol.h"
#include "../../../uC/controller_protocol.h"
#include "../../../uC/remote_commands.h"
#include "../../../uC/front_panel/led_control.h"
class NativePeer : public QObject {
public:
    QTcpSocket *socket;
    QByteArray session,input,actions,panel=QByteArray(44,0),details=QByteArray(32,0);
    QMap<int,int> values{{CTRL_BAND_MODE,1},{CTRL_RADIO_PTT,1},{CTRL_AMP_PTT,1},{CTRL_BACKLIGHT,75},{CTRL_METER,0},
        {CTRL_ANT_DISABLED,0},{CTRL_LOCAL_MODE,0},{CTRL_RADIO_POWER,1},{CTRL_BAND_POWER,100},{CTRL_RX_PREAMP,2}};
    int writes=0,reads=0,context=1;
    bool withSubmenus=false,replyWrites=true,replyReads=true,targetsRequested=false;
    QMap<int,int> *sharedValues=nullptr;
    static QByteArray framed(int command,const QByteArray &data) { return QByteArray::fromHex("fefe")+char(command)+char(data.size()>>8)+char(data.size())+data+char(0xfd); }
    static void put(QByteArray &data,int pos,int value) { data[pos]=char(value>>8); data[pos+1]=char(value); }
    explicit NativePeer(QTcpSocket *peer):QObject(peer),socket(peer) {
        panel[0]=1; panel[5]=3; panel[6]=10; panel[7]=char(0x43); panel[9]=1; panel[10]=6; panel[14]=2;
        panel[16]=1; panel[17]=8; put(panel,19,278); panel[23]=1; panel[24]=9; put(panel,26,310);
        panel[30]=2; put(panel,33,1); details[0]=1; details[11]=1; details[12]=6; details[13]=3; details[14]=1;
        const quint32 hz=7085000; for(int i=0;i<4;i++) details[7+i]=char(hz>>(24-8*i));
        put(details,21,(1<<9)|(1<<10)|(1<<15)); details[26]=1;
        connect(peer,&QTcpSocket::readyRead,this,[this] { receive(); });
        if(peer->bytesAvailable()) receive();
    }
    void send() {
        if(session.size()!=4) return;
        panel.replace(1,4,session); details.replace(1,4,session); put(panel,12,context); put(details,5,context);
        socket->write(framed(PANEL_STATUS,panel)+framed(CONTROLLER_STATUS,details)); socket->flush();
    }
    void legacy(const QByteArray &data) {
        if(data.size()<5) return;
        if(panel[5]!=data[3]) ++context;
        panel[5]=data[3]; panel[9]=data[4]; panel[11]=data.size()>=6?data[5]:0;
        panel[10]=char((data.size()<7 || (quint8(data[6])&1)?4:0) | 2 | (BoxClient::word(data,1)&(1<<LED_STATUS_RXANT)?1:0));
        details[23]=data[0]; details[21]=data[1]; details[22]=data[2]; values[CTRL_BAND_MODE]=quint8(data[4]); send();
    }
    void receive() {
        input+=socket->readAll();
        while(input.size()>=5) {
            if(input.left(2)!=QByteArray::fromHex("fefe")) { input.remove(0,1); continue; }
            const int length=quint8(input[3]); if(input.size()<length+5) return;
            const int command=quint8(input[2]); const auto data=input.mid(4,length); input.remove(0,length+5);
            if(command==CONTROLLER_HELLO && data.size()==5) { session=data.mid(1); send(); }
            else if(command==CONTROLLER_ACTION && data.size()>=8 && data.mid(1,4)==session) {
                const auto payload=data.mid(8); actions+=QByteArray::fromHex("fefe")+data[7]+char(payload.size())+payload+char(0xfd);
            } else if((command==CONTROLLER_READ || command==CONTROLLER_WRITE) && data.size()>=12) {
                if(command==CONTROLLER_READ && !replyReads) { ++reads; continue; }
                ++reads; QByteArray reply=data.left(12); int result=CTRL_OK; QByteArray value;
                auto &state=sharedValues ? *sharedValues : values;
                const int item=quint8(data[9]),index=quint8(data[10]),option=quint8(data[11]);
                if(BoxClient::word(data,7)!=context) result=CTRL_STALE;
                else if(command==CONTROLLER_WRITE) {
                    ++writes; if(!replyWrites) continue;
                    if(BoxClient::word(data,12)!=state.value(item)) result=CTRL_CONFLICT;
                    else state[item]=BoxClient::word(data,14);
                }
                if(item==CTRL_INFO) {
                    if(option&CTRL_INFO_ROTATOR_TARGETS) targetsRequested=true;
                    value=QByteArray::fromHex("0a0603010f0601")+"2.2.0-dev";
                }
                else if(item==CTRL_NETWORK) value=QByteArray::fromHex("c0a80182c0a80101ffffff00fb4ffb50");
                else if(item==CTRL_ANTENNA) {
                    const QStringList names{"3/3el","2/2el","4-SQ","3/3el BOP"};
                    value=QByteArray::fromHex("0100000000"); if(withSubmenus && index==2) { value[1]=1; value[2]=4; }
                    value+=names.value(index).toLatin1();
                } else if(item==CTRL_SUB_NAME) value=QStringList{"SW","NW","NE","SE"}.value(option).toLatin1();
                else { value.resize(2); put(value,0,state.value(item)); }
                reply+=char(result); reply+=value; socket->write(framed(CONTROLLER_REPLY,reply));
            }
        }
    }
    static void drain(MainWindowImpl &window) { for(int i=0;i<64 && window.TCPComm->rxQueueSize();i++) window.timerPollRXQueueUpdate(); }
    static void flush(MainWindowImpl &window) { window.timerPollStatusUpdate(); while(window.TCPComm->transmitMsg()) {} }
    bool synchronize(MainWindowImpl &window) {
        QElapsedTimer timeout; timeout.start();
        while(timeout.elapsed()<3000) {
            window.timerPollStatusUpdate(); drain(window); QTest::qWait(10);
            bool known=window.boxClient->ready(); for(const auto &a:window.boxClient->antennas) known&=a.known;
            if(known) { drain(window); actions.clear(); return true; }
        }
        return false;
    }
};
