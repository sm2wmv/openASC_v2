// SPDX-License-Identifier: GPL-3.0-or-later
#include "busupdate.h"
#include <QRandomGenerator>
#include <QRegularExpression>
#include <algorithm>

static const uint8_t *raw(const QByteArray &a) { return reinterpret_cast<const uint8_t *>(a.constData()); }
static QByteArray word32(quint32 value) {
    uint8_t data[4]; fw_put(data,value);
    return QByteArray(reinterpret_cast<const char *>(data),4);
}
QString BusUpdate::boardName(quint8 profile) {
    switch(profile) {
    case FW_DRIVER_V2: return tr("Driver V2");
    case FW_GENIO_PA: return tr("General I/O · SK3W amplifier controller");
    case FW_GENIO_SJ2W: return tr("General I/O · SJ2W rotator");
    case FW_GENIO_SK3W: return tr("General I/O · SK3W tower rotator");
    default: return {};
    }
}
QString BusUpdate::validate(const QByteArray &image) {
    const auto *p=raw(image);
    if(image.size()<FW_HEADER+6 || !image.startsWith("OASC") || p[4]!=FW_VERSION ||
       boardName(p[5]).isEmpty() || p[6]!=FW_BUS_VERSION || p[7])
        return tr("Choose a WMV2 Driver V2 or General I/O update file (.ascfw).");
    const auto size=fw_get(p+8);
    if(size<6 || size%2 || size>FW_MB_BOOT-FW_PAGE || size+FW_HEADER!=image.size() ||
       !fw_reset_valid(p+FW_HEADER,size)) return tr("Invalid image length or reset vector.");
    const auto content=image.left(12)+image.mid(FW_HEADER);
    if(fw_crc(raw(content),content.size())!=fw_get(p+12)) return tr("Invalid firmware checksum.");
    return {};
}
QByteArray BusUpdate::addresses(const QString &list,int minimum) {
    static const QRegularExpression validList(QStringLiteral(R"(^\s*[0-9]+(?:(?:\s*,\s*|\s+)[0-9]+)*\s*$)"));
    if(!validList.match(list).hasMatch()) return {};
    QByteArray entries;
    for(const auto &item:list.split(QRegularExpression(QStringLiteral("[,\\s]+")),Qt::SkipEmptyParts)) {
        bool ok=false;
        const int address=item.toInt(&ok);
        if(!ok || address<1 || address>254 || entries.contains(char(address))) return {};
        entries.append(char(address));
    }
    if(entries.size()<minimum || entries.size()>GW_ROSTER) return {};
    std::sort(entries.begin(),entries.end(),[](quint8 a,quint8 b){ return a<b; });
    return entries;
}
QString BusUpdate::addressText(const QByteArray &entries) {
    QStringList text;
    for(quint8 address:entries) text.append(QString::number(address));
    return text.join(", ");
}
QString BusUpdate::selectionError(const QByteArray &image,const QByteArray &targets,const QByteArray &roster) {
    if(targets.isEmpty()) return tr("Enter each target address once, separated by commas or spaces.");
    if(roster.size()<2 || roster.size()>GW_ROSTER)
        return tr("Enter 2 to %1 distinct station addresses, including the connected panel.").arg(GW_ROSTER);
    for(int i=0;i<roster.size();++i) {
        const auto id=quint8(roster[i]);
        if(!id || id==255 || roster.indexOf(char(id))!=i) return tr("Use each station address from 1 to 254 only once.");
    }
    const auto error=validate(image);
    if(!error.isEmpty()) return error;
    const auto profile=quint8(image[5]);
    for(int i=0;i<targets.size();++i) {
        const auto id=quint8(targets[i]);
        if(!gw_target_valid(profile,id)) return tr("Address %1 is outside the range for %2.").arg(id).arg(boardName(profile));
        if(targets.indexOf(char(id))!=i) return tr("Target address %1 appears more than once.").arg(id);
        if(!roster.contains(char(id))) return tr("Target address %1 is missing from the station list.").arg(id);
    }
    if(targets.size()>=roster.size()) return tr("Include the connected panel in the station list, outside the targets.");
    if(targets.size()>1 && !gw_group_image(raw(image),image.size()))
        return tr("The file has no valid group update marker for this profile. Choose a matching group image or update one board at a time.");
    return {};
}
BusUpdate::BusUpdate(CommClass &connection) : port(connection) {
    poll.setSingleShot(true);
    connect(&poll,&QTimer::timeout,this,[this]{ if(isActive()) send(GW_POLL); });
    connect(&port,&CommClass::responseReceived,this,&BusUpdate::receive);
    connect(&port,&CommClass::stateChanged,this,[this] {
        if(!port.isOpen()) { poll.stop(); package.clear(); request.clear(); }
    });
}
bool BusUpdate::start(const QByteArray &image,const QByteArray &targets,const QByteArray &roster) {
    if(isActive() || !port.isOpen() || port.isBusy() || !selectionError(image,targets,roster).isEmpty()) return false;
    package=image;
    participants=quint8(roster.size());
    target=targets.size()==1 ? quint8(targets[0]) : GW_GROUP_TARGET;
    groupMask=0;
    QByteArray body=QByteArray(1,char(target))+package.mid(5,1)+package.mid(8,8);
    if(target==GW_GROUP_TARGET) {
        for(quint8 address:targets) groupMask|=gw_target_bit(address);
        quint8 mask[3];
        gw_set_mask(mask,groupMask);
        body.append(reinterpret_cast<const char *>(mask),sizeof mask);
    }
    do { session=QRandomGenerator::global()->generate(); } while(!session);
    send(groupMask ? GW_OPEN_GROUP : GW_OPEN,body+roster);
    return true;
}
void BusUpdate::send(quint8 op,const QByteArray &body) {
    request=QByteArray(1,char(FW_BUS_VERSION))+char(op)+word32(session)+body;
    request+=word32(fw_crc(raw(request),request.size()));
    port.addTXMessage(GW_COMMAND,request.size(),raw(request));
}
static QString problem(quint8 code,quint8 detail) {
    switch(code) {
    case GW_OFFLINE: return QObject::tr("The bus has no active schedule. Enter setup from a running panel and check SYNC and the target address.");
    case GW_UNSAFE: return QObject::tr("The panel is busy or a PTT input is active. Check station interlocks.");
    case GW_ROSTER_ERROR: return QObject::tr("Include the connected panel, all targets and every other bus member once. Check the configured slot count.");
    case GW_UNKNOWN_NODE: return QObject::tr("Address %1 is missing from the station list.").arg(detail);
    case GW_MISSING: return QObject::tr("Address %1 did not confirm the hold. Check firmware, motion and amplifier power.").arg(detail);
    case GW_WRONG_TARGET: return QObject::tr("The board at address %1 rejected this hardware profile.").arg(detail);
    case GW_GROUP_UNSUPPORTED: return QObject::tr("Address %1 did not confirm group update support. Check that the unit is online and supports group updates. B2 bootloaders support single updates only.").arg(detail);
    case GW_TIMEOUT: return detail ? QObject::tr("No confirmation from address %1.").arg(detail) : QObject::tr("The board did not confirm the update step. Check its bootloader and bus connection.");
    case GW_FLASH_ERROR: return QObject::tr("The device reported a flash or verification error (%1).").arg(detail);
    case GW_STORAGE: return QObject::tr("The panel could not save or clear its maintenance state. Check the panel before continuing.");
    case GW_CONFLICT: return QObject::tr("A different maintenance session is active.");
    case GW_INSTALLED_MISMATCH: return QObject::tr("The restarted board at address %1 reported a different image size, type or CRC-32. The gateway blocked restoration.").arg(detail);
    default: return QObject::tr("The gateway rejected the update request.");
    }
}
void BusUpdate::receive(quint8 command,const QByteArray &payload) {
    if(!isActive()) return;
    const auto *p=raw(payload);
    if(command!=GW_COMMAND || payload.size()!=GW_REPLY || p[0]!=FW_BUS_VERSION ||
       payload.mid(16,4)!=request.right(4) || fw_get(p+24)!=fw_crc(p,24)) {
        port.abort(tr("Invalid gateway response. Keep the station off air and reconnect with the same file and address list.")); return;
    }
    const auto operation=quint8(request[1]);
    const bool opening=operation==GW_OPEN || operation==GW_OPEN_GROUP;
    if(p[1]==GW_FAILED) {
        auto why=p[13]==GW_INTERRUPTED ?
            (p[15] ? tr("The update was interrupted.") :
                     tr("The interrupted update was cancelled. Start a new update to program the board.")) :
            problem(p[13],p[14]);
        if(operation==GW_OPEN_GROUP && p[13]==GW_INVALID && !p[15])
            why=tr("The gateway rejected the group request. Check the gateway firmware or update one board at a time.");
        if(groupMask && p[13]==GW_FLASH_ERROR)
            why=tr("The board at address %1 reported a flash or verification error.").arg(p[14]);
        if(p[15]) why+=tr(" Keep the station off air. Reconnect and repeat with the original file, targets and station list.");
        port.abort(why); return;
    }
    const quint16 index=gw_index(p+8);
    const int total=gw_chunks(fw_get(raw(package)+8))/8;
    // DONE reports the installed image CRC instead of the address mask.
    // Require a matching group response before accepting that final CRC.
    if(groupMask && (p[1]==GW_DONE ? opening : fw_get(p+20)!=groupMask)) {
        port.abort(tr("The gateway did not confirm the selected target group. Keep the station off air and reconnect with the original file and address lists."));
        return;
    }
    if(!fw_get(p+4) || (!opening && fw_get(p+4)!=session) ||
       p[2]!=target || p[3]!=quint8(package[5]) || p[1]<GW_HOLD || p[1]>GW_DONE ||
       p[11]!=participants || !p[12] || p[12]>participants || p[13]!=GW_OK ||
       index>total*8 || p[10]>1 || (p[10] && (index>=total*8 || p[1]!=GW_WRITE))) {
        port.abort(tr("Unexpected update session. Check the connected panel and repeat the same update.")); return;
    }
    session=fw_get(p+4); // A reconnect continues the panel's persisted session.
    if(p[1]==GW_DONE) {
        if(p[15] || p[12]!=participants) {
            port.abort(tr("The gateway did not confirm release of every unit. Keep the station off air and reconnect with the same update."));
            return;
        }
        const quint32 installed=fw_get(p+20);
        if(installed!=fw_get(raw(package)+12)) {
            port.abort(tr("The final checksum differs from the selected file. Keep the station off air and check the installation."));
            return;
        }
        poll.stop(); package.clear(); request.clear();
        emit completed(installed); return;
    }
    const int pages=p[1]==GW_RELEASE ? total : qMax(0,index/8-(p[1]==GW_COMMIT ? 1 : 0));
    emit progress(p[1],p[12],p[11],pages,total,p[1]==GW_HOLD && !p[15]);
    if(!isActive()) return;
    if(p[10]) {
        const auto block=package.mid(FW_HEADER+int(index)*GW_BLOCK,GW_BLOCK).leftJustified(GW_BLOCK,char(0xff));
        send(GW_DATA,payload.mid(8,2)+block);
    } else poll.start(p[1]==GW_WRITE ? 20 : 80);
}
