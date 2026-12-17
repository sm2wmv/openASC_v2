// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmwareupdate.h"

static const uint8_t *bytes(const QByteArray &a) {
    return reinterpret_cast<const uint8_t *>(a.constData());
}

FirmwareUpdate::FirmwareUpdate(CommClass &connection) : port(connection) {
    connect(&port,&CommClass::responseReceived,this,&FirmwareUpdate::receive);
    connect(&port,&CommClass::stateChanged,this,[this] {
        if(!port.isOpen()) { package.clear(); request.clear(); }
    });
}

QString FirmwareUpdate::validate(const QByteArray &image,quint8 target) {
    const auto *p=bytes(image);
    if(image.size()<FW_HEADER+4 || !fw_prefix(p))
        return tr("Choose an openASC .ascfw update file. ISP HEX files cannot be installed over USB.");
    if(p[5]!=target) return tr("This file is for the other board. Choose the matching board and file.");
    if(!fw_header_valid(p,target) || image.size()!=FW_HEADER+fw_get(p+8) ||
       !fw_reset_valid(p+FW_HEADER,fw_get(p+8)))
        return tr("This image has an invalid size, header or reset vector.");
    const auto contents=image.left(12)+image.mid(FW_HEADER);
    if(fw_crc(bytes(contents),contents.size())!=fw_get(p+12))
        return tr("The firmware checksum failed. Obtain a fresh copy of the update.");
    return {};
}

bool FirmwareUpdate::start(const QByteArray &image,quint8 target) {
    if(isActive() || port.isBusy() || !port.isOpen() || !validate(image,target).isEmpty()) return false;
    package=image; offset=0;
    send(FW_HELLO);
    return true;
}

void FirmwareUpdate::send(quint8 operation) {
    const auto size=fw_get(bytes(package)+8);
    request=package.left(6);
    request.append(char(operation));
    request+=package.mid(12,4);
    if(operation==FW_DATA) fw_put(reinterpret_cast<uint8_t *>(request.data())+7,offset);
    if(operation==FW_BEGIN) request+=package.left(FW_HEADER);
    if(operation==FW_DATA) request+=package.mid(FW_HEADER+offset,FW_CHUNK);
    const auto crc=fw_crc(bytes(request),request.size());
    request.append(4,0);
    fw_put(reinterpret_cast<uint8_t *>(request.data())+request.size()-4,crc);
    port.addTXMessage(FW_COMMAND,request.size(),bytes(request));
    // Keep at most one packet outstanding, even for the largest panel image.
    const auto phase=operation==FW_HELLO ? tr("Waiting for the bootloader…") :
                     operation==FW_BEGIN ? tr("Preparing flash…") :
                     operation==FW_FINISH ? tr("Verifying flash…") :
                     tr("Writing firmware… %1%").arg(100*offset/size);
    emit progress(phase,offset,size);
}

void FirmwareUpdate::receive(quint8 command,const QByteArray &payload) {
    if(!isActive()) return;
    if(command!=FW_COMMAND || payload.size()!=FW_REPLY ||
       !fw_matches(bytes(payload),bytes(request),request.size())) {
        port.abort(tr("The bootloader reply is damaged or belongs to a different request. Reconnect and repeat the complete update."));
        return;
    }
    const auto status=bytes(payload)[15];
    if(status!=FW_OK) {
        QString detail;
        switch(status) {
        case FW_BUSY: detail=tr("Release PTT and finish any interrupted local or bus update before programming this board."); break;
        case FW_UNAVAILABLE: detail=tr("Check the installed bootloader and boot fuses."); break;
        case FW_LINK_FAILED: detail=tr("No verified reply from the motherboard. Check its bootloader and the internal serial link."); break;
        case FW_WRITE_FAILED: detail=tr("Flash page programming or readback failed. Check power and boot lock bits."); break;
        case FW_VERIFY_FAILED: detail=tr("The whole-image flash checksum failed."); break;
        case FW_BAD_IMAGE: detail=tr("The bootloader rejected the image or target."); break;
        default: detail=tr("The bootloader rejected the packet sequence."); break;
        }
        port.abort(detail+tr(" Reconnect and repeat the complete update."));
        return;
    }
    switch(bytes(request)[6]) {
    case FW_HELLO: send(FW_BEGIN); break;
    case FW_BEGIN: send(FW_DATA); break;
    case FW_DATA:
        offset+=request.size()-FW_REQUEST;
        send(offset==fw_get(bytes(package)+8) ? FW_FINISH : FW_DATA);
        break;
    case FW_FINISH:
        port.closePort();
        emit completed();
        break;
    }
}
