// SPDX-License-Identifier: GPL-2.0-or-later
// Offline screenshots of the real widgets using synthetic, in-memory settings.
#include "appearance.h"
#include "firmwarepreview.h"
#include "busscan.h"
#include <QTableWidget>
#include "mainwindowimpl.h"
#include "submenuimpl.h"
#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QTextStream>

static bool capture(QWidget &window, const QString &path)
{
    window.show();
    QCoreApplication::processEvents();
    return window.grab().save(path);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    const int font = QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
    if (font >= 0) QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 10));
#endif
    ConfiguratorAppearance::applyTheme();
    const QDir output(argc > 1 ? QString::fromLocal8Bit(argv[1]) : "configurator-preview");
    if (!QDir().mkpath(output.absolutePath())) return 1;

    ConfigDocument sample;
    sample.preferredPort = "COM5";
    sample.radioInterface.setRadioType(6); // FTDX101, MAIN receiver.
    sample.radioInterface.setRadioMode(3); // BCD band decoding with CAT features.
    sample.radioInterface.setCATEnable(true);
    sample.radioInterface.setPollInterval(100);
    sample.radioInterface.setSenseInput(1);
    sample.radioInterface.setRXPreamp(2);
    sample.radioInterface.setPowerEnabled(true);
    sample.radioInterface.setFrequencySeconds(3);
    for (int i=0; i<BAND_MAX; ++i) sample.radioInterface.setBandPower(i,100);
    sample.settingsClass.setSK3WButtons(true);
    sample.settingsClass.setNetworkAddress(1);
    sample.settingsClass.setNumberOfDevices(argc==3 ? 25 : 8);
    sample.settingsClass.setDeviceIsMaster(true);
    sample.settingsClass.setPowerMeterAddress(99,20);
    sample.settingsClass.setPowerMeterRefPower(99,3000);
    sample.settingsClass.setPowerMeterVSWRAlarm(99,3.0f);
    sample.settingsClass.setPowerMeterUpdateRateText(100);
    sample.settingsClass.setPowerMeterUpdateRateBargraph(100);
    sample.settingsClass.setAmpControlEnabled(true);
    sample.settingsClass.setAmpBandSegmentCount(3);
    sample.settingsClass.setAmpAddr(12);
    sample.settingsClass.setAmpSubAddr(1);
    for (int i=0; i<5; ++i) sample.settingsClass.setAmpFuncStatus(i,true);
    sample.settingsClass.setEthernetEnabled(true);
    sample.settingsClass.setEthernetIPAddr("192.168.1.130");
    sample.settingsClass.setEthernetSubmask("255.255.255.0");
    sample.settingsClass.setEthernetGateway("192.168.1.1");
    sample.settingsClass.setEthernetPort(4750);
    sample.settingsClass.setStatusFieldIndex(3);
    sample.sequencerFootswitch.setRadioPTTEnabled(true);
    sample.sequencerFootswitch.setAmpPTTEnabled(true);
    sample.sequencerFootswitch.setInhibitEnabled(true);
    sample.sequencerFootswitch.setInputEnabled(true);
    sample.sequencerFootswitch.setRadioPreDelay(10);
    sample.sequencerFootswitch.setAmpPreDelay(5);
    sample.sequencerFootswitch.setAntennaPostDelay(5);

    auto &band = sample.bandData[2]; // 40m; these are illustrative routes only.
    const QStringList antennas{"3/3el", "2/2el", "4-SQ", "3/3el BOP"};
    for (int i=0; i<4; ++i) {
        band.setAntennaName(i,antennas[i]);
        band.setAntennaOutputStr(i,QString::number(i+1)+"@5");
        band.setCombinationAllowed(i,true);
    }
    band.setAntennaOutputStr(4,"1,2@5"); band.setCombinationAllowed(4,true);
    band.setDefaultAntenna(0); band.setBandLockConf(1<<2);
    band.setSegmentCount(3);
    const int limits[]{7000,7050,7100,7200};
    const QStringList routes{"2,3,4@5","2,3,5@5","2,3@5"};
    for (int i=0; i<3; ++i) {
        band.setSegmentLow(i,limits[i]); band.setSegmentHigh(i,limits[i+1]); band.setSegmentOutputs(i,routes[i]); band.setSegmentAmpTune(i,true);
    }
    band.setSubMenuType(2,SUBMENU_VERT_ARRAY);
    band.setSubMenu4SQdirectionCount(2,4);
    const QStringList directions{"NE","SE","SW","NW"};
    for (int i=0; i<4; ++i) {
        band.setSubMenu4SQdirectionName(2,i,directions[i]);
        band.setSubMenu4SQdirectionOutputStr(2,i,QString::number(i+1)+"@8");
    }
    band.setSubMenuType(0,SUBMENU_STACK);
    band.setSubMenuStackName(0,"40m stack");
    band.setSubMenuStackCombinationCount(0,3);
    const QStringList stacks{"In phase","Out phase","Upper only"};
    for (int i=0; i<3; ++i) {
        band.setSubMenuStackCombinationName(0,i,stacks[i]);
        band.setSubMenuStackCombinationOutputStr(0,i,QString::number(i+1)+"@9");
    }
    sample.rotators.addRotator("40m main",18,1,0,450);
    sample.rotators.addRotator("40m second",18,2,0,450);
    for (int i=0; i<2; ++i) {
        band.setRotatorProperties(i,sample.rotators.getRotatorIndex(i),18,i+1,0,450);
        band.setHasRotator(i,true);
    }
    const QStringList receive{"Bev 40 deg","Bev 85 deg","Bev 120 deg","Bev 180 deg",
        "Bev 250 deg","Bev 280 deg","Bev 310 deg","Bev 0 deg","Loop N/S","Loop E/W","Vertical","Spare"};
    for (int i=0; i<12; ++i) {
        sample.rxAntennas.setAntennaName(i,receive[i]);
        sample.rxAntennas.setAntennaOutputStr(i,QString::number(i+1)+"@6");
    }
    for (int i=0; i<5; ++i) sample.rxAntennas.setBandOutputString(i,QString::number(i+1)+"@7");

    MainWindowImpl window;
    window.applyDocument(sample);
    window.comboBoxBand->setCurrentIndex(2);
    window.comboBoxPowerMeterBand->setCurrentIndex(2);
    window.comboBoxRadioBaudRate->setCurrentIndex(window.comboBoxRadioBaudRate->findText("38400"));
    window.comboBoxRotators->setCurrentIndex(1);
    if (argc==3) {
        window.tabWidgetSettings->setCurrentIndex(0);
        window.resize(1000,712);
        CommClass offline;
        BusScanDialog scan(offline);
        BusInventory example;
        example.local=4; example.limit=25; example.total=5;
        constexpr quint8 available=UNIT_INFO|UNIT_LOADER|UNIT_IMAGE|UNIT_HOLD|UNIT_FRESH;
        example.units[1]={1,FW_FRONT,available|UNIT_MASTER,0x39873cef};
        example.units[4]={1,FW_FRONT,available|UNIT_LOCAL,0x39873cef};
        example.units[6]={2,FW_DRIVER_V2,available,0x4f8d9596};
        example.units[12]={7,FW_GENIO_PA,available,0x4abda392};
        example.units[18]={4,FW_GENIO_SJ2W,available,0x938ce36c};
        scan.showInventory(example);
        scan.findChild<QTableWidget *>("busUnits")->selectRow(3);
        if(!capture(scan,output.filePath("scan.png"))) return 5;
        scan.hide();
        return previewBusUpdate(window,QString::fromLocal8Bit(argv[2]),
                 output.filePath("general-io-update.png")) ? 0 : 4;
    }
    const QStringList names{"01-overview","02-radio-features","03-tx-antennas","04-rx-antennas",
        "05-sequencer","06-rotators","07-external-control","08-misc"};
    for (int i=0; i<window.tabWidgetSettings->count(); ++i) {
        window.tabWidgetSettings->setCurrentIndex(i);
        if (!capture(window,output.filePath(names[i]+".png"))) return 2;
    }
    for (int antenna : {2,0}) {
        SubMenuImpl submenu(&window);
        submenu.setAntenna(window.bandData[2],antenna);
        if (!capture(submenu,output.filePath(antenna==2 ? "09-vertical-array.png" : "10-stack.png"))) return 3;
    }
    QTextStream(stdout) << "Saved all eight tabs and both antenna submenus to " << output.absolutePath() << '\n';
    return 0;
}
