// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include <QFileInfo>
#include <QScopedValueRollback>

static QString portKey(QString name) {
    name=name.trimmed();
#ifdef Q_OS_WIN
    if(name.startsWith("\\\\.\\")) name.remove(0,4);
    return name.toUpper();
#else
    const auto canonical=QFileInfo(name).canonicalFilePath();
    return canonical.isEmpty() ? name : canonical;
#endif
}
QString BridgeSettings::validate() const {
    if(boxPort.trimmed().isEmpty() || routerPort.trimmed().isEmpty()) return "Select both serial ports.";
    if(portKey(boxPort)==portKey(routerPort)) return "Choose two different serial ports.";
    if(baud!=1200 && baud!=2400 && baud!=4800 && baud!=9600 && baud!=14400 && baud!=19200 && baud!=28800 && baud!=38400 && baud!=57600)
        return "Choose a baud rate supported by the openASC box.";
    if(stopBits!=1 && stopBits!=2) return "Choose one or two stop bits.";
    return {};
}
DuplexPump::DuplexPump(QIODevice *a,QIODevice *b,QObject *parent):QObject(parent),device{a,b} {
    for(int i=0;i<2;++i) {
        connect(device[i],&QIODevice::readyRead,this,[this,i] { transfer(i); });
        connect(device[1-i],&QIODevice::bytesWritten,this,[this,i] { transfer(i); });
    }
}
void DuplexPump::start() { stop(); active=true; transfer(0); transfer(1); }
void DuplexPump::stop() { active=false; for(auto &bytes:pending) bytes.clear(); }
void DuplexPump::transfer(int from) {
    if(!active || pumping) return;
    const QScopedValueRollback<bool> guard(pumping,true);
    auto *source=device[from],*target=device[1-from];
    auto &bytes=pending[from];
    auto fail=[this](const QString &reason) { stop(); emit failed(reason); };
    if(!source->isOpen() || !target->isOpen()) { fail("Serial port closed"); return; }
    // Include Qt's serial write queue in the bound. A stalled destination must
    // never build a backlog of old radio-control commands to replay later.
    const auto room=Limit-bytes.size()-target->bytesToWrite();
    if(room<0 || source->bytesAvailable()>room) { fail("Serial bridge overflow; connection restarted"); return; }
    if(source->bytesAvailable()) {
        const auto data=source->read(room);
        if(data.isEmpty()) { fail("Serial read failed"); return; }
        if(!active) return; // A synchronous serial error may have closed both ports.
        bytes+=data;
        if(capture) emit trafficReceived(from,data);
    }
    while(active && !bytes.isEmpty()) {
        const auto written=target->write(bytes);
        if(!active) return;
        if(written<0) { fail("Serial write failed: "+target->errorString()); return; }
        if(!written) return; // Wait for bytesWritten; never spin on a full port.
        bytes.remove(0,written);
    }
}
SerialBridge::SerialBridge(QObject *parent):QObject(parent),pump(&box,&router,this) {
    retry.setInterval(2000);
    connect(&retry,&QTimer::timeout,this,&SerialBridge::connectPorts);
    connect(&pump,&DuplexPump::failed,this,&SerialBridge::fault);
    connect(&pump,&DuplexPump::trafficReceived,this,&SerialBridge::trafficReceived);
    for(auto *port:{&box,&router}) {
        port->setReadBufferSize(DuplexPump::Limit+1);
        connect(port,&QSerialPort::errorOccurred,this,[this,port](QSerialPort::SerialPortError error) {
            if(error!=QSerialPort::NoError && !opening && !closing && running)
                fault(port->portName()+": "+port->errorString());
        });
    }
}
void SerialBridge::setStatus(const QString &message) {
    if(state!=message) { state=message; emit statusChanged(state); }
}
void SerialBridge::disconnectPorts() {
    const QScopedValueRollback<bool> guard(closing,true);
    pump.stop();
    for(auto *port:{&box,&router}) if(port->isOpen()) {
        port->clear(QSerialPort::AllDirections); port->close();
    }
}
void SerialBridge::pause() {
    running=false; retry.stop(); disconnectPorts(); setStatus("Paused — serial ports are free");
}
void SerialBridge::start(const BridgeSettings &value) {
    pause(); settings=value;
    const auto error=settings.validate();
    if(!error.isEmpty()) { setStatus(error); return; }
    running=true; retry.start(); connectPorts();
}
void SerialBridge::fault(const QString &reason) {
    disconnectPorts();
    setStatus("Waiting to reconnect — "+reason);
}
void SerialBridge::connectPorts() {
    if(!running || opening || (box.isOpen() && router.isOpen())) return;
    const QScopedValueRollback<bool> guard(opening,true);
    disconnectPorts();
    box.setPortName(settings.boxPort.trimmed()); router.setPortName(settings.routerPort.trimmed());
    // Open Router first: don't repeatedly open the USB port while Router is
    // starting. Neither direction forwards DTR/RTS or keys the transmitter.
    for(auto *port:{&router,&box}) {
        if(!port->setBaudRate(settings.baud) || !port->setDataBits(QSerialPort::Data8) ||
           !port->setParity(QSerialPort::NoParity) ||
           !port->setStopBits(settings.stopBits==2 ? QSerialPort::TwoStop : QSerialPort::OneStop) ||
           !port->setFlowControl(QSerialPort::NoFlowControl) || !port->open(QIODevice::ReadWrite)) {
            fault(port->portName()+": "+port->errorString()); return;
        }
        port->setDataTerminalReady(false); port->setRequestToSend(false);
        if(!port->clear(QSerialPort::AllDirections)) { fault(port->portName()+": "+port->errorString()); return; }
    }
    pump.start();
    if(box.isOpen() && router.isOpen())
        setStatus(QString("Connected — %1 ↔ %2 (%3 baud, 8N%4)").arg(box.portName(),router.portName()).arg(settings.baud).arg(settings.stopBits));
}
