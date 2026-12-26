// SPDX-License-Identifier: GPL-2.0-or-later
#include <QtTest>
#include <QTemporaryDir>
#include <QBuffer>
#include <QFontDatabase>
#include <QScrollArea>
#include <QScrollBar>
#include "configdocument.h"
#include "mainwindowimpl.h"
#include "submenuimpl.h"
#include "serialports.h"
#include "generic.h"
#include "appearance.h"
#include "../../../uC/config_readback.h"
#include "../../../uC/ext_events.h"
#include "../../../uC/front_panel/radio_interface.h"
#include <cstring>
#include <QScopeGuard>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <aclapi.h>
#endif

static QByteArray frame(int command,const QByteArray &payload={}) {
    QByteArray b=QByteArray::fromHex("fefe"); b+=char(command); b+=char(payload.size()); b+=payload; b+=char(0xfd); return b;
}
static QByteArray withCrc(QByteArray b) {
    const auto crc=config_read_crc(reinterpret_cast<const uint8_t*>(b.constData()),b.size());
    b+=char(crc>>8); b+=char(crc); return b;
}
static void putWord(QByteArray &b,int i,int value) { b[i]=char(value); b[i+1]=char(value>>8); }
static ConfigRecords fixture(int version=CONFIG_READ_VERSION) {
    ConfigRecords records;
    auto add=[&](int kind,int index=0)->QByteArray& {
        auto &b=records[(kind<<8)|index]; b=QByteArray(config_read_size_version(kind,5),0); putWord(b,0,b.size()); return b;
    };
    auto &s=add(CONFIG_RECORD_SETTINGS);
    auto &meter=add(CONFIG_RECORD_METER);
    config_meter_encode(reinterpret_cast<uint8_t*>(meter.data()),5,10,4);
    auto &policy=add(CONFIG_RECORD_RADIO_POLICY);
    config_radio_policy_encode(reinterpret_cast<uint8_t*>(policy.data()),0);
    auto &scaleRecord=add(CONFIG_RECORD_METER_SCALES);
    const uint16_t scales[9]={0,3000,0,0,0,0,10000,0,65535};
    scaleRecord[2]=1;
    for(int i=0;i<9;++i) putWord(scaleRecord,3+2*i,scales[i]);
    scaleRecord=withCrc(scaleRecord.left(21));
    auto &txrx=add(CONFIG_RECORD_TXRX_POLICY);
    config_txrx_policy_encode(reinterpret_cast<uint8_t*>(txrx.data()),0);
    s[2]=7; s[3]=32; s[4]=1;
    for(int i=0;i<21;++i) s[5+i]=char(i);
    for(int i=0;i<9;++i) { s[26+i]=char(20+i); putWord(s,35+2*i,157+13*i); putWord(s,53+2*i,2000+31*i); }
    putWord(s,71,500); putWord(s,73,200); s[76]=4; s[77]=58; s[78]=13; s[79]=2;
    s[80]=1; s[81]=4; s[82]=2; putWord(s,83,31); s[85]=6;
    s.replace(86,12,QByteArray::fromHex("c0a80a05ffffff00c0a80a01")); putWord(s,98,64335); s[100]=1; s[101]=5;
    auto &r=add(CONFIG_RECORD_RADIO); r[2]=5; r[3]=2; r[4]=8; r[5]=2; r[6]=char(148); r[8]=2; r[9]=char(255); r[10]=1;
    auto &p=add(CONFIG_RECORD_PTT); p[26]=char(0x7b);
    for(int i=0;i<3;++i) { for(int j=0;j<7;++j) p[2+8*i+j]=char(1+j+10*i); p[9+8*i]=7; }
    auto &rx=add(CONFIG_RECORD_RX);
    for(int i=0;i<12;++i) {
        const auto label=i==0 ? QByteArray("123") : i==1 ? QByteArray() : QByteArray("RX ")+QByteArray::number(i+1);
        rx[2+i]=char(label.size()); rx.replace(14+13*i,label.size(),label);
        rx[170+i]=3; rx.replace(182+10*i,3,QByteArray::fromHex("01ff00"));
    }
    for(int i=0;i<4;++i) { rx[302+i]=3; rx.replace(306+10*i,3,QByteArray::fromHex("02ff06")); }
    for(int i=0;i<9;++i) {
        auto &b=add(CONFIG_RECORD_BAND,i);
        putWord(b,2,1800+i*3000); putWord(b,4,1900+i*3000); putWord(b,6,1900+i*3000); putWord(b,8,2000+i*3000);
        b[10]=b[11]=3; b.replace(12,3,QByteArray::fromHex("03ff05")); b.replace(27,3,QByteArray::fromHex("04ff05")); putWord(b,42,1<<i);
        auto &a=add(CONFIG_RECORD_ANTENNA,i); putWord(a,62,0xa55a); a[257]=char(i%4);
        for(int j=0;j<4;++j) {
            const auto label=QByteArray("TX ")+QByteArray::number(i)+QByteArray::number(j);
            a[6+j]=char(label.size()); a.replace(10+10*j,label.size(),label); a[50+j]=7;
            a[229+j]=char(18+j); a[233+j]=char(j); putWord(a,237+2*j,450+j); putWord(a,245+2*j,20+j);
            a[2+j]=char(j%2+1);
            auto &sub=add(j%2==0 ? CONFIG_RECORD_ARRAY : CONFIG_RECORD_STACK,i*4+j);
            const int count=j%2==0 ? 8 : 6, width=j%2==0 ? 4 : 10;
            sub[2]=char(count);
            for(int k=0;k<count;++k) {
                const auto label=QByteArray("D")+QByteArray::number(k+1);
                sub.replace(3+width*k,label.size(),label); sub[3+count*width+k]=3;
                sub.replace(3+count*(width+1)+10*k,3,QByteArray::fromHex("05ff07"));
            }
        }
        for(int j=0;j<15;++j) { a[64+j]=4; a.replace(79+10*j,4,QByteArray::fromHex("0102ff00")); }
    }
    if(version>=6) {
        const auto oldRX=records[CONFIG_RECORD_RX<<8];
        auto rx=oldRX.left(306); rx.append(char(0)); rx+=oldRX.mid(306); rx+=QByteArray(10,0);
        putWord(rx,0,357); records[CONFIG_RECORD_RX<<8]=rx;
        const auto old=records[CONFIG_RECORD_SETTINGS<<8];
        QByteArray expanded(112,0); putWord(expanded,0,112); expanded.replace(2,24,old.mid(2,24));
        for(int i=0;i<BAND_MAX;++i) {
            expanded[26+i]=char(20+i); putWord(expanded,37+2*i,157+13*i); putWord(expanded,59+2*i,2000+31*i);
        }
        expanded.replace(81,31,old.mid(71,31)); records[CONFIG_RECORD_SETTINGS<<8]=expanded;
        auto &meterScales=records[CONFIG_RECORD_METER_SCALES<<8];
        meterScales.resize(CONFIG_METER_SCALE_RECORD_SIZE); putWord(meterScales,0,CONFIG_METER_SCALE_RECORD_SIZE);
        putWord(meterScales,21,3000); putWord(meterScales,23,10000); meterScales=withCrc(meterScales.left(25));
        for(int i=0;i<BAND_MAX;++i) {
            QByteArray record(version>=12 ? 125 : 105,0); putWord(record,0,record.size()); putWord(record,2,1<<i); record[4]=i<9 ? 2 : 1;
            if(i<9) {
                const auto old=records[(CONFIG_RECORD_BAND<<8)|i];
                record.replace(5,4,old.mid(2,4)); record.replace(25,4,old.mid(6,4));
                record[9]=old[11]; record.replace(10,15,old.mid(27,15));
                record[29]=old[10]; record.replace(30,15,old.mid(12,15));
            } else {
                putWord(record,5,i==9 ? 5300 : 50000); putWord(record,7,i==9 ? 5500 : 54000);
                auto antenna=records[CONFIG_RECORD_ANTENNA<<8]; antenna[2]=antenna[3]=antenna[4]=antenna[5]=0;
                records[(CONFIG_RECORD_ANTENNA<<8)|i]=antenna;
            }
            records[(CONFIG_RECORD_BAND<<8)|i]=record;
        }
    }
    if(version>=7) {
        auto &preamp=add(CONFIG_RECORD_CAT_OPTIONS);
        config_cat_options_encode(reinterpret_cast<uint8_t*>(preamp.data()),0,0);
    }
    if(version>=8) {
        auto &features=add(CONFIG_RECORD_RADIO_FEATURES);
        config_radio_features_encode(reinterpret_cast<uint8_t*>(features.data()),0,0,3,nullptr);
    }
    if(version>=10) {
        auto &tune=add(CONFIG_RECORD_SEGMENT_TUNE);
        config_segment_tune_encode(reinterpret_cast<uint8_t*>(tune.data()),nullptr);
    }
    return records;
}
class FakeBox : public QIODevice {
public:
    ConfigRecords records=fixture();
    QList<QByteArray> writes;
    QByteArray incoming;
    bool unsupported=false, corrupt=false, silent=false, reject=false, wrongOffset=false,legacy=false,oldMeter=false,oldPolicy=false,oldScales=false,oldTXRX=false;
    int version=CONFIG_READ_VERSION;
    FakeBox() { open(QIODevice::ReadWrite|QIODevice::Unbuffered); }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return incoming.size()+QIODevice::bytesAvailable(); }
    void inject(const QByteArray &b) { incoming+=b; emit readyRead(); }
    void close() override { incoming.clear(); QIODevice::close(); }
protected:
    qint64 readData(char *p,qint64 max) override {
        const auto n=qMin(max,qint64(incoming.size())); memcpy(p,incoming.constData(),n); incoming.remove(0,n); return n;
    }
    qint64 writeData(const char *p,qint64 n) override {
        const QByteArray sent(p,n); writes.append(sent);
        if(silent) return n;
        QByteArray payload; int response=COMPUTER_COMM_ACK; const int cmd=quint8(sent[2]);
        if(reject || (unsupported && cmd==CONFIG_READ_INFO) ||
            (oldTXRX && cmd==CTRL_SET_DEVICE_SETTINGS && quint8(sent[4])==CTRL_SET_TXRX_POLICY) ||
            (oldScales && cmd==CTRL_SET_DEVICE_SETTINGS && quint8(sent[4])==CTRL_SET_POWERMETER_SCALES) ||
            (oldPolicy && cmd==CTRL_SET_RADIO_SETTINGS && quint8(sent[4])==CTRL_SET_RADIO_POLL_POLICY) ||
            (oldMeter && cmd==CTRL_SET_DEVICE_SETTINGS && quint8(sent[4])==CTRL_SET_POWERMETER_DISPLAY)) response=COMPUTER_COMM_NACK;
        else if(cmd==CONFIG_READ_INFO) {
            const int v=legacy ? 1 : version,kinds=v==1 ? 8 : v==2 ? 9 : v==3 ? 10 : v==4 ? 11 : v<=6 ? 12 : v==7 ? 13 : v<=9 ? 14 : CONFIG_RECORD_COUNT;
            response=cmd; payload=QByteArray::fromHex("0020090c0400"); payload[0]=char(v); payload[2]=char(v<6 ? 9 : BAND_MAX); payload[5]=char(kinds);
            for(int i=1;i<=kinds;++i) { payload+=char(config_read_size_version(i,v)>>8); payload+=char(config_read_size_version(i,v)); }
            payload=withCrc(payload);
        } else if(cmd==CONFIG_READ_RECORD) {
            response=cmd; payload=sent.mid(4,5);
            const int key=(quint8(payload[0])<<8)|quint8(payload[1]), offset=(quint8(payload[2])<<8)|quint8(payload[3]);
            payload+=records.value(key).mid(offset,quint8(payload[4]));
            if(wrongOffset) payload[3]=char(quint8(payload[3])+1);
            payload=withCrc(payload);
            if(corrupt) payload[payload.size()-1]^=1;
        } else if(cmd==CTRL_DONE) response=cmd;
        else if(cmd==CTRL_GET_FIRMWARE_REV) { response=cmd; payload="test"; }
        const auto reply=frame(response,payload);
        QTimer::singleShot(0,this,[this,reply] {
            if(!isOpen()) return;
            // Split inside the preamble and header, including payload FE/FD.
            inject(reply.left(1)); inject(reply.mid(1,2)); inject(reply.mid(3));
        });
        return n;
    }
};
static QList<QByteArray> messages(ConfigDocument d) {
    CommClass port; d.send(port); return port.pendingFrames();
}
static void exportFrames(const QString &name,const QList<QByteArray> &frames) {
    QDir directory(QStringLiteral(OPENASC_ROOT "/build/tests/configurator-frames"));
    if(!directory.mkpath(".")) qFatal("Cannot create firmware interoperability test directory");
    QFile file(directory.filePath(name+".bin"));
    if(!file.open(QIODevice::WriteOnly)) qFatal("Cannot write interoperability fixture");
    for(const auto &frame:frames) if(file.write(frame)!=frame.size()) qFatal("Fixture write failed");
}
class ConfiguratorTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        // Qt's offscreen platform does not discover Windows fonts itself.
        const int font=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        if(font>=0) QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(),9));
#endif
        ConfiguratorAppearance::applyTheme();
    }
    void firmwareActions() {
        MainWindowImpl window;
        auto *panel=window.findChild<QAction *>("updateFrontPanel");
        auto *board=window.findChild<QAction *>("updateMotherboard");
        QVERIFY(panel && board && panel->parent()==board->parent());
        auto *menu=qobject_cast<QMenu *>(panel->parent());
        QVERIFY(menu && !menu->isEnabled() && window.menuDevice->actions().contains(menu->menuAction()));
    }
    void segmentTunePolicy() {
        MainWindowImpl window; QString error;
        QVERIFY(!window.findChild<QCheckBox*>("checkBoxEthernetLocalMode"));
        ConfigDocument document;
        document.bandData[4].setSegmentCount(5); document.bandData[4].setDefaultBandLimits();
        document.bandData[4].setSegmentAmpTune(1,true); window.applyDocument(document);
        window.comboBoxBand->setCurrentIndex(4);
        for(int i=0;i<5;i++) {
            QCOMPARE(window.comboBoxButtonAUX1->itemText(68+i),QString("Select segment %1").arg(i+1));
            auto *check=window.findChild<QCheckBox*>(QString("segment%1AmpTune").arg(i+1)); QVERIFY(check && check->isEnabled());
            QCOMPARE(check->isChecked(),i==1); check->setChecked(i%2==0);
        }
        window.comboBoxBand->setCurrentIndex(2); window.comboBoxBand->setCurrentIndex(4);
        for(int i=0;i<5;i++) QCOMPARE(window.bandData[4].getSegmentAmpTune(i),i%2==0);
        QTemporaryDir directory; QSettings ini(directory.filePath("segments.ini"),QSettings::IniFormat);
        window.save(ini); ini.setValue("Settings/EthernetLocalMode",true);
        ConfigDocument loaded; QVERIFY2(loaded.load(ini,error),qPrintable(error));
        QVERIFY(!loaded.settingsClass.getEthernetLocalMode()); loaded.save(ini); QVERIFY(!ini.contains("Settings/EthernetLocalMode"));
        for(int i=0;i<5;i++) QCOMPARE(loaded.bandData[4].getSegmentAmpTune(i),i%2==0);
        auto payload=QByteArray(1,char(CTRL_SET_SEGMENT_TUNE))+QByteArray(BAND_MAX,char(0)); payload[5]=21;
        QVERIFY(messages(loaded).contains(frame(CTRL_SET_RADIO_SETTINGS,payload)));
        loaded.settingsClass.setAmpControlEnabled(true); loaded.settingsClass.setAmpBandSegmentCount(2);
        QVERIFY(!loaded.validate(error)); QVERIFY(error.contains("S3 AMP TUNE"));
        loaded.settingsClass.setAmpBandSegmentCount(5); QVERIFY2(loaded.validate(error),qPrintable(error));
        loaded.settingsClass.setAmpControlEnabled(false);
        exportFrames("segment-tune",messages(loaded));
        FakeBox box; uint8_t masks[BAND_MAX]={}; masks[4]=21;
        config_segment_tune_encode(reinterpret_cast<uint8_t*>(box.records[CONFIG_RECORD_SEGMENT_TUNE<<8].data()),masks);
        CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        for(int i=0;i<5;i++) QCOMPARE(read.document().bandData[4].getSegmentAmpTune(i),i%2==0);
        for(int i=0;i<int(CONFIG_SEGMENT_TUNE_RECORD_SIZE);i++) {
            auto records=box.records; records[CONFIG_RECORD_SEGMENT_TUNE<<8][i]^=1;
            QVERIFY(!ConfigDocument::decode(records,loaded,error));
        }
        QVERIFY(ConfigDocument::decode(fixture(9),loaded,error,9));
        for(int i=0;i<5;i++) QVERIFY(!loaded.bandData[4].getSegmentAmpTune(i));
        ini.setValue("20m/Segments/1/AmpTune","invalid"); QVERIFY(!loaded.load(ini,error));
    }
    void txrxEnablePolicy() {
        MainWindowImpl window; QString error;
        QVERIFY(window.checkBoxTXRXEnabled->isChecked());
        QVERIFY(window.tabTXAntennas->isAncestorOf(window.checkBoxTXRXEnabled));
        QTemporaryDir directory; QSettings ini(directory.filePath("txrx.ini"),QSettings::IniFormat);
        ConfigDocument loaded;
        for(bool checked:{false,true}) {
            window.checkBoxTXRXEnabled->setChecked(checked);
            QCOMPARE(window.settingsClass.getTXRXEnabled(),checked);
            QCOMPARE(messages(window)[2],frame(CTRL_SET_DEVICE_SETTINGS,QByteArray::fromHex("09")+char(checked)+char(0)));
            window.comboBoxBand->setCurrentIndex(6); // This is a box policy, not a per-band option.
            QCOMPARE(window.checkBoxTXRXEnabled->isChecked(),checked);
            window.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error));
            QCOMPARE(loaded.settingsClass.getTXRXEnabled(),checked);
            MainWindowImpl reopened; reopened.applyDocument(loaded);
            QCOMPARE(reopened.checkBoxTXRXEnabled->isChecked(),checked);
            QCOMPARE(messages(reopened),messages(window));
        }
        ini.remove("Settings/TXRXEnabled"); loaded.settingsClass.setTXRXEnabled(false);
        QVERIFY(loaded.load(ini,error)); QVERIFY(loaded.settingsClass.getTXRXEnabled());
        for(const auto &value:{"true"," TRUE ","1","false"," FALSE "," 0 "}) {
            ini.setValue("Settings/TXRXEnabled",value); QVERIFY(loaded.load(ini,error));
            const auto normalized=QString(value).trimmed().toLower();
            QCOMPARE(loaded.settingsClass.getTXRXEnabled(),normalized=="true" || normalized=="1");
        }
        for(const auto &value:{"2","-1","invalid",""}) {
            ini.setValue("Settings/TXRXEnabled",value); QVERIFY(!loaded.load(ini,error));
            QVERIFY(!loaded.settingsClass.getTXRXEnabled()); // A failed load preserves the GUI document.
        }
        for(int mode=0;mode<3;++mode) {
            auto records=fixture(); auto &bad=records[CONFIG_RECORD_TXRX_POLICY<<8];
            if(mode==0) bad[3]^=1;
            else { bad[mode==1 ? 2 : 3]=mode==1 ? 4 : 2; bad=withCrc(bad.left(4)); }
            QVERIFY(!ConfigDocument::decode(records,loaded,error));
        }
        FakeBox box; CommClass port(&box); SettingsReadback read(port);
        QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        window.applyDocument(read.document()); QVERIFY(!window.checkBoxTXRXEnabled->isChecked());
        window.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error));
        QCOMPARE(messages(loaded)[2],frame(CTRL_SET_DEVICE_SETTINGS,QByteArray::fromHex("090000")));
        FakeBox oldBox; oldBox.oldTXRX=true; CommClass oldPort(&oldBox); QSignalSpy errors(&oldPort,&CommClass::failed);
        ConfigDocument().send(oldPort); QTRY_COMPARE(errors.count(),1);
        QCOMPARE(oldBox.writes.size(),3); QVERIFY(oldPort.errorString().contains("TX/RX enable"));
        QVERIFY(oldPort.errorString().contains("Station records have not been sent"));
        window.tabWidgetSettings->setCurrentWidget(window.tabTXAntennas); window.show();
        QCoreApplication::processEvents(); QVERIFY(window.checkBoxTXRXEnabled->isVisible());
        QVERIFY(window.checkBoxTXRXEnabled->width()>=window.checkBoxTXRXEnabled->sizeHint().width());
        const QString path=QCoreApplication::applicationDirPath()+"/screenshots"; QDir().mkpath(path);
        QVERIFY(window.grab().save(path+"/txrx-option.png"));
    }
    void compactFieldsAndCompletePages() {
        MainWindowImpl window;
        window.show(); QCoreApplication::processEvents();
        QCOMPARE(window.width(),860);
        QCOMPARE(window.tabWidgetSettings->count(),8);
        QVERIFY(!window.findChild<QWidget *>("tabDebug"));
        QVERIFY(window.findChildren<QScrollArea *>().isEmpty());
        QVERIFY(!window.findChild<QCheckBox *>("checkBoxMultiband1"));
        QVERIFY(window.lineEditAntennaName1->width() >=
            window.lineEditAntennaName1->fontMetrics().horizontalAdvance("WWWWWWWWWW") + 12);
        for (auto *combo : {window.comboBoxRadioType, window.comboBoxRadioBaudRate,
                            window.comboBoxCATConnection, window.comboBoxRadioSenseInput}) {
            for (int i=0; i<combo->count(); ++i)
                QVERIFY(combo->width() >= combo->fontMetrics().horizontalAdvance(combo->itemText(i)) + 24);
        }
        const QList<QWidget *> fields{window.spinBoxNetworkAddress, window.spinBoxPowerMeterTextHold,
            window.comboBoxRadioBaudRate, window.lineEditAntennaName1};
        QList<int> widths;
        for (auto *field : fields) {
            widths.append(field->width());
            QVERIFY(field->width() < window.width()/4);
        }
        window.resize(1500,1000); QCoreApplication::processEvents();
        for (int i=0; i<fields.size(); ++i) QCOMPARE(fields[i]->width(),widths[i]);
        window.resize(860,740); QCoreApplication::processEvents();
        for (int tab=0; tab<window.tabWidgetSettings->count(); ++tab) {
            window.tabWidgetSettings->setCurrentIndex(tab); QCoreApplication::processEvents();
            auto *page=window.tabWidgetSettings->currentWidget();
            for (auto *bar : page->findChildren<QScrollBar *>())
                QVERIFY2(!bar->isVisible(),qPrintable(window.tabWidgetSettings->tabText(tab)));
            for (auto *field : page->findChildren<QWidget *>()) {
                if (!field->isVisible() || !(qobject_cast<QAbstractSpinBox *>(field) ||
                    qobject_cast<QComboBox *>(field) || qobject_cast<QLineEdit *>(field) ||
                    qobject_cast<QAbstractButton *>(field))) continue;
                for (auto *parent=field->parentWidget(); parent && parent!=&window; parent=parent->parentWidget()) {
                    const QRect rect(field->mapTo(parent,QPoint(0,0)),field->size());
                    QVERIFY2(parent->rect().contains(rect),qPrintable(field->objectName()+" clipped by "+parent->objectName()));
                }
            }
        }
        SubMenuImpl submenu(&window);
        submenu.setAntenna(window.bandData[2],0);
        submenu.show(); QCoreApplication::processEvents();
        for (auto *mode : {submenu.radioButton4SQ,submenu.radioButtonStack}) {
            mode->click(); QCoreApplication::processEvents();
            QCOMPARE(submenu.tabWidgetType->currentIndex(),mode==submenu.radioButton4SQ ? 0 : 1);
            for (auto *field : submenu.findChildren<QLineEdit *>()) {
                if (!field->isVisible()) continue;
                for (auto *parent=field->parentWidget(); parent && parent!=&submenu; parent=parent->parentWidget())
                    QVERIFY2(parent->rect().contains(QRect(field->mapTo(parent,QPoint(0,0)),field->size())),qPrintable(field->objectName()));
            }
        }
    }
    void sk3wButtonsPolicy() {
        MainWindowImpl window; QString error;
        QVERIFY(!window.checkBoxSK3WButtons->isChecked());
        QVERIFY(window.tabTXAntennas->isAncestorOf(window.checkBoxSK3WButtons));
        QTemporaryDir directory; QSettings ini(directory.filePath("sk3w.ini"),QSettings::IniFormat);
        ConfigDocument loaded;
        for(bool checked:{true,false}) {
            window.checkBoxSK3WButtons->setChecked(checked);
            QCOMPARE(window.settingsClass.getSK3WButtons(),checked);
            window.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error));
            QCOMPARE(loaded.settingsClass.getSK3WButtons(),checked);
            MainWindowImpl reopened; reopened.applyDocument(loaded);
            QCOMPARE(reopened.checkBoxSK3WButtons->isChecked(),checked);
            QCOMPARE(messages(reopened)[2],frame(CTRL_SET_DEVICE_SETTINGS,QByteArray::fromHex("0901")+char(checked)));
        }
        ini.remove("Settings/SK3WButtons"); loaded.settingsClass.setSK3WButtons(true);
        QVERIFY(loaded.load(ini,error)); QVERIFY(!loaded.settingsClass.getSK3WButtons());
        ini.setValue("Settings/SK3WButtons","2"); QVERIFY(!loaded.load(ini,error));
        QVERIFY(!loaded.settingsClass.getSK3WButtons());
        FakeBox box; config_button_policy_encode(reinterpret_cast<uint8_t*>(box.records[CONFIG_RECORD_TXRX_POLICY<<8].data()),1,1,0);
        CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        window.applyDocument(read.document()); QVERIFY(window.checkBoxSK3WButtons->isChecked());
        QVERIFY(window.checkBoxTXRXEnabled->isChecked());
        ConfigDocument old; QVERIFY(ConfigDocument::decode(fixture(8),old,error,8)); QVERIFY(!old.settingsClass.getSK3WButtons());
        window.tabWidgetSettings->setCurrentWidget(window.tabTXAntennas); window.show(); QCoreApplication::processEvents();
        QVERIFY(window.checkBoxSK3WButtons->isVisible());
        QVERIFY(window.checkBoxSK3WButtons->width()>=window.checkBoxSK3WButtons->sizeHint().width());
        const QString path=QCoreApplication::applicationDirPath()+"/screenshots"; QDir().mkpath(path);
        QVERIFY(window.grab().save(path+"/sk3w-buttons.png"));
    }
    void allowBandFollowers() {
        MainWindowImpl run;
        QVERIFY(run.groupBoxBandLock->isAncestorOf(run.checkBoxAllowBandFollowers));
        QVERIFY(!run.checkBoxAllowBandFollowers->isChecked());
        auto original=messages(run);
        run.checkBoxAllowBandFollowers->click();
        QVERIFY(run.settingsClass.getAllowBandFollowers());
        auto enabled=messages(run);
        exportFrames("allow-band-followers",enabled);
        QCOMPARE(enabled[1],frame(CTRL_CREATE_EEPROM_TABLE,QByteArray(1,CONFIG_FOLLOWER_VERSION)));
        QCOMPARE(enabled[2],frame(CTRL_SET_DEVICE_SETTINGS,QByteArray::fromHex("09010001")));
        QTemporaryDir tmp; QSettings ini(tmp.filePath("run.ini"),QSettings::IniFormat);
        run.save(ini); ConfigDocument loaded; QString error;
        QVERIFY2(loaded.load(ini,error),qPrintable(error)); QCOMPARE(messages(loaded),enabled);
        FakeBox old; old.version=CONFIG_SEGMENT_TUNE_VERSION; CommClass oldPort(&old);
        QSignalSpy failure(&oldPort,&CommClass::failed);
        loaded.send(oldPort); QTRY_COMPARE(failure.count(),1);
        QCOMPARE(old.writes,QList<QByteArray>{frame(CONFIG_READ_INFO,{})});
        ini.remove("Settings/AllowBandFollowers"); QVERIFY(loaded.load(ini,error));
        QCOMPARE(messages(loaded),original); run.applyDocument(loaded);
        QVERIFY(!run.checkBoxAllowBandFollowers->isChecked());
        FakeBox oldWritable; oldWritable.version=CONFIG_SEGMENT_TUNE_VERSION;
        CommClass oldWritePort(&oldWritable); loaded.send(oldWritePort);
        QTRY_COMPARE_WITH_TIMEOUT(oldWritable.writes.size(),original.size(),10000);
        QCOMPARE(oldWritable.writes,original);
        auto records=fixture();
        auto &policy=records[CONFIG_RECORD_TXRX_POLICY<<8];
        config_button_policy_encode(reinterpret_cast<uint8_t*>(policy.data()),1,0,1);
        QVERIFY2(ConfigDocument::decode(records,loaded,error),qPrintable(error));
        run.applyDocument(loaded); QVERIFY(run.checkBoxAllowBandFollowers->isChecked());
        QVERIFY(ConfigDocument::decode(fixture(10),loaded,error,10)); QVERIFY(!loaded.settingsClass.getAllowBandFollowers());
    }
    void sixSegmentCompatibility() {
        QTemporaryDir directory; QSettings ini(directory.filePath("segments.ini"),QSettings::IniFormat);
        ConfigDocument document,loaded; QString error;
        auto &band=document.bandData[BAND_20M-1];
        band.setSegmentCount(5); band.setDefaultBandLimits();
        document.extInput.setAUXFunc(1,EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6); // Existing, separate action.
        document.save(ini);
        QCOMPARE(ini.value("Format/Version").toInt(),3);
        QCOMPARE(ini.value("20M/Segments/size").toInt(),5);
        QVERIFY2(loaded.load(ini,error),qPrintable(error));
        for(int version:{10,11}) {
            loaded.settingsClass.setAllowBandFollowers(version==11);
            FakeBox old; old.version=version; CommClass port(&old);
            const auto sent=messages(loaded);
            QCOMPARE(sent[1],frame(CTRL_CREATE_EEPROM_TABLE,QByteArray(1,char(version))));
            int rows=0;
            for(const auto &packet:sent) if(quint8(packet[2])==CTRL_SET_BAND_DATA && packet[4]==9) {
                QVERIFY(quint8(packet[6])<5); ++rows;
            }
            QCOMPARE(rows,5*BAND_MAX);
            loaded.send(port); QTRY_COMPARE_WITH_TIMEOUT(old.writes.size(),sent.size(),10000);
        }
        // Any sixth-row data (even disabled), keypad or AUX binding needs v12.
        for(int option=0;option<6;++option) {
            ConfigDocument d;
            auto &b=d.bandData[BAND_20M-1];
            if(option==0) b.setSegmentOutputs(5,"12@0");
            if(option==1) b.setSegmentAmpTune(5,true);
            if(option==2) b.setSegmentHigh(5,14350);
            if(option==3) d.extInput.setButtonFunction(EXT_CTRL_SELECT_SEGMENT_6);
            if(option==4) d.extInput.setAUXFunc(1,EXT_CTRL_SELECT_SEGMENT_6);
            if(option==5) d.extInput.setAUXFunc(2,EXT_CTRL_SELECT_SEGMENT_6);
            d.save(ini); QCOMPARE(ini.value("Format/Version").toInt(),4);
            QVERIFY2(loaded.load(ini,error),qPrintable(error)); QCOMPARE(messages(loaded),messages(d));
            FakeBox old; old.version=option%2 ? 10 : 11; CommClass port(&old);
            QSignalSpy failure(&port,&CommClass::failed);
            loaded.send(port); QTRY_COMPARE(failure.count(),1);
            QCOMPARE(old.writes,QList<QByteArray>{frame(CONFIG_READ_INFO,{})});
            QVERIFY(port.errorString().contains("S6"));
        }
        MainWindowImpl window; window.applyDocument(document);
        window.comboBoxBand->setCurrentIndex(BAND_20M-1);
        window.spinBoxSegmentCount->setValue(6); window.pushButtonDefaultBandLimits->click();
        window.findChild<QCheckBox*>("segment6AmpTune")->setChecked(true);
        for(auto *choice:{window.comboBoxButtonAUX1,window.comboBoxButtonAUX2,window.comboBoxExtKeypadFunc}) {
            QCOMPARE(choice->itemText(73),QString("Select segment 6"));
            choice->setCurrentIndex(73);
        }
        window.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error));
        QCOMPARE(loaded.extInput.getButtonFunction(),73); QCOMPARE(loaded.extInput.getAUXFunc(2),73);
        loaded.settingsClass.setAmpControlEnabled(true); loaded.settingsClass.setAmpBandSegmentCount(5);
        QVERIFY(!loaded.validate(error)); QVERIFY(error.contains("S6 AMP TUNE"));
        loaded.settingsClass.setAmpBandSegmentCount(6); QVERIFY2(loaded.validate(error),qPrintable(error));
        const auto sent=messages(loaded);
        QCOMPARE(sent[1],frame(CTRL_CREATE_EEPROM_TABLE,QByteArray(1,12)));
        auto payload=QByteArray(1,char(CTRL_SET_SEGMENT_TUNE))+QByteArray(BAND_MAX,0); payload[BAND_20M]=32;
        QVERIFY(sent.contains(frame(CTRL_SET_RADIO_SETTINGS,payload)));
        exportFrames("segment-six-tune",sent);
        FakeBox current; CommClass port(&current); loaded.send(port);
        QTRY_COMPARE_WITH_TIMEOUT(current.writes.size(),sent.size(),10000);
        uint8_t masks[BAND_MAX]={}; masks[BAND_20M-1]=32;
        for(int version:{11,12}) {
            auto records=fixture(version);
            config_segment_tune_encode(reinterpret_cast<uint8_t*>(records[CONFIG_RECORD_SEGMENT_TUNE<<8].data()),masks);
            QCOMPARE(ConfigDocument::decode(records,loaded,error,version),version==12);
            if(version==12) QVERIFY(loaded.bandData[BAND_20M-1].getSegmentAmpTune(5));
        }
        auto invalid=fixture(11); invalid[CONFIG_RECORD_BAND<<8][4]=6;
        QVERIFY(!ConfigDocument::decode(invalid,loaded,error,11));
        ini.setValue("20M/SegmentCount",7); QVERIFY(loaded.load(ini,error)); // Editable but cannot be sent.
        QVERIFY(!loaded.validate(error)); QVERIFY(messages(loaded).isEmpty());
        ini.setValue("20M/Segments/size",7); QVERIFY(!loaded.load(ini,error));
    }
    void sixSegmentsAnd60mRX() {
        FakeBox box;
        auto &band=box.records[(CONFIG_RECORD_BAND<<8)|(BAND_6M-1)];
        band[4]=6;
        for(int i=0;i<6;++i) {
            const int pos=5+20*i;
            putWord(band,pos,50000+4000*i/6); putWord(band,pos+2,50000+4000*(i+1)/6);
            band[pos+4]=5; band.replace(pos+5,5,QByteArray::fromHex("020304ff05")); band[pos+7]=char(4+i);
        }
        auto &rx=box.records[CONFIG_RECORD_RX<<8]; rx[306]=4; rx.replace(347,4,QByteArray::fromHex("0203ff05"));
        CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        MainWindowImpl window; window.applyDocument(read.document());
        window.tabWidgetSettings->setCurrentWidget(window.tabTXAntennas);
        window.comboBoxBand->setCurrentIndex(BAND_6M-1);
        QVERIFY(window.tabTXAntennas->isAncestorOf(window.tableBandSegments));
        QCOMPARE(window.comboBoxBand->count(),BAND_MAX);
        QCOMPARE(window.comboBoxBand->currentText(),QString("6m"));
        QCOMPARE(window.spinBoxSegmentCount->value(),6);
        QCOMPARE(window.lineEditRXAntennaOutputStr60M->text(),QString("2,3@5"));
        QCOMPARE(window.settingsClass.getPowerMeterFullScale(BAND_6M-1),10000u);
        for(int count=1;count<=6;++count) {
            window.spinBoxSegmentCount->setValue(count);
            QCOMPARE(window.bandData[BAND_6M-1].getSegmentCount(),count);
            for(int i=0;i<6;++i) {
                QCOMPARE(window.tableBandSegments->cellWidget(i,0)->isEnabled(),i<count);
                QCOMPARE(window.tableBandSegments->cellWidget(i,2)->isEnabled(),i<count);
                QCOMPARE(window.bandData[BAND_6M-1].getSegmentOutputs(i),QString("2,3,%1@5").arg(4+i));
            }
            QString error; QVERIFY2(window.validate(error),qPrintable(error));
            exportFrames(QString("segments-%1").arg(count),messages(window));
        }
        window.findChild<QLineEdit*>("segment6Outputs")->setText("2,3,10@5");
        window.comboBoxBand->setCurrentIndex(BAND_60M-1);
        QCOMPARE(window.spinBoxSegmentCount->value(),1); // Counts are per band.
        window.lineEditRXAntennaOutputStr60M->setText("4@5");
        window.comboBoxBand->setCurrentIndex(BAND_6M-1);
        QCOMPARE(window.findChild<QLineEdit*>("segment6Outputs")->text(),QString("2,3,10@5"));
        QTemporaryDir directory; QSettings ini(directory.filePath("segments.ini"),QSettings::IniFormat); QString error;
        window.spinBoxSegmentCount->setValue(1); window.save(ini); ConfigDocument loaded;
        QVERIFY2(loaded.load(ini,error),qPrintable(error)); QCOMPARE(messages(loaded),messages(window));
        QCOMPARE(loaded.bandData[BAND_6M-1].getSegmentOutputs(5),QString("2,3,10@5"));
        QCOMPARE(loaded.bandData[BAND_6M-1].getSegmentHigh(5),54000);
        QCOMPARE(loaded.rxAntennas.getBandOutputString(4),QString("4@5"));
        window.spinBoxSegmentCount->setValue(6); window.show(); QCoreApplication::processEvents();
        const auto preview=window.grab();
        QVERIFY(window.tableBandSegments->cellWidget(5,2)->isVisible());
        QVERIFY(window.tableBandSegments->cellWidget(5,2)->geometry().bottom()<window.tableBandSegments->viewport()->height());
        QDir().mkpath(QCoreApplication::applicationDirPath()+"/screenshots");
        QVERIFY(preview.save(QCoreApplication::applicationDirPath()+"/screenshots/six-segments.png"));
        window.tabWidgetSettings->setCurrentWidget(window.tabRXAntennas);
        QVERIFY(window.grab().save(QCoreApplication::applicationDirPath()+"/screenshots/rx-60m.png"));
        // All older readback layouts and original firmware with no readback must
        // be rejected before even the EEPROM-table creation command is sent.
        for(int version=0;version<CONFIG_SEGMENT_TUNE_VERSION;++version) {
            FakeBox old; old.version=version; old.unsupported=!version;
            CommClass oldPort(&old); QSignalSpy failures(&oldPort,&CommClass::failed);
            loaded.send(oldPort); QTRY_COMPARE(failures.count(),1);
            QCOMPARE(old.writes.size(),1); QCOMPARE(old.writes.first(),frame(CONFIG_READ_INFO,{}));
            QVERIFY(oldPort.errorString().contains("No settings have been written"));
        }
    }
    void amplifierAntennaPresets() {
        MainWindowImpl window; QString error;
        QVERIFY(!window.settingsClass.getAmpFuncStatus(5));
        QVERIFY(!window.checkBoxAmplifierAntennaPresets->isChecked());
        QVERIFY(window.groupBoxAmplifierControl->isAncestorOf(window.checkBoxAmplifierAntennaPresets));
        window.groupBoxAmplifierControl->setChecked(true);
        const auto baseline=messages(window);
        window.checkBoxAmplifierAntennaPresets->click();
        QVERIFY(window.settingsClass.getAmpFuncStatus(5));
        QTemporaryDir directory; QSettings ini(directory.filePath("antenna-presets.ini"),QSettings::IniFormat);
        window.save(ini); ConfigDocument loaded;
        QVERIFY2(loaded.load(ini,error),qPrintable(error)); QVERIFY(loaded.settingsClass.getAmpFuncStatus(5));
        QCOMPARE(messages(loaded),messages(window));
        window.checkBoxAmplifierAntennaPresets->click(); QCOMPARE(messages(window),baseline);
        window.checkBoxAmplifierAntennaPresets->click(); QCOMPARE(messages(window),messages(loaded));
        auto records=fixture(); auto &settings=records[CONFIG_RECORD_SETTINGS<<8];
        putWord(settings,93,0x20); // Existing amplifier-functions word; no new EEPROM field.
        QVERIFY2(ConfigDocument::decode(records,loaded,error),qPrintable(error));
        window.applyDocument(loaded); QVERIFY(window.checkBoxAmplifierAntennaPresets->isChecked());
        window.checkBoxAmplifierAntennaPresets->click(); QVERIFY(!window.settingsClass.getAmpFuncStatus(5));
        exportFrames("amplifier-antenna-presets",messages(loaded));
        window.tabWidgetSettings->setCurrentWidget(window.tabExternalInput); window.show(); QCoreApplication::processEvents();
        QVERIFY(window.checkBoxAmplifierAntennaPresets->isVisible());
        QVERIFY(window.rect().contains(window.checkBoxAmplifierAntennaPresets->mapTo(&window,window.checkBoxAmplifierAntennaPresets->rect().bottomRight())));
    }
    void radioPreampAndUSBConnection() {
        MainWindowImpl window; QString error;
        QCOMPARE(window.radioInterface.getRXPreamp(),0); QCOMPARE(window.radioInterface.getCATConnection(),0);
        QVERIFY(window.tabRXAntennas->isAncestorOf(window.comboBoxRXPreamp));
        QTemporaryDir directory; QSettings ini(directory.filePath("preamp.ini"),QSettings::IniFormat);
        ConfigDocument loaded;
        for(int model:{RADIO_MODEL_FTDX101,RADIO_MODEL_ELECRAFT_K3}) for(int mode=0;mode<4;++mode) for(int usb=0;usb<2;++usb) {
            ConfigDocument doc; doc.radioInterface.setRadioType(model); doc.radioInterface.setCATEnable(true);
            window.applyDocument(doc);
            window.comboBoxRXPreamp->setCurrentIndex(mode); window.comboBoxCATConnection->setCurrentIndex(usb);
            QCOMPARE(window.radioInterface.getRXPreamp(),mode); QCOMPARE(window.radioInterface.getCATConnection(),usb);
            QVERIFY2(window.validate(error),qPrintable(error));
            QCOMPARE(messages(window)[5],frame(CTRL_SET_RADIO_SETTINGS,QByteArray::fromHex("04")+char(mode)+char(usb)));
            window.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error));
            QCOMPARE(loaded.radioInterface.getRXPreamp(),mode); QCOMPARE(loaded.radioInterface.getCATConnection(),usb);
            exportFrames(QString("radio-preamp-%1-%2-%3").arg(model).arg(mode).arg(usb),messages(loaded));
            auto records=fixture(); records[CONFIG_RECORD_RADIO<<8][2]=char(model);
            config_cat_options_encode(reinterpret_cast<uint8_t*>(records[CONFIG_RECORD_CAT_OPTIONS<<8].data()),mode,usb);
            QVERIFY2(ConfigDocument::decode(records,loaded,error),qPrintable(error)); window.applyDocument(loaded);
            QCOMPARE(window.comboBoxRXPreamp->currentIndex(),mode); QCOMPARE(window.comboBoxCATConnection->currentIndex(),usb);
        }
        ini.remove("RadioInterface/radioRXPreamp"); ini.remove("RadioInterface/radioCATConnection");
        QVERIFY(loaded.load(ini,error)); QCOMPARE(loaded.radioInterface.getRXPreamp(),0); QCOMPARE(loaded.radioInterface.getCATConnection(),0);
        for(const auto &key:{"radioRXPreamp","radioCATConnection"}) {
            for(const auto &value:{"-1","256","not a number",""}) {
                ini.setValue(QString("RadioInterface/")+key,value); QVERIFY(!loaded.load(ini,error));
                ini.remove(QString("RadioInterface/")+key);
            }
        }
        loaded.radioInterface.setRXPreamp(1); loaded.radioInterface.setCATEnable(false); QVERIFY(!loaded.validate(error));
        loaded.radioInterface.setCATEnable(true); loaded.radioInterface.setRadioType(RADIO_MODEL_TS590); QVERIFY(!loaded.validate(error));
        for(int i=0;i<6;++i) {
            auto records=fixture(); records[CONFIG_RECORD_CAT_OPTIONS<<8][i]^=1;
            QVERIFY(!ConfigDocument::decode(records,loaded,error));
        }
        FakeBox box; box.records[CONFIG_RECORD_RADIO<<8][2]=RADIO_MODEL_FTDX101;
        config_cat_options_encode(reinterpret_cast<uint8_t*>(box.records[CONFIG_RECORD_CAT_OPTIONS<<8].data()),3,1);
        CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        QCOMPARE(read.document().radioInterface.getRXPreamp(),3); QCOMPARE(read.document().radioInterface.getCATConnection(),1);
        window.applyDocument(read.document()); window.show();
        const auto path=QCoreApplication::applicationDirPath()+"/screenshots"; QDir().mkpath(path);
        window.tabWidgetSettings->setCurrentIndex(0); QCoreApplication::processEvents();
        for(auto *field:{static_cast<QWidget*>(window.comboBoxRadioBaudRate),static_cast<QWidget*>(window.comboBoxRadioStopbits),static_cast<QWidget*>(window.spinBoxCIVAddress)})
            QVERIFY(field->height()>=field->sizeHint().height());
        QVERIFY(window.groupBoxCAT->geometry().bottom()<window.radioSenseForm->geometry().top());
        QVERIFY(window.frameRadioInterface->geometry().bottom()<window.frameNetworkConfiguration->geometry().top());
        QVERIFY(window.grab().save(path+"/usb-cat.png"));
        window.tabWidgetSettings->setCurrentWidget(window.tabRXAntennas); QVERIFY(window.grab().save(path+"/rx-preamp.png"));
    }
    void radioPowerAndStatusFeatures() {
        MainWindowImpl window; QString error;
        auto *enabled=window.findChild<QCheckBox*>("checkBoxRadioPowerEnabled");
        auto *frequency=window.findChild<QSpinBox*>("spinBoxFrequencyPopupSeconds");
        auto *segment=window.findChild<QSpinBox*>("spinBoxSegmentPopupSeconds");
        auto *page=window.findChild<QWidget*>("tabRadioFeatures");
        QVERIFY(enabled && frequency && segment && page); QVERIFY(!enabled->isChecked());
        QCOMPARE(frequency->value(),0); QCOMPARE(segment->value(),3);
        QCOMPARE(window.comboBoxButtonAUX1->itemText(66),QString("Previous band segment"));
        QCOMPARE(window.comboBoxButtonAUX2->itemText(67),QString("Next band segment"));
        ConfigDocument document; document.radioInterface.setRadioType(RADIO_MODEL_FTDX101); document.radioInterface.setCATEnable(true);
        document.radioInterface.setRadioMode(RADIO_INTERFACE_BCD); window.applyDocument(document);
        QVERIFY(enabled->isEnabled()); enabled->setChecked(true); frequency->setValue(4); segment->setValue(5);
        for(int i=0;i<BAND_MAX;++i) {
            auto *spin=window.findChild<QSpinBox*>(QString("spinBoxRadioPower%1").arg(i)); QVERIFY(spin);
            spin->setValue(10+i*5);
        }
        window.comboBoxStatusField->setCurrentIndex(8);
        window.comboBoxButtonAUX1->setCurrentIndex(66); window.comboBoxButtonAUX2->setCurrentIndex(67);
        QVERIFY2(window.validate(error),qPrintable(error));
        auto features=QByteArray::fromHex("05010405"); for(int i=0;i<BAND_MAX;++i) features+=char(10+i*5);
        QCOMPARE(messages(window)[6],frame(CTRL_SET_RADIO_SETTINGS,features)); exportFrames("radio-power-status",messages(window));
        QTemporaryDir directory; QSettings ini(directory.filePath("radio-features.ini"),QSettings::IniFormat); window.save(ini);
        QCOMPARE(ini.value("Format/Version").toInt(),3);
        ConfigDocument loaded; QVERIFY2(loaded.load(ini,error),qPrintable(error)); QVERIFY(loaded.radioInterface.getPowerEnabled());
        QCOMPARE(loaded.radioInterface.getFrequencySeconds(),4); QCOMPARE(loaded.radioInterface.getSegmentSeconds(),5);
        for(int i=0;i<BAND_MAX;++i) QCOMPARE(loaded.radioInterface.getBandPower(i),10+i*5);
        FakeBox box; box.records[CONFIG_RECORD_RADIO<<8][2]=RADIO_MODEL_FTDX101;
        auto &record=box.records[CONFIG_RECORD_RADIO_FEATURES<<8]; uint8_t watts[BAND_MAX];
        for(int i=0;i<BAND_MAX;++i) watts[i]=10+i*5;
        config_radio_features_encode(reinterpret_cast<uint8_t*>(record.data()),1,4,5,watts);
        CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        window.applyDocument(read.document()); QVERIFY(enabled->isChecked()); QCOMPARE(frequency->value(),4);
        for(int i=0;i<BAND_MAX;++i) QCOMPARE(window.radioInterface.getBandPower(i),10+i*5);
        for(int i=0;i<record.size();++i) {
            auto records=box.records; records[CONFIG_RECORD_RADIO_FEATURES<<8][i]^=1;
            QVERIFY(!ConfigDocument::decode(records,loaded,error));
        }
        for(const auto &key:{"PowerEnabled","FrequencyPopupSeconds","SegmentPopupSeconds","BandPowerW[0]"}) {
            const auto full=QString("RadioInterface/")+key;
            const auto old=ini.value(full);
            ini.setValue(full,"invalid"); QVERIFY(!loaded.load(ini,error)); ini.setValue(full,old);
        }
        document=window; document.radioInterface.setRadioType(RADIO_MODEL_TS590); QVERIFY(!document.validate(error));
        document.radioInterface.setRadioType(RADIO_MODEL_ELECRAFT_K3); document.radioInterface.setBandPower(0,111); QVERIFY(!document.validate(error));
        document.radioInterface.setBandPower(0,5); QVERIFY(document.validate(error));
        document.radioInterface.setRadioType(RADIO_MODEL_FTDX101); document.radioInterface.setBandPower(0,4); QVERIFY(!document.validate(error));
        document.radioInterface.setBandPower(0,0); QVERIFY(document.validate(error));
        FakeBox old; old.version=7; old.records=fixture(7); CommClass oldPort(&old); SettingsReadback oldRead(oldPort);
        QSignalSpy oldComplete(&oldRead,&SettingsReadback::completed); QVERIFY(oldRead.start()); QTRY_COMPARE_WITH_TIMEOUT(oldComplete.count(),1,10000);
        QVERIFY(!oldRead.document().radioInterface.getPowerEnabled()); QCOMPARE(oldRead.document().radioInterface.getFrequencySeconds(),0);
        window.tabWidgetSettings->setCurrentWidget(page); window.show(); QCoreApplication::processEvents();
        QVERIFY(frequency->height()>=frequency->sizeHint().height()); QVERIFY(segment->height()>=segment->sizeHint().height());
        QVERIFY(window.grab().save(QCoreApplication::applicationDirPath()+"/screenshots/radio-features.png"));
    }
    void radioTXPollingPolicy() {
        MainWindowImpl window; QString error;
        QVERIFY(window.checkBoxRadioNoPollDuringTX->isChecked());
        QVERIFY(window.radioInterface.getNoPollDuringTX());
        QTemporaryDir directory; QSettings ini(directory.filePath("radio.ini"),QSettings::IniFormat);
        ConfigDocument loaded;
        for(bool checked:{false,true}) {
            window.checkBoxRadioNoPollDuringTX->setChecked(checked);
            QCOMPARE(window.radioInterface.getNoPollDuringTX(),checked);
            QCOMPARE(messages(window)[4],frame(CTRL_SET_RADIO_SETTINGS,QByteArray::fromHex("03")+char(checked)));
            window.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error));
            QCOMPARE(loaded.radioInterface.getNoPollDuringTX(),checked);
            QCOMPARE(messages(loaded),messages(window));
            MainWindowImpl reopened; reopened.applyDocument(loaded);
            QCOMPARE(reopened.checkBoxRadioNoPollDuringTX->isChecked(),checked);
            exportFrames(checked ? "no-poll-tx" : "poll-in-tx",messages(window));
        }
        loaded.radioInterface.setNoPollDuringTX(false); ini.remove("RadioInterface/radioNoPollDuringTX");
        QVERIFY(loaded.load(ini,error)); QVERIFY(loaded.radioInterface.getNoPollDuringTX());
        for(const auto &value:{"true"," TRUE ","1","false"," FALSE "," 0 "}) {
            ini.setValue("RadioInterface/radioNoPollDuringTX",value); QVERIFY(loaded.load(ini,error));
            const auto normalized=QString(value).trimmed().toLower();
            QCOMPARE(loaded.radioInterface.getNoPollDuringTX(),normalized=="true" || normalized=="1");
        }
        ini.remove("RadioInterface/radioNoPollDuringTX"); QVERIFY(loaded.load(ini,error));
        for(const auto &value:{"2","-1","invalid",""}) {
            ini.setValue("RadioInterface/radioNoPollDuringTX",value); QVERIFY(!loaded.load(ini,error));
            QVERIFY(loaded.radioInterface.getNoPollDuringTX());
        }
        for(int version=1;version<=CONFIG_READ_VERSION;++version) {
            FakeBox box; box.version=version; box.records=fixture(version); CommClass port(&box); SettingsReadback read(port);
            QSignalSpy complete(&read,&SettingsReadback::completed);
            QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
            auto document=read.document(); QCOMPARE(document.radioInterface.getNoPollDuringTX(),version<3);
            QCOMPARE(document.radioInterface.getRXPreamp(),0); QCOMPARE(document.radioInterface.getCATConnection(),0);
            QCOMPARE(document.settingsClass.getTXRXEnabled(),version<5);
            QCOMPARE(document.settingsClass.getPowerMeterFullScale(1),version<4 ? 0u : 3000u);
            QCOMPARE(document.settingsClass.getPowerMeterFullScale(6),version<4 ? 0u : 10000u);
            window.applyDocument(document); QCOMPARE(window.checkBoxRadioNoPollDuringTX->isChecked(),version<3);
        }
        for(int mode=0;mode<3;++mode) {
            auto records=fixture(); auto &bad=records[CONFIG_RECORD_RADIO_POLICY<<8];
            if(mode==0) bad[3]^=1; // Damaged record.
            else { bad[mode==1 ? 2 : 3]=2; bad=withCrc(bad.left(4)); }
            QVERIFY(!ConfigDocument::decode(records,loaded,error)); QVERIFY(loaded.radioInterface.getNoPollDuringTX());
        }
        FakeBox oldBox; oldBox.oldPolicy=true; CommClass oldPort(&oldBox); QSignalSpy errors(&oldPort,&CommClass::failed);
        ConfigDocument().send(oldPort); QTRY_COMPARE(errors.count(),1);
        QCOMPARE(oldBox.writes.size(),5); QVERIFY(oldPort.errorString().contains("radio TX polling"));
        QVERIFY(oldPort.errorString().contains("Station records have not been sent"));
    }
    void saveFilesWithoutCreatingDestinationDirectories() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
#ifdef Q_OS_WIN
        // Model a share that allows file writes but rejects temporary directories.
        auto nativePath=QDir::toNativeSeparators(directory.path()).toStdWString();
        PSECURITY_DESCRIPTOR descriptor=nullptr; PACL original=nullptr,restricted=nullptr;
        QCOMPARE(GetNamedSecurityInfoW(nativePath.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,
            nullptr,nullptr,&original,nullptr,&descriptor),DWORD(ERROR_SUCCESS));
        const auto freeDescriptor=qScopeGuard([&] { LocalFree(descriptor); });
        SID_IDENTIFIER_AUTHORITY authority=SECURITY_WORLD_SID_AUTHORITY; PSID everyone=nullptr;
        QVERIFY(AllocateAndInitializeSid(&authority,1,SECURITY_WORLD_RID,0,0,0,0,0,0,0,&everyone));
        const auto freeSid=qScopeGuard([&] { FreeSid(everyone); });
        EXPLICIT_ACCESS_W access{};
        access.grfAccessPermissions=FILE_ADD_SUBDIRECTORY; access.grfAccessMode=DENY_ACCESS;
        access.grfInheritance=NO_INHERITANCE; access.Trustee.TrusteeForm=TRUSTEE_IS_SID;
        access.Trustee.TrusteeType=TRUSTEE_IS_WELL_KNOWN_GROUP;
        access.Trustee.ptstrName=static_cast<LPWSTR>(everyone);
        QCOMPARE(SetEntriesInAclW(1,&access,original,&restricted),DWORD(ERROR_SUCCESS));
        const auto freeAcl=qScopeGuard([&] { LocalFree(restricted); });
        const auto restoreAcl=qScopeGuard([&] {
            SetNamedSecurityInfoW(nativePath.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,
                                 nullptr,nullptr,original,nullptr);
        });
        QCOMPARE(SetNamedSecurityInfoW(nativePath.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,
            nullptr,nullptr,restricted,nullptr),DWORD(ERROR_SUCCESS));
        QTemporaryDir rejected(directory.filePath("forbidden-XXXXXX"));
        QVERIFY(!rejected.isValid()); // The old save path fails here before touching the INI.
#endif
        QString error; ConfigDocument document;
        QVERIFY2(ConfigDocument::decode(fixture(),document,error),qPrintable(error));
        MainWindowImpl window; window.applyDocument(document);
        const auto path=directory.filePath(QString::fromUtf8("radio settings å.ini"));
        QVERIFY2(window.saveToFile(path,error),qPrintable(error));
        window.spinBoxPowerMeterFullScale->setValue(4321);
        QVERIFY2(window.saveToFile(path,error),qPrintable(error)); // Replace, not just Save As.
        MainWindowImpl loaded; QVERIFY2(loaded.loadFromFile(path,error),qPrintable(error));
        QCOMPARE(loaded.spinBoxPowerMeterFullScale->value(),4321);
#ifdef Q_OS_WIN
        QFile saved(path); QVERIFY(saved.open(QIODevice::ReadOnly));
        const auto before=saved.readAll(); saved.close();
        const auto permissions=saved.permissions();
        const auto restorePermissions=qScopeGuard([&] { QFile::setPermissions(path,permissions); });
        QVERIFY(QFile::setPermissions(path,QFile::ReadOwner|QFile::ReadUser|QFile::ReadGroup|QFile::ReadOther));
        window.spinBoxPowerMeterFullScale->setValue(9999);
        QVERIFY(!window.saveToFile(path,error));
        QVERIFY(error.contains(QDir::toNativeSeparators(path)));
        QVERIFY(saved.open(QIODevice::ReadOnly)); QCOMPARE(saved.readAll(),before); saved.close();
#endif
    }
    void catProfilesRoundTrip() {
        QTemporaryDir directory; MainWindowImpl window; QString error;
        for(int model=0;model<=RADIO_MODEL_MAX;++model) {
            ConfigDocument d; d.radioInterface.setRadioType(model); d.radioInterface.setRadioMode(1);
            d.radioInterface.setCIVAddress(0x94); d.radioInterface.setCATEnable(true);
            QVERIFY2(d.validate(error),qPrintable(error));
            window.applyDocument(d); QCOMPARE(window.comboBoxRadioType->currentIndex(),model);
            QVERIFY(!window.comboBoxRadioType->currentText().isEmpty());
            QSettings ini(directory.filePath(QString::number(model)+".ini"),QSettings::IniFormat);
            d.save(ini); ini.sync(); ConfigDocument loaded;
            QVERIFY2(loaded.load(ini,error),qPrintable(error));
            QCOMPARE(loaded.radioInterface.getRadioType(),quint8(model));
            QCOMPARE(loaded.radioInterface.getCIVAddress(),quint8(0x94));
            QCOMPARE(messages(loaded),messages(d));
            exportFrames(QString("radio-%1").arg(model),messages(d));
            auto records=fixture(); records[CONFIG_RECORD_RADIO<<8][2]=char(model);
            ConfigDocument read; QVERIFY2(ConfigDocument::decode(records,read,error),qPrintable(error));
            QCOMPARE(read.radioInterface.getRadioType(),quint8(model));
        }
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_FT1000),QString("FT-1000D (CAT unavailable)"));
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_FT1000MP),QString("FT-1000MP"));
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_FT1000MKV),QString("FT-1000MKV"));
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_FT2000),QString("FT-2000"));
        for(int model=RADIO_MODEL_FT1000MP;model<=RADIO_MODEL_FT2000;++model) {
            window.comboBoxRadioType->setCurrentIndex(model);
            window.comboBoxRadioBaudRate->setCurrentIndex(RADIO_SERIAL_BAUDRATE_4800);
            window.comboBoxRadioStopbits->setCurrentIndex(1);
            const auto path=directory.filePath(QString("yaesu-gui-%1.ini").arg(model));
            QVERIFY2(window.saveToFile(path,error),qPrintable(error));
            MainWindowImpl reopened; QVERIFY2(reopened.loadFromFile(path,error),qPrintable(error));
            QCOMPARE(reopened.comboBoxRadioType->currentIndex(),model);
            QCOMPARE(reopened.radioInterface.getBaudrate(),quint8(RADIO_SERIAL_BAUDRATE_4800));
            QCOMPARE(reopened.radioInterface.getStopbits(),quint8(2));
            QCOMPARE(messages(reopened),messages(window));
            exportFrames(QString("radio-yaesu-gui-%1").arg(model),messages(reopened));
        }
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_FTDX101),QString("FTDX101D / FTDX101MP"));
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_ELECRAFT_K3),QString("Elecraft K3"));
        QCOMPARE(window.comboBoxRadioType->itemText(RADIO_MODEL_TS590),QString("Kenwood TS-590S / TS-590SG"));
        QVERIFY(window.comboBoxRadioType->itemText(RADIO_MODEL_ICOM_TX).contains("Icom CI-V TX"));
        QCOMPARE(window.spinBoxCIVAddress->value(),0x94);
        QCOMPARE(window.spinBoxCIVAddress->displayIntegerBase(),16);
        QCOMPARE(window.spinBoxCIVAddress->prefix(),QString("0x"));
        window.comboBoxRadioType->setCurrentIndex(RADIO_MODEL_ICOM);
        window.comboBoxRadioType->setCurrentIndex(RADIO_MODEL_ICOM_TX);
        window.spinBoxCIVAddress->setValue(0x98);
        QCOMPARE(window.radioInterface.getRadioType(),quint8(RADIO_MODEL_ICOM_TX));
        QCOMPARE(window.radioInterface.getCIVAddress(),quint8(0x98));
        const auto path=directory.filePath("icom-gui.ini");
        QVERIFY2(window.saveToFile(path,error),qPrintable(error));
        MainWindowImpl reopened; QVERIFY2(reopened.loadFromFile(path,error),qPrintable(error));
        QCOMPARE(reopened.comboBoxRadioType->currentIndex(),RADIO_MODEL_ICOM_TX);
        QCOMPARE(reopened.spinBoxCIVAddress->value(),0x98);
        QCOMPARE(messages(reopened),messages(window));
        exportFrames("radio-icom-gui",messages(reopened));
        window.show();
        QDir().mkpath(QStringLiteral(OPENASC_ROOT "/build/configurator-cat/screenshots"));
        QVERIFY(window.grab().save(QStringLiteral(OPENASC_ROOT "/build/configurator-cat/screenshots/icom.png")));
        ConfigDocument bad; bad.radioInterface.setRadioType(RADIO_MODEL_MAX+1); QVERIFY(!bad.validate(error));
    }
    void routesAndDefaults() {
        QCOMPARE(config_read_crc(reinterpret_cast<const uint8_t*>("123456789"),9),uint16_t(0x29b1));
        QByteArray bytes;
        QVERIFY(parseOutputRoute("14,16@4 1@0",bytes,10)); QCOMPARE(bytes,QByteArray::fromHex("0e10ff0401ff00"));
        bool ok; QCOMPARE(outputRouteText(bytes,&ok),QString("14,16@4 1@0")); QVERIFY(ok);
        for(const auto &bad:{"1","1@","0@4","255@4","1@255","13@0","1,,2@4","1@-1","9999999999@4"}) QVERIFY2(!parseOutputRoute(bad,bytes),bad);
        QVERIFY(!parseOutputRoute("1@4 2@4 3@4 4@4",bytes,10));
        ConfigDocument d; QString error; QVERIFY2(d.validate(error),qPrintable(error));
        const auto sent=messages(d); QVERIFY(sent.size()>300);
        for(const auto &f:sent) if(quint8(f[2])==CTRL_SET_SEQUENCER_SETTINGS && quint8(f[3])==10) {
            QCOMPARE(quint8(f[12]),quint8(0)); QCOMPARE(quint8(f[13]),quint8(0));
        }
    }
    void fullReadGuiIniAndWriteRoundTrip() {
        FakeBox box; CommClass port(&box); SettingsReadback read(port);
        QSignalSpy complete(&read,&SettingsReadback::completed), errors(&port,&CommClass::failed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000); QCOMPARE(errors.count(),0);
        auto d=read.document();
        QCOMPARE(d.settingsClass.getNetworkAddress(),7); QCOMPARE(d.radioInterface.getRadioType(),quint8(5));
        QCOMPARE(d.radioInterface.getStopbits(),quint8(2)); QCOMPARE(d.rotators.getRotatorCount(),4);
        QCOMPARE(d.rxAntennas.getAntennaName(0),QString("123")); QCOMPARE(d.rxAntennas.getAntennaOutputStr(1),QString("1@0"));
        QCOMPARE(d.bandData[8].getSubMenuStackCombinationName(3,5),QString("D6"));
        QVERIFY(d.inhibitActiveHigh); QCOMPARE(d.sequencerComputer.getRadioPreDelay(),10);
        QCOMPARE(d.sequencerFootswitch.getRadioPreDelay(),110); QCOMPARE(d.sequencerRadioSense.getRadioPreDelay(),210);
        QCOMPARE(d.bandData[5].getBandLockConf(),32);
        QCOMPARE(d.settingsClass.getPowerMeterTextHold(),500u); QCOMPARE(d.settingsClass.getPowerMeterMarkerHold(),1000u);
        QCOMPARE(d.settingsClass.getPowerMeterBarSamples(),4u);
        exportFrames("all-fields",messages(d));
        MainWindowImpl window; window.comboBoxBand->setCurrentIndex(5);
        window.checkBoxPowerMeterAllBands->setChecked(true);
        d.preferredPort="COM5"; window.applyDocument(d);
        QCOMPARE(window.spinBoxPowerMeterTextHold->value(),500); QCOMPARE(window.spinBoxPowerMeterMarkerHold->value(),1000);
        QCOMPARE(window.spinBoxPowerMeterBarSamples->value(),4);
        QCOMPARE(window.lineEditRXAntennaOutputs1->text(),QString("1@0"));
        QCOMPARE(window.lineEditRXAntennaOutputs2->text(),QString("1@0"));
        QCOMPARE(window.comboBoxRadioType->currentIndex(),5); QCOMPARE(window.comboBoxRadioMode->currentIndex(),2);
        QCOMPARE(window.sliderPollInterval->value(),255); QCOMPARE(window.comboBoxRadioStopbits->currentIndex(),1);
        QCOMPARE(window.findChild<QSpinBox*>("segment1Low")->value(),16800);
        QCOMPARE(window.comboBoxAntennaRotator4->currentIndex(),4);
        QVERIFY(window.checkBoxSubMenuEnabledAnt1->isChecked()); QVERIFY(window.checkBoxSubMenuEnabledAnt4->isChecked());
        QCOMPARE(messages(window),messages(d));
        window.bandData[6].setSubMenuType(0,SUBMENU_NONE); window.comboBoxBand->setCurrentIndex(6);
        QVERIFY(!window.checkBoxSubMenuEnabledAnt1->isChecked()); QVERIFY(window.checkBoxSubMenuEnabledAnt2->isChecked());
        window.comboBoxBand->setCurrentIndex(5); window.applyDocument(d);
        QVERIFY(window.checkBoxSubMenuEnabledAnt1->isChecked());
        QTemporaryDir directory; QVERIFY(directory.isValid()); QString error;
        const auto path=directory.filePath("saved.ini"); QVERIFY2(window.saveToFile(path,error),qPrintable(error));
        MainWindowImpl reopened; QVERIFY2(reopened.loadFromFile(path,error),qPrintable(error));
        QCOMPARE(messages(reopened),messages(d)); QCOMPARE(selectedSerialPort(reopened.comboBoxDevicePort),QString("COM5"));
        window.show(); QCoreApplication::processEvents(); QVERIFY(!window.grab().isNull());
        QDir().mkpath(QStringLiteral(OPENASC_ROOT "/build/configurator-release/screenshots"));
        QVERIFY(window.grab().save(QStringLiteral(OPENASC_ROOT "/build/configurator-release/screenshots/main.png")));
        for(int i=0;i<window.tabWidgetSettings->count();++i) {
            window.tabWidgetSettings->setCurrentIndex(i);
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(QStringLiteral(OPENASC_ROOT "/build/configurator-release/screenshots/tab-%1.png").arg(i)));
        }
    }
    void repeatedProgrammingAndReconnect() {
        FakeBox box; CommClass port(&box); QSignalSpy complete(&port,&CommClass::eventReceieved), errors(&port,&CommClass::failed);
        ConfigDocument first, second; second.settingsClass.setNetworkAddress(23); second.rxAntennas.setAntennaName(11,"New box");
        const auto a=messages(first), b=messages(second);
        first.send(port); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000); QCOMPARE(box.writes,a); QVERIFY(!port.isBusy());
        box.writes.clear(); second.send(port); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),2,10000); QCOMPARE(box.writes,b);
        port.closePort(); box.writes.clear(); box.open(QIODevice::ReadWrite|QIODevice::Unbuffered);
        first.send(port); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),3,10000); QCOMPARE(box.writes,a); QCOMPARE(errors.count(),0);
        box.reject=true; second.send(port); QTRY_COMPARE(errors.count(),1); QVERIFY(!port.isOpen()); QVERIFY(!port.isBusy());
        box.reject=false; box.open(QIODevice::ReadWrite|QIODevice::Unbuffered); box.writes.clear();
        second.send(port); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),4,10000); QCOMPARE(box.writes,b);
    }
    void storedValuesFitGuiControls() {
        ConfigDocument d; QString error;
        auto records=fixture(); records[(CONFIG_RECORD_RADIO<<8)][5]=0;
        QVERIFY2(ConfigDocument::decode(records,d,error),qPrintable(error)); QCOMPARE(d.radioInterface.getStopbits(),quint8(1));
        d.radioInterface.setCIVAddress(0); d.radioInterface.setPollInterval(0);
        d.settingsClass.setDeviceIsMaster(false); d.settingsClass.setNumberOfDevices(0);
        d.settingsClass.setPowerMeterRefPower(0,65535); d.settingsClass.setPowerMeterVSWRAlarm(0,655.35f);
        d.settingsClass.setPowerMeterUpdateRateText(65535); d.settingsClass.setPowerMeterUpdateRateBargraph(65535);
        d.settingsClass.setPowerMeterTextHold(0); d.settingsClass.setPowerMeterMarkerHold(25500);
        d.settingsClass.setPowerMeterBarSamples(16);
        d.bandData[0].setDefaultAntenna(255);
        MainWindowImpl w; w.applyDocument(d);
        QCOMPARE(w.spinBoxCIVAddress->value(),0); QCOMPARE(w.sliderPollInterval->value(),0);
        QCOMPARE(w.spinBoxNetworkNrOfDevices->value(),0); QCOMPARE(w.spinBoxPowerMeterRefPower->value(),65535);
        QCOMPARE(w.doubleSpinBoxPowerMeterSWR->value(),655.35); QCOMPARE(w.spinBoxPowerMeterUpdateRateText->value(),65535);
        QCOMPARE(w.spinBoxPowerMeterUpdateRateBargraph->value(),65535);
        QCOMPARE(w.spinBoxPowerMeterTextHold->value(),0); QCOMPARE(w.spinBoxPowerMeterMarkerHold->value(),25500);
        QCOMPARE(w.spinBoxPowerMeterBarSamples->value(),16);
        QVERIFY(!w.radioButtonAntennaDefault1->isChecked() && !w.radioButtonAntennaDefault4->isChecked());
        QVERIFY2(d.validate(error),qPrintable(error)); QCOMPARE(messages(w),messages(d));
    }
    void peakHoldSettings() {
        MainWindowImpl w;
        QCOMPARE(w.settingsClass.getPowerMeterTextHold(),1000u); QCOMPARE(w.settingsClass.getPowerMeterMarkerHold(),1000u);
        QCOMPARE(w.spinBoxPowerMeterTextHold->singleStep(),100); QCOMPARE(w.spinBoxPowerMeterMarkerHold->singleStep(),100);
        QCOMPARE(w.settingsClass.getPowerMeterUpdateRateBargraph(),50u);
        w.spinBoxPowerMeterTextHold->setValue(500); w.spinBoxPowerMeterMarkerHold->setValue(700);
        QCOMPARE(w.settingsClass.getPowerMeterTextHold(),500u); QCOMPARE(w.settingsClass.getPowerMeterMarkerHold(),700u);
        QCOMPARE(messages(w)[8],frame(CTRL_SET_DEVICE_SETTINGS,QByteArray::fromHex("06050701")));
        QTemporaryDir directory; QSettings ini(directory.filePath("meter.ini"),QSettings::IniFormat); w.save(ini);
        ConfigDocument loaded; QString error; QVERIFY2(loaded.load(ini,error),qPrintable(error)); QCOMPARE(messages(loaded),messages(w));
        ini.remove("Settings/PowerMeterTextHoldMs"); ini.remove("Settings/PowerMeterMarkerHoldMs");
        QVERIFY(loaded.load(ini,error)); QCOMPARE(loaded.settingsClass.getPowerMeterTextHold(),1000u);
        QCOMPARE(loaded.settingsClass.getPowerMeterMarkerHold(),1000u);
        for(const auto &bad:{QString("-100"),QString("555"),QString("25600"),QString("invalid"),QString("4294967396")}) {
            ini.setValue("Settings/PowerMeterTextHoldMs",bad); QVERIFY(!loaded.load(ini,error));
        }
        w.settingsClass.setPowerMeterTextHold(555); QVERIFY(!w.validate(error)); QVERIFY(messages(w).isEmpty());
        FakeBox legacyBox; legacyBox.legacy=true; legacyBox.records=fixture(1); CommClass legacyPort(&legacyBox); SettingsReadback read(legacyPort);
        QSignalSpy completed(&read,&SettingsReadback::completed); QVERIFY(read.start());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(),1,10000);
        auto legacy=read.document(); QCOMPARE(legacy.settingsClass.getPowerMeterTextHold(),0u); QCOMPARE(legacy.settingsClass.getPowerMeterMarkerHold(),0u);
        QCOMPARE(legacy.settingsClass.getPowerMeterBarSamples(),1u);
        FakeBox oldBox; oldBox.oldMeter=true; CommClass oldPort(&oldBox); QSignalSpy errors(&oldPort,&CommClass::failed);
        ConfigDocument().send(oldPort); QTRY_COMPARE(errors.count(),1);
        QCOMPARE(oldBox.writes.size(),9); QVERIFY(oldPort.errorString().contains("peak-hold"));
    }
    void barAveragingSettings() {
        MainWindowImpl w;
        QCOMPARE(w.settingsClass.getPowerMeterBarSamples(),1u);
        QCOMPARE(w.spinBoxPowerMeterBarSamples->minimum(),1); QCOMPARE(w.spinBoxPowerMeterBarSamples->maximum(),16);
        QCOMPARE(w.spinBoxPowerMeterBarSamples->singleStep(),1);
        QTemporaryDir directory; QSettings ini(directory.filePath("meter.ini"),QSettings::IniFormat);
        ConfigDocument loaded; QString error;
        for(int samples=1;samples<=16;++samples) {
            w.spinBoxPowerMeterBarSamples->setValue(samples); QCOMPARE(w.settingsClass.getPowerMeterBarSamples(),unsigned(samples));
            QCOMPARE(messages(w)[8],frame(CTRL_SET_DEVICE_SETTINGS,QByteArray::fromHex("060a0a")+char(samples)));
            w.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error)); QCOMPARE(messages(loaded),messages(w));
        }
        ini.remove("Settings/PowerMeterBarSamples");
        QVERIFY(loaded.load(ini,error)); QCOMPARE(loaded.settingsClass.getPowerMeterBarSamples(),1u);
        for(const auto &bad:{QVariant("-1"),QVariant("0"),QVariant("17"),QVariant("invalid"),QVariant("4294967297"),QVariant("1.5"),QVariant(1.5)}) {
            ini.setValue("Settings/PowerMeterBarSamples",bad); QVERIFY(!loaded.load(ini,error));
            QCOMPARE(loaded.settingsClass.getPowerMeterBarSamples(),1u); // Rejected load preserves document.
        }
        for(unsigned samples:{0u,17u,256u}) {
            w.settingsClass.setPowerMeterBarSamples(samples); QVERIFY(!w.validate(error)); QVERIFY(messages(w).isEmpty());
        }
        // A box with the earlier peak-hold extension still reads accurately.
        FakeBox box; auto &meter=box.records[CONFIG_RECORD_METER<<8];
        meter[2]=1; meter[5]=0; meter=withCrc(meter.left(6));
        CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        auto d=read.document(); QCOMPARE(d.settingsClass.getPowerMeterBarSamples(),1u);
        QCOMPARE(d.settingsClass.getPowerMeterTextHold(),500u); QCOMPARE(d.settingsClass.getPowerMeterMarkerHold(),1000u);
        // Valid CRC must not make an invalid version/window acceptable.
        for(int mode=0;mode<4;++mode) {
            auto records=fixture(); auto &bad=records[CONFIG_RECORD_METER<<8];
            bad[2]=mode==0 ? 1 : mode==3 ? 3 : 2; bad[5]=mode==1 ? 0 : mode==2 ? 17 : 1;
            bad=withCrc(bad.left(6));
            QVERIFY(!ConfigDocument::decode(records,d,error)); QCOMPARE(d.settingsClass.getPowerMeterBarSamples(),1u);
        }
    }
    void meterFullScaleSettings() {
        MainWindowImpl w; QString error;
        QCOMPARE(w.spinBoxPowerMeterFullScale->value(),0);
        QCOMPARE(w.spinBoxPowerMeterFullScale->text(),QString("From power meter"));
        w.comboBoxPowerMeterBand->setCurrentIndex(1); w.spinBoxPowerMeterFullScale->setValue(3000);
        w.comboBoxPowerMeterBand->setCurrentIndex(6); w.spinBoxPowerMeterFullScale->setValue(10000);
        w.comboBoxPowerMeterBand->setCurrentIndex(1); QCOMPARE(w.spinBoxPowerMeterFullScale->value(),3000);
        QCOMPARE(w.settingsClass.getPowerMeterFullScale(6),10000u);
        QByteArray payload(1+2*BAND_MAX,0); payload[0]=8; payload[3]=0x0b; payload[4]=char(0xb8); payload[13]=0x27; payload[14]=0x10;
        QCOMPARE(messages(w)[3],frame(CTRL_SET_DEVICE_SETTINGS,payload));
        QTemporaryDir directory; QSettings ini(directory.filePath("scales.ini"),QSettings::IniFormat);
        w.save(ini); ConfigDocument loaded; QVERIFY2(loaded.load(ini,error),qPrintable(error));
        QCOMPARE(messages(loaded),messages(w));
        MainWindowImpl reopened; reopened.applyDocument(loaded); reopened.comboBoxPowerMeterBand->setCurrentIndex(6);
        QCOMPARE(reopened.spinBoxPowerMeterFullScale->value(),10000);
        exportFrames("meter-scales",messages(w));
        for(const auto &bad:{"-1","65536","4294967296","1.5","invalid"}) {
            ini.setValue("Settings/PowerMeterFullScale[1]",bad); QVERIFY(!loaded.load(ini,error));
            QCOMPARE(loaded.settingsClass.getPowerMeterFullScale(1),3000u);
        }
        ini.remove("Settings/PowerMeterFullScale[1]"); QVERIFY(loaded.load(ini,error));
        QCOMPARE(loaded.settingsClass.getPowerMeterFullScale(1),0u); // Existing INIs use meter range.
        w.checkBoxPowerMeterAllBands->click(); w.spinBoxPowerMeterFullScale->setValue(65535);
        for(int i=0;i<BAND_MAX;++i) QCOMPARE(w.settingsClass.getPowerMeterFullScale(i),65535u);
        w.spinBoxPowerMeterFullScale->setValue(0);
        for(int i=0;i<BAND_MAX;++i) QCOMPARE(w.settingsClass.getPowerMeterFullScale(i),0u);
        w.settingsClass.setPowerMeterFullScale(1,65536); QVERIFY(!w.validate(error)); QVERIFY(messages(w).isEmpty());
        for(int badPart:{0,2,5,21}) {
            auto records=fixture(); records[CONFIG_RECORD_METER_SCALES<<8][badPart]^=1;
            QVERIFY(!ConfigDocument::decode(records,loaded,error)); QCOMPARE(loaded.settingsClass.getPowerMeterFullScale(6),10000u);
        }
        FakeBox box; CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed);
        QVERIFY(read.start()); QTRY_COMPARE_WITH_TIMEOUT(complete.count(),1,10000);
        reopened.applyDocument(read.document()); reopened.comboBoxPowerMeterBand->setCurrentIndex(6);
        QCOMPARE(reopened.spinBoxPowerMeterFullScale->value(),10000);
        reopened.save(ini); QVERIFY2(loaded.load(ini,error),qPrintable(error)); QCOMPARE(messages(loaded),messages(reopened));
        FakeBox oldBox; oldBox.oldScales=true; CommClass oldPort(&oldBox); QSignalSpy errors(&oldPort,&CommClass::failed);
        ConfigDocument().send(oldPort); QTRY_COMPARE(errors.count(),1);
        QCOMPARE(oldBox.writes.size(),4); QVERIFY(oldPort.errorString().contains("per-band power-meter scales"));
        QVERIFY(oldPort.errorString().contains("Station records have not been sent"));
        reopened.show();
        const QString path=QCoreApplication::applicationDirPath()+"/screenshots"; QDir().mkpath(path);
        QVERIFY(reopened.grab().save(path+"/power-meter-scale.png"));
    }
    void readFailureKeepsDocument() {
        for(int mode=0;mode<4;++mode) {
            FakeBox box; box.unsupported=mode==0; box.corrupt=mode==1; box.wrongOffset=mode==2;
            CommClass port(&box); SettingsReadback read(port); QSignalSpy complete(&read,&SettingsReadback::completed),errors(&port,&CommClass::failed);
            QVERIFY(read.start()); if(mode==3) port.cancel();
            QTRY_COMPARE(errors.count(),1); QCOMPARE(complete.count(),0); QVERIFY(!read.isActive()); QVERIFY(!port.isBusy());
        }
        ConfigDocument d; d.settingsClass.setNetworkAddress(42); QString error;
        auto records=fixture(); records[(CONFIG_RECORD_RX<<8)][2]=char(200);
        QVERIFY(!ConfigDocument::decode(records,d,error)); QCOMPARE(d.settingsClass.getNetworkAddress(),42);
        records=fixture(); records.remove(CONFIG_RECORD_SETTINGS<<8);
        QVERIFY(!ConfigDocument::decode(records,d,error)); QCOMPARE(d.settingsClass.getNetworkAddress(),42);
        records=fixture(); records[CONFIG_RECORD_METER<<8][3]^=1;
        QVERIFY(!ConfigDocument::decode(records,d,error)); QCOMPARE(d.settingsClass.getNetworkAddress(),42);
    }
    void timeoutAndMalformedReplies() {
        FakeBox box; box.silent=true; CommClass port(&box); QSignalSpy errors(&port,&CommClass::failed);
        port.addTXMessage(CTRL_GET_FIRMWARE_REV,0,nullptr);
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(),1,6500); QVERIFY(!port.isBusy()); QVERIFY(!port.isOpen());
        box.open(QIODevice::ReadWrite|QIODevice::Unbuffered); port.addTXMessage(CTRL_DONE,0,nullptr);
        QCoreApplication::processEvents(); box.inject(QByteArray::fromHex("fefe04ff"));
        QCOMPARE(errors.count(),2); QVERIFY(!port.isOpen());
    }
    void fragmentedDuplicateCannotAcknowledgeNextWrite() {
        FakeBox box; box.silent=true; CommClass port(&box);
        const auto ack=frame(COMPUTER_COMM_ACK,{});
        for(int split=1;split<ack.size();++split) {
            box.writes.clear();
            port.addTXMessage(CTRL_SET_TIME,0,nullptr);
            port.addTXMessage(CTRL_SET_TIME,0,nullptr);
            port.addTXMessage(CTRL_DONE,0,nullptr);
            QTRY_COMPARE(box.writes.size(),1);
            box.inject(ack+ack.left(split));
            QTRY_COMPARE(box.writes.size(),2);
            box.inject(ack.mid(split));
            QCoreApplication::processEvents();
            QCOMPARE(box.writes.size(),2);
            box.inject(ack);
            QTRY_COMPARE(box.writes.size(),3);
            box.inject(frame(CTRL_DONE,{}));
            QTRY_VERIFY(!port.isBusy());
        }
    }
    void cancelReadbackDuringProgress() {
        for(int cancelAt : {1,2}) {
            FakeBox box; CommClass port(&box); SettingsReadback read(port);
            int calls=0;
            connect(&read,&SettingsReadback::progress,this,[&](const QString &) {
                if(++calls==cancelAt) port.cancel();
            });
            read.start(); QTRY_COMPARE(calls,cancelAt);
            QVERIFY(!port.isOpen()); QVERIFY(!read.isActive()); QVERIFY(!port.isBusy());
            QCOMPARE(box.writes.size(),cancelAt-1);
            box.open(QIODevice::ReadWrite|QIODevice::Unbuffered);
            QSignalSpy complete(&read,&SettingsReadback::completed);
            QVERIFY(read.start()); QTRY_COMPARE(complete.count(),1);
        }
    }
    void cancelUploadWhileBusyStateIsReported() {
        FakeBox box; CommClass port(&box); ConfigDocument document;
        connect(&port,&CommClass::stateChanged,this,[&] {
            if(port.isBusy() && port.isOpen()) port.cancel();
        });
        document.send(port);
        QTRY_VERIFY(!port.isOpen());
        QVERIFY(!port.isBusy()); QVERIFY(box.writes.isEmpty());
    }
    void replyCallbacksCannotAdvanceTransfer() {
        FakeBox box; box.silent=true; CommClass port(&box);
        QSignalSpy errors(&port,&CommClass::failed),replies(&port,&CommClass::responseReceived);
        bool nested=false;
        connect(&port,&CommClass::responseReceived,this,[&](quint8,const QByteArray &) {
            if(nested) return;
            nested=true;
            QVERIFY(port.isBusy());
            port.addTXMessage(CTRL_DONE,0,nullptr);
            // Progress dialogs and application callbacks can dispatch queued
            // events. They must not send the next request while handling this ACK.
            QCoreApplication::processEvents();
            QCOMPARE(box.writes.size(),1);
            box.inject(frame(COMPUTER_COMM_ACK,{})); // Duplicate, not the next ACK.
        });
        port.addTXMessage(CTRL_SET_TIME,0,nullptr);
        port.addTXMessage(CTRL_GET_FIRMWARE_REV,0,nullptr);
        QTRY_COMPARE(box.writes.size(),1);
        box.inject(frame(COMPUTER_COMM_ACK,{}));
        QTRY_COMPARE(box.writes.size(),2); QCOMPARE(replies.count(),1);
        box.inject(frame(CTRL_GET_FIRMWARE_REV,"test"));
        QTRY_COMPARE(box.writes.size(),3); QCOMPARE(replies.count(),2);
        box.inject(frame(CTRL_DONE,{}));
        QTRY_VERIFY(!port.isBusy()); QCOMPARE(replies.count(),3); QCOMPARE(errors.count(),0);

        port.addTXMessage(CTRL_DONE,0,nullptr); QTRY_COMPARE(box.writes.size(),4);
        box.inject(frame(CTRL_DONE,{})); // Cancel before its deferred notification.
        port.closePort(); QCoreApplication::processEvents();
        QCOMPARE(replies.count(),3); QVERIFY(!port.isBusy());
    }
    void rotatorAndSubmenuCancel() {
        RotatorClass r; r.addRotator("A",10,1,0,360); r.addRotator("B",10,2,0,360);
        QCOMPARE(r.deleteRotator(0),0); QCOMPARE(r.getRotatorSubAddress(0),quint8(2)); QCOMPARE(r.getRotatorAddress(-1),quint8(0));
        QTemporaryDir dir; QSettings ini(dir.filePath("rotators.ini"),QSettings::IniFormat); r.writeSettings(ini);
        r.loadSettings(ini); r.loadSettings(ini); QCOMPARE(r.getRotatorSubAddress(0),quint8(2));
        BandClass band; band.setSubMenuType(0,SUBMENU_VERT_ARRAY);
        SubMenuImpl menu; menu.setAntenna(band,0); menu.radioButtonStack->click(); menu.pushButtonCancel->click();
        QCOMPARE(band.getSubMenuType(0),SUBMENU_VERT_ARRAY);
        band.setSubMenu4SQdirectionCount(0,2); band.setSubMenu4SQdirectionName(0,7,"SSE");
        band.setSubMenu4SQdirectionOutputStr(0,7,"1@5");
        menu.setAntenna(band,0); QVERIFY(!menu.lineEditDirection8->isEnabled());
        menu.pushButtonSave->click(); QCOMPARE(band.getSubMenu4SQdirectionName(0,7),QString("SSE"));
        QCOMPARE(band.getSubMenu4SQdirectionOutputStr(0,7),QString("1@5"));
        menu.spinBoxDirCount->setValue(0); QVERIFY(!menu.lineEditDirection1->isEnabled());
    }
    void portChoices() {
        QComboBox combo; populateSerialPorts(&combo,{{"COM5","\\\\.\\COM5","USB adapter"},{"COM11","\\\\.\\COM11","Second adapter"}});
        combo.setCurrentIndex(-1); combo.setEditText("COM5");
        populateSerialPorts(&combo,{{"COM5","\\\\.\\COM5","USB adapter"}});
        QCOMPARE(selectedSerialPort(&combo),QString("\\\\.\\COM5")); QCOMPARE(combo.currentText(),QString("COM5"));
        QCOMPARE(combo.itemData(combo.currentIndex(),Qt::ToolTipRole).toString(),QString("USB adapter\n\\\\.\\COM5"));
        combo.setEditText("/dev/ttyUSB0"); populateSerialPorts(&combo,{{"ttyUSB0","/dev/ttyUSB0","USB serial"}});
        QCOMPARE(combo.currentIndex(),0); QCOMPARE(selectedSerialPort(&combo),QString("/dev/ttyUSB0"));
        populateSerialPorts(&combo,{}); QCOMPARE(selectedSerialPort(&combo),QString("/dev/ttyUSB0"));
    }
    void invalidIniAndCancelledFileOperation() {
        QTemporaryDir dir; ConfigDocument d; QSettings ini(dir.filePath("invalid.ini"),QSettings::IniFormat); d.save(ini);
        ini.setValue("80M/SubMenu/size",500); ini.sync(); QString error;
        d.settingsClass.setNetworkAddress(42); QVERIFY(!d.load(ini,error)); QCOMPARE(d.settingsClass.getNetworkAddress(),42);
        ini.setValue("80M/SubMenu/size",4); ini.setValue("Settings/networkAddress",-1); QVERIFY(!d.load(ini,error));
        MainWindowImpl w; const auto original=messages(w); QVERIFY(!w.loadFromFile({},error)); QVERIFY(!w.saveToFile({},error)); QCOMPARE(messages(w),original);
    }
    void stationExamples() {
        QDir examples(qEnvironmentVariable("OPENASC_TEST_EXAMPLES",QStringLiteral(OPENASC_ROOT "/conf_examples")));
        const auto files=examples.entryList({"*.ini"},QDir::Files);
        if(files.isEmpty()) QSKIP("User station examples are optional local test inputs.");
        QTemporaryDir tmp; MainWindowImpl window; FakeBox box; CommClass port(&box); QSignalSpy done(&port,&CommClass::eventReceieved);
        int count=0;
        for(const auto &file:files) {
            QSettings original(examples.filePath(file),QSettings::IniFormat); ConfigDocument d; QString error;
            QVERIFY2(d.load(original,error),qPrintable(file+": "+error));
            QVERIFY2(window.loadFromFile(examples.filePath(file),error),qPrintable(error));
            if(!d.validate(error)) {
                // User confirmed that output 0 in the 2024 radio-4 file is an
                // old configuration mistake. Open it for editing, never send it.
                QVERIFY(error.contains("0@5")); QVERIFY(messages(d).isEmpty());
                QCOMPARE(window.bandData[2].getAntennaOutputStr(10),QString("0@5"));
                qInfo()<<file<<error;
                continue;
            }
            QCOMPARE(messages(window),messages(d));
            exportFrames(file,messages(d));
            QVERIFY2(window.saveToFile(tmp.filePath(file),error),qPrintable(error));
            QSettings saved(tmp.filePath(file),QSettings::IniFormat); ConfigDocument again; QVERIFY2(again.load(saved,error),qPrintable(error));
            QCOMPARE(messages(again),messages(d));
            // Reuse the application and communication objects for every box/file.
            box.writes.clear(); again.send(port); ++count; QTRY_COMPARE_WITH_TIMEOUT(done.count(),count,10000);
            QCOMPARE(box.writes,messages(d)); port.closePort(); box.open(QIODevice::ReadWrite|QIODevice::Unbuffered);
        }
        qInfo()<<"Verified station INI files:"<<files;
    }
};
QTEST_MAIN(ConfiguratorTest)
#include "configurator_test.moc"
