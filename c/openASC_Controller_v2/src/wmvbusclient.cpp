// SPDX-License-Identifier: GPL-3.0-or-later
#include "wmvbusclient.h"
WMVBusClient::WMVBusClient(QObject *parent) : QObject(parent), socket(this)
{
    connect(&socket, &HostSocket::connectionStatusChanged, this, &WMVBusClient::connectionStatusChanged);
    connect(&socket, &HostSocket::connectionError, this, [this](const QString &message) {
        clearQueues(); emit connectionError(message);
    });
    connect(&socket, &QTcpSocket::disconnected, this, &WMVBusClient::clearQueues);
}
void WMVBusClient::clearQueues() { buffer.clear(); queue.clear(); partialAge.invalidate(); }
void WMVBusClient::stopProcess() { socket.closeHost(); clearQueues(); }
void WMVBusClient::initClient(unsigned char address, QString host, unsigned int port)
{
    stopProcess(); busAddr = address;
    socket.openHost(host, port);
}
void WMVBusClient::receiveMsg()
{
    if (!isConnected() || queue.size() >= 64) return;
    if (partialAge.isValid() && partialAge.elapsed() > 1000) buffer.clear();
    // One 4 KiB input chunk per poll. Parsed packets wait in the 64-slot
    // queue and the next poll resumes at the first unread packet.
    if(socket.bytesAvailable() && buffer.size()<WMV_FRAME_MAX) {
        buffer+=socket.read(4096);
        partialAge.restart();
    } else if(!partialAge.isValid() && !buffer.isEmpty()) partialAge.start();
    // This monitor is passive. Accept captures from either generation of
    // Ethernet bridge without ever transmitting an ACK or a bus command.
    while(queue.size()<64) {
        const auto start=buffer.indexOf(char(0xfe));
        if(start<0) { buffer.clear(); return; }
        if(start) buffer.remove(0,start);
        if(buffer.size()<2) return;
        const bool v2=quint8(buffer[1])==0xfc;
        if(!v2 && quint8(buffer[1])!=0xfe) { buffer.remove(0,1); continue; }
        const int offset=v2 ? 7 : 8;
        if(buffer.size()<offset) return;
        const int length=quint8(buffer[offset-1]);
        if(length>WMV_PAYLOAD_MAX) { buffer.remove(0,1); continue; }
        const int size=length+(v2 ? 10 : 9);
        if(buffer.size()<size) return;
        if(quint8(buffer[size-1])!=0xfd) { buffer.remove(0,1); continue; }
        quint16 sum=0;
        if(v2) {
            sum=0xffff;
            for(int i=2;i<size-3;++i) sum=wmv_crc_byte(sum,quint8(buffer[i]));
            if(sum!=(quint8(buffer[size-3])|(quint16(quint8(buffer[size-2]))<<8))) {
                buffer.remove(0,size); continue;
            }
        } else {
            for(int i=2;i<size-1;++i) if(i!=4) sum=quint8(sum+quint8(buffer[i]));
            if(sum!=quint8(buffer[4])) { buffer.remove(0,1); continue; }
        }
        BUS_MESSAGE message{};
        message.from_addr=quint8(buffer[2]); message.to_addr=quint8(buffer[3]); message.checksum=sum;
        message.flags=quint8(buffer[offset-3]); message.cmd=quint8(buffer[offset-2]); message.length=length;
        for(int i=0;i<length;++i) message.data[i]=quint8(buffer[offset+i]);
        buffer.remove(0,size);
        queue.enqueue(message);
    }
    // The remaining bytes have not been examined. They may be complete
    // packets and must survive a slow consumer beyond the inter-byte timeout.
    partialAge.invalidate();
}
