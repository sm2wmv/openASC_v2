// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include "serialports.h"
#include "traffic.h"
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

static QSettings preferences() { return QSettings(QSettings::IniFormat,QSettings::UserScope,"openASC","CAT Bridge"); }
#ifdef Q_OS_WIN
static const char *runKey="openASC CAT Bridge";
#else
static QString startupFile() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/autostart/openasc-cat-bridge.desktop";
}
#endif
static bool startupEnabled() {
#ifdef Q_OS_WIN
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat);
    return run.contains(runKey);
#else
    return QFileInfo::exists(startupFile());
#endif
}
static bool setStartup(bool enabled) {
#ifdef Q_OS_WIN
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat);
    if(enabled) run.setValue(runKey,"\""+QDir::toNativeSeparators(QCoreApplication::applicationFilePath())+"\" --background");
    else run.remove(runKey);
    run.sync(); return run.status()==QSettings::NoError;
#else
    const auto file=startupFile();
    if(!enabled) return !QFileInfo::exists(file) || QFile::remove(file);
    if(!QDir().mkpath(QFileInfo(file).absolutePath())) return false;
    QString exe=QCoreApplication::applicationFilePath();
    exe.replace("\\","\\\\").replace("\"","\\\"").replace("`","\\`").replace("$","\\$").replace("%","%%");
    QSaveFile output(file);
    const auto text=("[Desktop Entry]\nType=Application\nName=openASC CAT Bridge\nExec=\""+exe+"\" --background\nTerminal=false\n").toUtf8();
    return output.open(QIODevice::WriteOnly) && output.write(text)==text.size() && output.commit();
#endif
}
BridgeWindow::BridgeWindow(SerialBridge *engine,QWidget *parent):QWidget(parent),bridge(engine) {
    setWindowTitle("openASC CAT Bridge"); setMinimumWidth(440);
    auto *layout=new QVBoxLayout(this);
    auto *intro=new QLabel("Connect the openASC front-panel USB port to microHAM Router’s 2nd CAT port. This utility runs independently in the notification area.",this);
    intro->setWordWrap(true); layout->addWidget(intro);
    auto *form=new QFormLayout;
    boxPort=new QComboBox(this); routerPort=new QComboBox(this);
    boxPort->setObjectName("boxPort"); routerPort->setObjectName("routerPort");
    boxPort->setEditable(true); routerPort->setEditable(true);
    const auto config=savedSettings();
    boxPort->setEditText(config.boxPort); routerPort->setEditText(config.routerPort);
    refreshSerialPorts(boxPort); refreshSerialPorts(routerPort);
    form->addRow("openASC USB port:",boxPort); form->addRow("microHAM 2nd CAT port:",routerPort);
    baud=new QComboBox(this); stopBits=new QComboBox(this);
    for(int value:{1200,2400,4800,9600,14400,19200,28800,38400,57600}) baud->addItem(QString::number(value),value);
    baud->setCurrentIndex(baud->findData(config.baud));
    stopBits->addItem("1",1); stopBits->addItem("2",2); stopBits->setCurrentIndex(stopBits->findData(config.stopBits));
    form->addRow("Baud rate:",baud); form->addRow("Stop bits:",stopBits); layout->addLayout(form);
    auto *refresh=new QPushButton("Refresh serial ports",this); layout->addWidget(refresh);
    connect(refresh,&QPushButton::clicked,this,[this] { refreshSerialPorts(boxPort); refreshSerialPorts(routerPort); });
    auto *help=new QLabel("Use the same baud rate and stop bits in the box and Router. Data format is 8 bits, no parity and no flow control. Enable CAT and select USB via PC bridge in the box configuration. Band decoding can use CAT-poll or BCD.\n\nPause the bridge before opening the USB port in the Configurator; resume it after configuration.",this);
    help->setWordWrap(true); layout->addWidget(help);
    autostart=new QCheckBox("Start in the background when I sign in",this); autostart->setChecked(startupEnabled()); layout->addWidget(autostart);
    status=new QLabel(bridge->status(),this); status->setWordWrap(true); status->setObjectName("status"); layout->addWidget(status);
    connect(bridge,&SerialBridge::statusChanged,status,&QLabel::setText);
    auto *debug=new QPushButton("CAT traffic…",this); debug->setObjectName("trafficButton"); layout->addWidget(debug);
    connect(debug,&QPushButton::clicked,this,&BridgeWindow::showTraffic);
    auto *buttons=new QHBoxLayout;
    auto *start=new QPushButton("Save and start",this),*pause=new QPushButton("Pause for configuration",this),*close=new QPushButton("Close",this);
    buttons->addWidget(start); buttons->addWidget(pause); buttons->addWidget(close); layout->addLayout(buttons);
    connect(start,&QPushButton::clicked,this,&BridgeWindow::save);
    connect(pause,&QPushButton::clicked,bridge,&SerialBridge::pause);
    connect(close,&QPushButton::clicked,this,&QWidget::close);
}
BridgeSettings BridgeWindow::savedSettings() const {
    auto settings=preferences();
    return {settings.value("BoxPort").toString(),settings.value("RouterPort").toString(),
        settings.value("Baud",38400).toInt(),settings.value("StopBits",1).toInt()};
}
void BridgeWindow::save() {
    const BridgeSettings config{selectedSerialPort(boxPort),selectedSerialPort(routerPort),baud->currentData().toInt(),stopBits->currentData().toInt()};
    const auto error=config.validate();
    if(!error.isEmpty()) { QMessageBox::warning(this,windowTitle(),error); return; }
    auto settings=preferences();
    settings.setValue("BoxPort",config.boxPort); settings.setValue("RouterPort",config.routerPort);
    settings.setValue("Baud",config.baud); settings.setValue("StopBits",config.stopBits); settings.sync();
    if(settings.status()!=QSettings::NoError || !setStartup(autostart->isChecked())) {
        QMessageBox::warning(this,windowTitle(),"Could not save the bridge or startup settings."); return;
    }
    bridge->start(config); emit settingsSaved();
}
void BridgeWindow::showSettings() { show(); raise(); activateWindow(); }
void BridgeWindow::showTraffic() {
    if(!traffic) traffic=new TrafficWindow(bridge,this);
    traffic->show(); traffic->raise(); traffic->activateWindow();
}
void BridgeWindow::closeEvent(QCloseEvent *event) {
    if(hideOnClose) { hide(); event->ignore(); }
    else QWidget::closeEvent(event);
}
