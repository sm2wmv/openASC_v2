// SPDX-License-Identifier: GPL-3.0-or-later
// Capture the real Controller with synthetic settings and a loopback-only fake box.
#include "mainwindowimpl.h"
#include "appearance.h"
#include "nativepeer.h"
#include <QApplication>
#include <QFontDatabase>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTextEdit>
#include <QThread>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QPainter>
#include "../../../uC/front_panel/led_control.h"

static QByteArray frame(int command,const QByteArray &data={}) {
    QByteArray result(2,char(0xfe)); result+=char(command); result+=char(data.size()>>8);
    result+=char(data.size()); result+=data; result+=char(0xfd); return result;
}
template<class F> void until(F condition) {
    QElapsedTimer timer; timer.start();
    while(!condition()) { QCoreApplication::processEvents(); QThread::msleep(1); if(timer.elapsed()>3000) qFatal("Preview connection timeout"); }
}
static void capture(QWidget &widget,const QString &path) {
    widget.show(); QCoreApplication::processEvents();
    if(!widget.grab().save(path)) qFatal("Cannot save preview");
}
static void pttSamples(MainWindowImpl &window,unsigned state,const QString &path) {
    QWidget panel; auto *layout=new QHBoxLayout(&panel); layout->setContentsMargins(14,14,14,14); layout->setSpacing(12);
    const int states[]{LED_PTT_STATUS_OK,LED_PTT_STATUS_INHIBIT,LED_PTT_STATUS_ACTIVE};
    const QStringList names{"Idle","Blocked","Transmitting"};
    for(int i=0;i<3;++i) {
        window.setLEDStatus(state,states[i]);
        auto *card=new QGroupBox(names[i],&panel); auto *row=new QHBoxLayout(card);
        auto *indicator=new QLabel; indicator->setPixmap(window.labelLEDPTT->pixmap(Qt::ReturnByValue));
        row->addWidget(indicator,0,Qt::AlignVCenter); row->addWidget(new QLabel("PTT")); row->addStretch();
        layout->addWidget(card);
    }
    panel.resize(566,100); capture(panel,path);
    window.setLEDStatus(state,LED_PTT_STATUS_OK);
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    int font=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeuib.ttf");
    if(font>=0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(),10));
    ControllerAppearance::applyTheme();
    QDir output(argc>1 ? QString::fromLocal8Bit(argv[1]) : "screenshots");
    const QString outputPath=output.absolutePath(); QDir().mkpath(outputPath);
    QTemporaryDir temporary; if(!temporary.isValid()) return 1;
    const QString previous=QDir::currentPath(); QDir::setCurrent(temporary.path());
    QTcpServer server; if(!server.listen(QHostAddress::LocalHost)) return 2;
    {
        QSettings s("settings.ini",QSettings::IniFormat);
        s.setValue("Settings/mainWindowPosX",0); s.setValue("Settings/showMousePointer",true);
        s.setValue("Settings/frameRotatorWindow",true);
        s.setValue("Settings/BargraphsUpdateRate",100); s.setValue("Settings/TextUpdateRate",200);
        s.setValue("Settings/networkIPAddress","station.example.net"); s.setValue("Settings/networkPort",4750);
        s.setValue("Settings/powerMeterNetworkIPAddress","analyzer.example.net"); s.setValue("Settings/powerMeterNetworkPort",34555);
        for(int i=0;i<4;++i) {
            s.setValue(QString("Settings/Box%1Name").arg(QChar('A'+i)),QStringList{"B1","B2","C","D"}[i]);
            s.setValue(QString("Settings/Box%1NetworkAddr").arg(QChar('A'+i)),10+i);
        }
        QSettings r("rotator_settings.ini",QSettings::IniFormat);
        r.beginGroup("40m"); r.beginWriteArray("Ant",3);
        for(int i=0;i<3;++i) {
            r.setArrayIndex(i); r.setValue("Name",QStringList{"3/3el","2/2el","4-SQ"}[i]);
            r.setValue("Exist",true); r.setValue("HasRotor",i<2); r.setValue("BeamWidth",i==2 ? 80 : 42);
            r.setValue("VerticalArray",i==2); r.setValue("VerticalArrayNrDirs",4);
            for(int j=0;j<4;++j) { r.setValue(QString("VerticalArrayDir%1Angle").arg(j+1),45+90*j); r.setValue(QString("VerticalArrayDir%1Name").arg(j+1),QStringList{"NE","SE","SW","NW"}[j]); }
        }
        r.endArray(); r.endGroup();
        const QStringList rx{"Bev 40 deg","Bev 85 deg","Bev 120 deg","Bev 180 deg","Bev 250 deg","Bev 280 deg","Bev 310 deg","Bev 0 deg"};
        const int dirs[]{40,85,120,180,250,280,310,0};
        for(int i=0;i<rx.size();++i) {
            r.setValue(QString("RXAntennas/RXAnt%1Name").arg(i+1),rx[i]);
            r.setValue(QString("RXAntennas/RXAnt%1StartDir").arg(i+1),(dirs[i]+350)%360);
            r.setValue(QString("RXAntennas/RXAnt%1StopDir").arg(i+1),(dirs[i]+10)%360);
        }
        const int presets[]{310,220,180,70,100};
        for(int i=0;i<5;++i) { r.setValue(QString("PresetButtons/Preset%1Text").arg(i+1),QStringList{"NA","SA","EU","AS","OC"}[i]); r.setValue(QString("PresetButtons/Preset%1Angle").arg(i+1),presets[i]); }
    }
    {
        MainWindowImpl w;
        for(auto *timer:w.findChildren<QTimer*>()) timer->stop();
        w.TCPComm->connectToHost("127.0.0.1",server.serverPort());
        until([&]{return w.TCPComm->isConnected()&&server.hasPendingConnections();});
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); fake.withSubmenus=true;
        fake.panel[10]=7; fake.panel[11]=1;
        if(!fake.synchronize(w)) qFatal("Native preview connection timeout");
        QByteArray data=frame(REMOTE_COMMAND_CONNECTED);
        const QStringList rx{"Bev 40 deg","Bev 85 deg","Bev 120 deg","Bev 180 deg","Bev 250 deg","Bev 280 deg","Bev 310 deg","Bev 0 deg"};
        for(int i=0;i<rx.size();++i) data+=frame(REMOTE_COMMAND_RX_ANT_INFO,QByteArray(1,char(i))+rx[i].toLatin1());
        const unsigned leds=(1u<<LED_STATUS_TX_ANT1)|(1u<<LED_STATUS_TX_ANT2)|(1u<<LED_STATUS_RX_ANT3)|
            (1u<<LED_STATUS_TXRX)|(1u<<LED_STATUS_RXANT)|(1u<<LED_STATUS_ROTATING)|(1u<<LED_STATUS_ROTATE);
        QByteArray radios(24,0); for(int i=0;i<4;++i) radios[i]=char(10+i);
        radios[6]=3; radios[8]=5; data+=frame(REMOTE_COMMAND_BAND_INFO,radios);
        peer->write(data); peer->flush(); until([&]{return w.TCPComm->rxQueueSize()>=10;});
        while(w.TCPComm->rxQueueSize()) w.timerPollRXQueueUpdate();
        capture(w,outputPath+"/01-main-window.png");
        capture(*w.frameRadioInfo,outputPath+"/08-radio-status.png");
        if(w.size()!=QSize(566,600)) qFatal("Main window size changed");
        if(w.pushButtonRotate->height()!=70 || w.pushButtonTX1->height()!=90 ||
           w.frameDisplay->height()!=94 || w.frameDisplay->contentsRect().width()<347)
            qFatal("Approved main controls changed size");
        auto &map=*w.rotatorWindow;
        // Two automatic turns reported by other operators, without sending
        // either a heading command or a synthetic local click.
        fake.panel[21]=1<<FLAG_ROTATOR_ROTATION_CCW;
        fake.panel[28]=1<<FLAG_ROTATOR_ROTATION_CW;
        NativePeer::put(fake.panel,26,65);
        NativePeer::put(fake.panel,33,3);
        fake.details.append(QByteArray(8,char(0xff)));
        NativePeer::put(fake.details,32,220); NativePeer::put(fake.details,34,120);
        fake.send();
        until([&]{NativePeer::drain(w); return map.getTargetDir(0)==220 && map.getTargetDir(1)==120;});
        map.setAntennaUsedBy(0,"B1"); map.setAntennaUsedBy(1,"B1"); map.setAntennaUsedBy(2,"C");
        map.pushButtonAnt1Clicked();
        capture(map,outputPath+"/02-rotator-window.png");
        if(map.size()!=QSize(800,600)) qFatal("Rotator window size changed");
        map.hide();
        auto *tabs=w.settingsDialog->findChild<QTabWidget*>("tabWidget");
        for(int i=0;i<tabs->count();++i) { tabs->setCurrentIndex(i); capture(*w.settingsDialog,outputPath+QString("/0%1-settings.png").arg(i+3)); }
        w.settingsDialog->hide();
        // Settings captures show the bordered defaults; these examples show the
        // optional frameless controls without changing the saved station setup.
        for(int i=0;i<SettingsDialog::FrameCount;++i) w.settingsDialog->setWindowFrame(SettingsDialog::FrameWindow(i),false);
        capture(map,outputPath+"/02-rotator-window.png"); map.hide();
        w.powerMeterWindow->setContext("40m",12,2000);
        w.powerMeterWindow->sample(1300,14,124,2000,12);
        w.powerMeterWindow->sample(800,14,130,2000,12);
        w.powerMeterWindow->timerUpdateTextUpdate(); w.powerMeterWindow->timerUpdateBargraphsUpdate();
        capture(*w.powerMeterWindow,outputPath+"/09-power-meter.png");
        w.powerMeterWindow->clear(); capture(*w.powerMeterWindow,outputPath+"/10-power-meter-offline.png"); w.powerMeterWindow->hide();
        auto *terminal=w.terminalWindow->findChild<QTextEdit*>("textEdit");
        terminal->setTextColor(QColor("#82c8ed")); terminal->append("openASC Controller - example terminal");
        terminal->setTextColor(QColor("#e1e8f0")); terminal->append("Box B1: 40m\nRX antenna: Bev 40 deg\nTarget heading: 310 degrees");
        terminal->setTextColor(QColor("#ff7070")); terminal->append("Example warning: command not available");
        capture(*w.terminalWindow,outputPath+"/05-terminal.png"); w.terminalWindow->hide();
        capture(*w.keypadWindow,outputPath+"/06-keypad.png"); w.keypadWindow->hide();
        pttSamples(w,leds,outputPath+"/07-ptt-states.png");
        capture(*w.menubar,outputPath+"/11-menu-bar.png");
        QContextMenuEvent context(QContextMenuEvent::Mouse,QPoint(40,20),w.powerMeterWindow->mapToGlobal(QPoint(40,20)));
        w.powerMeterWindow->show(); QApplication::sendEvent(w.powerMeterWindow,&context);
        if(auto *menu=w.powerMeterWindow->findChild<QMenu*>("windowContextMenu")) { capture(*menu,outputPath+"/12-window-menu.png"); menu->hide(); }
        w.powerMeterWindow->hide();
        w.TCPComm->stopConnection();
    }
    QDir::setCurrent(previous);
    return 0;
}
