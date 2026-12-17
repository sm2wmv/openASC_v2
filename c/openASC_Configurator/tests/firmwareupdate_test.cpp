// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "firmwareupdate.h"
#include "../../../uC/bootloader/link.h"
#include "../../../uC/bootloader/update.h"

static QByteArray flash,otherBoard;
extern "C" int replay_usb(const uint8_t *,uint32_t,const uint8_t *,uint32_t);
extern "C" void swap_simulated_boards(void) { flash.swap(otherBoard); }
extern "C" uint8_t flash_read(uint32_t address) {
    return quint8(flash.at(address));
}
extern "C" uint8_t flash_page(uint32_t address,const uint8_t *page) {
    if(address%FW_PAGE || address+FW_PAGE>flash.size()) qFatal("Boot section access");
    memcpy(flash.data()+address,page,FW_PAGE);
    return 1;
}

static QByteArray image(quint8 target,int size) {
    QByteArray b("OASC",4);
    b.append(FW_VERSION).append(char(target)).append(10,0);
    fw_put(reinterpret_cast<uint8_t *>(b.data())+8,size);
    for(int i=0;i<size;i++) b.append(char((i*37)^ (i>>16)));
    b.replace(FW_HEADER,4,QByteArray::fromHex("0c940200"));
    const auto content=b.left(12)+b.mid(FW_HEADER);
    fw_put(reinterpret_cast<uint8_t *>(b.data())+12,
           fw_crc(reinterpret_cast<const uint8_t *>(content.constData()),content.size()));
    return b;
}

// Loop the real Qt serial queue back through the same C flash engine as the MCU.
class Loader : public QIODevice {
public:
    fw_update update{};
    QByteArray incoming,requests,replies;
    quint8 target;
    int writes=0;
    enum Fault { None, WrongTarget, Corrupt, Stale, Legacy, Silent, Verify } fault=None;
    explicit Loader(quint8 board) : target(board) {
        flash=QByteArray(fw_limit(board)+FW_PAGE,char(0xff));
        open(QIODevice::ReadWrite|QIODevice::Unbuffered);
    }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return incoming.size()+QIODevice::bytesAvailable(); }
    qint64 readData(char *data,qint64 max) override {
        const auto n=qMin(max,qint64(incoming.size()));
        memcpy(data,incoming.constData(),n); incoming.remove(0,n); return n;
    }
    qint64 writeData(const char *data,qint64 count) override {
        ++writes;
        const auto *p=reinterpret_cast<const uint8_t *>(data)+4;
        const auto n=quint8(data[3]);
        if(count!=5+n || quint8(data[0])!=0xfe || quint8(data[1])!=0xfe || quint8(data[2])!=FW_COMMAND ||
           quint8(data[count-1])!=0xfd || !fw_request_valid(p,n)) qFatal("Bad request");
        requests.append(data,count);
        if(fault==Silent) return count;
        uint8_t wire[FW_LINK_MAX],decoded[FW_MAX];
        if(target==FW_MOTHERBOARD) {
            const auto length=fw_link_encode(wire,p,n);
            if(fw_link_decode(decoded,wire,length)!=n) qFatal("Internal link framing");
            p=decoded;
        }
        if(fault==Verify && p[6]==FW_FINISH) flash[10]^=1;
        const auto status=fw_process(&update,target,p,n);
        uint8_t result[FW_REPLY];
        fw_reply(result,p,n,status);
        if(fault==WrongTarget) result[5]^=3;
        if(fault==Stale && p[6]==FW_DATA) result[7]^=1;
        fw_put(result+16,fw_crc(result,16));
        if(fault==Corrupt) result[19]^=1;
        QByteArray b=QByteArray::fromHex("fefe");
        b.append(FW_COMMAND).append(char(FW_REPLY)).append(reinterpret_cast<char *>(result),FW_REPLY).append(char(0xfd));
        if(fault==Legacy) b=QByteArray::fromHex("fefefb00fd");
        replies+=b;
        QTimer::singleShot(0,this,[this,b] {
            if(!isOpen()) return;
            incoming=b.left(1); emit readyRead();
            incoming=b.mid(1,8); emit readyRead();
            incoming=b.mid(9); emit readyRead();
        });
        return count;
    }
};

class FirmwareTest : public QObject {
    Q_OBJECT
    void transfer(quint8 target,const QByteArray &file) {
        Loader loader(target);
        CommClass port(&loader);
        FirmwareUpdate sender(port);
        QSignalSpy done(&sender,&FirmwareUpdate::completed),failure(&port,&CommClass::failed);
        QVERIFY(sender.start(file,target));
        QVERIFY(!sender.start(file,target));
        QTRY_VERIFY_WITH_TIMEOUT(!sender.isActive(),20000);
        QCOMPARE(failure.size(),0);
        QCOMPARE(done.size(),1);
        QVERIFY(!port.isOpen());
        QVERIFY(fw_bootable(target));
        QCOMPARE(flash.left(file.size()-FW_HEADER),file.mid(FW_HEADER));
        QCOMPARE(flash.mid(fw_limit(target),FW_HEADER),file.left(FW_HEADER));
        QCOMPARE(loader.writes,3+(file.size()-FW_HEADER+FW_CHUNK-1)/FW_CHUNK);

        // Start again from erased target flash, including the actual front
        // loader's mailbox, stream parser, relay, reply and launch paths.
        const auto verified=flash;
        flash.fill(char(0xff));
        if(target==FW_MOTHERBOARD) {
            const auto panel=image(FW_FRONT,258);
            otherBoard=panel.mid(FW_HEADER).leftJustified(fw_limit(FW_FRONT),char(0xff))+panel.left(FW_HEADER);
            swap_simulated_boards();
            QVERIFY(fw_bootable(FW_FRONT));
        }
        QVERIFY(replay_usb(reinterpret_cast<const uint8_t *>(loader.requests.constData()),loader.requests.size(),
                           reinterpret_cast<const uint8_t *>(loader.replies.constData()),loader.replies.size()));
        if(target==FW_MOTHERBOARD) {
            QVERIFY(fw_bootable(FW_FRONT));
            swap_simulated_boards();
        }
        QCOMPARE(flash,verified);
        QVERIFY(fw_bootable(target));
    }
private slots:
    void fullTransfers() {
        transfer(FW_FRONT,image(FW_FRONT,131074));
        transfer(FW_MOTHERBOARD,image(FW_MOTHERBOARD,65538));
    }
    void builtPackages() {
        const auto directory=qEnvironmentVariable("OPENASC_UPDATE_DIR");
        if(directory.isEmpty()) QSKIP("Set OPENASC_UPDATE_DIR to test the built pair too");
        for(quint8 board : {FW_FRONT,FW_MOTHERBOARD}) {
            QFile f(QDir(directory).filePath(board==FW_FRONT ? "front_panel.ascfw" : "motherboard.ascfw"));
            QVERIFY(f.open(QIODevice::ReadOnly));
            transfer(board,f.readAll());
        }
    }
    void invalidFilesNeverContactDevice() {
        Loader loader(FW_FRONT);
        CommClass port(&loader);
        FirmwareUpdate sender(port);
        auto valid=image(FW_FRONT,500),bad=valid;
        bad[35]^=1;
        for(const auto &file : {QByteArray(),valid.left(15),valid.chopped(1),valid+"x",bad,
                                image(FW_MOTHERBOARD,500),image(FW_FRONT,fw_limit(FW_FRONT)+2)})
            QVERIFY(!sender.start(file,FW_FRONT));
        QCOMPARE(loader.writes,0);
    }
    void interruptedPageAndReconnect() {
        for(quint8 board : {FW_FRONT,FW_MOTHERBOARD}) {
            Loader loader(board);
            CommClass port(&loader);
            FirmwareUpdate sender(port);
            QSignalSpy done(&sender,&FirmwareUpdate::completed),failure(&port,&CommClass::failed);
            const auto file=image(board,782);
            // Cancel once the first page was written, while the next block
            // is still queued. No packet should escape on reconnect.
            auto cancel=connect(&sender,&FirmwareUpdate::progress,this,[&](const QString &,int offset,int) {
                if(offset==FW_PAGE) port.cancel();
            });
            QVERIFY(sender.start(file,board));
            QTRY_COMPARE(failure.size(),1);
            QVERIFY(!sender.isActive() && !port.isOpen() && !fw_bootable(board));
            QCOMPARE(loader.writes,2+FW_PAGE/FW_CHUNK);
            QCOMPARE(flash.left(FW_PAGE),file.mid(FW_HEADER,FW_PAGE));
            QCOMPARE(done.size(),0);
            disconnect(cancel);
            loader.update={};
            QVERIFY(loader.open(QIODevice::ReadWrite|QIODevice::Unbuffered));
            QVERIFY(sender.start(file,board));
            QTRY_COMPARE(done.size(),1);
            QCOMPARE(failure.size(),1);
            QVERIFY(fw_bootable(board));
            QCOMPARE(flash.left(782),file.mid(FW_HEADER));
        }
    }
    void failedRepliesAndCancel() {
        for(auto fault : {Loader::WrongTarget,Loader::Corrupt,Loader::Stale,Loader::Legacy,Loader::Silent,Loader::Verify}) {
            Loader loader(FW_MOTHERBOARD); loader.fault=fault;
            CommClass port(&loader);
            FirmwareUpdate sender(port);
            QSignalSpy done(&sender,&FirmwareUpdate::completed),failure(&port,&CommClass::failed);
            QVERIFY(sender.start(image(FW_MOTHERBOARD,500),FW_MOTHERBOARD));
            if(fault==Loader::Silent) { QTRY_COMPARE(loader.writes,1); port.cancel(); }
            QTRY_COMPARE(failure.size(),1);
            QVERIFY(!sender.isActive() && !port.isOpen() && !fw_bootable(FW_MOTHERBOARD));
            QCOMPARE(done.size(),0);
            QCOMPARE(loader.writes,fault==Loader::Verify ? 19 : fault==Loader::Stale ? 3 : 1);
        }
    }
};
QTEST_GUILESS_MAIN(FirmwareTest)
#include "firmwareupdate_test.moc"
