#include "nativepeer.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QToolButton>
#include <QContextMenuEvent>
#include <QtMath>
#include <cmath>
#include <memory>
#include "appearance.h"
#include "mainwindowimpl.h"
#include "windowcontrols.h"

static void mouse(QWidget *target,QEvent::Type type,const QPoint &global,Qt::MouseButton button,Qt::MouseButtons buttons) {
    QMouseEvent e(type,target->mapFromGlobal(global),target->window()->mapFromGlobal(global),global,button,buttons,Qt::NoModifier);
    QApplication::sendEvent(target,&e);
}
static void drag(QWidget *target,const QPoint &local,const QPoint &delta,int hold=0) {
    const auto global=target->mapToGlobal(local);
    mouse(target,QEvent::MouseButtonPress,global,Qt::LeftButton,Qt::LeftButton);
    if(hold) QTest::qWait(hold);
    mouse(target,QEvent::MouseMove,global+delta,Qt::NoButton,Qt::LeftButton);
    mouse(target,QEvent::MouseButtonRelease,global+delta,Qt::LeftButton,Qt::NoButton);
}
static QMenu *contextMenu(QWidget *window) {
    QContextMenuEvent event(QContextMenuEvent::Mouse,QPoint(40,20),window->mapToGlobal(QPoint(40,20)));
    QApplication::sendEvent(window,&event);
    for(auto *menu:window->findChildren<QMenu*>("windowContextMenu")) if(menu->isVisible()) return menu;
    return nullptr;
}
class WindowTest : public QObject {
    Q_OBJECT
    QString previous;
    std::unique_ptr<QTemporaryDir> directory;
private slots:
    void initTestCase() {
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeuib.ttf");
        ControllerAppearance::applyTheme();
    }
    void init() {
        previous=QDir::currentPath(); directory=std::make_unique<QTemporaryDir>(); QVERIFY(QDir::setCurrent(directory->path()));
        QSettings cfg("rotator_settings.ini",QSettings::IniFormat); cfg.beginGroup("40m"); cfg.beginWriteArray("Ant",4);
        for(int i=0;i<4;++i) { cfg.setArrayIndex(i); cfg.setValue("Exist",true); cfg.setValue("HasRotor",true); cfg.setValue("Name",QString("A%1").arg(i+1)); }
        cfg.endArray(); cfg.endGroup();
    }
    void cleanup() { QVERIFY(QDir::setCurrent(previous)); directory.reset(); }
    void framesCloseAndMenus() {
        MainWindowImpl w; w.show();
        const QList<QWidget*> windows{&w,w.rotatorWindow,w.powerMeterWindow,w.keypadWindow,w.terminalWindow,w.settingsDialog};
        for(auto *window:windows) QVERIFY(!window->windowFlags().testFlag(Qt::FramelessWindowHint));
        for(int i=0;i<SettingsDialog::FrameCount;++i) w.settingsDialog->setWindowFrame(SettingsDialog::FrameWindow(i),false);
        for(auto *window:windows) QVERIFY(window->windowFlags().testFlag(Qt::FramelessWindowHint));
        QCOMPARE(w.rotatorWindow->size(),QSize(800,600)); QCOMPARE(w.size(),QSize(566,600));
        QVERIFY(!w.findChild<QToolButton*>("closeWindowButton",Qt::FindDirectChildrenOnly));
        auto *quit=w.findChild<QAction*>("actionQuit"); QVERIFY(quit); QVERIFY(!w.menuNetwork->actions().contains(quit));
        const auto actions=w.menubar->actions(); QCOMPARE(actions.last(),quit);
        QVERIFY(actions.size()>1); QCOMPARE(actions[actions.size()-2]->menu()->title(),QString("Windows"));
        for(auto *window:QList<QWidget*>{w.powerMeterWindow,w.keypadWindow,w.terminalWindow,w.settingsDialog}) {
            window->show(); QCoreApplication::processEvents();
            QVERIFY(!window->findChild<QToolButton*>("closeWindowButton"));
            auto *menu=contextMenu(window); QVERIFY(menu);
            QCOMPARE(menu->actions().first()->text(),QString("Close"));
            menu->actions().first()->trigger(); menu->hide();
            QVERIFY(!window->isVisible()); QVERIFY(w.isVisible());
        }
        w.rotatorWindow->show(); QTest::mouseClick(w.rotatorWindow->pushButtonRotateQuit,Qt::LeftButton);
        QVERIFY(!w.rotatorWindow->isVisible()); QVERIFY(w.isVisible());
        w.actionPowerMeterTriggered(); QVERIFY(w.powerMeterWindow->isVisible());
        auto *menu=contextMenu(w.powerMeterWindow); QVERIFY(menu);
        QCOMPARE(menu->actions().last(),quit); QCOMPARE(menu->actions().first()->text(),QString("Close"));
        menu->actions().first()->trigger(); menu->hide(); QVERIFY(!w.powerMeterWindow->isVisible());
        w.settingsDialog->show(); auto *hold=w.settingsDialog->findChild<QSpinBox*>("powerMeterPeakHold"); hold->setValue(2000);
        w.settingsDialog->close();
        QCOMPARE(hold->value(),500); // Closing settings is Cancel, never Apply.
    }
    void independentBordersAndSavedPreferences() {
        {
            MainWindowImpl w; w.show();
            const QList<QWidget*> windows{&w,w.rotatorWindow,w.powerMeterWindow,w.keypadWindow,w.terminalWindow,w.settingsDialog};
            for(auto *window:windows) window->show();
            QCoreApplication::processEvents();
            for(int i=0;i<windows.size();++i) {
                const auto geometry=windows[i]->geometry();
                w.settingsDialog->setWindowFrame(SettingsDialog::FrameWindow(i),false);
                QCoreApplication::processEvents();
                for(int j=0;j<windows.size();++j) {
                    QCOMPARE(windows[j]->windowFlags().testFlag(Qt::FramelessWindowHint),i==j);
                    QVERIFY(windows[j]->isVisible());
                }
                QCOMPARE(windows[i]->geometry(),geometry);
                QCOMPARE(w.rotatorWindow->size(),QSize(800,600)); QCOMPARE(w.size(),QSize(566,600));
                w.settingsDialog->setWindowFrame(SettingsDialog::FrameWindow(i),true);
            }
            auto *main=w.settingsDialog->findChild<QCheckBox*>("frameMainWindow");
            auto *rotator=w.settingsDialog->findChild<QCheckBox*>("frameRotatorWindow");
            QVERIFY(main); QVERIFY(rotator);
            main->setChecked(false); rotator->setChecked(false); w.settingsDialog->reject();
            QVERIFY(main->isChecked()); QVERIFY(rotator->isChecked());
            QVERIFY(!w.windowFlags().testFlag(Qt::FramelessWindowHint));
            w.settingsDialog->show(); main->setChecked(false); rotator->setChecked(false);
            QTest::mouseClick(w.settingsDialog->findChild<QPushButton*>("pushButtonOK"),Qt::LeftButton);
            QVERIFY(w.windowFlags().testFlag(Qt::FramelessWindowHint));
            QVERIFY(w.rotatorWindow->windowFlags().testFlag(Qt::FramelessWindowHint));
            // A context change must not save unrelated, unconfirmed settings edits.
            auto *host=w.settingsDialog->findChild<QLineEdit*>("lineEditIP"); const auto savedHost=w.settingsDialog->getNetworkIPAddress();
            host->setText("unconfirmed.example");
            QContextMenuEvent context(QContextMenuEvent::Mouse,QPoint(40,20),w.powerMeterWindow->mapToGlobal(QPoint(40,20)));
            QApplication::sendEvent(w.powerMeterWindow,&context);
            auto *menu=w.powerMeterWindow->findChild<QMenu*>("windowContextMenu"); QVERIFY(menu);
            auto *toggle=menu->findChild<QAction*>("toggleWindowFrame"); QVERIFY(toggle); QVERIFY(toggle->isChecked());
            toggle->trigger(); menu->hide();
            QVERIFY(w.powerMeterWindow->windowFlags().testFlag(Qt::FramelessWindowHint));
            QVERIFY(!w.keypadWindow->windowFlags().testFlag(Qt::FramelessWindowHint));
            QCOMPARE(w.settingsDialog->getNetworkIPAddress(),savedHost);
            QSettings saved("settings.ini",QSettings::IniFormat); QCOMPARE(saved.value("Settings/networkIPAddress").toString(),savedHost);
            QCOMPARE(host->text(),QString("unconfirmed.example")); w.settingsDialog->reject(); QCOMPARE(host->text(),savedHost);
        }
        MainWindowImpl restarted;
        const QList<QWidget*> windows{&restarted,restarted.rotatorWindow,restarted.powerMeterWindow,restarted.keypadWindow,restarted.terminalWindow,restarted.settingsDialog};
        for(int i=0;i<windows.size();++i) {
            QCOMPARE(restarted.settingsDialog->getWindowFrame(SettingsDialog::FrameWindow(i)),i>=3);
            QCOMPARE(windows[i]->windowFlags().testFlag(Qt::FramelessWindowHint),i<3);
        }
    }
    void legacyRotatorPreference() {
        { QSettings saved("settings.ini",QSettings::IniFormat); saved.setValue("Settings/frameRotatorWindow",false); }
        MainWindowImpl w;
        QVERIFY(w.rotatorWindow->windowFlags().testFlag(Qt::FramelessWindowHint));
        for(auto *window:QList<QWidget*>{&w,w.powerMeterWindow,w.keypadWindow,w.terminalWindow,w.settingsDialog})
            QVERIFY(!window->windowFlags().testFlag(Qt::FramelessWindowHint));
    }
    void draggingAndClicks_data() {
        QTest::addColumn<bool>("border"); QTest::newRow("bordered")<<true; QTest::newRow("frameless")<<false;
    }
    void draggingAndClicks() {
        QFETCH(bool,border);
        MainWindowImpl w;
        // Isolate gesture handling from the native connection guard, which is
        // covered by native_test. An offline command still cannot be transmitted.
        w.pushButtonTX1->setEnabled(true);
        for(int i=0;i<SettingsDialog::FrameCount;++i) w.settingsDialog->setWindowFrame(SettingsDialog::FrameWindow(i),border);
        w.show(); QCoreApplication::processEvents();
        const auto start=w.pos(),rotatorStart=w.rotatorWindow->pos(); const QPoint delta(60,40);
        QSignalSpy clicked(w.pushButtonTX1,&QPushButton::clicked);
        drag(w.pushButtonTX1,w.pushButtonTX1->rect().center(),delta);
        QCOMPARE(w.pos(),start); QCOMPARE(clicked.count(),0); // Quick movements never move or activate a button.
        drag(w.pushButtonTX1,w.pushButtonTX1->rect().center(),delta,2050);
        QCOMPARE(w.pos(),start+delta); QCOMPARE(clicked.count(),0); QCOMPARE(w.rotatorWindow->pos(),rotatorStart);
        QVERIFY(!w.pushButtonTX1->isDown()); QTest::mouseClick(w.pushButtonTX1,Qt::LeftButton); QCOMPARE(clicked.count(),1);
        const auto before=w.pos(); drag(w.frameDisplay,w.frameDisplay->rect().center(),QPoint(-30,20),2050); QCOMPARE(w.pos(),before+QPoint(-30,20));
        w.powerMeterWindow->show(); QCoreApplication::processEvents(); auto *bar=w.powerMeterWindow->findChild<QWidget*>("forwardBar"); QVERIFY(bar);
        const auto powerStart=w.powerMeterWindow->pos(); drag(bar,bar->rect().center(),delta,2050); QCOMPARE(w.powerMeterWindow->pos(),powerStart+delta);
        w.settingsDialog->show(); auto *url=w.settingsDialog->findChild<QLineEdit*>("lineEditIP");
        const auto settingsStart=w.settingsDialog->pos(); drag(url,url->rect().center(),delta); QCOMPARE(w.settingsDialog->pos(),settingsStart);
        w.keypadWindow->show(); QCoreApplication::processEvents(); auto *key=w.keypadWindow->findChild<QPushButton*>("pushButtonExt1");
        QSignalSpy keypadClicked(key,&QPushButton::clicked); const auto keypadStart=w.keypadWindow->pos();
        drag(key,key->rect().center(),delta,2050); QCOMPARE(keypadClicked.count(),0); QCOMPARE(w.keypadWindow->pos(),keypadStart+delta);
        QTest::mouseClick(key,Qt::LeftButton); QCOMPARE(keypadClicked.count(),1);
    }
    void holdContextMenuTakesPriority() {
        MainWindowImpl w; w.show(); QCoreApplication::processEvents();
        const auto original=w.pos(),point=w.frameDisplay->mapToGlobal(w.frameDisplay->rect().center());
        mouse(w.frameDisplay,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        QTest::qWait(2050); // A stationary hold arms movement but does not grab touch input.
        QVERIFY(QWidget::mouseGrabber()!=&w);
        auto *menu=contextMenu(&w); QVERIFY(menu);
        mouse(w.frameDisplay,QEvent::MouseButtonRelease,point,Qt::LeftButton,Qt::NoButton);
        QCOMPARE(w.pos(),original); menu->hide();
        mouse(w.frameDisplay,QEvent::MouseMove,point+QPoint(30,40),Qt::NoButton,Qt::LeftButton);
        QCOMPARE(w.pos(),original);
    }
    void rotatorCloseHoldAndCancel() {
        MainWindowImpl w; w.show(); auto &map=*w.rotatorWindow; map.show(); QCoreApplication::processEvents();
        auto *quit=w.findChild<QAction*>("actionQuit"); QVERIFY(quit);
        disconnect(quit,&QAction::triggered,&w,&QWidget::close); // Observe the actual quit action without exiting QtTest.
        QSignalSpy requested(quit,&QAction::triggered); auto *button=map.pushButtonRotateQuit;
        QCOMPARE(button->text(),QString("Close")); QVERIFY(button->isVisible());
        QTest::mouseClick(button,Qt::LeftButton); QVERIFY(!map.isVisible()); QCOMPARE(requested.count(),0);
        map.show(); QCoreApplication::processEvents();
        QTest::mousePress(button,Qt::LeftButton); QTest::qWait(2800); QCOMPARE(requested.count(),0);
        QTRY_COMPARE_WITH_TIMEOUT(requested.count(),1,1000);
        QTest::mouseRelease(button,Qt::LeftButton); QVERIFY(map.isVisible()); // No ordinary Close after a quit hold.
        QTest::mousePress(button,Qt::LeftButton); QTest::qWait(100);
        auto *menu=contextMenu(&map); QVERIFY(menu); QTest::qWait(3100); QCOMPARE(requested.count(),1);
        QTest::mouseRelease(button,Qt::LeftButton); menu->hide(); QVERIFY(map.isVisible());
        QTest::mousePress(button,Qt::LeftButton); QEvent deactivate(QEvent::WindowDeactivate); QApplication::sendEvent(&map,&deactivate);
        QTest::qWait(3100); QTest::mouseRelease(button,Qt::LeftButton); QCOMPARE(requested.count(),1); QVERIFY(map.isVisible());
    }
    void mapTapAfterInterruptedPress_data() {
        QTest::addColumn<bool>("framed");
        QTest::addColumn<QPoint>("abandoned");
        QTest::addColumn<bool>("releaseElsewhere");
        QTest::newRow("framed-lost-east") << true << QPoint(450,300) << false;
        QTest::newRow("borderless-lost-center") << false << QPoint(300,300) << false;
        QTest::newRow("framed-outside-center") << true << QPoint(300,300) << true;
        QTest::newRow("borderless-outside-east") << false << QPoint(450,300) << true;
    }
    void mapTapAfterInterruptedPress() {
        QFETCH(bool,framed);
        QFETCH(QPoint,abandoned);
        QFETCH(bool,releaseElsewhere);
        QSettings cfg("rotator_settings.ini",QSettings::IniFormat);
        cfg.setValue("40m/Ant/1/BeamWidth",50);
        cfg.setValue("PresetButtons/Preset4Text","240");
        cfg.setValue("PresetButtons/Preset4Angle",240);
        cfg.sync();

        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        MainWindowImpl w; w.show(); w.TCPComm->connectToHost("127.0.0.1",server.serverPort());
        QTRY_VERIFY(w.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer box(peer.data()); QVERIFY(box.synchronize(w));
        QTimer drain;
        connect(&drain,&QTimer::timeout,&w,[&]{ NativePeer::drain(w); }); drain.start(10);
        w.settingsDialog->setWindowFrame(SettingsDialog::RotatorFrame,framed);
        auto &map=*w.rotatorWindow; map.show(); QCoreApplication::processEvents();
        QTest::mouseClick(map.pushButtonAnt1,Qt::LeftButton);
        QVERIFY(map.pushButtonPreset4->isEnabled());
        const auto verifyHeading=[&](int angle) {
            QCOMPARE(map.getTargetDir(0),angle);
            while(w.TCPComm->transmitMsg()) {}
            QByteArray expected=QByteArray::fromHex("fefe")+char(REMOTE_COMMAND_ROTATOR_SET_HEADING)+char(3);
            expected+=char(0); expected+=char(angle>>8); expected+=char(angle); expected+=char(0xfd);
            QTRY_COMPARE(box.actions,expected);
            box.actions.clear();
        };
        // The old touch either lost its release completely or ended in another window.
        auto *first=map.childAt(abandoned); QVERIFY(first);
        mouse(first,QEvent::MouseButtonPress,map.mapToGlobal(abandoned),Qt::LeftButton,Qt::LeftButton);
        if(releaseElsewhere)
            mouse(&w,QEvent::MouseButtonRelease,w.mapToGlobal(QPoint(2,2)),Qt::LeftButton,Qt::NoButton);
        QVERIFY(!w.TCPComm->transmitMsg()); QVERIFY(box.actions.isEmpty());

        const QPoint west(103,335); // 260 degrees
        auto *next=map.childAt(west); QVERIFY(next);
        QTest::mouseClick(next,Qt::LeftButton,Qt::NoModifier,next->mapFrom(&map,west));
        verifyHeading(260);
        if(QTest::currentTestFailed()) return;
        QTest::mouseClick(map.pushButtonPreset4,Qt::LeftButton);
        verifyHeading(240);
        if(QTest::currentTestFailed()) return;
        const QPoint printed260(3,352);
        auto *scale=map.childAt(printed260); QVERIFY(scale);
        QTest::mouseClick(scale,Qt::LeftButton,Qt::NoModifier,scale->mapFrom(&map,printed260));
        verifyHeading(260);
        if(QTest::currentTestFailed()) return;
        NativePeer::put(box.panel,19,90);
        box.panel[21]=char(1u<<FLAG_ROTATOR_ROTATION_CW);
        box.send(); QTRY_COMPARE(map.labelAnt1Dir->text(),QStringLiteral("90°"));
        // Hit-test a point inside the moving antenna label, as Qt would on screen.
        map.repaint();
        auto *label=map.labelMapNameAnt1; QVERIFY(label->isVisible());
        const QPoint point=label->mapTo(&map,label->rect().center());
        auto *overlay=map.childAt(point); QVERIFY(overlay);
        const int angle=(qRound(qRadiansToDegrees(std::atan2(double(point.x()-300),double(300-point.y()))))+360)%360;
        QTest::mouseClick(overlay,Qt::LeftButton,Qt::NoModifier,overlay->mapFrom(&map,point));
        verifyHeading(angle);
    }
    void mapDragDoesNotRotate() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        MainWindowImpl w; w.TCPComm->connectToHost("127.0.0.1",server.serverPort());
        QTRY_VERIFY(w.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections()); QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        NativePeer fake(peer.data()); QVERIFY(fake.synchronize(w));
        QTimer heartbeat,drain; connect(&heartbeat,&QTimer::timeout,&fake,&NativePeer::send); heartbeat.start(500);
        connect(&drain,&QTimer::timeout,&w,[&] { NativePeer::drain(w); }); drain.start(20);

        w.settingsDialog->setWindowFrame(SettingsDialog::RotatorFrame,false);
        auto &map=*w.rotatorWindow; map.loadBand(3); map.show(); QCoreApplication::processEvents();
        map.pushButtonAnt1Clicked(); const auto original=map.pos();
        drag(map.imageLabel,QPoint(450,300),QPoint(55,35));
        drag(map.imageLabel,QPoint(450,300),QPoint(55,35),2050);
        drag(map.imageLabel,QPoint(450,300),QPoint(),2050); // A held context gesture must not become a map tap on release.
        QCOMPARE(map.pos(),original); QVERIFY(!w.TCPComm->transmitMsg()); QCOMPARE(qint64(fake.actions.size()),qint64(0));
        QTest::mouseClick(map.imageLabel,Qt::LeftButton,Qt::NoModifier,QPoint(450,300));
        QVERIFY(w.TCPComm->transmitMsg()); QTRY_VERIFY(qint64(fake.actions.size())>0);
        const auto heading=std::exchange(fake.actions,QByteArray()); QCOMPARE(quint8(heading[2]),quint8(REMOTE_COMMAND_ROTATOR_SET_HEADING));
        const auto beforeJog=map.pos(),point=map.pushButtonRotateCW->mapToGlobal(map.pushButtonRotateCW->rect().center());
        mouse(map.pushButtonRotateCW,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        QVERIFY(w.TCPComm->transmitMsg()); QTRY_VERIFY(qint64(fake.actions.size())>0);
        QCOMPARE(quint8(std::exchange(fake.actions,QByteArray())[2]),quint8(REMOTE_COMMAND_ROTATOR_TURN_CW));
        mouse(map.pushButtonRotateCW,QEvent::MouseMove,point+QPoint(12,10),Qt::NoButton,Qt::LeftButton);
        QCOMPARE(map.pos(),beforeJog);
        mouse(map.pushButtonRotateCW,QEvent::MouseButtonRelease,point+QPoint(12,10),Qt::LeftButton,Qt::NoButton);
        QVERIFY(w.TCPComm->transmitMsg()); QTRY_VERIFY(qint64(fake.actions.size())>0);
        QCOMPARE(quint8(std::exchange(fake.actions,QByteArray())[2]),quint8(REMOTE_COMMAND_ROTATOR_STOP));
        // Closing the map also releases a held manual turn, without quitting the app.
        map.pushButtonRotateCWPressed(); QTest::mouseClick(map.pushButtonRotateQuit,Qt::LeftButton);
        while(w.TCPComm->transmitMsg()) {} QTRY_VERIFY(qint64(fake.actions.size())>0);
        const auto stopped=std::exchange(fake.actions,QByteArray()); QVERIFY(stopped.contains(QByteArray::fromHex("fefe")+char(REMOTE_COMMAND_ROTATOR_STOP)));
        QVERIFY(!map.isVisible()); w.TCPComm->stopConnection();
    }
    void shutdownDeliversStop() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost)); TCPClass client;
        client.connectToHost("127.0.0.1",server.serverPort()); QTRY_VERIFY(client.isConnected());
        QTRY_VERIFY(server.hasPendingConnections()); QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        QSignalSpy finished(&client,&TCPClass::shutdownFinished);
        client.addTXMessage(REMOTE_COMMAND_ROTATOR_STOP,0); client.finishConnection();
        QTRY_VERIFY(peer->bytesAvailable()>0); QCOMPARE(peer->readAll(),QByteArray::fromHex("fefe")+char(REMOTE_COMMAND_ROTATOR_STOP)+QByteArray::fromHex("0100fd"));
        QTRY_COMPARE(finished.count(),1); QTRY_COMPARE(peer->state(),QAbstractSocket::UnconnectedState);
        QTest::qWait(550); QCOMPARE(finished.count(),1);
    }
};
QTEST_MAIN(WindowTest)
#include "window_test.moc"
