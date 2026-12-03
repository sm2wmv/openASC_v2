// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QDir>
#include <QSettings>
#include "mainwindowimpl.h"
#include "commands.h"
static QByteArray frame(quint8 command, QByteArray data) {
    QByteArray result(2, char(0xfe)); result.append(char(command));
    result.append(char(data.size() >> 8)); result.append(char(data.size()));
    result += data; result.append(char(0xfd)); return result;
}
class UITest : public QObject {
    Q_OBJECT
private slots:
    void inactivityAndReconnect() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const QString previous = QDir::currentPath();
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "127.0.0.1");
            settings.setValue("Settings/networkPort", server.serverPort());
            settings.setValue("Settings/activityTimer", true);
            settings.setValue("Settings/activityTimerTimeoutLimit", 30);
        }
        {
            MainWindowImpl window;
            window.actionConnectTriggered();
            for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
            window.timerPollStatusUpdate(); // A pending connection must not be aborted.
            QTRY_VERIFY(window.TCPComm->isConnected());
            QTRY_VERIFY(server.hasPendingConnections());
            QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
            // Quiet connection survives the old 15-second packet-idle watchdog.
            for (int i=0; i<1600; ++i) window.timerPollStatusUpdate();
            QVERIFY(window.TCPComm->isConnected());
            QByteArray info(1, char(11)); info += "Antenna 12";
            peer->write(frame(REMOTE_COMMAND_RX_ANT_INFO, info)); peer->flush();
            QTRY_VERIFY(window.TCPComm->rxQueueSize()); window.timerPollRXQueueUpdate();
            QCOMPARE(window.frameRXAntennas->findChildren<QPushButton*>().size(), 1);
            peer->write(frame(REMOTE_COMMAND_RX_ANT_INFO, info)); peer->flush();
            QTRY_VERIFY(window.TCPComm->rxQueueSize()); window.timerPollRXQueueUpdate();
            QCOMPARE(window.frameRXAntennas->findChildren<QPushButton*>().size(), 1);
            // Invalid indices and truncated frames reach the real UI dispatcher safely.
            peer->write(frame(REMOTE_COMMAND_RX_ANT_INFO, QByteArray(1, char(255))) +
                frame(REMOTE_COMMAND_ROTATOR_SET_HEADING, {}) + frame(REMOTE_COMMAND_BAND_INFO, {})); peer->flush();
            QTRY_COMPARE(window.TCPComm->rxQueueSize(), 3u);
            while (window.TCPComm->rxQueueSize()) window.timerPollRXQueueUpdate();
            for (int i=0; i<29; ++i) window.timerActivityUpdate();
            QVERIFY(window.TCPComm->isConnected());
            window.pushButtonMenuClicked(); window.timerPollStatusUpdate(); // User action renews the lease.
            for (int i=0; i<29; ++i) window.timerActivityUpdate();
            QVERIFY(window.TCPComm->isConnected());
            // Incoming display/status traffic does not count as user activity.
            peer->write(frame(REMOTE_COMMAND_CONNECTED, {})); peer->flush();
            QTRY_VERIFY(window.TCPComm->rxQueueSize()); window.timerPollRXQueueUpdate();
            QTimer::singleShot(0, [] {
                for (auto *widget : QApplication::topLevelWidgets())
                    if (auto *box = qobject_cast<QMessageBox*>(widget)) box->accept();
            });
            window.timerActivityUpdate();
            QVERIFY(!window.TCPComm->isConnected());
            QTRY_COMPARE(peer->state(), QAbstractSocket::UnconnectedState);
            window.actionConnectTriggered();
            for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
            QTRY_VERIFY(window.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
            QScopedPointer<QTcpSocket> next(server.nextPendingConnection());
            next->write(frame(REMOTE_COMMAND_RX_ANT_INFO, info)); next->flush();
            QTRY_VERIFY(window.TCPComm->rxQueueSize()); window.timerPollRXQueueUpdate();
            QCOMPARE(window.frameRXAntennas->findChildren<QPushButton*>().size(), 1);
            window.actionDisconnectTriggered();
        }
        QVERIFY(QDir::setCurrent(previous));
    }
};
QTEST_MAIN(UITest)
#include "ui_test.moc"
