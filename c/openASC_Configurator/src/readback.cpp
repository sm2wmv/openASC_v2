// SPDX-License-Identifier: GPL-2.0-or-later
#include "readback.h"
#include "../../../uC/config_readback.h"

SettingsReadback::SettingsReadback(CommClass &p,QObject *parent):QObject(parent),port(p) {
    connect(&port,&CommClass::responseReceived,this,&SettingsReadback::receive);
    connect(&port,&CommClass::stateChanged,this,[this] { if(!port.isOpen()) { active=false; records.clear(); pending.clear(); partial.clear(); } });
    connect(&port,&CommClass::failed,this,[this] { active=false; records.clear(); pending.clear(); partial.clear(); });
}
bool SettingsReadback::start() {
    if(active || !port.isOpen() || port.isBusy()) return false;
    active=true; records.clear(); pending.clear(); partial.clear(); request.clear();
    port.addTXMessage(CONFIG_READ_INFO,0,nullptr);
    emit progress(tr("Checking settings readback support…"));
    return active;
}
void SettingsReadback::receive(quint8 command,const QByteArray &payload) {
    if(!active) return;
    auto fail=[this](const QString &message) { port.abort(message); };
    if(payload.size()<2 || config_read_crc(reinterpret_cast<const uint8_t*>(payload.constData()),payload.size()-2)!=
        ((quint8(payload[payload.size()-2])<<8)|quint8(payload.back()))) {
        fail(tr("Settings reply failed its integrity check. Existing GUI settings were kept.")); return;
    }
    if(command==CONFIG_READ_INFO) {
        version=quint8(payload[0]);
        const int kinds=version==1 ? 8 : version==2 ? 9 : version==3 ? 10 : version==4 ? 11 : version<=6 ? 12 : version==7 ? 13 : version<=9 ? 14 : CONFIG_RECORD_COUNT;
        bool valid=payload.size()==8+2*kinds && (version>=1 && version<=CONFIG_READ_VERSION) && quint8(payload[1])==CONFIG_READ_CHUNK &&
            quint8(payload[2])==(version<6 ? BAND_LEGACY_COUNT : BAND_MAX) && quint8(payload[3])==12 && quint8(payload[4])==4 && quint8(payload[5])==kinds;
        if(valid) for(int i=1;i<=kinds;++i) valid=valid && (((quint8(payload[4+2*i])<<8)|quint8(payload[5+2*i]))==config_read_size_version(i,version));
        if(!valid) { fail(tr("This firmware uses an unsupported settings readback format.")); return; }
        for(int i=1;i<=4;++i) pending.append(i<<8);
        if(version>=2) pending.append(CONFIG_RECORD_METER<<8);
        if(version>=3) pending.append(CONFIG_RECORD_RADIO_POLICY<<8);
        if(version>=4) pending.append(CONFIG_RECORD_METER_SCALES<<8);
        if(version>=5) pending.append(CONFIG_RECORD_TXRX_POLICY<<8);
        if(version>=7) pending.append(CONFIG_RECORD_CAT_OPTIONS<<8);
        if(version>=8) pending.append(CONFIG_RECORD_RADIO_FEATURES<<8);
        if(version>=10) pending.append(CONFIG_RECORD_SEGMENT_TUNE<<8);
        for(int i=0;i<(version<6 ? BAND_LEGACY_COUNT : BAND_MAX);++i) { pending.append((CONFIG_RECORD_BAND<<8)|i); pending.append((CONFIG_RECORD_ANTENNA<<8)|i); }
    } else if(command==CONFIG_READ_RECORD) {
        if(request.size()!=5 || payload.size()!=7+quint8(request[4]) || payload.left(5)!=request || pending.isEmpty()) {
            fail(tr("Settings reply does not match the requested block.")); return;
        }
        partial+=payload.mid(5,quint8(request[4]));
        const int key=pending.first(),kind=key>>8;
        if(partial.size()==config_read_size_version(kind,version)) {
            records.insert(key,partial);
            if(kind==CONFIG_RECORD_ANTENNA) for(int i=0;i<4;++i) {
                const int type=quint8(partial[2+i]);
                if(type>2) { fail(tr("Stored antenna settings have an invalid submenu type.")); return; }
                if(type) pending.append(((type==1 ? CONFIG_RECORD_ARRAY : CONFIG_RECORD_STACK)<<8)|((key&255)*4+i));
            }
            pending.removeFirst(); partial.clear();
        }
    } else { fail(tr("Unexpected command during settings readback.")); return; }
    nextChunk();
}
void SettingsReadback::nextChunk() {
    if(pending.isEmpty()) {
        QString error;
        if(!ConfigDocument::decode(records,result,error,version)) { port.abort(error); return; }
        active=false; records.clear(); emit completed(); return;
    }
    const int key=pending.first(), offset=partial.size(), count=qMin(CONFIG_READ_CHUNK,int(config_read_size_version(key>>8,version))-offset);
    request.clear(); request.append(char(key>>8)); request.append(char(key&255));
    request.append(char(offset>>8)); request.append(char(offset&255)); request.append(char(count));
    port.addTXMessage(CONFIG_READ_RECORD,request.size(),reinterpret_cast<const unsigned char*>(request.constData()));
    emit progress(tr("Reading settings: %1 records received…").arg(records.size()));
}
