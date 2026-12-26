// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "busscan.h"
#include "../../../uC/wmv_bus/compatibility.h"
#include <QCheckBox>
#include <QLabel>
#include <QTableWidget>
#include <QPushButton>
extern "C" {
void sim_start(void);
void sim_scan(const uint8_t *,uint8_t,uint8_t *,uint8_t);
void sim_gateway(const uint8_t *,uint8_t,uint8_t *);
int sim_verified(const uint8_t *,uint32_t);
}

static QByteArray sample(quint8 type,const QMap<int,quint8> &revisions={},bool includeRequirements=true) {
    QByteArray image("OASC",4);
    const bool usb=type==FW_FRONT || type==FW_MOTHERBOARD;
    image.append(char(1)).append(char(type)).append(char(usb ? 0 : FW_BUS_VERSION)).append(9,0);
    image.append(QByteArray::fromHex("0c940200"));
    for(int i=0;i<270;++i) image.append(char(i));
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
        else sim_gateway(p+4,p[3],out);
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
