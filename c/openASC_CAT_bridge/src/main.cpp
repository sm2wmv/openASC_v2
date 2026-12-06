// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QStandardPaths>
#include <QSystemTrayIcon>

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("openASC CAT Bridge"); app.setOrganizationName("openASC");
    const auto path=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if(!QDir().mkpath(path)) return 1;
    QLockFile lock(path+"/bridge.lock"); lock.setStaleLockTime(0);
    const auto name="openasc-cat-"+QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex().left(20));
    if(!lock.tryLock(0)) {
        QLocalSocket existing; existing.connectToServer(name);
        if(existing.waitForConnected(1000)) { existing.write("show\n"); existing.waitForBytesWritten(1000); }
        else QMessageBox::information(nullptr,app.applicationName(),"The CAT bridge is already running. Open it from the notification area.");
        return 0;
    }
    SerialBridge bridge;
    BridgeWindow window(&bridge);
    QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption); QLocalServer::removeServer(name); server.listen(name);
    QObject::connect(&server,&QLocalServer::newConnection,&window,[&] {
        while(auto *client=server.nextPendingConnection()) { window.showSettings(); client->disconnectFromServer(); client->deleteLater(); }
    });
    QPixmap pixmap(32,32); pixmap.fill(Qt::transparent);
    { QPainter painter(&pixmap); painter.setRenderHint(QPainter::Antialiasing);
      painter.setBrush(QColor("#315cb2")); painter.setPen(Qt::NoPen); painter.drawRoundedRect(1,1,30,30,6,6);
      painter.setPen(QPen(Qt::white,2)); painter.drawLine(7,11,25,11); painter.drawLine(20,7,25,11); painter.drawLine(20,15,25,11);
      painter.drawLine(7,22,25,22); painter.drawLine(7,22,12,18); painter.drawLine(7,22,12,26); }
    QSystemTrayIcon tray(QIcon(pixmap),&app); window.setWindowIcon(QIcon(pixmap));
    QMenu menu;
    auto *status=menu.addAction(bridge.status()); status->setEnabled(false);
    menu.addSeparator();
    menu.addAction("Settings…",&window,&BridgeWindow::showSettings);
    menu.addAction("CAT traffic…",&window,&BridgeWindow::showTraffic);
    auto *pause=menu.addAction("Pause for configuration",&bridge,&SerialBridge::pause);
    auto *resume=menu.addAction("Resume",&bridge,[&] {
        if(window.savedSettings().validate().isEmpty()) bridge.start(window.savedSettings()); else window.showSettings();
    });
    menu.addSeparator(); menu.addAction("Exit",&app,&QCoreApplication::quit);
    auto update=[&](const QString &text) { status->setText(text); tray.setToolTip("openASC CAT Bridge\n"+text);
        pause->setEnabled(bridge.isRunning()); resume->setEnabled(!bridge.isRunning()); };
    QObject::connect(&bridge,&SerialBridge::statusChanged,&app,update);
    QObject::connect(&tray,&QSystemTrayIcon::activated,&window,[&](QSystemTrayIcon::ActivationReason reason) {
        if(reason==QSystemTrayIcon::DoubleClick || reason==QSystemTrayIcon::Trigger) window.showSettings();
    });
    tray.setContextMenu(&menu);
    window.hideOnClose=QSystemTrayIcon::isSystemTrayAvailable();
    app.setQuitOnLastWindowClosed(!window.hideOnClose);
    if(window.hideOnClose) tray.show();
    const bool configured=window.savedSettings().validate().isEmpty();
    if(configured) bridge.start(window.savedSettings());
    update(bridge.status());
    if(!app.arguments().contains("--background") || !configured || !window.hideOnClose) window.showSettings();
    const auto result=app.exec(); bridge.pause(); return result;
}
