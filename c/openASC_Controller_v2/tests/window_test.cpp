// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QToolButton>
#include <QContextMenuEvent>
#include <memory>
#include "appearance.h"
#include "mainwindowimpl.h"
#include "windowcontrols.h"

static void mouse(QWidget *target,QEvent::Type type,const QPoint &global,Qt::MouseButton button,Qt::MouseButtons buttons) {
    QMouseEvent e(type,target->mapFromGlobal(global),target->window()->mapFromGlobal(global),global,button,buttons,Qt::NoModifier);
    QApplication::sendEvent(target,&e);
}
static void drag(QWidget *target,const QPoint &local,const QPoint &delta) {
    const auto global=target->mapToGlobal(local);
    mouse(target,QEvent::MouseButtonPress,global,Qt::LeftButton,Qt::LeftButton);
    mouse(target,QEvent::MouseMove,global+delta,Qt::NoButton,Qt::LeftButton);
    mouse(target,QEvent::MouseButtonRelease,global+delta,Qt::LeftButton,Qt::NoButton);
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
        for(auto *window:QList<QWidget*>{&w,w.rotatorWindow,w.powerMeterWindow,w.keypadWindow,w.terminalWindow,w.settingsDialog})
            QVERIFY(window->windowFlags().testFlag(Qt::FramelessWindowHint));
        QCOMPARE(w.rotatorWindow->size(),QSize(800,600)); QCOMPARE(w.size(),QSize(566,600));
        QVERIFY(!w.findChild<QToolButton*>("closeWindowButton",Qt::FindDirectChildrenOnly));
        auto *quit=w.findChild<QAction*>("actionQuit"); QVERIFY(quit); QVERIFY(w.menuNetwork->actions().contains(quit));
        for(auto *window:QList<QWidget*>{w.powerMeterWindow,w.keypadWindow,w.terminalWindow,w.settingsDialog}) {
            window->show(); QCoreApplication::processEvents();
            auto *close=window->findChild<QToolButton*>("closeWindowButton"); QVERIFY(close); QCOMPARE(close->size(),QSize(32,32));
            QVERIFY(close->visibleRegion().contains(close->rect()));
            QTest::mouseClick(close,Qt::LeftButton); QVERIFY(!window->isVisible()); QVERIFY(w.isVisible());
        }
        w.rotatorWindow->show(); QTest::mouseClick(w.rotatorWindow->pushButtonRotateQuit,Qt::LeftButton);
        QVERIFY(!w.rotatorWindow->isVisible()); QVERIFY(w.isVisible());
        w.actionPowerMeterTriggered(); QVERIFY(w.powerMeterWindow->isVisible());
        QContextMenuEvent context(QContextMenuEvent::Mouse,QPoint(40,20),w.powerMeterWindow->mapToGlobal(QPoint(40,20)));
        QApplication::sendEvent(w.powerMeterWindow,&context);
        auto *menu=w.powerMeterWindow->findChild<QMenu*>("windowContextMenu"); QVERIFY(menu); QVERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last(),quit); QCOMPARE(menu->actions().first()->text(),QString("Close window"));
        menu->actions().first()->trigger(); menu->hide(); QVERIFY(!w.powerMeterWindow->isVisible());
        w.settingsDialog->show(); auto *hold=w.settingsDialog->findChild<QSpinBox*>("powerMeterPeakHold"); hold->setValue(2000);
        QTest::mouseClick(w.settingsDialog->findChild<QToolButton*>("closeWindowButton"),Qt::LeftButton);
        QCOMPARE(hold->value(),500); // Closing settings is Cancel, never Apply.
    }
    void draggingAndClicks() {
        MainWindowImpl w; w.show(); QCoreApplication::processEvents();
        const auto start=w.pos(),rotatorStart=w.rotatorWindow->pos(); const QPoint delta(60,40);
        QSignalSpy clicked(w.pushButtonTX1,&QPushButton::clicked);
        drag(w.pushButtonTX1,w.pushButtonTX1->rect().center(),delta);
        QCOMPARE(w.pos(),start+delta); QCOMPARE(clicked.count(),0); QCOMPARE(w.rotatorWindow->pos(),rotatorStart);
        QVERIFY(!w.pushButtonTX1->isDown()); QTest::mouseClick(w.pushButtonTX1,Qt::LeftButton); QCOMPARE(clicked.count(),1);
        const auto before=w.pos(); drag(w.frameDisplay,w.frameDisplay->rect().center(),QPoint(-30,20)); QCOMPARE(w.pos(),before+QPoint(-30,20));
        w.powerMeterWindow->show(); QCoreApplication::processEvents(); auto *bar=w.powerMeterWindow->findChild<QWidget*>("forwardBar"); QVERIFY(bar);
        const auto powerStart=w.powerMeterWindow->pos(); drag(bar,bar->rect().center(),delta); QCOMPARE(w.powerMeterWindow->pos(),powerStart+delta);
        w.settingsDialog->show(); auto *url=w.settingsDialog->findChild<QLineEdit*>("lineEditIP");
        const auto settingsStart=w.settingsDialog->pos(); drag(url,url->rect().center(),delta); QCOMPARE(w.settingsDialog->pos(),settingsStart);
        w.keypadWindow->show(); QCoreApplication::processEvents(); auto *key=w.keypadWindow->findChild<QPushButton*>("pushButtonExt1");
        QSignalSpy keypadClicked(key,&QPushButton::clicked); const auto keypadStart=w.keypadWindow->pos();
        drag(key,key->rect().center(),delta); QCOMPARE(keypadClicked.count(),0); QCOMPARE(w.keypadWindow->pos(),keypadStart+delta);
        QTest::mouseClick(key,Qt::LeftButton); QCOMPARE(keypadClicked.count(),1);
    }
    void mapDragDoesNotRotate() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        MainWindowImpl w; w.TCPComm->connectToHost("127.0.0.1",server.serverPort());
        QTRY_VERIFY(w.TCPComm->isConnected()); QTRY_VERIFY(server.hasPendingConnections()); QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        auto &map=*w.rotatorWindow; map.loadBand(3); map.show(); QCoreApplication::processEvents();
        map.pushButtonAnt1Clicked(); const auto original=map.pos();
        drag(map.imageLabel,QPoint(450,300),QPoint(55,35));
        QCOMPARE(map.pos(),original+QPoint(55,35)); QVERIFY(!w.TCPComm->transmitMsg()); QCOMPARE(peer->bytesAvailable(),qint64(0));
        QTest::mouseClick(map.imageLabel,Qt::LeftButton,Qt::NoModifier,QPoint(450,300));
        QVERIFY(w.TCPComm->transmitMsg()); QTRY_VERIFY(peer->bytesAvailable()>0);
        const auto heading=peer->readAll(); QCOMPARE(quint8(heading[2]),quint8(REMOTE_COMMAND_ROTATOR_SET_HEADING));
        const auto beforeJog=map.pos(),point=map.pushButtonRotateCW->mapToGlobal(map.pushButtonRotateCW->rect().center());
        mouse(map.pushButtonRotateCW,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        QVERIFY(w.TCPComm->transmitMsg()); QTRY_VERIFY(peer->bytesAvailable()>0);
        QCOMPARE(quint8(peer->readAll()[2]),quint8(REMOTE_COMMAND_ROTATOR_TURN_CW));
        mouse(map.pushButtonRotateCW,QEvent::MouseMove,point+QPoint(12,10),Qt::NoButton,Qt::LeftButton);
        QCOMPARE(map.pos(),beforeJog);
        mouse(map.pushButtonRotateCW,QEvent::MouseButtonRelease,point+QPoint(12,10),Qt::LeftButton,Qt::NoButton);
        QVERIFY(w.TCPComm->transmitMsg()); QTRY_VERIFY(peer->bytesAvailable()>0);
        QCOMPARE(quint8(peer->readAll()[2]),quint8(REMOTE_COMMAND_ROTATOR_STOP));
        // Closing the map also releases a held manual turn, without quitting the app.
        map.pushButtonRotateCWPressed(); QTest::mouseClick(map.pushButtonRotateQuit,Qt::LeftButton);
        while(w.TCPComm->transmitMsg()) {} QTRY_VERIFY(peer->bytesAvailable()>0);
        const auto stopped=peer->readAll(); QVERIFY(stopped.contains(QByteArray::fromHex("fefe")+char(REMOTE_COMMAND_ROTATOR_STOP)));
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
