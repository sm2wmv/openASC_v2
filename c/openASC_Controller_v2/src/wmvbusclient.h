// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WMVBUSCLIENT_H
#define WMVBUSCLIENT_H
#include <QTcpSocket>
#include <QQueue>
#include <QElapsedTimer>
#include "../../../uC/wmv_bus/protocol.h"
#include "../../../uC/wmv_bus/bus_commands.h"
typedef wmv_message BUS_MESSAGE;
// Passive monitor of the Ethernet WMV gateway; the gateway owns bus arbitration.
class WMVBusClient {
public:
    void initClient(unsigned char addr, QString host, unsigned int port);
    unsigned char getBusAddress() const { return busAddr; }
    void stopProcess();
    void receiveMsg();
    bool isConnected() const { return socket.state() == QAbstractSocket::ConnectedState; }
    int messageInRXQueue() const { return !queue.isEmpty(); }
    BUS_MESSAGE getMessageInRXQueue() { return queue.isEmpty() ? BUS_MESSAGE{} : queue.dequeue(); }
private:
    QTcpSocket socket;
    QQueue<BUS_MESSAGE> queue;
    QByteArray buffer;
    QElapsedTimer partialAge;
    unsigned char busAddr = 0;
};
#endif
