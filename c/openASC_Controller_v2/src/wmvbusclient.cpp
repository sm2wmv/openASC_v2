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
    if(socket.bytesAvailable() && buffer.size()<int(WMV_PAYLOAD_MAX+9)) {
        buffer+=socket.read(4096);
        partialAge.restart();
    } else if(!partialAge.isValid() && !buffer.isEmpty()) partialAge.start();
    const QByteArray preamble(2, char(0xfe));
    while(queue.size()<64) {
        const auto start = buffer.indexOf(preamble);
        if (start < 0) {
            buffer = !buffer.isEmpty() && quint8(buffer.back()) == 0xfe ? preamble.left(1) : QByteArray();
            return;
        }
        if (start) buffer.remove(0, start);
        if (buffer.size() < 8) return;
        const unsigned length = quint8(buffer[7]);
        if (length > WMV_PAYLOAD_MAX) { buffer.remove(0, 1); continue; }
        if (buffer.size() < int(length + 9)) return;
        quint8 sum = 0;
        for (unsigned i = 2; i < length + 8; ++i) if (i != 4) sum += quint8(buffer[int(i)]);
        if (sum != quint8(buffer[4]) || quint8(buffer[int(length + 8)]) != 0xfd) {
            buffer.remove(0, 1); continue;
        }
        BUS_MESSAGE message{};
        message.from_addr = quint8(buffer[2]); message.to_addr = quint8(buffer[3]); message.checksum = sum;
        message.flags = quint8(buffer[5]); message.cmd = quint8(buffer[6]); message.length = length;
        for (unsigned i = 0; i < length; ++i) message.data[i] = quint8(buffer[int(i + 8)]);
        buffer.remove(0, int(length + 9));
        queue.enqueue(message);
    }
    // The remaining bytes have not been examined. They may be complete
    // packets and must survive a slow consumer beyond the inter-byte timeout.
    partialAge.invalidate();
}
