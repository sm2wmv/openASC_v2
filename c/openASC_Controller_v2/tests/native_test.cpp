// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTcpServer>
#include <QTemporaryDir>
#include "appearance.h"
#include "nativepeer.h"
#include "../../../uC/ext_events.h"
struct Fixture {
    QTemporaryDir directory;
    QString previous=QDir::currentPath();
    QTcpServer server;
    std::unique_ptr<MainWindowImpl> window;
    Fixture() {
        QDir::setCurrent(directory.path()); server.listen(QHostAddress::LocalHost);
        QSettings settings("settings.ini",QSettings::IniFormat);
        settings.setValue("Settings/mainWindowPosX",0);
        settings.setValue("Settings/networkIPAddress","127.0.0.1"); settings.setValue("Settings/networkPort",server.serverPort());
        settings.setValue("Settings/powerMeterEnabled",false); settings.setValue("Settings/activityTimer",false);
        settings.setValue("Settings/BoxANetworkAddr",10); settings.setValue("Settings/BoxAName","B1"); settings.sync();
        window=std::make_unique<MainWindowImpl>(); window->show(); window->actionConnectTriggered();
    }
    ~Fixture() { window->actionDisconnectTriggered(); window.reset(); QDir::setCurrent(previous); }
};
class NativeTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeuib.ttf");
        ControllerAppearance::applyTheme();
    }
    void confirmedMenuEditsAndConflicts() {
        Fixture f; QVERIFY(f.directory.isValid()); QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window; QVERIFY(box.synchronize(w));
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        w.boxMenu->openPage();
        auto *power=w.boxMenu->findChild<QSpinBox*>("boxSetting12"); QVERIFY(power);
        QTRY_VERIFY(power->isEnabled()); QCOMPARE(power->value(),100);
        QPushButton *apply=nullptr; for(auto *b:w.boxMenu->findChildren<QPushButton*>()) if(b->text()=="Apply") apply=b;
        QVERIFY(apply); power->setValue(120); box.values[CTRL_BAND_POWER]=80; apply->click();
        QTRY_COMPARE(box.writes,1); QTRY_COMPARE(power->value(),80);
        bool conflict=false; for(auto *label:w.boxMenu->findChildren<QLabel*>()) conflict|=label->text().contains("another Controller"); QVERIFY(conflict);
        power->setValue(125); apply->click(); QTRY_COMPARE(box.values[CTRL_BAND_POWER],125); QTRY_COMPARE(power->value(),125);
        QVERIFY(!apply->isEnabled());
        // A band change discards an editor belonging to the old band.
        power->setValue(130); ++box.context; box.panel[5]=BAND_60M; box.send();
        QTRY_COMPARE(w.boxClient->band(),int(BAND_60M)); QTRY_VERIFY(!apply->isEnabled());
        QCOMPARE(box.writes,2);
        // A lost write acknowledgement is not retried automatically.
        QTRY_VERIFY(power->isEnabled()); box.replyWrites=false; power->setValue(140); apply->click();
        QTRY_COMPARE(box.writes,3); QTest::qWait(1900); QCOMPARE(box.writes,3);
        bool timeout=false; for(auto *label:w.boxMenu->findChildren<QLabel*>()) timeout|=label->text().contains("No confirmation"); QVERIFY(timeout);
    }
    void cancelledReconnectStaysDisconnected() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window; QVERIFY(box.synchronize(w));
        w.actionReconnect();
        w.actionDisconnectTriggered();
        QTest::qWait(1200);
        QVERIFY(!w.TCPComm->isConnected()); QVERIFY(!f.server.hasPendingConnections());
        // Repeated reconnect requests collapse to one new connection.
        w.actionReconnect(); w.actionReconnect();
        QTRY_VERIFY_WITH_TIMEOUT(f.server.hasPendingConnections(),2000);
        QScopedPointer<QTcpSocket> next(f.server.nextPendingConnection()); NativePeer replacement(next.data());
        QVERIFY(replacement.synchronize(w)); QTest::qWait(200);
        QVERIFY(w.TCPComm->isConnected()); QVERIFY(!f.server.hasPendingConnections());
    }
    void rebootDisconnectStillReconnects() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window; QVERIFY(box.synchronize(w));
        w.actionRebootTriggered();
        QTRY_VERIFY(!box.actions.isEmpty());
        socket->disconnectFromHost();
        QTRY_VERIFY(!w.TCPComm->isConnected());
        QTRY_VERIFY_WITH_TIMEOUT(f.server.hasPendingConnections(),6500);
        QScopedPointer<QTcpSocket> next(f.server.nextPendingConnection()); NativePeer replacement(next.data());
        QVERIFY(replacement.synchronize(w));
    }
    void subButtonRequiresConfiguredChoices() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); auto &w=*f.window; QVERIFY(box.synchronize(w));
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        QVERIFY(!w.pushButtonSub->isEnabled()); w.pushButtonSubClicked(); QVERIFY(!w.boxMenu->isVisible());
        QVERIFY(w.labelBoxBBand->text().isEmpty()); QVERIFY(w.labelBoxBName->text().isEmpty());
        auto *segment=w.findChild<QLabel*>("labelCurrentSegment"),*amp=w.findChild<QLabel*>("labelAmplifierStatus");
        QVERIFY(segment && amp); QCOMPARE(segment->parentWidget(),w.frameRadioInfo); QCOMPARE(amp->parentWidget(),w.frameRadioInfo);
        QVERIFY(segment->text().isEmpty());
        QCOMPARE(amp->text(),w.boxClient->ampText());
        box.withSubmenus=true; ++box.context; box.send();
        QTRY_VERIFY(w.pushButtonSub->isEnabled()); w.pushButtonSub->click(); QVERIFY(w.boxMenu->isVisible());
        QCOMPARE(w.boxMenu->currentPage(),1); w.boxMenu->hide();
        box.withSubmenus=false; ++box.context; box.send();
        QTRY_VERIFY(!w.pushButtonSub->isEnabled()); w.pushButtonSubClicked(); QVERIFY(!w.boxMenu->isVisible());
        QVERIFY(box.actions.isEmpty()); QCOMPARE(box.writes,0);
    }
    void auxButtonsFrequencyAndNoBandLed() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); auto &w=*f.window; QVERIFY(box.synchronize(w));
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        auto *aux1=w.findChild<QPushButton*>("pushButtonAux1"),*aux2=w.findChild<QPushButton*>("pushButtonAux2");
        QVERIFY(aux1 && aux2); QVERIFY(aux1->isEnabled() && aux2->isEnabled());
        QVERIFY(aux1->geometry().top()>w.pushButtonMenu->geometry().bottom());
        QCOMPARE(aux1->geometry().top(),aux2->geometry().top());
        QTest::mousePress(aux1,Qt::LeftButton); QTRY_COMPARE(box.actions.size(),7);
        QCOMPARE(box.actions,QByteArray::fromHex("fefec1020001fd"));
        QTest::mouseRelease(aux1,Qt::LeftButton); QTRY_COMPARE(box.actions.size(),14);
        QCOMPARE(box.actions.mid(7),QByteArray::fromHex("fefec1020000fd"));
        QTest::mousePress(aux2,Qt::LeftButton); QTRY_COMPARE(box.actions.size(),21);
        QEvent deactivate(QEvent::WindowDeactivate); QApplication::sendEvent(&w,&deactivate);
        QTRY_COMPARE(box.actions.size(),28); QCOMPARE(box.actions.mid(21),QByteArray::fromHex("fefec1020100fd"));
        QVERIFY(!aux2->isDown());
        box.panel[14]=2; box.details.replace(7,4,QByteArray(4,char(0))); box.send();
        QTRY_VERIFY(w.frameDisplay->accessibleName().contains("S2 - --.---.--"));
        w.rotatorWindow->show(); box.send();
        QTRY_COMPARE(w.labelLEDRotate->pixmap().toImage(),ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green,true).toImage());
        box.panel[5]=0; ++box.context; box.send();
        QTRY_COMPARE(w.boxClient->band(),0);
        QCOMPARE(w.labelLEDRotate->pixmap().toImage(),ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green,false).toImage());
    }
    void staleStateAndReconnect() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); auto &w=*f.window; QVERIFY(box.synchronize(w)); const QByteArray oldSession=box.session;
        auto *input=w.terminalWindow->findChild<QLineEdit*>("lineEditCommand"); QVERIFY(input);
        w.terminalWindow->pushButtonSetAddressClicked();
        QTest::qWait(3150); QVERIFY(!w.boxClient->ready()); QVERIFY(!w.pushButtonTX1->isEnabled());
        w.pushButtonTX1Clicked(); QTest::qWait(100); QVERIFY(box.actions.isEmpty());
        box.send(); QTRY_VERIFY(w.boxClient->ready());
        QSignalSpy sent(w.TCPComm,&TCPClass::userCommandQueued);
        input->setText("test"); w.terminalWindow->lineEditCommandReturnPressed();
        QCOMPARE(sent.count(),0); QCOMPARE(input->text(),QString("test"));
        w.terminalWindow->pushButtonSetAddressClicked(); QCOMPARE(sent.count(),2);
        w.terminalWindow->lineEditCommandReturnPressed(); QCOMPARE(sent.count(),3);
        w.actionDisconnectTriggered(); w.actionConnectTriggered(); QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> second(f.server.nextPendingConnection()); NativePeer next(second.data()); QVERIFY(next.synchronize(w));
        QVERIFY(next.session!=oldSession); QVERIFY(next.actions.isEmpty());
        auto stale=next.panel; stale.replace(1,4,oldSession); stale[5]=BAND_6M;
        second->write(NativePeer::framed(PANEL_STATUS,stale)); QTest::qWait(60); QCOMPARE(w.boxClient->band(),int(BAND_40M));
    }
    void sharedRotatorTargets() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window;
        QSettings settings("rotator_settings.ini",QSettings::IniFormat);
        settings.beginGroup("40m"); settings.beginWriteArray("Ant",4);
        for(int i=0;i<4;i++) {
            settings.setArrayIndex(i); settings.setValue("Exist",true); settings.setValue("HasRotor",true);
            settings.setValue("BeamWidth",i==3 ? 0 : 35);
        }
        settings.endArray(); settings.endGroup(); settings.sync();
        QVERIFY(box.synchronize(w)); QVERIFY(box.targetsRequested);
        auto &map=*w.rotatorWindow;
        QCOMPARE(map.getTargetDir(0),-1); // Initial, legacy 32-byte D1 still works.
        box.details.append(QByteArray(8,char(0xff)));
        box.panel[21]=1<<FLAG_ROTATOR_ROTATION_CW;
        box.panel[28]=1<<FLAG_ROTATOR_ROTATION_CCW;
        box.panel[35]=1<<FLAG_ROTATOR_ROTATION_CW; // Switched array in the box.
        box.panel[37]=1; box.panel[42]=1<<FLAG_ROTATOR_ROTATION_CW; // Hidden on this map.
        NativePeer::put(box.details,32,12); NativePeer::put(box.details,34,0);
        NativePeer::put(box.details,36,90); NativePeer::put(box.details,38,95);
        box.send(); QTRY_COMPARE(map.getTargetDir(0),12); QCOMPARE(map.getTargetDir(1),0);
        map.show(); QCoreApplication::processEvents();
        QCOMPARE(map.getTargetDir(2),-1); QCOMPARE(map.getTargetDir(3),-1);
        QVERIFY(!map.pushButtonSTOP->isEnabled());
        // A second operator retargets a moving antenna. C2 has not changed.
        NativePeer::put(box.details,32,330);
        socket->write(NativePeer::framed(CONTROLLER_STATUS,box.details));
        QTRY_COMPARE(map.getTargetDir(0),330);
        auto stale=box.details; stale[1]=char(quint8(stale[1])^1); NativePeer::put(stale,32,25);
        socket->write(NativePeer::framed(CONTROLLER_STATUS,stale));
        socket->write(NativePeer::framed(CONTROLLER_STATUS,box.details.left(39)));
        box.panel[22]=50; box.panel[28]=1<<FLAG_ROTATOR_NO_ROTATION;
        socket->write(NativePeer::framed(PANEL_STATUS,box.panel));
        QTRY_COMPARE(map.getTargetDir(0),-1); QCOMPARE(map.getTargetDir(1),-1);
        box.panel[22]=0; socket->write(NativePeer::framed(PANEL_STATUS,box.panel));
        QTRY_COMPARE(map.getTargetDir(0),330); // Fresh again, same bearing.
        NativePeer::put(box.details,32,361); box.send(); QTRY_COMPARE(map.getTargetDir(0),-1);
        NativePeer::put(box.details,32,210); box.send(); QTRY_COMPARE(map.getTargetDir(0),210);
        ++box.context; NativePeer::put(box.panel,12,box.context);
        socket->write(NativePeer::framed(PANEL_STATUS,box.panel));
        QTRY_COMPARE(map.getTargetDir(0),-1); // New context must not reuse the previous D1.
        box.panel[5]=BAND_20M; box.send(); QTRY_COMPARE(w.boxClient->band(),int(BAND_20M));
        QTRY_VERIFY(w.boxClient->ready()); QCOMPARE(map.getTargetDir(0),-1);
        QVERIFY(box.actions.isEmpty()); // Only observations, no selection, STOP or echo to the bus.
    }
    void lostHeartbeatReleasesHeldControls() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window; QVERIFY(box.synchronize(w));
        QSettings map("rotator_settings.ini",QSettings::IniFormat);
        map.beginGroup("40m"); map.beginWriteArray("Ant",1); map.setArrayIndex(0);
        map.setValue("Exist",true); map.setValue("HasRotor",true); map.endArray(); map.endGroup(); map.sync();
        w.rotatorWindow->loadBand(BAND_40M); w.rotatorWindow->pushButtonAnt1Clicked();
        w.rotatorWindow->pushButtonRotateCWPressed();
        auto *aux=w.findChild<QPushButton*>("pushButtonAux1"); QVERIFY(aux);
        QTest::mousePress(aux,Qt::LeftButton);
        const auto start=QByteArray::fromHex("fefebc0100fd");
        const auto press=QByteArray::fromHex("fefec1020001fd");
        const auto release=QByteArray::fromHex("fefec1020000fd");
        const auto stop=QByteArray::fromHex("fefe")+char(REMOTE_COMMAND_ROTATOR_STOP)+QByteArray::fromHex("0100fd");
        QTRY_VERIFY(box.actions.contains(start) && box.actions.contains(press));
        QTRY_VERIFY_WITH_TIMEOUT(!w.boxClient->ready(),4000);
        QTRY_VERIFY(box.actions.contains(stop) && box.actions.contains(release));
        QCOMPARE(box.actions.count(stop),1); QCOMPARE(box.actions.count(release),1);
        QVERIFY(!aux->isDown()); QVERIFY(w.TCPComm->isConnected());
        box.actions.clear(); box.send(); QTRY_VERIFY(w.boxClient->ready());
        QTest::mouseRelease(aux,Qt::LeftButton); w.rotatorWindow->pushButtonRotateCWReleased();
        QTest::qWait(100); QVERIFY(box.actions.isEmpty());
    }
    void staleDuringWriteRecoversMenu() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); auto &w=*f.window; QVERIFY(box.synchronize(w));
        w.boxMenu->openPage();
        auto *power=w.boxMenu->findChild<QSpinBox*>("boxSetting12"); QVERIFY(power);
        QTRY_VERIFY(power->isEnabled());
        QPushButton *apply=nullptr; for(auto *b:w.boxMenu->findChildren<QPushButton*>()) if(b->text()=="Apply") apply=b;
        QVERIFY(apply); box.send(); QTest::qWait(2400);
        box.replyWrites=false; power->setValue(120); apply->click(); QTRY_COMPARE(box.writes,1);
        QTest::qWait(750); QVERIFY(!w.boxClient->ready());
        box.replyWrites=true; box.send();
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        QTRY_VERIFY(w.boxClient->ready()); QTRY_VERIFY_WITH_TIMEOUT(power->isEnabled(),3500);
        QCOMPARE(power->value(),100); QCOMPARE(box.writes,1); // Never replay an unconfirmed mutation.
    }
    void setupCancelsQueuedEditsAndConflictKeepsReads() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window; QVERIFY(box.synchronize(w));
        box.replyReads=false; const int reads=box.reads;
        w.boxClient->read(CTRL_NETWORK); QTRY_VERIFY(box.reads>reads);
        w.boxClient->write(CTRL_BAND_POWER,100,150);
        box.panel[10]=char(quint8(box.panel[10])|16); box.send();
        QTRY_VERIFY(w.boxClient->busy()); QVERIFY(!w.TCPComm->canSendActions());
        box.replyReads=true; box.panel[10]=6; box.send();
        QTRY_VERIFY(w.boxClient->antennas[3].known);
        QCOMPARE(box.writes,0);
        QSignalSpy writes(w.boxClient,&BoxClient::writeFinished);
        w.boxClient->write(CTRL_BAND_POWER,99,120);
        w.boxClient->write(CTRL_RADIO_PTT,1,0);
        w.boxClient->read(CTRL_NETWORK);
        QTRY_COMPARE(writes.count(),1); QCOMPARE(writes.first().at(1).toInt(),int(CTRL_CONFLICT));
        QTRY_COMPARE(w.boxClient->network.size(),16);
        QCOMPARE(box.writes,1);
    }
    void fullQueueLeavesMenuEditRetryable() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections());
        QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection()); NativePeer box(socket.data());
        auto &w=*f.window; QVERIFY(box.synchronize(w)); w.boxMenu->openPage();
        auto *power=w.boxMenu->findChild<QSpinBox*>("boxSetting12"); QVERIFY(power);
        QTRY_VERIFY(power->isEnabled());
        QPushButton *apply=nullptr;
        for(auto *b:w.boxMenu->findChildren<QPushButton*>()) if(b->text()=="Apply") apply=b;
        QVERIFY(apply); power->setValue(120);
        for(int i=1;i<=64;++i) w.boxClient->read(CTRL_NETWORK,i);
        QSignalSpy problems(w.boxClient,&BoxClient::problem); apply->click();
        QCOMPARE(problems.count(),1); QVERIFY(apply->isEnabled()); QCOMPARE(box.writes,0);
        const int reads=box.reads; QTRY_VERIFY(box.reads>reads+1);
        apply->click(); QTRY_COMPARE(box.values[CTRL_BAND_POWER],120); QCOMPARE(box.writes,1);
    }
    void staleDuringMetadataReloadsNames() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); box.replyReads=false; auto &w=*f.window;
        QTRY_VERIFY(w.boxClient->ready()); QTest::qWait(3150); QVERIFY(!w.boxClient->ready());
        QVERIFY(!w.boxClient->antennas[0].known);
        box.replyReads=true; box.send();
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        QTRY_VERIFY(w.boxClient->ready()); QTRY_VERIFY_WITH_TIMEOUT(w.boxClient->antennas[3].known,3500);
        QCOMPARE(w.boxClient->antennas[0].name,QString("3/3el")); QVERIFY(w.pushButtonTX1->isEnabled());
    }
    void submenuKeepsUnappliedEdits() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); box.withSubmenus=true; box.values[CTRL_SUB_POSITION]=1;
        auto &w=*f.window; QVERIFY(box.synchronize(w));
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        w.boxMenu->openPage(); auto *power=w.boxMenu->findChild<QSpinBox*>("boxSetting12"); QVERIFY(power);
        QTRY_VERIFY(power->isEnabled()); power->setValue(120);
        w.boxMenu->openPage(1);
        QPushButton *direction=nullptr,*apply=nullptr;
        QTRY_VERIFY(w.boxClient->antennas[2].options.value(0)=="SW");
        for(auto *b:w.boxMenu->findChildren<QPushButton*>()) { if(b->text()=="SW") direction=b; if(b->text()=="Apply") apply=b; }
        QVERIFY(direction && apply); direction->click(); QTRY_COMPARE(box.writes,1);
        QTest::qWait(150); QVERIFY(apply->isEnabled()); QCOMPARE(power->value(),120);
        apply->click(); QTRY_COMPARE(box.values[CTRL_BAND_POWER],120); QCOMPARE(box.writes,2);
        QTRY_VERIFY(!apply->isEnabled()); w.boxMenu->openPage(); QTRY_VERIFY(power->isEnabled());
        w.boxClient->write(CTRL_CLEAR_ERRORS,0,0); QTRY_COMPARE(box.writes,3);
        QTest::qWait(100); power->setValue(130); apply->click();
        QTRY_COMPARE(box.values[CTRL_BAND_POWER],130); QTest::qWait(100);
        QCOMPARE(box.writes,4); // Action replies never become editable scalar fields.
    }
    void twoLiveClientsConflictAndReconnect() {
        QTcpServer servers[2]; TCPClass transports[2]; BoxClient first(&transports[0]),second(&transports[1]);
        BoxClient *clients[]{&first,&second}; QTimer pump;
        connect(&pump,&QTimer::timeout,this,[&] {
            for(int i=0;i<2;++i) {
                while(transports[i].transmitMsg()) {}
                while(transports[i].rxQueueSize()) {
                    const auto frame=transports[i].getMessage(); clients[i]->receive(quint8(frame[0]),frame.mid(3));
                }
            }
        });
        // A delayed TX pump also verifies the initial HELLO survives timer ticks.
        for(int i=0;i<2;++i) { QVERIFY(servers[i].listen(QHostAddress::LocalHost)); transports[i].connectToHost("127.0.0.1",servers[i].serverPort()); }
        QTRY_VERIFY(servers[0].hasPendingConnections() && servers[1].hasPendingConnections());
        QScopedPointer<QTcpSocket> leftSocket(servers[0].nextPendingConnection()),rightSocket(servers[1].nextPendingConnection());
        NativePeer left(leftSocket.data()),right(rightSocket.data());
        QMap<int,int> state=left.values; left.sharedValues=right.sharedValues=&state;
        QTest::qWait(150); pump.start(5);
        QTRY_VERIFY(first.ready() && second.ready()); QTRY_VERIFY(first.antennas[3].known && second.antennas[3].known);
        QVERIFY(left.session!=right.session); const auto rightSession=right.session;
        QTimer heartbeat; bool rightHeartbeat=true;
        connect(&heartbeat,&QTimer::timeout,this,[&] {
            if(leftSocket->state()==QAbstractSocket::ConnectedState) left.send();
            if(rightHeartbeat) right.send();
        }); heartbeat.start(400);
        QSignalSpy firstWrites(&first,&BoxClient::writeFinished),secondWrites(&second,&BoxClient::writeFinished);
        first.write(CTRL_BAND_POWER,100,120); second.write(CTRL_BAND_POWER,100,80);
        QTRY_COMPARE(firstWrites.count(),1); QTRY_COMPARE(secondWrites.count(),1);
        const int a=firstWrites[0][1].toInt(),b=secondWrites[0][1].toInt();
        QVERIFY((a==CTRL_OK && b==CTRL_CONFLICT) || (a==CTRL_CONFLICT && b==CTRL_OK));
        QCOMPARE(left.writes,1); QCOMPARE(right.writes,1);
        first.read(CTRL_BAND_POWER); second.read(CTRL_BAND_POWER);
        QTRY_COMPARE(first.values.value(CTRL_BAND_POWER),state.value(CTRL_BAND_POWER));
        QTRY_COMPARE(second.values.value(CTRL_BAND_POWER),state.value(CTRL_BAND_POWER));
        // A split snapshot during another operator's band change cannot enable
        // controls against a mixture of the old panel and new detail state.
        rightHeartbeat=false; left.context=right.context=2; left.panel[5]=right.panel[5]=BAND_60M;
        left.send(); NativePeer::put(right.details,5,2);
        rightSocket->write(NativePeer::framed(CONTROLLER_STATUS,right.details));
        QTRY_COMPARE(first.band(),int(BAND_60M)); QTRY_VERIFY(!second.ready());
        transports[1].addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,quint8(EXT_CTRL_TOGGLE_TX_ANT1));
        QTest::qWait(50); QVERIFY(right.actions.isEmpty());
        right.send(); rightHeartbeat=true; QTRY_VERIFY(second.ready()); QTRY_VERIFY(second.antennas[3].known);
        transports[0].stopConnection(); QTRY_VERIFY(!first.ready()); QVERIFY(second.ready());
        transports[0].connectToHost("127.0.0.1",servers[0].serverPort()); QTRY_VERIFY(servers[0].hasPendingConnections());
        QScopedPointer<QTcpSocket> replacement(servers[0].nextPendingConnection()); NativePeer reconnected(replacement.data());
        QTRY_VERIFY(first.ready()); QVERIFY(reconnected.session!=left.session);
        QCOMPARE(right.session,rightSession); QVERIFY(second.ready());
        second.write(CTRL_BAND_POWER,state.value(CTRL_BAND_POWER),90);
        QTRY_COMPARE(state.value(CTRL_BAND_POWER),90); QCOMPARE(right.writes,2);
    }
    void departedBoxClearsFooter() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); auto &w=*f.window; QVERIFY(box.synchronize(w));
        QByteArray peers(24,0); peers[0]=10; peers[6]=BAND_40M;
        socket->write(NativePeer::framed(REMOTE_COMMAND_BAND_INFO,peers)); QTRY_COMPARE(w.labelBoxABand->text(),QString("40m"));
        peers.fill(0); socket->write(NativePeer::framed(REMOTE_COMMAND_BAND_INFO,peers));
        QTRY_COMPARE(w.labelBoxABand->text(),QString("N/A"));
        peers[0]=10; socket->write(NativePeer::framed(REMOTE_COMMAND_BAND_INFO,peers));
        QTRY_COMPARE(w.labelBoxABand->text(),QString("None")); // Connected box, no band selected.
    }
    void liveScreenshots() {
        Fixture f; QTRY_VERIFY(f.server.hasPendingConnections()); QScopedPointer<QTcpSocket> socket(f.server.nextPendingConnection());
        NativePeer box(socket.data()); box.withSubmenus=true; auto &w=*f.window; QVERIFY(box.synchronize(w));
        QTimer heartbeat; connect(&heartbeat,&QTimer::timeout,&box,&NativePeer::send); heartbeat.start(500);
        const QStringList rx{"Bev 40 deg","Bev 85 deg","Bev 120 deg","Bev 180 deg","Bev 250 deg","Bev 280 deg","Bev 310 deg","Bev 0 deg"};
        for(int i=0;i<rx.size();i++) socket->write(NativePeer::framed(REMOTE_COMMAND_RX_ANT_INFO,QByteArray(1,char(i))+rx[i].toLatin1()));
        QTRY_COMPARE(w.frameRXAntennas->findChildren<QPushButton*>().size(),8);
        QTRY_COMPARE(w.boxClient->antennas[2].options.value(3),QString("SE"));
        const QString path=QCoreApplication::applicationDirPath()+"/native-screenshots"; QDir().mkpath(path);
        QTest::qWait(100); QVERIFY(w.grab().save(path+"/01-controller.png"));
        QCOMPARE(w.size(),QSize(566,600)); QCOMPARE(w.rotatorWindow->size(),QSize(800,600));
        for(int page=0;page<6;page++) {
            w.boxMenu->openPage(page); QTest::qWait(1200);
            if(page==4) QTRY_COMPARE(w.boxClient->network.size(),16);
            QVERIFY(w.boxMenu->grab().save(path+QString("/0%1-box-menu.png").arg(page+2)));
            QVERIFY(w.boxMenu->height()<=600); QVERIFY(w.boxMenu->width()<=800);
        }
    }
};
QTEST_MAIN(NativeTest)
#include "native_test.moc"
