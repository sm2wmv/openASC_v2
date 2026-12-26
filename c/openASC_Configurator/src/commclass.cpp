// SPDX-License-Identifier: GPL-2.0-or-later
#include "commclass.h"
#include "../../../uC/config_readback.h"
#include "../../../uC/bootloader/wake.h"
#include "../../../uC/bootloader/scan_protocol.h"

CommClass::CommClass(QIODevice *transport,QObject *parent) : QObject(parent), device(transport ? transport : &port) {
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    connect(&timeout,&QTimer::timeout,this,[this] {
        if(waking) {
            fail(tr("Setup was not confirmed. Check USB1 DTR wiring, release PTT and stop CAT software. You can also hold Rotate + Sub for three seconds."));
            return;
        }
        if(!queue.isEmpty() && quint8(queue.head()[2])==SCAN_COMMAND) {
            fail(tr("No reply to the bus scan. Check the WMV2 panel firmware and enter setup from a running box."));
            return;
        }
        if(!queue.isEmpty() && quint8(queue.head()[2])==GW_COMMAND) {
            fail(tr("No reply from the bus gateway. Keep the station off air. Check live setup, reconnect and repeat with the same image, targets and station list."));
            return;
        }
        if(!queue.isEmpty() && quint8(queue.head()[2])==FW_COMMAND) {
            fail(tr("No verified bootloader reply. Check setup mode, PTT, the USB port and the one-time ISP installation. Reconnect and repeat the complete update."));
            return;
        }
        fail(tr("No reply from the box. Check the cable and configuration mode. Read settings requires firmware with readback support."));
    });
    connect(device,&QIODevice::readyRead,this,&CommClass::receive);
    connect(&port,&QSerialPort::errorOccurred,this,[this](QSerialPort::SerialPortError code) {
        if(port.isOpen() && code!=QSerialPort::NoError && code!=QSerialPort::TimeoutError)
            fail(port.errorString());
    });
}
CommClass::~CommClass() { disconnect(); closePort(); }
int CommClass::openPort(const QString &name) {
    closePort();
    port.setPortName(name.trimmed());
    port.setBaudRate(QSerialPort::Baud115200);
    port.setDataBits(QSerialPort::Data8);
    port.setParity(QSerialPort::NoParity);
    port.setStopBits(QSerialPort::OneStop);
    port.setFlowControl(QSerialPort::NoFlowControl);
    port.setReadBufferSize(4096);
    if(!port.open(QIODevice::ReadWrite)) { error=port.errorString(); return 1; }
    port.clear(); error.clear(); emit stateChanged(); return 0;
}
int CommClass::closePort() {
    ++generation;
    timeout.stop(); waking=waiting=notifying=false; queue.clear(); received.clear();
    completed=total=0;
    if(device && device->isOpen()) device->close();
    emit stateChanged(); return 0;
}
bool CommClass::isOpen() const { return device && device->isOpen(); }
void CommClass::requestSetup() {
    if(isBusy() || !port.isOpen()) return;
    waking=true; received.clear(); timeout.start(20000);
    const unsigned epoch=generation;
    emit stateChanged();
    // Establish the starting level regardless of the driver default. Let
    // any transition from opening the port expire before the first edge.
    if(epoch!=generation) return;
    if(!port.setDataTerminalReady(false)) {
        if(epoch==generation) fail(tr("This port cannot drive DTR. Hold Rotate + Sub to enter setup."));
        return;
    }
    QTimer::singleShot(700,this,[this,epoch] { pulseDtr(epoch,0); });
}
void CommClass::pulseDtr(unsigned epoch,int index) {
    if(epoch!=generation || !waking) return;
    if(!port.setDataTerminalReady(!(index&1))) {
        if(epoch==generation) fail(tr("This port cannot drive DTR. Hold Rotate + Sub to enter setup."));
        return;
    }
    if(index<FW_WAKE_INTERVALS)
        QTimer::singleShot(fw_wake_ms(index),Qt::PreciseTimer,this,[this,epoch,index] { pulseDtr(epoch,index+1); });
}
void CommClass::fail(const QString &message) {
    error=message; closePort(); emit failed(message);
}
void CommClass::cancel() {
    fail(!queue.isEmpty() && quint8(queue.head()[2])==FW_COMMAND ?
         tr("Firmware transfer cancelled. Keep power connected. Reconnect and repeat the complete update for this board.") :
         tr("Transfer cancelled. Reconnect before starting another transfer."));
}
void CommClass::addTXMessage(unsigned char cmd,unsigned char length,const unsigned char *data) {
    if(length>50 || (length && !data) || queue.size()>=4096) {
        fail(tr("Invalid or oversized configuration command.")); return;
    }
    const bool startTransfer=!isBusy();
    if(startTransfer) completed=total=0;
    QByteArray frame; frame.append(char(0xfe)); frame.append(char(0xfe));
    frame.append(char(cmd)); frame.append(char(length));
    if(length) frame.append(reinterpret_cast<const char*>(data),length);
    frame.append(char(0xfd)); queue.enqueue(frame); ++total;
    if(startTransfer) {
        // A complete upload enqueues all frames in this turn. Notify once
        // after construction so cancellation can drop the whole transfer.
        const unsigned epoch=generation;
        QTimer::singleShot(0,this,[this,epoch] {
            if(epoch!=generation) return;
            emit stateChanged();
            if(epoch==generation) pump();
        });
    }
}
void CommClass::addTXMessage(unsigned char cmd,unsigned char value) { addTXMessage(cmd,1,&value); }
void CommClass::pump() {
    if(waiting || notifying || queue.isEmpty() || !isOpen()) return;
    const QByteArray frame=queue.head();
    waiting=true;
    timeout.start(quint8(frame[2])==FW_COMMAND && frame.size()>10 && quint8(frame[10])==FW_HELLO ? 20000 : 5000);
    const unsigned epoch=generation;
    if(device->write(frame)!=frame.size() && epoch==generation) fail(tr("Could not send the complete command to the serial port."));
}
void CommClass::receive() {
    // A previous fragment may have closed the port on a bad reply.
    if(!isOpen()) return;
    received+=device->readAll();
    if(waking) {
        // Ignore CAT traffic until the panel confirms the switch to 115200.
        QByteArray ready=QByteArray::fromHex("fefe");
        ready.append(char(FW_WAKE_COMMAND)).append(char(5)).append(FW_WAKE_DATA,5).append(char(0xfd));
        if(!received.contains(ready)) { received=received.right(ready.size()-1); return; }
        received.clear(); timeout.stop(); waking=false;
        emit stateChanged(); emit setupReady(); return;
    }
    if(!waiting || queue.isEmpty()) { received.clear(); return; }
    if(received.size()>4096) { fail(tr("Serial receive buffer overflow.")); return; }
    while(!received.isEmpty()) {
        const int start=received.indexOf(QByteArray::fromHex("fefe"));
        if(start<0) { received=received.endsWith(char(0xfe)) ? QByteArray(1,char(0xfe)) : QByteArray(); return; }
        if(start) received.remove(0,start);
        if(received.size()<4) return;
        const quint8 command=quint8(received[2]), length=quint8(received[3]);
        if(length>50) { fail(tr("Invalid serial reply length.")); return; }
        if(received.size()<length+5) return;
        if(quint8(received[length+4])!=0xfd) { fail(tr("Damaged serial reply.")); return; }
        const QByteArray payload=received.mid(4,length);
        // Only one request is on the wire. Even a partial header following its
        // reply belongs to unsolicited input and must not cross into the next
        // request, where its delayed suffix could be mistaken for a fresh ACK.
        received.clear();
        const quint8 request=quint8(queue.head()[2]);
        const bool layoutCheck=request==CONFIG_READ_INFO && queue.size()>1 && quint8(queue.at(1)[2])==CTRL_CREATE_EEPROM_TABLE;
        if(command==COMPUTER_COMM_NACK) {
            if(request==SCAN_COMMAND) {
                fail(tr("This panel rejected the scan. Use the WMV2 gateway firmware and live setup mode."));
                return;
            }
            if(request==GW_COMMAND) {
                fail(tr("The panel rejected the bus update. Install the gateway front-panel firmware and enter setup from normal operation.")); return;
            }
            if(request==FW_COMMAND) {
                fail(tr("The box rejected the firmware request. Check that the matching bootloaders and applications were installed by ISP.")); return;
            }
            if(layoutCheck) {
                fail(tr("This front panel does not support the required settings format (including SK3W buttons and segment AMP TUNE). Update its firmware to a version with this settings format before sending settings. No settings have been written.")); return;
            }
            if(request==CTRL_SET_DEVICE_SETTINGS && queue.head().size()>=7 && quint8(queue.head()[4])==CTRL_SET_TXRX_POLICY) {
                fail(tr("The box rejected the TX/RX enable / SK3W buttons options. Update the front-panel firmware, then reconnect and retry. Station records have not been sent.")); return;
            }
            if(request==CTRL_SET_DEVICE_SETTINGS && queue.head().size()>=6 && quint8(queue.head()[4])==CTRL_SET_POWERMETER_SCALES) {
                fail(tr("The box rejected per-band power-meter scales. Update the front-panel firmware to 2.0.3 or later, then reconnect and retry. Station records have not been sent.")); return;
            }
            if(request==CTRL_SET_RADIO_SETTINGS && queue.head().size()==7 && quint8(queue.head()[4])==CTRL_SET_RADIO_POLL_POLICY) {
                fail(tr("The box rejected the radio TX polling option. Update the front-panel firmware to a version with this option, then reconnect and retry. Station records have not been sent.")); return;
            }
            if(request==CTRL_SET_RADIO_SETTINGS && queue.head().size()==8 && quint8(queue.head()[4])==CTRL_SET_CAT_OPTIONS) {
                fail(tr("The box rejected the CAT connection/preamp options. Update the front-panel firmware, then reconnect and retry. Station records have not been sent.")); return;
            }
            if(request==CTRL_SET_DEVICE_SETTINGS && queue.head().size()>=8 && quint8(queue.head()[4])==CTRL_SET_POWERMETER_DISPLAY) {
                fail(tr("The box rejected the power-meter display settings. Update the front-panel firmware to a version with bar averaging and peak-hold support, then reconnect and retry. Station records have not been sent.")); return;
            }
            if(request==CTRL_CREATE_EEPROM_TABLE) {
                if(quint8(queue.head()[3])==2) {
                    fail(tr("The box could not complete the settings upload. It will remain in setup mode after restart. Reconnect and send the full configuration again.")); return;
                }
                fail(tr("This front panel does not support the required settings format (including SK3W buttons and segment AMP TUNE). Update its firmware to a version with this settings format before sending settings. No settings have been written.")); return;
            }
            fail(request==CONFIG_READ_INFO ? tr("The box rejected settings readback. It needs the updated front-panel firmware and valid stored settings.") :
                tr("The box rejected command 0x%1. Transfer stopped; reconnect before trying again.").arg(request,2,16,QChar('0')));
            return;
        }
        const quint8 expected=(request==FW_COMMAND || request==GW_COMMAND || request==SCAN_COMMAND || request==CTRL_GET_FIRMWARE_REV || request==CTRL_DONE || request==CONFIG_READ_INFO || request==CONFIG_READ_RECORD) ? request : COMPUTER_COMM_ACK;
        if(command!=expected || ((command==COMPUTER_COMM_ACK || command==CTRL_DONE) && length)) {
            fail(request==CONFIG_READ_INFO ? tr("This box does not support settings readback. Update its front-panel firmware first.") :
                tr("Unexpected reply from the box. Transfer stopped.")); return;
        }
        if(layoutCheck) {
            const quint8 required=quint8(queue.at(1)[4]); // Layout in the queued table-create request.
            bool valid=payload.size()==8+2*CONFIG_RECORD_COUNT && quint8(payload[0])>=required &&
                quint8(payload[0])<=CONFIG_READ_VERSION &&
                quint8(payload[1])==CONFIG_READ_CHUNK && quint8(payload[2])==BAND_MAX &&
                quint8(payload[3])==12 && quint8(payload[4])==4 && quint8(payload[5])==CONFIG_RECORD_COUNT;
            if(valid) {
                valid=config_read_crc(reinterpret_cast<const uint8_t*>(payload.constData()),payload.size()-2)==
                    ((quint8(payload[payload.size()-2])<<8)|quint8(payload.back()));
                for(int i=1;i<=CONFIG_RECORD_COUNT;++i)
                    valid=valid && ((quint8(payload[4+2*i])<<8)|quint8(payload[5+2*i]))==config_read_size_version(i,quint8(payload[0]));
            }
            if(!valid) {
                if(required==CONFIG_SIX_SEGMENT_VERSION && !payload.isEmpty() && quint8(payload[0])<required) {
                    fail(tr("This configuration uses S6 settings or a Select segment 6 button. Update the front-panel firmware to support six segments. No settings have been written.")); return;
                }
                if(required==CONFIG_FOLLOWER_VERSION && !payload.isEmpty() && quint8(payload[0])==CONFIG_SEGMENT_TUNE_VERSION) {
                    fail(tr("This firmware does not support allowing other boxes to join its band. Update this box or clear the checkbox. No settings have been written.")); return;
                }
                fail(tr("The box did not confirm the required settings format (including SK3W buttons and segment AMP TUNE). Update its firmware to a version with this settings format and reconnect. No settings have been written.")); return;
            }
        }
        timeout.stop(); waiting=false; notifying=true; queue.dequeue(); ++completed;
        // Defer notifications until the entire serial batch has been consumed,
        // so a callback cannot turn a duplicate reply into the next request's ACK.
        const unsigned epoch=generation;
        const int done=completed, count=total;
        QTimer::singleShot(0,this,[this,command,payload,request,epoch,done,count] {
            if(epoch!=generation) return;
            // Modal progress widgets can process events. Notify only after the
            // receive batch is drained, with a snapshot of this reply's counts.
            emit progress(done,count);
            if(epoch!=generation) return;
            emit responseReceived(command,payload);
            if(epoch!=generation) return;
            if(command==CTRL_GET_FIRMWARE_REV) emit eventReceieved(EVENT_TYPE_REV_INFO,tr("Firmware rev: ")+QString::fromLatin1(payload));
            if(epoch!=generation) return;
            if(command==CTRL_DONE) emit eventReceieved(EVENT_TYPE_TRANSMISSION_DONE,QString());
            if(epoch!=generation) return;
            if(request==CTRL_REBOOT) { closePort(); return; }
            // A modal progress callback may run the event loop. Keep the next
            // command blocked until every callback for this reply has returned.
            notifying=false;
            emit stateChanged(); pump();
        });
    }
}
