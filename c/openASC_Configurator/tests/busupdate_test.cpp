// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "busscan.h"
#include "busprogress.h"
#include "../../../uC/wmv_bus/compatibility.h"
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QSet>
#include <QPushButton>
extern "C" {
void sim_start(void);
void sim_scan(const uint8_t *,uint8_t,uint8_t *,uint8_t);
void sim_gateway(const uint8_t *,uint8_t,uint8_t *);
int sim_verified(const uint8_t *,uint32_t);
}

static constexpr quint8 busProfiles[]={
    FW_DRIVER_V2,FW_GENIO_PA,FW_GENIO_SJ2W,FW_GENIO_SK3W,
    FW_ROTATOR_SJ2W,FW_RS232_ALFASPID,FW_RS232_PROSISTEL,FW_RS232_GREEN_HERON,
    FW_PICKUP_V1_1,FW_PICKUP_V1_2,FW_PICKUP_V2_1,FW_PICKUP_V2_2,FW_PICKUP_V2_160M,
    FW_PICKUP_V2_80M,FW_PICKUP_V2_40M,FW_PICKUP_V2_20M,FW_PICKUP_V2_15M,FW_PICKUP_V2_10M
};
static QByteArray sample(quint8 type,const QMap<int,quint8> &revisions={},bool includeRequirements=true,
                         quint8 groupProfile=0,int bodyBytes=270,const QByteArray &suffix={}) {
    QByteArray image("OASC",4);
    const bool usb=type==FW_FRONT || type==FW_MOTHERBOARD;
    image.append(char(1)).append(char(type)).append(char(usb ? 0 : FW_BUS_VERSION)).append(9,0);
    image.append(QByteArray::fromHex("0c940200"));
    for(int i=0;i<bodyBytes;++i) image.append(char(i));
    if(groupProfile) image.append(GW_GROUP_MAGIC).append(char(1)).append(char(groupProfile));
    image.append(suffix);
    if(usb && includeRequirements) {
        image.append(WMV_COMPAT_MARKER).append(char(WMV_COMPAT_FORMAT)).append(WMV_COMPAT_COUNT,char(1));
        for(auto it=revisions.cbegin();it!=revisions.cend();++it)
            image[image.size()-WMV_COMPAT_COUNT+it.key()]=char(it.value());
    }
    auto *data=reinterpret_cast<quint8 *>(image.data());
    fw_put(data+8,image.size()-16);
    const auto body=image.left(12)+image.mid(16);
    fw_put(data+12,fw_crc(reinterpret_cast<const quint8 *>(body.constData()),body.size()));
    return image;
}
static QByteArray groupImage(quint8 profile) { return sample(profile,{},true,profile); }
class Panel : public QIODevice {
    QByteArray buffer;
public:
    bool bad=false,held=false,premature=false,olderPanel=false;
    int scanCalls=0;
    Panel() { sim_start(); open(QIODevice::ReadWrite|QIODevice::Unbuffered); }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return buffer.size()+QIODevice::bytesAvailable(); }
    qint64 readData(char *p,qint64 max) override {
        const auto n=qMin(max,qint64(buffer.size()));
        memcpy(p,buffer.constData(),n);
        buffer.remove(0,n);
        return n;
    }
    virtual void gateway(const quint8 *request,quint8 n,quint8 *out) { sim_gateway(request,n,out); }
    qint64 writeData(const char *data,qint64 n) override {
        const auto *p=reinterpret_cast<const quint8 *>(data);
        if(n<15 || p[0]!=0xfe || p[1]!=0xfe || (p[2]!=GW_COMMAND && p[2]!=SCAN_COMMAND) ||
           p[3]+5!=n || p[n-1]!=0xfd) qFatal("Bad gateway request");
        quint8 out[SCAN_REPLY];
        const int length=p[2]==SCAN_COMMAND ? SCAN_REPLY : GW_REPLY;
        if(p[2]==SCAN_COMMAND) {
            scanCalls++;
            if(olderPanel && p[5]==SCAN_START_CHECK) {
                memset(out,0,sizeof out);
                out[0]=FW_BUS_VERSION; out[1]=SCAN_INVALID;
                out[33]=9; // Earlier panel's SYNC counter must not be read as a revision.
                fw_put(out+35,fw_crc(out,35));
            } else sim_scan(p+4,p[3],out,held);
        }
        else gateway(p+4,p[3],out);
        if(premature && p[2]==GW_COMMAND && p[5]==GW_OPEN) {
            // A well-formed response carrying the selected CRC still cannot
            // claim success with an outstanding hold and missing releases.
            out[1]=GW_DONE; out[15]=1; out[12]=1;
            memcpy(out+20,p+4+12,4); fw_put(out+24,fw_crc(out,24));
        }
        if(bad) out[20]^=1;
        QByteArray b=QByteArray::fromHex("fefe");
        b.append(char(p[2])).append(char(length)).append(reinterpret_cast<char *>(out),length).append(char(0xfd));
        QTimer::singleShot(0,this,[this,b] {
            buffer=b.left(5); emit readyRead();
            buffer=b.mid(5); emit readyRead();
        });
        return n;
    }
};
// Model the group reply format independently of the unicast C fixture.
// Only one copy of each requested block should go over USB.
class GroupPanel : public Panel {
public:
    enum Fault { None, WrongMask, WrongSession, WrongTarget, Unsupported, OldGateway, FlashError, MissingRelease, WrongCrc, EarlyDone, NeedsIsolation };
    Fault fault=None;
    bool single=false,isolated=false;
    quint8 problemAddress=12;
    QByteArray opening,data;
    quint32 session=0;
    int calls=0;
    void gateway(const quint8 *p,quint8 n,quint8 *out) override {
        ++calls;
        if(n<10 || fw_get(p+n-4)!=fw_crc(p,n-4)) qFatal("Damaged gateway command");
        if(calls==1) {
            const auto open=isolated ? (single ? GW_OPEN_ISOLATED : GW_OPEN_GROUP_ISOLATED)
                                     : (single ? GW_OPEN : GW_OPEN_GROUP);
            if(p[1]!=open || n<(single ? 22 : 26) || !fw_get(p+2))
                qFatal("Unexpected gateway open");
            opening=QByteArray(reinterpret_cast<const char *>(p),n);
            session=fw_get(p+2)==77 ? 78 : 77; // Reconnect to a persisted session.
        } else {
            if(fw_get(p+2)!=session) qFatal("Wrong session");
            if(p[1]==GW_DATA && n==44 && gw_index(p+6)==data.size()/GW_BLOCK)
                data.append(reinterpret_cast<const char *>(p+8),GW_BLOCK);
            else if(p[1]!=GW_POLL || n!=10) qFatal("Unexpected transfer request");
        }
        const auto *body=reinterpret_cast<const quint8 *>(opening.constData());
        const auto blocks=gw_chunks(fw_get(body+8));
        const auto sent=data.size()/GW_BLOCK;
        memset(out,0,GW_REPLY);
        out[0]=FW_BUS_VERSION; out[2]=body[6]; out[3]=body[7];
        fw_put(out+4,session);
        gw_set_index(out+8,sent);
        out[11]=out[12]=opening.size()-(single ? 20 : 23);
        out[15]=1;
        memcpy(out+16,p+n-4,4);
        if(!single) memcpy(out+20,body+16,3);
        if(calls==1) { out[1]=GW_HOLD; out[15]=0; out[12]=1; }
        else if(p[1]==GW_DATA && !(sent%8)) out[1]=GW_COMMIT;
        else if(sent<blocks) { out[1]=GW_WRITE; out[10]=1; }
        else {
            out[1]=GW_DONE; out[15]=0;
            memcpy(out+20,body+12,4);
            if(fault==MissingRelease) --out[12];
            if(fault==WrongCrc) out[20]^=1;
        }
        if(fault==WrongMask && calls==2) out[20]^=1;
        if(fault==WrongSession && calls==2) out[4]^=1;
        if(fault==WrongTarget) out[2]=12;
        if(fault==Unsupported || fault==FlashError || fault==OldGateway) {
            out[1]=GW_FAILED; out[14]=problemAddress;
            out[13]=fault==Unsupported ? GW_GROUP_UNSUPPORTED : fault==FlashError ? GW_FLASH_ERROR : GW_INVALID;
            out[15]=fault==FlashError;
        }
        if(fault==NeedsIsolation) {
            out[1]=GW_FAILED; out[13]=GW_ISOLATION_REQUIRED; out[14]=10; out[15]=0;
        }
        if(fault==EarlyDone) {
            out[1]=GW_DONE; out[12]=out[11]; out[15]=0;
            memcpy(out+20,body+12,4);
        }
        fw_put(out+24,fw_crc(out,24));
    }
};
class GatewayTest : public QObject {
    Q_OBJECT
private slots:
    void inputChecks() {
        for(auto id:{FW_DRIVER_V2,FW_GENIO_PA,FW_GENIO_SJ2W,FW_GENIO_SK3W})
            QVERIFY(BusUpdate::validate(sample(id)).isEmpty());
        QVERIFY(!BusUpdate::validate(sample(FW_MOTHERBOARD)).isEmpty());
        auto corrupt=sample(FW_DRIVER_V2);
        corrupt[24]=0;
        QVERIFY(!BusUpdate::validate(corrupt).isEmpty());
        QCOMPARE(BusUpdate::addresses("12, 4  6"),QByteArray::fromHex("04060c"));
        for(auto list:{"1,1","1,0","255,1","12","1,2b"}) QVERIFY(BusUpdate::addresses(list).isEmpty());
    }
    void profileValidation() {
        QSet<QString> files,names;
        for(quint8 type:busProfiles) {
            const auto name=BusUpdate::boardName(type),file=BusUpdate::firmwareName(type);
            QVERIFY(!name.isEmpty() && !names.contains(name));
            QVERIFY(file.endsWith(".ascfw") && !files.contains(file));
            files.insert(file); names.insert(name);
            QVERIFY(BusUpdate::validate(groupImage(type)).isEmpty());
            if(type<FW_ROTATOR_SJ2W) continue;
            const quint8 family=FW_IS_PICKUP(type) ? 6 : 4;
            const quint8 first=family==4 ? 10 : type<=FW_PICKUP_V1_2 ? 16 : 2;
            const quint8 last=family==4 ? 25 : type<=FW_PICKUP_V1_2 ? 31 : 15;
            const quint8 flags=UNIT_FRESH|UNIT_INFO|UNIT_IMAGE|UNIT_LOADER|UNIT_HOLD;
            BusUnit unit{family,type,flags};
            QVERIFY(unit.selectable(first) && unit.selectable(last));
            QVERIFY(!unit.selectable(first-1) && !unit.selectable(last+1));
            unit.family=family==4 ? 6 : 4;
            QVERIFY(!unit.selectable(first));
            unit.family=family; unit.flags|=UNIT_MASTER;
            QVERIFY(!unit.selectable(first));
            // Even a single-target file with a valid outer CRC needs its own
            // profile embedded in the application, not a different calibration.
            QVERIFY(!BusUpdate::validate(sample(type)).isEmpty());
            const quint8 other=type==FW_PICKUP_V1_1 ? FW_PICKUP_V1_2 : FW_PICKUP_V1_1;
            QVERIFY(!BusUpdate::validate(sample(type,{},true,other)).isEmpty());
            const auto limit=gw_image_limit(type);
            QVERIFY(BusUpdate::validate(sample(type,{},true,type,limit-12)).isEmpty());
            QVERIFY(!BusUpdate::validate(sample(type,{},true,type,limit-10)).isEmpty());
        }
        QCOMPARE(BusUpdate::firmwareName(FW_PICKUP_V1_2),QString("sensor_unit_PICKUP_UNIT_ID_2.ascfw"));
        QCOMPARE(BusUpdate::firmwareName(FW_PICKUP_V2_20M),QString("sensor_unit_v2_PICKUP_UNIT_ID_SK3W_20M.ascfw"));
        QVERIFY(!BusUpdate::validate(groupImage(0xfe)).isEmpty());
    }
    void driverMasterSelection() {
        const auto image=sample(FW_DRIVER_V2,{},true,FW_DRIVER_V2,270,"OASCM1");
        const auto roster=BusUpdate::addresses("1,2,4,15,25");
        for(const auto &targets:{BusUpdate::addresses("1",1),BusUpdate::addresses("1,2,15")}) {
            QVERIFY(BusUpdate::selectionError(image,targets,roster).isEmpty());
            for(const auto &suffix:{"","OASCM2","xxOASCM1","OASC","OASCM1OASCGPxx"}) {
                const auto old=sample(FW_DRIVER_V2,{},true,FW_DRIVER_V2,270,suffix);
                QVERIFY(BusUpdate::selectionError(old,targets,roster).contains("master-capable"));
            }
            QVERIFY(!BusUpdate::selectionError(groupImage(FW_GENIO_PA),targets,roster).isEmpty());
            QVERIFY(!BusUpdate::selectionError(sample(FW_DRIVER_V2,{},true,FW_GENIO_PA,270,"OASCM1"),targets,roster).isEmpty());
        }
        QVERIFY(!BusUpdate::selectionError(image,BusUpdate::addresses("2,25"),roster).isEmpty());
        QCOMPARE(gw_profile_bit(FW_DRIVER_V2,25),0u); // Cannot alias bit 23.
        QVERIFY(BusUpdate::selectionError(groupImage(FW_DRIVER_V2),BusUpdate::addresses("2,15"),roster).isEmpty());
        QVERIFY(BusUpdate::selectionError(sample(FW_DRIVER_V2),BusUpdate::addresses("2",1),roster).isEmpty());
        constexpr quint8 available=UNIT_FRESH|UNIT_INFO|UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
        constexpr quint8 master=available|UNIT_MASTER;
        BusUnit driver{2,FW_DRIVER_V2,master};
        QVERIFY(driver.selectable(1) && !driver.selectable(2));
        for(auto flag:{UNIT_FRESH,UNIT_INFO,UNIT_HOLD,UNIT_LOADER,UNIT_IMAGE,UNIT_MASTER,UNIT_LOCAL,UNIT_CONFLICT}) {
            driver.flags=master^flag;
            QVERIFY(!driver.selectable(1));
        }
        driver.flags=master; driver.family=4;
        QVERIFY(!driver.selectable(1));
        driver.family=3;
        QVERIFY(driver.selectable(1));
        BusUnit other{7,FW_GENIO_PA,master};
        QVERIFY(!other.selectable(1) && !other.selectable(2));

        CommClass port;
        BusScanDialog scan(port);
        BusInventory s;
        s.local=4; s.limit=26; s.total=3;
        s.units[1]=driver;
        s.units[2]={2,FW_DRIVER_V2,available};
        s.units[4]={1,FW_FRONT,available|UNIT_LOCAL};
        scan.showInventory(s);
        auto *table=scan.findChild<QTableWidget *>("busUnits");
        auto *choose=scan.findChild<QPushButton *>("chooseBusFirmware");
        QCOMPARE(table->item(0,2)->text(),"Master");
        QCOMPARE(table->item(0,4)->text(),"Bus update");
        table->selectRow(0);
        QVERIFY(choose->isEnabled() && scan.address()==1);
        QVERIFY(scan.findChild<QLabel *>("scanStatus")->text().contains("SYNC"));
        BusConfirmation single(scan,"driver.ascfw",image);
        const auto info=single.findChild<QLabel *>("holdRequirements")->text();
        QVERIFY(info.contains("master-capable B3") && info.contains("ISP") && info.contains("extended holds"));
        table->selectionModel()->select(table->model()->index(1,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QCOMPARE(scan.targets(),QByteArray::fromHex("0102"));
        QVERIFY(choose->isEnabled() && scan.profile()==FW_DRIVER_V2);
        BusConfirmation wrong(scan,"driver.ascfw",groupImage(FW_DRIVER_V2));
        QVERIFY(!wrong.findChild<QCheckBox *>("stationConfirmed")->isEnabled());
        BusConfirmation group(scan,"driver.ascfw",image);
        QVERIFY(group.findChild<QCheckBox *>("stationConfirmed")->isEnabled());
        s.units[4].flags|=UNIT_MASTER;
        scan.showInventory(s);
        table->selectRow(0);
        QVERIFY(!choose->isEnabled()); // Two masters cannot pass preflight.
    }
    void finnpaHoldParticipant() {
        CommClass port;
        BusScanDialog scan(port);
        auto *table=scan.findChild<QTableWidget *>("busUnits");
        auto *choose=scan.findChild<QPushButton *>("chooseBusFirmware");
        auto *status=scan.findChild<QLabel *>("scanStatus");
        constexpr quint8 peer=UNIT_FRESH|UNIT_INFO|UNIT_HOLD;
        constexpr quint8 driver=peer|UNIT_LOADER|UNIT_IMAGE;
        BusInventory s;
        s.local=7; s.limit=25; s.total=5;
        s.units[1]={2,FW_DRIVER_V2,driver|UNIT_MASTER};
        s.units[2]={3,FW_DRIVER_V2,driver};
        s.units[7]={1,FW_FRONT,peer|UNIT_LOCAL};
        s.units[13]={10,0,peer};
        s.units[18]={4,0,peer}; // Passive bench adapter retains its own label.
        scan.showInventory(s);
        QCOMPARE(table->item(3,1)->text(),"FinnPA");
        QCOMPARE(table->item(3,4)->text(),"Hold only");
        QCOMPARE(table->item(4,4)->text(),"Check loader");
        QVERIFY(!s.units[13].selectable(13));
        table->selectRow(3);
        QVERIFY(!choose->isEnabled() && status->text().contains("ISP"));
        table->clearSelection();
        const auto image=sample(FW_DRIVER_V2,{},true,FW_DRIVER_V2,270,"OASCM1");
        for(int row:{0,1}) {
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
            QVERIFY(choose->isEnabled());
            BusConfirmation confirm(scan,"driver.ascfw",image);
            QCOMPARE(confirm.targets,QByteArray::fromHex(row ? "0102" : "01"));
            QCOMPARE(confirm.roster,BusUpdate::addresses("1,2,7,13,18"));
            QVERIFY(confirm.findChild<QCheckBox *>("stationConfirmed")->isEnabled());
        }
        table->selectionModel()->select(table->model()->index(3,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QVERIFY(!choose->isEnabled());
        for(auto flag:{UNIT_HOLD,UNIT_FRESH,UNIT_INFO,UNIT_CONFLICT}) {
            s.units[13].flags=peer^flag;
            scan.showInventory(s);
            table->selectRow(0);
            QVERIFY(!choose->isEnabled());
            QCOMPARE(table->item(3,4)->text(),flag==UNIT_HOLD ? "No hold" : flag==UNIT_FRESH ?
                     "Cached only" : flag==UNIT_INFO ? "PING only" : "Conflict");
            if(flag==UNIT_HOLD)
                QVERIFY(status->text().contains("FinnPA 13") && status->text().contains("PTT") && status->text().contains("ISP"));
        }
    }
    void driverMasterTransfers() {
        const auto image=sample(FW_DRIVER_V2,{},true,FW_DRIVER_V2,270,"OASCM1");
        const auto roster=BusUpdate::addresses("1,2,4,15");
        for(bool single:{false,true}) for(bool recovery:{false,true}) {
            GroupPanel device;
            device.single=single;
            device.held=device.isolated=recovery;
            CommClass serial(&device);
            BusUpdate bus(serial);
            const auto targets=BusUpdate::addresses(single ? "1" : "1,2,15",1);
            bool isolated=false;
            if(recovery) {
                // A held gateway can return an empty inventory while only
                // the admitted driver loader is producing SYNC.
                BusScanDialog scan(serial);
                scan.scan();
                QTRY_VERIFY(!serial.isBusy());
                scan.findChild<QPushButton *>("recoverUpdate")->click();
                QVERIFY(scan.recovering() && scan.addresses().isEmpty());
                BusConfirmation confirm(scan,"driver.ascfw",image);
                confirm.findChild<QLineEdit *>("recoveryTargets")->setText(BusUpdate::addressText(targets));
                confirm.findChild<QLineEdit *>("recoveryStation")->setText(BusUpdate::addressText(roster));
                QVERIFY(confirm.findChild<QLabel *>("holdRequirements")->text().contains("loader alone"));
                QCOMPARE(confirm.targets,targets);
                QCOMPARE(confirm.roster,roster);
                confirm.findChild<QCheckBox *>("stationConfirmed")->click();
                confirm.findChild<QCheckBox *>("motorIsolation")->click();
                QVERIFY(confirm.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
                isolated=confirm.isolationConfirmed();
            }
            QSignalSpy done(&bus,&BusUpdate::completed),error(&serial,&CommClass::failed);
            QVERIFY(!bus.start(groupImage(FW_DRIVER_V2),targets,roster,isolated));
            QCOMPARE(device.calls,0);
            QVERIFY(bus.start(image,targets,roster,isolated));
            QTRY_VERIFY(!done.isEmpty() || !error.isEmpty());
            QVERIFY2(error.isEmpty(),qPrintable(serial.errorString()));
            QCOMPARE(done.size(),1);
            QCOMPARE(quint8(device.opening[6]),quint8(single ? 1 : GW_GROUP_TARGET));
            if(!single) QCOMPARE(device.opening.mid(16,3),QByteArray::fromHex("012080"));
            QCOMPARE(device.opening.mid(single ? 16 : 19,roster.size()),roster);
            QCOMPARE(device.data,image.mid(FW_HEADER).leftJustified(512,char(0xff)));
        }
        for(bool single:{false,true}) {
            GroupPanel device;
            device.single=single;
            device.fault=GroupPanel::Unsupported;
            device.problemAddress=single ? 1 : 2;
            CommClass serial(&device);
            BusUpdate bus(serial);
            QSignalSpy error(&serial,&CommClass::failed);
            QVERIFY(bus.start(image,BusUpdate::addresses(single ? "1" : "1,2",1),roster));
            QTRY_COMPARE(error.size(),1);
            QVERIFY(serial.errorString().contains("SYNC master"));
            QVERIFY(serial.errorString().contains("extended hold"));
            QVERIFY(serial.errorString().contains(QString("Address %1").arg(device.problemAddress)));
            QVERIFY(device.data.isEmpty() && !bus.isActive() && !serial.isOpen());
        }
    }
    void calibratedSelectionAndMotorIsolation() {
        CommClass port;
        BusScanDialog scan(port);
        BusInventory s;
        const quint8 flags=UNIT_INFO|UNIT_FRESH|UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
        s.local=1; s.limit=32; s.total=6;
        s.units[1]={1,FW_FRONT,flags|UNIT_MASTER|UNIT_LOCAL};
        s.units[2]={2,FW_DRIVER_V2,flags};
        s.units[10]={4,FW_RS232_ALFASPID,flags};
        s.units[16]={6,FW_PICKUP_V1_1,flags};
        s.units[17]={6,FW_PICKUP_V1_2,flags};
        s.units[31]={6,FW_PICKUP_V1_1,flags};
        scan.showInventory(s);
        auto *table=scan.findChild<QTableWidget *>("busUnits");
        auto *choose=scan.findChild<QPushButton *>("chooseBusFirmware");
        auto toggle=[&](int row) {
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Toggle|QItemSelectionModel::Rows);
        };
        toggle(3); toggle(4);
        QVERIFY(!choose->isEnabled() && !scan.profile());
        toggle(4); toggle(5);
        QVERIFY(choose->isEnabled() && scan.profile()==FW_PICKUP_V1_1);
        QVERIFY(scan.findChild<QLabel *>("scanStatus")->text().contains("sensor_unit_PICKUP_UNIT_ID_1.ascfw"));
        BusConfirmation wrong(scan,"wrong.ascfw",groupImage(FW_PICKUP_V1_2));
        QVERIFY(!wrong.findChild<QCheckBox *>("stationConfirmed")->isEnabled());
        QVERIFY(!wrong.findChild<QLabel *>("selectionError")->text().isEmpty());
        table->selectRow(5);
        BusConfirmation high(scan,"pickup.ascfw",groupImage(FW_PICKUP_V1_1));
        QVERIFY(high.findChild<QLabel *>("holdRequirements")->text().contains("above address 25"));
        // A non-target RS-232 adapter also requires isolated motor power.
        for(int row:{1,2}) {
            table->selectRow(row);
            QCOMPARE(scan.targets().size(),1);
            const auto type=scan.profile();
            BusConfirmation confirm(scan,BusUpdate::firmwareName(type),groupImage(type));
            auto *ack=confirm.findChild<QCheckBox *>("stationConfirmed");
            auto *isolation=confirm.findChild<QCheckBox *>("motorIsolation");
            auto *start=confirm.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            QVERIFY(ack && isolation && !start->isEnabled() && !confirm.isolationConfirmed());
            ack->click();
            QVERIFY(!start->isEnabled());
            isolation->click();
            QVERIFY(start->isEnabled() && confirm.isolationConfirmed());
            ack->click();
            QVERIFY(!start->isEnabled());
        }
    }
    void groupSelection() {
        CommClass port;
        BusScanDialog scan(port);
        BusInventory s;
        s.local=1; s.limit=26; s.total=6;
        constexpr quint8 available=UNIT_FRESH|UNIT_INFO|UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
        s.units[1]={1,FW_FRONT,available|UNIT_MASTER|UNIT_LOCAL};
        s.units[2]={2,FW_DRIVER_V2,available};
        s.units[3]={3,FW_DRIVER_V2,available};
        s.units[4]={4,FW_GENIO_SK3W,available};
        s.units[5]={2,FW_DRIVER_V2,quint8(available&~UNIT_LOADER)};
        s.units[6]={2,0,available};
        scan.showInventory(s);
        auto *table=scan.findChild<QTableWidget *>("busUnits");
        auto *choose=scan.findChild<QPushButton *>("chooseBusFirmware");
        auto *status=scan.findChild<QLabel *>("scanStatus");
        QCOMPARE(table->selectionMode(),QAbstractItemView::ExtendedSelection);
        auto toggle=[&](int row) {
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Toggle|QItemSelectionModel::Rows);
        };
        toggle(2); toggle(1);
        QVERIFY(choose->isEnabled());
        QCOMPARE(scan.targets(),QByteArray::fromHex("0203"));
        QCOMPARE(scan.profile(),FW_DRIVER_V2);
        QCOMPARE(scan.address(),0);
        BusConfirmation confirm(scan,"driver.ascfw",groupImage(FW_DRIVER_V2));
        QVERIFY(!confirm.isolationConfirmed());
        QCOMPARE(confirm.targets,scan.targets());
        QCOMPARE(confirm.roster,QByteArray::fromHex("010203040506"));
        auto *ack=confirm.findChild<QCheckBox *>();
        auto *start=confirm.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(!start->isEnabled());
        ack->click();
        QVERIFY(start->isEnabled());
        QVERIFY(confirm.findChildren<QLineEdit *>().isEmpty());
        for(int row:{0,3,4,5}) {
            toggle(row);
            QVERIFY(!choose->isEnabled());
            QCOMPARE(scan.profile(),0);
            QVERIFY(status->text().contains(row==3 ? "different hardware profiles" : "cannot be programmed"));
            toggle(row);
            QVERIFY(choose->isEnabled());
        }
        scan.showInventory(s);
        QVERIFY(scan.targets().isEmpty() && !choose->isEnabled());
    }
    void recoveryLists() {
        Panel device;
        device.held=true;
        CommClass port(&device);
        BusScanDialog scan(port);
        scan.scan();
        QTRY_VERIFY(!port.isBusy());
        scan.findChild<QPushButton *>("recoverUpdate")->click();
        QVERIFY(scan.recovering());
        BusConfirmation confirm(scan,"driver.ascfw",groupImage(FW_DRIVER_V2));
        auto *targets=confirm.findChild<QLineEdit *>("recoveryTargets");
        auto *roster=confirm.findChild<QLineEdit *>("recoveryStation");
        auto *start=confirm.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        auto *ack=confirm.findChild<QCheckBox *>("stationConfirmed");
        auto *isolation=confirm.findChild<QCheckBox *>("motorIsolation");
        QVERIFY(isolation && !isolation->isEnabled());
        auto *error=confirm.findChild<QLabel *>("selectionError");
        QVERIFY(targets && roster && error && !ack->isEnabled() && !start->isEnabled());
        roster->setText("4, 6, 12, 14");
        for(auto text:{"12,12","12,13","12,4","16,6","12,,6","12,","12,0","12,1","-2","65538"}) {
            targets->setText(text);
            QVERIFY(!ack->isEnabled() && !start->isEnabled() && !error->text().isEmpty());
        }
        targets->setText("12, 6");
        QVERIFY(ack->isEnabled() && error->text().isEmpty());
        ack->click();
        QVERIFY(!start->isEnabled() && !isolation->isChecked());
        isolation->click();
        QVERIFY(start->isEnabled());
        QCOMPARE(confirm.targets,QByteArray::fromHex("060c"));
        QCOMPARE(confirm.roster,QByteArray::fromHex("04060c0e"));
        roster->setText("6, 12, 14"); // Missing panel.
        QVERIFY(!start->isEnabled() && !ack->isEnabled() && !ack->isChecked());
        QVERIFY(!confirm.isolationConfirmed());
        roster->setText("6, 12, 4, 25"); // Address outside the schedule.
        QVERIFY(!ack->isEnabled());
        roster->setText("6, 12, 4");
        QVERIFY(ack->isEnabled() && !start->isEnabled());
        targets->setText("12");
        ack->click();
        QVERIFY(!start->isEnabled() && !isolation->isChecked());
        isolation->click();
        QVERIFY(start->isEnabled());
        QCOMPARE(confirm.targets,QByteArray::fromHex("0c"));
    }
    void rejectedGroupInputs() {
        GroupPanel device;
        CommClass serial(&device);
        BusUpdate bus(serial);
        const auto image=groupImage(FW_DRIVER_V2);
        const auto targets=BusUpdate::addresses("2,12"),roster=BusUpdate::addresses("2,4,12");
        QVERIFY(!bus.start(sample(FW_DRIVER_V2),targets,roster));
        QVERIFY(!bus.start(sample(FW_DRIVER_V2,{},true,FW_GENIO_PA),targets,roster));
        QVERIFY(!bus.start(groupImage(FW_GENIO_SJ2W),targets,roster));
        QVERIFY(!bus.start(image,targets,targets));
        QVERIFY(!bus.start(image,targets,BusUpdate::addresses("2,4,10")));
        QVERIFY(!bus.start(image,QByteArray::fromHex("0202"),roster));
        QVERIFY(!bus.start(image,QByteArray::fromHex("020000"),roster));
        QVERIFY(!bus.start(image,QByteArray(),roster));
        QVERIFY(!serial.isBusy() && serial.pendingFrames().isEmpty() && !device.calls);
    }
    void individualTransfers() {
        for(quint8 type:busProfiles) {
            GroupPanel device;
            device.single=true;
            CommClass serial(&device);
            BusUpdate bus(serial);
            const auto image=groupImage(type);
            const quint8 address=type==FW_PICKUP_V1_1 || type==FW_PICKUP_V1_2 ? 31 : 12;
            const auto roster=QByteArray(1,char(1))+char(address);
            QSignalSpy done(&bus,&BusUpdate::completed),error(&serial,&CommClass::failed);
            device.isolated=FW_IS_SERIAL(type);
            if(device.isolated) QVERIFY(!bus.start(image,address,roster));
            QVERIFY(bus.start(image,address,roster,device.isolated));
            QTRY_VERIFY(!done.isEmpty() || !error.isEmpty());
            QVERIFY2(error.isEmpty(),qPrintable(serial.errorString()));
            QCOMPARE(done.size(),1);
            QCOMPARE(device.opening.mid(6,2),QByteArray(1,char(address))+char(type));
            QCOMPARE(device.opening.mid(16,roster.size()),roster);
            QCOMPARE(device.data,image.mid(FW_HEADER).leftJustified(512,char(0xff)));
        }
    }
    void groupTransfers() {
        for(quint8 type:busProfiles) {
            GroupPanel device;
            CommClass serial(&device);
            BusUpdate bus(serial);
            const auto image=groupImage(type);
            const bool upper=type==FW_GENIO_SJ2W || type==FW_ROTATOR_SJ2W || FW_IS_SERIAL(type);
            const bool v1=type==FW_PICKUP_V1_1 || type==FW_PICKUP_V1_2;
            const auto targets=BusUpdate::addresses(v1 ? "16,25,31" : upper ? "10,12,25" : "2,12,15");
            const auto roster=QByteArray::fromHex("01")+targets+QByteArray::fromHex("e6");
            QSignalSpy done(&bus,&BusUpdate::completed),progress(&bus,&BusUpdate::progress),error(&serial,&CommClass::failed);
            device.isolated=FW_IS_SERIAL(type);
            if(device.isolated) QVERIFY(!bus.start(image,targets,roster));
            QVERIFY(bus.start(image,targets,roster,device.isolated));
            QTRY_VERIFY(!done.isEmpty() || !error.isEmpty());
            QVERIFY2(error.isEmpty(),qPrintable(serial.errorString()));
            QCOMPARE(done.size(),1);
            QCOMPARE(device.opening.mid(6,2),QByteArray(1,char(255))+char(type));
            QCOMPARE(device.opening.mid(8,8),image.mid(8,8));
            QCOMPARE(device.opening.mid(16,3),QByteArray::fromHex(v1 ? "018200" : upper ? "000580" : "012400"));
            QCOMPARE(device.opening.mid(19,roster.size()),roster);
            QCOMPARE(device.data,image.mid(FW_HEADER).leftJustified(512,char(0xff)));
            QCOMPARE(progress.first().at(5).toBool(),true);
            QCOMPARE(progress.last().at(0).toInt(),int(GW_COMMIT));
            QCOMPARE(progress.last().at(3).toInt(),1); // Last page pending confirmation.
            QCOMPARE(progress.last().at(4).toInt(),2);
            QVERIFY(!bus.isActive() && serial.isOpen());
        }
    }
    void isolationRefusal() {
        for(bool single:{false,true}) for(bool isolated:{false,true}) {
            GroupPanel device;
            device.single=single;
            device.isolated=isolated;
            device.fault=isolated ? GroupPanel::OldGateway : GroupPanel::NeedsIsolation;
            CommClass serial(&device);
            BusUpdate bus(serial);
            QSignalSpy error(&serial,&CommClass::failed);
            const auto targets=BusUpdate::addresses(single ? "2" : "2,3",1);
            QVERIFY(bus.start(groupImage(FW_DRIVER_V2),targets,BusUpdate::addresses("1,2,3,10"),isolated));
            QTRY_COMPARE(error.size(),1);
            QVERIFY(serial.errorString().contains("isolation"));
            QVERIFY(serial.errorString().contains(isolated ? "gateway firmware" : "10"));
            QVERIFY(!bus.isActive() && !serial.isOpen() && device.data.isEmpty());
            QCOMPARE(device.calls,1); // No fallback to a legacy OPEN.
        }
    }
    void groupProgress() {
        BusProgress dialog(nullptr);
        auto shows=[&](const QString &text) {
            for(auto *label:dialog.findChildren<QLabel *>()) if(label->text().contains(text)) return true;
            return false;
        };
        dialog.setBoard(FW_GENIO_SJ2W,BusUpdate::addresses("25, 10, 12"),"rotator.ascfw");
        dialog.setProgress(GW_HOLD,2,5,0,9,true);
        QVERIFY(shows("3 targets") && shows("10, 12, 25") && shows("2 of 5 units"));
        QVERIFY(shows("Checking group support") && !shows("Requesting station hold"));
        dialog.setProgress(GW_HOLD,4,5,0,9);
        QVERIFY(shows("Requesting station hold") && !shows("Checking group support"));
        dialog.setProgress(GW_COMMIT,5,5,8,9);
        QVERIFY(shows("8 of 9 pages verified by all targets") && shows("89%"));
        dialog.setProgress(GW_RELEASE,3,5,9,9);
        QVERIFY(shows("Confirming release") && shows("3 of 5 units") && shows("100%"));
        dialog.setBoard(FW_DRIVER_V2,2,"driver.ascfw");
        dialog.setProgress(GW_WRITE,5,5,1,7);
        QVERIFY(shows("Bus address 2") && !shows("all targets"));
    }
    void rejectedGroupReplies() {
        for(auto fault:{GroupPanel::WrongMask,GroupPanel::WrongSession,GroupPanel::WrongTarget,GroupPanel::Unsupported,
                        GroupPanel::OldGateway,GroupPanel::FlashError,GroupPanel::MissingRelease,GroupPanel::WrongCrc,GroupPanel::EarlyDone}) {
            GroupPanel device;
            device.fault=fault;
            CommClass serial(&device);
            BusUpdate bus(serial);
            QSignalSpy done(&bus,&BusUpdate::completed),error(&serial,&CommClass::failed);
            QVERIFY(bus.start(groupImage(FW_DRIVER_V2),BusUpdate::addresses("6,12"),BusUpdate::addresses("4,6,12")));
            QTRY_COMPARE(error.size(),1);
            QVERIFY(done.isEmpty() && !bus.isActive() && !serial.isOpen());
            if(fault!=GroupPanel::MissingRelease && fault!=GroupPanel::WrongCrc) QVERIFY(device.data.isEmpty());
            if(fault==GroupPanel::Unsupported || fault==GroupPanel::FlashError) QVERIFY(serial.errorString().contains("12"));
            if(fault==GroupPanel::Unsupported) QVERIFY(serial.errorString().contains("B2"));
            if(fault==GroupPanel::OldGateway) QVERIFY(serial.errorString().contains("gateway firmware"));
        }
    }
    void discovery() {
        Panel device;
        CommClass serial(&device);
        BusScanDialog scan(serial);
        scan.show();
        scan.scan();
        auto *table=scan.findChild<QTableWidget *>("busUnits");
        auto *choose=scan.findChild<QPushButton *>("chooseBusFirmware");
        QVERIFY(table && choose);
        QTRY_COMPARE(table->rowCount(),3);
        QCOMPARE(device.scanCalls,3);
        QCOMPARE(table->item(0,2)->text(),QString("Main box · Master"));
        QCOMPARE(scan.addresses(),QString("4, 6, 12"));
        table->selectRow(0);
        QVERIFY(!choose->isEnabled());
        table->selectRow(2);
        QCOMPARE(scan.address(),12);
        QCOMPARE(scan.profile(),FW_DRIVER_V2);
        QVERIFY(choose->isEnabled());
        device.bad=true;
        scan.scan();
        QTRY_COMPARE(device.scanCalls,4);
        QTRY_VERIFY(!serial.isBusy());
        QVERIFY(!table->rowCount() && !choose->isEnabled());
        device.bad=false; device.held=true;
        scan.scan();
        QTRY_COMPARE(device.scanCalls,5);
        QTRY_VERIFY(!serial.isBusy());
        QVERIFY(!choose->isEnabled() && !table->rowCount());
    }
    void automaticBoxCheck() {
        for(quint8 target:{FW_FRONT,FW_MOTHERBOARD}) {
            Panel device;
            CommClass serial(&device);
            BusScanDialog check(serial);
            check.checkBoxFirmware("selected.ascfw",sample(target,{{WMV_DRIVER,2}}));
            check.show();
            auto *table=check.findChild<QTableWidget *>("busUnits");
            auto *review=check.findChild<QCheckBox *>("reviewedBus");
            auto *next=check.findChild<QPushButton *>("chooseBusFirmware");
            QVERIFY(table && review && next && !next->isEnabled());
            QTRY_COMPARE(table->rowCount(),target==FW_FRONT ? 2 : 3);
            QCOMPARE(device.scanCalls,3);
            QCOMPARE(table->item(0,0)->text(),"12");
            QCOMPARE(table->item(0,2)->text(),"1");
            QCOMPARE(table->item(0,3)->text(),"2");
            QCOMPARE(table->item(0,5)->text(),"Update · bus");
            QCOMPARE(table->item(1,5)->text(),"Compatible");
            if(target==FW_MOTHERBOARD) QCOMPARE(table->item(1,1)->text(),"Local front panel");
            QVERIFY(check.findChild<QLabel *>("scanSummary")->text().contains("You need to update these boards"));
            QVERIFY(!next->isEnabled());
            review->click();
            QVERIFY(next->isEnabled());
            check.scan();
            QVERIFY(!next->isEnabled() && !review->isChecked());
            QTRY_COMPARE(device.scanCalls,6);
            QTRY_VERIFY(!serial.isBusy());
            review->click();
            next->click();
            QCOMPARE(check.result(),int(QDialog::Accepted));
        }
    }
    void olderGatewayAndFailedScans() {
        Panel device;
        device.olderPanel=true;
        CommClass serial(&device);
        QTemporaryDir kit;
        QFile driver(kit.filePath("driver_unit_v2.ascfw"));
        QVERIFY(driver.open(QIODevice::WriteOnly));
        driver.write(sample(FW_DRIVER_V2));
        driver.close();
        BusScanDialog check(serial);
        check.checkBoxFirmware(kit.filePath("front_panel.ascfw"),sample(FW_FRONT));
        check.show();
        auto *table=check.findChild<QTableWidget *>("busUnits");
        auto *next=check.findChild<QPushButton *>("chooseBusFirmware");
        auto *review=check.findChild<QCheckBox *>("reviewedBus");
        QTRY_COMPARE(table->rowCount(),2);
        QCOMPARE(device.scanCalls,4);
        QCOMPARE(table->item(1,5)->text(),"Check · image differs");
        QCOMPARE(table->item(0,2)->text(),"—");
        QVERIFY(!next->isEnabled() && review->isVisible());
        device.bad=true;
        check.scan();
        QTRY_COMPARE(device.scanCalls,5);
        QTRY_VERIFY(!serial.isBusy());
        QVERIFY(!next->isEnabled() && !review->isVisible() && !table->rowCount());
        device.bad=device.olderPanel=false;
        device.held=true;
        check.scan();
        QTRY_COMPARE(device.scanCalls,6);
        QTRY_VERIFY(!serial.isBusy());
        QVERIFY(!next->isEnabled() && !check.findChild<QPushButton *>("recoverUpdate")->isVisible());
        check.reject();
        QCOMPARE(check.result(),int(QDialog::Rejected));
    }
    void mixedStation() {
        CommClass offline;
        BusScanDialog check(offline);
        check.checkBoxFirmware("panel.ascfw",sample(FW_FRONT));
        auto *summary=check.findChild<QLabel *>("scanSummary");
        auto *table=check.findChild<QTableWidget *>("busUnits");
        BusInventory s;
        s.local=4; s.limit=25; s.total=1;
        const quint8 fresh=UNIT_FRESH|UNIT_INFO;
        s.units[4]={1,FW_FRONT,fresh|UNIT_LOCAL|UNIT_MASTER,0,1};
        check.showInventory(s);
        QVERIFY(summary->text().contains("could not"));
        s.units[6]={10,0,fresh,0,1}; // ISP-only FinnPA, no installed CRC.
        s.total=2;
        check.showInventory(s);
        QCOMPARE(table->item(0,5)->text(),"Compatible");
        QVERIFY(summary->text().contains("match"));
        s.units[7]={6,0,fresh,0,2}; // Newer breaking revisions also need attention.
        s.units[8]={4,FW_DRIVER_V2,fresh,0,1};
        s.units[9]={2,FW_DRIVER_V2,fresh|UNIT_CONFLICT,0,1};
        s.units[10]={2,FW_DRIVER_V2,UNIT_FRESH,0,1};
        s.units[11]={3,FW_DRIVER_V2,0,0,1};
        s.total=7;
        check.showInventory(s);
        QCOMPARE(table->item(0,5)->text(),"Update · ISP");
        QCOMPARE(table->item(1,5)->text(),"Unknown profile");
        QCOMPARE(table->item(2,5)->text(),"Address conflict");
        QCOMPARE(table->item(3,5)->text(),"PING only");
        QCOMPARE(table->item(4,5)->text(),"Cached only");
        BusScanDialog oldFile(offline);
        oldFile.checkBoxFirmware("old.ascfw",sample(FW_FRONT,{},false));
        oldFile.showInventory(s);
        QVERIFY(oldFile.findChild<QLabel *>("scanSummary")->text().contains("could not"));
    }
    void rotatorAndMeterUpgrade() {
        CommClass offline;
        BusScanDialog check(offline);
        const auto image=sample(FW_FRONT,{{WMV_ROTATOR,2},{WMV_SJ2W_GENIO,2},{WMV_PICKUP,3}});
        check.checkBoxFirmware("front_panel.ascfw",image);
        constexpr quint8 fresh=UNIT_FRESH|UNIT_INFO;
        constexpr quint8 loadable=fresh|UNIT_IMAGE|UNIT_HOLD|UNIT_LOADER;
        BusInventory s;
        s.local=7; s.limit=25; s.total=6;
        s.units[7]={1,FW_FRONT,loadable|UNIT_LOCAL|UNIT_MASTER,0,1};
        s.units[3]={3,FW_DRIVER_V2,loadable,0xaabbccdd,1};
        s.units[5]={4,FW_GENIO_SK3W,loadable,0,1};
        s.units[12]={4,FW_GENIO_SJ2W,loadable,0,1};
        s.units[15]={6,0,fresh,0,1};
        s.units[18]={4,0,fresh,0,1};
        check.showInventory(s);
        auto *table=check.findChild<QTableWidget *>("busUnits");
        QCOMPARE(table->rowCount(),5);
        QVERIFY(check.findChild<QLabel *>("scanSummary")->text().contains("12, 15, 18"));
        QCOMPARE(table->item(0,5)->text(),"Update · bus blocked");
        QCOMPARE(table->item(1,1)->text(),"Power meter pickup");
        QCOMPARE(table->item(1,3)->text(),"3");
        QCOMPARE(table->item(1,5)->text(),"Update · ISP");
        QCOMPARE(table->item(2,1)->text(),"Rotator");
        QCOMPARE(table->item(2,5)->text(),"Update · ISP");
        QCOMPARE(table->item(3,0)->text(),"3");
        QCOMPARE(table->item(3,5)->text(),"Compatible");
        QCOMPARE(table->item(4,5)->text(),"Compatible");
        s.units[15]={6,FW_PICKUP_V2_80M,loadable,0,1};
        s.units[18]={4,FW_RS232_GREEN_HERON,loadable,0,1};
        check.showInventory(s);
        QCOMPARE(table->item(1,1)->text(),BusUpdate::boardName(FW_PICKUP_V2_80M));
        QCOMPARE(table->item(2,1)->text(),BusUpdate::boardName(FW_RS232_GREEN_HERON));
        for(int row:{0,1,2}) QCOMPARE(table->item(row,5)->text(),"Update · bus");
        s.units.remove(15);
        s.units.remove(18);
        s.total=4;
        check.showInventory(s);
        QCOMPARE(table->item(0,5)->text(),"Update · bus");
    }
    void builtBoxRequirements() {
        const auto directory=qEnvironmentVariable("OPENASC_UPDATE_DIR");
        if(directory.isEmpty()) QSKIP("Set OPENASC_UPDATE_DIR to check the built pair too");
        for(const auto *file:{"front_panel.ascfw","motherboard.ascfw"}) {
            QFile f(QDir(directory).filePath(file));
            QVERIFY(f.open(QIODevice::ReadOnly));
            Panel device;
            CommClass serial(&device);
            BusScanDialog check(serial);
            check.checkBoxFirmware(f.fileName(),f.readAll());
            check.show();
            auto *table=check.findChild<QTableWidget *>("busUnits");
            QTRY_VERIFY(table->rowCount()>=2);
            for(int i=0;i<table->rowCount();++i) {
                const bool driver=table->item(i,0)->text()=="12";
                const auto expected=wmv_compat_revision(driver ? 2 : 1,driver ? FW_DRIVER_V2 : FW_FRONT);
                QCOMPARE(table->item(i,3)->text(),QString::number(expected));
            }
        }
        // USB-only kits may omit bus images. Check both package and build layouts.
        QDir bus(directory);
        if(bus.dirName()=="updates") bus.cd("../bus-updates");
        for(quint8 type:busProfiles) {
            QFile f(bus.filePath(BusUpdate::firmwareName(type)));
            if(!f.exists()) continue;
            QVERIFY(f.open(QIODevice::ReadOnly));
            const auto image=f.readAll();
            QVERIFY(image.size()>=FW_HEADER);
            QCOMPARE(quint8(image[5]),type);
            if(type==FW_DRIVER_V2) {
                const auto issue=BusUpdate::selectionError(image,BusUpdate::addresses("1,2"),BusUpdate::addresses("1,2,4"));
                QVERIFY2(issue.isEmpty(),qPrintable(issue));
            }
            const bool v1=type==FW_PICKUP_V1_1 || type==FW_PICKUP_V1_2;
            const auto targets=BusUpdate::addresses(v1 ? "16,31" : "10,12");
            const auto error=BusUpdate::selectionError(image,targets,QByteArray(1,char(4))+targets);
            QVERIFY2(error.isEmpty(),qPrintable(f.fileName()+" "+error));
        }
    }
    void incompleteScan() {
        BusInventory s;
        s.nonce=55;
        QByteArray packet(SCAN_REPLY,0);
        auto *p=reinterpret_cast<quint8 *>(packet.data());
        p[0]=FW_BUS_VERSION; p[1]=SCAN_READY; p[6]=1; p[7]=255; p[9]=2;
        p[11]=1; p[12]=1; p[13]=FW_FRONT;
        p[14]=UNIT_FRESH|UNIT_LOCAL|UNIT_MASTER|UNIT_INFO|UNIT_HOLD;
        p[19]=230; p[20]=6; p[22]=UNIT_FRESH;
        fw_put(p+2,56); fw_put(p+35,fw_crc(p,35));
        QCOMPARE(s.append(packet),int(SCAN_INVALID));
        fw_put(p+2,55); fw_put(p+35,fw_crc(p,35));
        QCOMPARE(s.append(packet),int(SCAN_READY));
        QCOMPARE(s.addresses(),QString("1, 230"));
        QVERIFY(!s.blocker().isEmpty());
        s.units[230].flags|=UNIT_INFO;
        QVERIFY(!s.blocker().isEmpty());
        s.units[230].flags|=UNIT_HOLD;
        QVERIFY(s.blocker().isEmpty());
        s.units[230].flags|=UNIT_CONFLICT;
        QVERIFY(!s.blocker().isEmpty());
        s.units[230].flags&=~UNIT_CONFLICT;
        s.warnings=SCAN_OVERFLOW;
        QVERIFY(!s.blocker().isEmpty());
        QCOMPARE(s.append(packet),int(SCAN_INVALID));
    }
    void endToEnd() {
        Panel device;
        CommClass serial(&device);
        BusUpdate bus(serial);
        const auto image=sample(FW_DRIVER_V2),list=BusUpdate::addresses("4,6,12");
        QSignalSpy done(&bus,&BusUpdate::completed),progress(&bus,&BusUpdate::progress),error(&serial,&CommClass::failed);
        QVERIFY(!bus.start(image,1,list));
        QVERIFY(!bus.start(image,12,QByteArray::fromHex("040c0c")));
        QVERIFY(!bus.start(image,12,QByteArray::fromHex("0400ff0c")));
        QVERIFY(bus.start(image,12,list));
        QVERIFY(!bus.start(image,12,list));
        QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty() || !error.isEmpty(),15000);
        QVERIFY2(error.isEmpty(),qPrintable(error.isEmpty() ? QString() : error.first().first().toString()));
        QVERIFY(!bus.isActive() && serial.isOpen());
        QCOMPARE(done.first().first().toUInt(),fw_get(reinterpret_cast<const quint8 *>(image.constData())+12));
        QVERIFY(sim_verified(reinterpret_cast<const quint8 *>(image.constData())+16,image.size()-16));
        QVERIFY(!progress.isEmpty());
        QCOMPARE(progress.last().at(0).toInt(),int(GW_RELEASE));
        QCOMPARE(progress.last().at(3).toInt(),2);
    }
    void missingReleases() {
        Panel device;
        device.premature=true;
        CommClass serial(&device);
        BusUpdate bus(serial);
        QSignalSpy done(&bus,&BusUpdate::completed),errors(&serial,&CommClass::failed);
        QVERIFY(bus.start(sample(FW_DRIVER_V2),12,BusUpdate::addresses("4,6,12")));
        QTRY_COMPARE(errors.count(),1);
        QVERIFY(!serial.isOpen() && !bus.isActive() && done.isEmpty());
    }
    void damagedReply() {
        Panel device;
        device.bad=true;
        CommClass serial(&device);
        BusUpdate bus(serial);
        QSignalSpy errors(&serial,&CommClass::failed);
        QVERIFY(bus.start(sample(FW_DRIVER_V2),12,BusUpdate::addresses("4,6,12")));
        QTRY_COMPARE(errors.count(),1);
        QVERIFY(!serial.isOpen() && !bus.isActive());
    }
};
QTEST_MAIN(GatewayTest)
#include "busupdate_test.moc"
