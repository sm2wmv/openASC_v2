// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "appearance.h"
#include <QTcpServer>
#include <QTemporaryDir>
#include <QDir>
#include <QSettings>
#include <QFontDatabase>
#include <QStatusBar>
#include <QStyleFactory>
#include <QPainter>
#include <QAbstractItemView>
#include "mainwindowimpl.h"
#include "commands.h"
#include "nativepeer.h"
#include "../../../uC/ext_events.h"
#include "../../../uC/front_panel/led_control.h"
static QByteArray frame(quint8 command, QByteArray data) {
    QByteArray result(2, char(0xfe)); result.append(char(command));
    result.append(char(data.size() >> 8)); result.append(char(data.size()));
    result += data; result.append(char(0xfd)); return result;
}
class UITest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        // The offscreen plugin does not discover Windows system fonts itself.
        const int font = QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeuib.ttf");
        if (font >= 0) QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 11));
#endif
        ControllerAppearance::applyTheme();
    }
    void indicatorStatesAndSettingsLayout() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory { QString path=QDir::currentPath(); ~RestoreDirectory() { QDir::setCurrent(path); } } restore;
        QVERIFY(QDir::setCurrent(directory.path()));
        MainWindowImpl window; window.show(); QCoreApplication::processEvents();
        const auto center=[](QLabel *label) {
            const QImage image=label->pixmap(Qt::ReturnByValue).toImage();
            return image.pixelColor(image.width()/2,image.height()/2);
        };
        window.setLEDStatus(0,LED_PTT_STATUS_OK);
        QCOMPARE(center(window.labelLEDPTT).alpha(),0);
        window.setLEDStatus(0,LED_PTT_STATUS_INHIBIT);
        QCOMPARE(center(window.labelLEDPTT),QColor("#ff6b72"));
        window.setLEDStatus(0,LED_PTT_STATUS_ACTIVE);
        QCOMPARE(center(window.labelLEDPTT),QColor("#4ed68a"));
        window.setLEDStatus((1u<<LED_STATUS_TX_ANT1)|(1u<<LED_STATUS_RX_ANT3)|
                            (1u<<LED_STATUS_ROTATING)|(1u<<LED_STATUS_RXANT),LED_PTT_STATUS_OK);
        QCOMPARE(center(window.labelLEDTX1),QColor("#4ed68a"));
        QCOMPARE(center(window.labelLEDTX2).alpha(),0);
        QCOMPARE(center(window.labelLEDRX3),QColor("#ff6b72"));
        QCOMPARE(center(window.labelLEDRotating),QColor("#f1ce55"));
        QCOMPARE(center(window.rotatorWindow->labelLEDRXMode),QColor("#4ed68a"));
        window.setLEDStatus(0,LED_PTT_STATUS_OK);
        QCOMPARE(center(window.rotatorWindow->labelLEDRXMode).alpha(),0);
        QCOMPARE(center(window.labelLEDRemote).alpha(),0);
        QVERIFY(window.pushButtonRotate->font().bold());
        QVERIFY(window.labelBoxABand->font().bold());
        QVERIFY(!window.pushButtonMenu->font().bold());
        QVERIFY(window.pushButtonMenu->width()>=65);
        QCOMPARE(window.frameStatus->width(),220);
        auto &settings=*window.settingsDialog;
        auto *tabs=settings.findChild<QTabWidget*>("tabWidget"); QVERIFY(tabs);
        settings.show();
        for(int page=0;page<tabs->count();++page) {
            tabs->setCurrentIndex(page); QCoreApplication::processEvents();
            for(auto *widget:settings.findChildren<QWidget*>()) {
                if (!widget->isVisible() || !(qobject_cast<QLabel*>(widget) || qobject_cast<QAbstractButton*>(widget) ||
                    qobject_cast<QComboBox*>(widget) || qobject_cast<QAbstractSpinBox*>(widget) || qobject_cast<QLineEdit*>(widget))) continue;
                QVERIFY2(widget->visibleRegion().contains(widget->rect()),qPrintable(widget->objectName()));
            }
        }
        QVERIFY(settings.width()<=440); QVERIFY(settings.height()<=500);
    }
    void radioStatusRowsAndColumns() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory { QString path=QDir::currentPath(); ~RestoreDirectory() { QDir::setCurrent(path); } } restore;
        QVERIFY(QDir::setCurrent(directory.path()));
        MainWindowImpl window;
        QLabel *names[]{window.labelBoxAName,window.labelBoxBName,window.labelBoxCName,
                        window.labelBoxDName,window.labelBoxEName,window.labelBoxFName};
        QLabel *bands[]{window.labelBoxABand,window.labelBoxBBand,window.labelBoxCBand,
                        window.labelBoxDBand,window.labelBoxEBand,window.labelBoxFBand};
        const QStringList stationNames{"B1","B2","C","D","E","F"};
        for(int i=0;i<6;++i) {
            names[i]->setText("Radio "+stationNames[i]+":");
            bands[i]->setText(i%2 ? "None" : "40m");
        }
        window.show(); QCoreApplication::processEvents();
        const auto bounds=[&window](QWidget *widget) { return QRect(widget->mapTo(window.frameRadioInfo,QPoint()),widget->size()); };
        QVector<QRect> initial;
        for(int i=0;i<6;++i) {
            QCOMPARE(bounds(names[i]).top(),bounds(bands[i]).top());
            QCOMPARE(bounds(names[i]).top(),bounds(names[i%2]).top());
            if(i%2) {
                QCOMPARE(bounds(names[i]).left(),bounds(names[i-1]).left());
                QCOMPARE(bounds(bands[i]).left(),bounds(bands[i-1]).left());
            }
            for(auto *label:{names[i],bands[i]}) {
                QVERIFY(label->visibleRegion().contains(label->rect()));
                QVERIFY(label->font().bold()); QCOMPARE(label->font().pointSize(),10);
                initial.append(bounds(label));
            }
        }
        for(int i=0;i<6;++i) bands[i]->setText(i%2 ? "160m" : "6m");
        QCoreApplication::processEvents();
        for(int i=0;i<6;++i) {
            QCOMPARE(bounds(names[i]),initial[2*i]);
            QCOMPARE(bounds(bands[i]),initial[2*i+1]);
        }
        QCOMPARE(window.frameRadioInfo->size(),QSize(555,56));
        QCOMPARE(window.size(),QSize(566,600));
    }
    void hostnameSettingsAndCancel() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const QString previous = QDir::currentPath();
        QVERIFY(QDir::setCurrent(directory.path()));
        {
            SettingsDialog settings;
            auto *panel = settings.findChild<QLineEdit*>("lineEditIP");
            auto *meter = settings.findChild<QLineEdit*>("lineEditPowerMeterIP");
            QVERIFY(panel && meter);
            panel->setText("  localhost  "); meter->setText(" gateway.example.net ");
            settings.saveSettings();
            QCOMPARE(panel->text(), QStringLiteral("localhost"));
            QCOMPARE(settings.getPowerMeterNetworkIPAddress(), QStringLiteral("gateway.example.net"));
            if (qEnvironmentVariableIsSet("OPENASC_TEST_SCREENSHOTS")) {
                settings.resize(settings.sizeHint());
                QVERIFY(settings.grab().save(QCoreApplication::applicationDirPath()+"/hostname-settings.png"));
            }
        }
        {
            SettingsDialog reloaded;
            QCOMPARE(reloaded.getNetworkIPAddress(), QStringLiteral("localhost"));
            QCOMPARE(reloaded.getPowerMeterNetworkIPAddress(), QStringLiteral("gateway.example.net"));
        }
        {
            MainWindowImpl window;
            window.actionConnectTriggered();
            QVERIFY(!window.actionConnect->isEnabled());
            QVERIFY(window.actionDisconnect->isEnabled());
            window.actionDisconnectTriggered();
            QTest::qWait(100);
            QVERIFY(!window.TCPComm->isConnecting()); QVERIFY(!window.TCPComm->isConnected());
            QVERIFY(window.actionConnect->isEnabled());
            QVERIFY(!window.actionDisconnect->isEnabled());
            QCOMPARE(window.labelLEDRemote->toolTip(), QStringLiteral("Disconnected"));
            QVERIFY(!window.findChild<QStatusBar*>());
        }
        QVERIFY(QDir::setCurrent(previous));
    }
    void connectedLayout_data() {
        QTest::addColumn<int>("antennas");
        QTest::newRow("no-rx-antennas") << 0;
        QTest::newRow("eight-rx-antennas") << 8;
        QTest::newRow("twelve-rx-antennas") << 12;
    }
    void connectedLayout() {
        QFETCH(int, antennas);
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory {
            QString path = QDir::currentPath();
            ~RestoreDirectory() { QDir::setCurrent(path); }
        } restoreDirectory;
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        QTcpServer refused; QVERIFY(refused.listen(QHostAddress::LocalHost));
        const auto refusedPort = refused.serverPort(); refused.close();
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "localhost");
            settings.setValue("Settings/networkPort", server.serverPort());
            settings.setValue("Settings/powerMeterEnabled", true);
            settings.setValue("Settings/powerMeterNetworkIPAddress", "127.0.0.1");
            settings.setValue("Settings/powerMeterNetworkPort", refusedPort);
            settings.setValue("Settings/PickupAddr2",12);
            settings.setValue("Settings/BoxANetworkAddr", 10);
            settings.setValue("Settings/BoxBNetworkAddr", 20);
            settings.setValue("Settings/BoxCNetworkAddr", 30);
            settings.setValue("Settings/BoxAName", "1");
            settings.setValue("Settings/BoxBName", "2");
            settings.setValue("Settings/BoxCName", "3");
        }
        MainWindowImpl window;
        // Settle the hidden dialog's initial Qt layout before recording it.
        const QPixmap initialRotator = window.rotatorWindow->grab();
        QVERIFY(!initialRotator.isNull());
        const QSize rotatorSize = window.rotatorWindow->size();
        QCOMPARE(rotatorSize, QSize(800, 600));
        QMap<QWidget*, QRect> rotatorControls;
        for (auto *button : window.rotatorWindow->findChildren<QPushButton*>())
            rotatorControls.insert(button, button->geometry());
        QSignalSpy meterErrors(window.busClient, &WMVBusClient::connectionError);
        window.show();
        window.actionConnectTriggered();
        QTRY_VERIFY(window.TCPComm->isConnected());
        QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(window));
        // A real box keeps sending bounded heartbeats while Windows waits for
        // a refused gateway connection. Without them the native session expires.
        QTimer heartbeat(&window); heartbeat.setInterval(500);
        connect(&heartbeat,&QTimer::timeout,&fake,&NativePeer::send); heartbeat.start();
        QTRY_COMPARE(meterErrors.count(), 1);
        // Inspect the complete batch before the UI timer can consume it.
        // Otherwise fast hosts may empty the queue before QTRY observes it.
        for (auto *timer : window.findChildren<QTimer*>()) timer->stop();

        QImage lcd(128, 64, QImage::Format_RGB32); lcd.fill(Qt::black);
        {
            QPainter painter(&lcd); painter.setPen(Qt::white);
            painter.setFont(QFont(QApplication::font().family(), 12, QFont::Bold));
            painter.drawRect(0, 0, 127, 63);
            painter.drawText(lcd.rect(), Qt::AlignCenter, "openASC\nSM2WMV");
        }
        QByteArray pages(1024, 0);
        for (int y=0; y<64; ++y) for (int x=0; x<128; ++x)
            if (qGray(lcd.pixel(x,y))>127) pages[(y/8)*128+x] = char(quint8(pages[(y/8)*128+x]) | (1u<<(y%8)));
        QByteArray messages = frame(REMOTE_COMMAND_CONNECTED, {}) + frame(REMOTE_COMMAND_DISPLAY_DATA, pages);
        QByteArray radios(24, 0);
        radios[0]=10; radios[1]=20; radios[2]=30;
        radios[6]=BAND_60M; radios[7]=BAND_6M; radios[8]=9;
        messages += frame(REMOTE_COMMAND_BAND_INFO, radios);
        for (int i=0; i<antennas; ++i)
            messages += frame(REMOTE_COMMAND_RX_ANT_INFO, QByteArray(1, char(i)) + "Bev " + QByteArray::number(40+i*20) + " deg");
        peer->write(messages); peer->flush();
        QTRY_VERIFY(window.TCPComm->rxQueueSize()>=unsigned(3+antennas)); // A heartbeat can already be in flight.
        while (window.TCPComm->rxQueueSize()) NativePeer::drain(window);
        QCOMPARE(window.frameRXAntennas->findChildren<QPushButton*>().size(), antennas);
        QTest::qWait(50);
        // A render completes deferred Qt layout/polish before geometry checks.
        const QPixmap layoutPreview = window.grab();
        if (qEnvironmentVariableIsSet("OPENASC_TEST_SCREENSHOTS")) {
            QVERIFY(layoutPreview.save(QCoreApplication::applicationDirPath()+QString("/layout-rx-%1.png").arg(antennas)));
            qInfo() << "Frames" << window.frameMisc->geometry() << window.frameTXRXAntButtons->geometry()
                    << window.frameMenu->geometry() << window.frameRadioInfo->geometry();
            for (auto *button : QList<QPushButton*>{window.pushButtonRotate, window.pushButtonTXRXMode, window.pushButtonRXAntEnable,
                                 window.pushButtonSub, window.pushButtonTX1, window.pushButtonRX1})
                qInfo() << button->objectName() << button->geometry();
        }
        QCOMPARE(window.size(), QSize(566, 600));
        QCOMPARE(window.rotatorWindow->size(), rotatorSize);
        for (auto it=rotatorControls.cbegin(); it!=rotatorControls.cend(); ++it)
            QCOMPARE(it.key()->geometry(), it.value());
        QVERIFY(!window.findChild<QStatusBar*>());
        QCOMPARE(window.labelLEDRemote->toolTip(),QString("Connected"));
        QVERIFY(!window.findChild<QLabel*>("powerMeterConnectionStatus"));
        QCOMPARE(window.labelBoxABand->text(), QStringLiteral("60m"));
        QCOMPARE(window.labelBoxBBand->text(), QStringLiteral("6m"));
        QCOMPARE(window.labelBoxCBand->text(), QStringLiteral("10m"));
        // Match the supplied original layout: 70-pixel utility buttons and
        // equal 90-pixel TX/RX rows, rather than giving the TX row extra height.
        for (auto *button : QList<QPushButton*>{window.pushButtonRotate, window.pushButtonTXRXMode, window.pushButtonRXAntEnable, window.pushButtonSub})
            QCOMPARE(button->height(), 70);
        for (auto *button : {window.pushButtonTX1, window.pushButtonTX2, window.pushButtonTX3, window.pushButtonTX4})
            QCOMPARE(button->height(), 90);
        for (auto *button : {window.pushButtonRX1, window.pushButtonRX2, window.pushButtonRX3, window.pushButtonRX4})
            QCOMPARE(button->height(), 90);
        for (auto *button : window.centralWidget()->findChildren<QPushButton*>()) {
            if (!button->isVisible()) continue;
            QVERIFY2(button->visibleRegion().contains(button->rect()), qPrintable(button->text()));
        }
        const auto inWindow = [&window](QWidget *widget) { return QRect(widget->mapTo(&window, QPoint()), widget->size()); };
        const QPair<QLabel*,QPushButton*> indicatorButtons[]{
            {window.labelLEDRotate,window.pushButtonRotate},{window.labelLEDTXRX,window.pushButtonTXRXMode},
            {window.labelLEDRXMode,window.pushButtonRXAntEnable},{window.labelLEDSub,window.pushButtonSub},
            {window.labelLEDTX1,window.pushButtonTX1},{window.labelLEDTX2,window.pushButtonTX2},
            {window.labelLEDTX3,window.pushButtonTX3},{window.labelLEDTX4,window.pushButtonTX4},
            {window.labelLEDRX1,window.pushButtonRX1},{window.labelLEDRX2,window.pushButtonRX2},
            {window.labelLEDRX3,window.pushButtonRX3},{window.labelLEDRX4,window.pushButtonRX4}
        };
        for(const auto &pair:indicatorButtons) {
            const auto indicator=inWindow(pair.first),button=inWindow(pair.second);
            QCOMPARE(indicator.height(),15);
            QCOMPARE(button.top()-indicator.bottom()-1,4);
            QCOMPARE(indicator.center().x(),button.center().x());
        }
        QVERIFY(inWindow(window.frameMisc).bottom() < inWindow(window.frameDisplay).top());
        QVERIFY(inWindow(window.frameDisplay).bottom() < inWindow(window.frameTXRXAntButtons).top());
        QVERIFY(inWindow(window.frameTXRXAntButtons).bottom() < inWindow(window.frameMenu).top());
        QVERIFY(inWindow(window.frameMenu).bottom() < inWindow(window.frameRadioInfo).top());
        QVERIFY(window.rect().contains(inWindow(window.frameRadioInfo)));
        QVERIFY(window.height()-inWindow(window.frameRadioInfo).bottom() <= 8);
        if (antennas) QVERIFY(inWindow(window.frameRXAntennas).bottom() < inWindow(window.frameMenu).top());

        // Preserve the original wide LCD footprint, including with display scaling.
        QCOMPARE(window.frameDisplay->height(), 94);
        QVERIFY(!window.frameDisplay->grab().isNull());
        QVERIFY(window.pushButtonTX1->toolTip().contains("3/3el"));
        QVERIFY(!window.pushButtonMenuEnter->isVisible());
        const QString connection = window.labelLEDRemote->toolTip();
        window.TCPComm->connectionStatusChanged(QStringLiteral("Could not resolve ")+QString(250,'x'));
        QCoreApplication::processEvents();
        QVERIFY(!window.findChild<QStatusBar*>());
        window.TCPComm->connectionStatusChanged(connection);
        window.actionDisconnectTriggered();
    }
    void sharedRotatorStationLabels() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory {
            QString path = QDir::currentPath();
            ~RestoreDirectory() { QDir::setCurrent(path); }
        } restoreDirectory;
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "localhost");
            settings.setValue("Settings/networkPort", server.serverPort());
            settings.setValue("Settings/BoxANetworkAddr", 10); settings.setValue("Settings/BoxAName", "B1");
            settings.setValue("Settings/BoxBNetworkAddr", 20); settings.setValue("Settings/BoxBName", "C");
            QSettings rotators("rotator_settings.ini", QSettings::IniFormat);
            for (const auto *band : {"80m", "17m"}) {
                rotators.beginGroup(band); rotators.beginWriteArray("Ant",4);
                for (int i=0;i<4;++i) {
                    rotators.setArrayIndex(i); rotators.setValue("RotatorIndex",i<2 ? 7 : i==2 ? 8 : 0);
                }
                rotators.endArray(); rotators.endGroup();
            }
        }
        MainWindowImpl window; window.actionConnectTriggered();
        QTRY_VERIFY(window.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(window));
        for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
        const auto deliver=[&](quint8 command,const QByteArray &data) {
            if(command==REMOTE_COMMAND_STATUS) fake.legacy(data);
            else peer->write(frame(command,data));
            peer->flush(); QTRY_VERIFY(window.TCPComm->rxQueueSize()>=1u); NativePeer::drain(window);
        };
        QByteArray status(7,0); status[3]=BAND_80M;
        deliver(REMOTE_COMMAND_STATUS,status);
        auto *a1=window.rotatorWindow->findChild<QLabel*>("labelAnt1UsedBy");
        auto *a2=window.rotatorWindow->findChild<QLabel*>("labelAnt2UsedBy");
        auto *a3=window.rotatorWindow->findChild<QLabel*>("labelAnt3UsedBy");
        QVERIFY(a1 && a2 && a3);
        QByteArray peers(24,0);
        peers[5]=10; peers[4]=20; peers[11]=BAND_17M; peers[10]=BAND_17M;
        peers[17]=3; peers[16]=1; // B1 uses two antennas on the same tower.
        deliver(REMOTE_COMMAND_BAND_INFO,peers);
        QCOMPARE(a1->text(),QStringLiteral("B1 C")); QCOMPARE(a2->text(),a1->text()); QVERIFY(a3->text().isEmpty());
        peers[3]=10; peers[9]=BAND_17M; peers[15]=3; // Duplicate peer records also stay singular.
        deliver(REMOTE_COMMAND_BAND_INFO,peers); QCOMPARE(a1->text(),QStringLiteral("B1 C"));
        peers[17]=peers[15]=4; deliver(REMOTE_COMMAND_BAND_INFO,peers);
        QCOMPARE(a1->text(),QStringLiteral("C")); QCOMPARE(a3->text(),QStringLiteral("B1"));
        status[3]=0; deliver(REMOTE_COMMAND_STATUS,status);
        QVERIFY(a1->text().isEmpty() && a2->text().isEmpty() && a3->text().isEmpty());
        QCOMPARE(window.rotatorWindow->size(),QSize(800,600));
        window.actionDisconnectTriggered();
    }
    void panelButtonCommands() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory {
            QString path = QDir::currentPath();
            ~RestoreDirectory() { QDir::setCurrent(path); }
        } restoreDirectory;
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "127.0.0.1");
            settings.setValue("Settings/networkPort", server.serverPort());
            settings.setValue("Settings/powerMeterEnabled", false);
        }
        MainWindowImpl window; window.show();
        window.actionConnectTriggered();
        QTRY_VERIFY(window.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(window));
        const struct { QPushButton *button; unsigned char command; } actions[] = {
            {window.pushButtonTXRXMode, EXT_CTRL_TOGGLE_TXRX_MODE},
            {window.pushButtonRX1, EXT_CTRL_TOGGLE_RX_ANT1},
            {window.pushButtonRX2, EXT_CTRL_TOGGLE_RX_ANT2},
            {window.pushButtonRX3, EXT_CTRL_TOGGLE_RX_ANT3},
            {window.pushButtonRX4, EXT_CTRL_TOGGLE_RX_ANT4},
            {window.pushButtonTX1, EXT_CTRL_TOGGLE_TX_ANT1},
            {window.pushButtonTX2, EXT_CTRL_TOGGLE_TX_ANT2},
            {window.pushButtonTX3, EXT_CTRL_TOGGLE_TX_ANT3},
            {window.pushButtonTX4, EXT_CTRL_TOGGLE_TX_ANT4},
            {window.pushButtonRXAntEnable, EXT_CTRL_TOGGLE_RX_ANT_MODE},
        };
        for (const auto &action : actions) {
            QVERIFY2(action.button->isEnabled(), qPrintable(action.button->objectName()));
            QByteArray expected(2, char(0xfe)); expected.append(char(REMOTE_COMMAND_BUTTON_EVENT));
            expected.append(char(1)); expected.append(char(action.command)); expected.append(char(0xfd));
            for (int click=0; click<2; ++click) {
                QTest::mouseClick(action.button, Qt::LeftButton);
                NativePeer::flush(window);
                QTRY_COMPARE(qint64(fake.actions.size()), qint64(expected.size()));
                QCOMPARE(std::exchange(fake.actions,QByteArray()), expected);
                QVERIFY(fake.actions.isEmpty()); // Exactly one command per actual button click.
            }
        }
        window.pushButtonMenu->click(); QVERIFY(window.boxMenu->isVisible()); window.boxMenu->hide();
        window.pushButtonSub->click(); QVERIFY(!window.boxMenu->isVisible());
        window.pushButtonRotate->click(); QVERIFY(window.rotatorWindow->isVisible());
        QVERIFY(fake.actions.isEmpty());
        window.actionDisconnectTriggered();
        for (const auto &action : actions) QTest::mouseClick(action.button, Qt::LeftButton);
        window.actionConnectTriggered();
        QTRY_VERIFY(window.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
        QScopedPointer<QTcpSocket> next(server.nextPendingConnection());
        NativePeer nextFake(next.data()); QVERIFY(nextFake.synchronize(window));
        QVERIFY(nextFake.actions.isEmpty());
        window.actionDisconnectTriggered();
    }
    void bandModeCommands() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory {
            QString path = QDir::currentPath();
            ~RestoreDirectory() { QDir::setCurrent(path); }
        } restoreDirectory;
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "127.0.0.1");
            settings.setValue("Settings/networkPort", server.serverPort());
            settings.setValue("Settings/powerMeterEnabled", false);
        }
        MainWindowImpl window; window.show();
        window.actionConnectTriggered();
        QTRY_VERIFY(window.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(window));
        const auto report = [&](int band, int automatic, int txrx=-1) {
            QByteArray data(3, char(0)); data.append(char(band)); data.append(char(automatic)); data.append(char(0));
            if(txrx>=0) data.append(char(txrx));
            fake.legacy(data);
        };
        const QSize size=window.size();
        for(const int band:{BAND_60M,BAND_6M}) for(const int automatic:{0,1}) {
            report(band,automatic);
            QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
            QCOMPARE(window.comboBoxBand->currentIndex(),automatic ? BAND_MAX+1 : band);
            QVERIFY(window.comboBoxBand->currentText().contains(band==BAND_60M ? "60m" : "6m"));
            QVERIFY(fake.actions.isEmpty());
        }
        for (const int automatic : {1,0,1}) {
            report(1,automatic);
            QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
            QCOMPARE(window.comboBoxBand->currentIndex(), automatic ? BAND_MAX+1 : 1);
            QVERIFY(window.comboBoxBand->itemText(BAND_MAX+1).contains("160m"));
            QVERIFY(fake.actions.isEmpty()); // Received status never sends a selection back.
            QCOMPARE(window.size(),size);
        }
        const struct { int index; unsigned char command,value; } choices[] = {
            {2,REMOTE_COMMAND_SET_NEW_BAND,2},
            {BAND_60M,REMOTE_COMMAND_SET_NEW_BAND,BAND_60M},
            {BAND_6M,REMOTE_COMMAND_SET_NEW_BAND,BAND_6M},
            {BAND_MAX+1,REMOTE_COMMAND_SET_BAND_MODE,1},
            {0,REMOTE_COMMAND_SET_NEW_BAND,0},
            {0,REMOTE_COMMAND_SET_NEW_BAND,0} // Re-selecting None must still restore the default.
        };
        for (const auto &choice : choices) {
            window.comboBoxBand->setCurrentIndex(choice.index);
            QVERIFY(fake.actions.isEmpty());
            QVERIFY(QMetaObject::invokeMethod(window.comboBoxBand,"activated",Q_ARG(int,choice.index)));
            NativePeer::flush(window);
            QByteArray expected(2,char(0xfe)); expected.append(char(choice.command));
            expected.append(char(1)); expected.append(char(choice.value)); expected.append(char(0xfd));
            QTRY_COMPARE(qint64(fake.actions.size()),qint64(expected.size()));
            QCOMPARE(std::exchange(fake.actions,QByteArray()),expected); QVERIFY(fake.actions.isEmpty());
        }
        // Exercise real popup input while status arrives from the box. The
        // operator must be able to leave Auto, including for the active band.
        for(const int band : {1,2,BAND_60M,BAND_6M}) {
            report(1,1);
            QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
            window.comboBoxBand->showPopup();
            report(1,1);
            QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
            auto *view=window.comboBoxBand->view();
            const QModelIndex item=window.comboBoxBand->model()->index(band,0);
            view->scrollTo(item);
            QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,view->visualRect(item).center());
            NativePeer::flush(window);
            QByteArray expected(2,char(0xfe)); expected.append(char(REMOTE_COMMAND_SET_NEW_BAND));
            expected.append(char(1)); expected.append(char(band)); expected.append(char(0xfd));
            QTRY_COMPARE(qint64(fake.actions.size()),qint64(expected.size()));
            QCOMPARE(std::exchange(fake.actions,QByteArray()),expected); QVERIFY(fake.actions.isEmpty());
            report(band,0);
            QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
            QCOMPARE(window.comboBoxBand->currentIndex(),band);
        }
        // A PTT-rejected manual selection is corrected by the returned status,
        // even though the box's actual band did not change.
        window.comboBoxBand->setCurrentIndex(2); report(1,1);
        QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
        QCOMPARE(window.comboBoxBand->currentIndex(),BAND_MAX+1);
        report(0,1);
        QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
        QCOMPARE(window.comboBoxBand->currentText(),QStringLiteral("Auto (None)"));
        for(const int txrx : {0,1,0,-1}) {
            report(1,1,txrx);
            QTRY_VERIFY((NativePeer::drain(window), window.boxClient->panel==fake.panel && window.boxClient->details==fake.details));
            QCOMPARE(window.pushButtonTXRXMode->isEnabled(),txrx!=0); // Older status packets allow it.
            QVERIFY(window.pushButtonRXAntEnable->isEnabled());
            QCOMPARE(window.size(),size);
            window.pushButtonTXRXMode->click(); NativePeer::flush(window);
            if(txrx) {
                QByteArray expected(2,char(0xfe)); expected.append(char(REMOTE_COMMAND_BUTTON_EVENT));
                expected.append(char(1)); expected.append(char(EXT_CTRL_TOGGLE_TXRX_MODE)); expected.append(char(0xfd));
                QTRY_COMPARE(qint64(fake.actions.size()),qint64(expected.size()));
                QCOMPARE(std::exchange(fake.actions,QByteArray()),expected);
            }
            QVERIFY(fake.actions.isEmpty());
            QCOMPARE(qint64(fake.actions.size()),qint64(0));
        }
        window.actionDisconnectTriggered();
    }
    void extendedBandSettingsAndRotators() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory {
            QString path = QDir::currentPath();
            ~RestoreDirectory() { QDir::setCurrent(path); }
        } restoreDirectory;
        QVERIFY(QDir::setCurrent(directory.path()));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX",0);
            settings.setValue("Settings/PowerMeterAllBands",true);
            for (int i=0;i<BAND_MAX;++i) {
                settings.setValue(QString("Settings/PickupAddr%1").arg(i),20+i);
                settings.setValue(QString("Settings/PickupType%1").arg(i),i%3);
            }
            QSettings rotators("rotator_settings.ini", QSettings::IniFormat);
            rotators.beginGroup("6m"); rotators.beginWriteArray("Ant",5);
            // Only four antennas fit the protocol and map, even with bad INI input.
            for (int i=0;i<5;++i) {
                rotators.setArrayIndex(i);
                rotators.setValue("Name",QString("6m antenna %1").arg(i+1));
                rotators.setValue("Exist",true); rotators.setValue("HasRotor",true);
                rotators.setValue("BeamWidth",30); rotators.setValue("RotatorIndex",i+1);
            }
            rotators.endArray(); rotators.endGroup();
        }
        {
            SettingsDialog settings;
            auto *bands=settings.findChild<QComboBox*>("comboBoxPowerMeterBand"); QVERIFY(bands);
            QCOMPARE(bands->count(),BAND_MAX);
            QCOMPARE(bands->itemText(BAND_60M-1),QStringLiteral("60m"));
            QCOMPARE(bands->itemText(BAND_6M-1),QStringLiteral("6m"));
            // Displaying settings with "all bands" checked must not overwrite them.
            for (int i=0;i<BAND_MAX;++i) {
                bands->setCurrentIndex(i);
                QCOMPARE(settings.getPowerMeterPickupAddr(i),quint8(20+i));
                QCOMPARE(settings.getPowerMeterPickupType(i),quint8(i%3));
            }
            settings.saveSettings();
        }
        SettingsDialog saved;
        QCOMPARE(saved.getPowerMeterPickupAddr(BAND_6M-1),quint8(30));
        RotatorDialog rotators;
        rotators.setRXAntStatus(false); // No selected antenna at startup.
        rotators.disableButtonAntSelection();
        rotators.loadBand(BAND_6M); rotators.show();
        QCOMPARE(rotators.size(),QSize(800,600));
        QVERIFY(rotators.frameAnt4->isVisible());
        QCOMPARE(rotators.labelAnt1Title->text(),QStringLiteral("6m antenna 1"));
        rotators.pushButtonAnt1Clicked();
        rotators.loadBand(BAND_60M); // No mapping: do not inherit 6m rotators.
        for (auto *frame : {rotators.frameAnt1,rotators.frameAnt2,rotators.frameAnt3,rotators.frameAnt4})
            QVERIFY(!frame->isVisible());
        QVERIFY(!rotators.pushButtonRotateCW->isEnabled());
        QVERIFY(!rotators.pushButtonSTOP->isEnabled());
        rotators.setRXAntStatus(false);
        rotators.disableButtonAntSelection();
        rotators.loadBand(255);
        QCOMPARE(rotators.size(),QSize(800,600));
    }
    void rxAntennaMapStatus() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        struct RestoreDirectory {
            QString path = QDir::currentPath();
            ~RestoreDirectory() { QDir::setCurrent(path); }
        } restoreDirectory;
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "127.0.0.1");
            settings.setValue("Settings/networkPort", server.serverPort());
            settings.setValue("Settings/powerMeterEnabled", false);
            QSettings rotators("rotator_settings.ini", QSettings::IniFormat);
            rotators.beginGroup("RXAntennas");
            for (int i=1; i<=12; ++i) {
                rotators.setValue(QString("RXAnt%1Name").arg(i), QString("RX%1").arg(i));
                rotators.setValue(QString("RXAnt%1StartDir").arg(i), -1);
                rotators.setValue(QString("RXAnt%1StopDir").arg(i), -1);
            }
            rotators.setValue("RXAnt1StartDir", 20); rotators.setValue("RXAnt1StopDir", 60);
            rotators.setValue("RXAnt2StartDir", 80); rotators.setValue("RXAnt2StopDir", 120);
            rotators.setValue("RXAnt12StartDir", 260); rotators.setValue("RXAnt12StopDir", 300);
        }
        MainWindowImpl window; window.show(); window.rotatorWindow->show();
        window.actionConnectTriggered();
        QTRY_VERIFY(window.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        for (auto *timer : window.findChildren<QTimer*>()) timer->stop();
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(window));
        const auto sendStatus = [&](int antenna) {
            const quint16 leds = antenna ? 1u<<LED_STATUS_RXANT : 0;
            QByteArray data;
            data.append(char(0)); data.append(char(leds>>8)); data.append(char(leds));
            data.append(char(1)); data.append(char(0)); data.append(char(antenna));
            fake.legacy(data);
        };
        QRect previousLabel;
        for (const int antenna : {1,2,12}) {
            sendStatus(antenna);
            QTRY_VERIFY(window.TCPComm->rxQueueSize()); NativePeer::drain(window);
            QCoreApplication::processEvents();
            QCOMPARE(window.rotatorWindow->labelMapNameRX->text(), QString("RX%1").arg(antenna));
            QVERIFY(window.rotatorWindow->labelMapNameRX->isVisible());
            const auto geometry=window.rotatorWindow->labelMapNameRX->geometry();
            QVERIFY(geometry!=previousLabel); previousLabel=geometry;
            QCOMPARE(window.rotatorWindow->size(), QSize(800,600));
        }
        // The map's RX button only changes what map clicks edit. Toggling it
        // must neither send a panel command nor hide the active RX direction.
        QTest::mouseClick(window.rotatorWindow->pushButtonRX, Qt::LeftButton);
        QVERIFY(window.rotatorWindow->pushButtonRX->isChecked());
        QTest::mouseClick(window.rotatorWindow->pushButtonRX, Qt::LeftButton);
        QVERIFY(!window.rotatorWindow->pushButtonRX->isChecked());
        QCOMPARE(window.rotatorWindow->labelMapNameRX->text(), QStringLiteral("RX12"));
        QVERIFY(fake.actions.isEmpty()); QCOMPARE(qint64(fake.actions.size()), qint64(0));
        sendStatus(0);
        QTRY_VERIFY(window.TCPComm->rxQueueSize()); NativePeer::drain(window);
        QVERIFY(!window.rotatorWindow->labelMapNameRX->isVisible());
        // Two map clicks before any new status arrives must send only direct
        // selection, never an RX toggle based on the stale "off" indication.
        QTest::mouseClick(window.rotatorWindow->pushButtonRX, Qt::LeftButton);
        QVERIFY(window.rotatorWindow->pushButtonRX->isChecked());
        QVERIFY(fake.actions.isEmpty()); QCOMPARE(qint64(fake.actions.size()), qint64(0));
        for (int click=0; click<2; ++click) {
            QTest::mouseClick(window.rotatorWindow, Qt::LeftButton, Qt::NoModifier, QPoint(450,300));
            NativePeer::flush(window);
            QByteArray expected(2, char(0xfe)); expected.append(char(REMOTE_COMMAND_BUTTON_EVENT));
            expected.append(char(1)); expected.append(char(EXT_CTRL_SEL_RX_ANT2)); expected.append(char(0xfd));
            QTRY_COMPARE(qint64(fake.actions.size()), qint64(expected.size()));
            QCOMPARE(std::exchange(fake.actions,QByteArray()), expected); QVERIFY(fake.actions.isEmpty());
        }
        window.actionDisconnectTriggered();
    }
    void inactivityAndReconnect() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const QString previous = QDir::currentPath();
        QVERIFY(QDir::setCurrent(directory.path()));
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        {
            QSettings settings("settings.ini", QSettings::IniFormat);
            settings.setValue("Settings/mainWindowPosX", 0);
            settings.setValue("Settings/networkIPAddress", "localhost");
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
            QVERIFY(window.labelLEDRemote->toolTip().contains("Waiting"));
            QVERIFY(!QPixmap(QCoreApplication::applicationDirPath()+"/leds/led_green_on_15x15.png").isNull());
            if (qEnvironmentVariableIsSet("OPENASC_TEST_SCREENSHOTS"))
                QVERIFY(window.grab().save(QCoreApplication::applicationDirPath()+"/hostname-connected.png"));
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
