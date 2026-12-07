// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include "panelgestures.h"
#include <QtTest>
#include <QDir>
#include <QFontDatabase>
#include <QPainter>
#include <QDialog>
#include <QTabWidget>
#include <QGroupBox>
#include <QPushButton>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QTcpServer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSettings>
#include <QTemporaryDir>
#include <memory>
#include "../../../uC/panel_protocol.h"
#include "../../../uC/remote_commands.h"
static QByteArray sampleState(const QByteArray &session,int band=3,int context=1,int meter=12) {
    QByteArray d(PANEL_STATUS_SIZE,0); d[0]=1; d.replace(1,4,session);
    d[5]=char(band); d[6]=3; d[7]=char(0x43); d[9]=1; d[10]=7; d[11]=7;
    d[12]=char(context>>8); d[13]=char(context); d[14]=1; d[15]=char(meter);
    for(int i=0;i<4;++i) d[22+7*i]=char(255);
    return d;
}
static QByteArray framed(const QByteArray &data) { return QByteArray::fromHex("fefec200")+char(data.size())+data+char(0xfd); }
static QJsonObject sampleRecord(int id,int watts,int source,double stamp) {
    return {{"id",id},{"source",source},{"command",112},{"status","valid"},{"timestamp",stamp},
            {"payload",QJsonArray{3,watts>>8,watts&255,0,0,0,100}}};
}
class PanelTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        for(const auto &name:{"segoeui.ttf","segoeuib.ttf"})
            QVERIFY(QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/"+name)>=0);
        QApplication::setFont(QFont("Segoe UI",10));
#endif
    }
    void powerCapture() {
        Power p; p.samples=2; p.hold=500;
        p.sample(1000,2000,12,100,100); p.sample(100,2000,12,110,110);
        QCOMPARE(p.value,100.0); QCOMPARE(p.average,550.0); QCOMPARE(p.held(500),1000.0);
        QCOMPARE(p.held(601),100.0); QVERIFY(!p.fresh(2110));
        p.sample(50,3000,13,2200,2200); QCOMPARE(p.peak,50.0); QCOMPARE(p.average,50.0);
        p.clear(); QVERIFY(!p.fresh(2200));
    }
    void snapshotValidation() {
        QByteArray d(PANEL_STATUS_SIZE,0),session=QByteArray::fromHex("01020304");
        d[0]=1; d.replace(1,4,session); d[5]=3; d[6]=3; d[7]=char(0x43); d[9]=1; d[10]=7; d[11]=7;
        d[16]=1; d[17]=8; d[19]=1; d[20]=22; d[21]=8;
        Station s; QVERIFY(s.decode(d,session,100)); QCOMPARE(s.rxMask(),4); QVERIFY(s.directionFresh(0,200));
        QVERIFY(!s.directionFresh(0,5100)); QVERIFY(!s.decode(d, QByteArray(4,0),300));
        auto bad=d; bad[5]=100; QVERIFY(!s.decode(bad,session,300)); QCOMPARE(s.band,3);
        bad=d; bad[16]=5; QVERIFY(!s.decode(bad,session,300));
        QVERIFY(!s.decode(d.left(43),session,300));
    }
    void iniMapping() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto rot=dir.filePath("rotator.ini"),box=dir.filePath("box.ini");
        { QSettings r(rot,QSettings::IniFormat); r.setValue("40m/Ant/1/Name","3/3el"); r.setValue("40m/Ant/1/RotatorIndex",1); r.setValue("Towers/Rotator1Name","60m");
          r.setValue("40m/Ant/3/VerticalArrayNrDirs",2); r.setValue("40m/Ant/3/VerticalArrayDir2Name","NW"); r.setValue("40m/Ant/3/VerticalArrayDir2Angle",315);
          r.setValue("RXAntennas/RXAnt12Name","North"); r.setValue("RXAntennas/RXAnt12StartDir",330); r.setValue("RXAntennas/RXAnt12StopDir",30); }
        { QSettings b(box,QSettings::IniFormat); b.setValue("Settings/powermeterAddress[9]",42); b.setValue("Settings/PowerMeterFullScale[9]",10000); b.setValue("Settings/PowerMeterRefPowerValue[8]",75); }
        Layout l; l.load(rot,box); QCOMPARE(l.antennas[3][0].name,QString("3/3el")); QCOMPARE(l.antennas[3][0].tower,QString("60m"));
        QCOMPARE(l.antennas[3][2].directionAngles[1],315); QCOMPARE(l.rxNames[11],QString("North")); QCOMPARE(l.meter[10],42); QCOMPARE(l.scale[10],10000);
        QCOMPARE(l.scale[9],0); // A reflected-power protection limit is never a display scale.
        Station s; s.band=3; s.mask=0x43; s.flags=2;
        QCOMPARE(l.supportMask(s),-1); // Incomplete layout must not invent an A4 feed.
        { QSettings r(rot,QSettings::IniFormat); for(int i=1;i<=4;++i) r.setValue(QString("40m/Ant/%1/Exist").arg(i),i<4); }
        l.load(rot,box); QCOMPARE(l.supportMask(s),3);
    }
    void supportFeedMapping() {
        Layout l; Station s; s.band=3; s.mask=0x43; s.flags=2;
        l.knownAntennas[3]=15; l.antennas[3][3].exists=false;
        QCOMPARE(l.supportMask(s),3); // Main A3 leaves A1 + A2 for support.
        s.flags|=1; QCOMPARE(l.supportMask(s),3); // Main Beverage on leaves the feed alone.
        s.ptt=4; QCOMPARE(l.supportMask(s),3); // TX never substitutes the TX combination.
        s.flags=0; QCOMPARE(l.supportMask(s),4); // Shared TX/RX follows the low nibble.
        s.flags=2; s.mask=0x77; QCOMPARE(l.supportMask(s),0);
        s.mask=0x03; QCOMPARE(l.supportMask(s),7);
        s.mask=0x83; QCOMPARE(l.supportMask(s),-1); // Selected antenna missing from layout.
        QCOMPARE(l.supportMask(s,0x24),6); // A4 aliases A1, even if its own map slot is hidden.
        l.antennas[3][3].exists=true;
        s.mask=0x43; QCOMPARE(l.supportMask(s,0x24),3); // Never show A4 as an extra physical feed.
        s.mask=0x83; QCOMPARE(l.supportMask(s,0x24),6);
        s.mask=0x13; QCOMPARE(l.supportMask(s,0x24),6);
        s.mask=0x93; QCOMPARE(l.supportMask(s,0x24),6); // Both variants selected still consume one feed.
        s.mask=0x43; QCOMPARE(l.supportMask(s,0x27),3); // Reciprocal A1/A4 aliases form one group.
        s.band=10; QCOMPARE(l.supportMask(s),-1);
        s.band=0; QCOMPARE(l.supportMask(s),0);
    }
    void supportUsesTwoBoxes() {
        QTcpServer mainBox,supportBox; QVERIFY(mainBox.listen(QHostAddress::LocalHost)); QVERIFY(supportBox.listen(QHostAddress::LocalHost));
        PanelClient c; PanelSettings cfg; cfg.host="127.0.0.1"; cfg.port=mainBox.serverPort(); cfg.label="B1";
        cfg.supportHost="127.0.0.1"; cfg.supportPort=supportBox.serverPort(); cfg.supportLabel="B2";
        c.start(cfg); c.layout.knownAntennas[3]=15; c.layout.antennas[3][3].exists=false;
        SupportWindow w(&c); w.start(); w.show();
        QTRY_VERIFY(mainBox.hasPendingConnections()); QTRY_VERIFY(supportBox.hasPendingConnections());
        QScopedPointer<QTcpSocket> primary(mainBox.nextPendingConnection()),secondary(supportBox.nextPendingConnection());
        QTRY_COMPARE(primary->bytesAvailable(),qint64(10)); QTRY_COMPARE(secondary->bytesAvailable(),qint64(10));
        const auto mainSession=primary->readAll().mid(5,4),supportSession=secondary->readAll().mid(5,4);
        auto mainState=sampleState(mainSession),own=sampleState(supportSession);
        own[6]=4; own[7]=char(0x11); own[10]=0; own[11]=2;
        primary->write(framed(mainState)); secondary->write(framed(own));
        const QByteArray name=QByteArray(1,char(1))+"Support Bev 80";
        secondary->write(QByteArray::fromHex("fefe")+char(REMOTE_COMMAND_RX_ANT_INFO)+char(0)+char(name.size())+name+char(0xfd));
        auto *feed=w.findChild<QLabel*>("feedCombo"),*rx=w.findChild<QLabel*>("supportRxName"),*state=w.findChild<QLabel*>("supportRxState"),*warning=w.findChild<QLabel*>("supportWarning");
        QVERIFY(feed && rx && state && warning);
        QTRY_COMPARE(feed->text(),QString("A1 + A2")); QTRY_COMPARE(rx->text(),QString("Support Bev 80")); QCOMPARE(state->text(),QString("OFF"));
        own[10]=1; secondary->write(framed(own)); QTRY_COMPARE(state->text(),QString("ON")); QCOMPARE(feed->text(),QString("A1 + A2"));
        mainState[10]=6; primary->write(framed(mainState)); QTRY_COMPARE(c.station.flags,6); QCOMPARE(feed->text(),QString("A1 + A2"));
        mainState[7]=char(0x33); primary->write(framed(mainState)); QTRY_COMPARE(feed->text(),QString("A3")); QCOMPARE(state->text(),QString("ON"));
        own[5]=5; secondary->write(framed(own)); QTRY_VERIFY(warning->text().contains("different bands")); QCOMPARE(feed->text(),QString("A3"));
        c.station.received=c.now()-3000; w.refresh(); QCOMPARE(feed->text(),QString("—")); QCOMPARE(rx->text(),QString("Support Bev 80"));
        primary->write(framed(mainState)); QTRY_COMPARE(feed->text(),QString("A3"));
        secondary->disconnectFromHost(); QTRY_VERIFY(!w.supportClient()->ready()); w.refresh(); QCOMPARE(state->text(),QString("—")); QCOMPARE(feed->text(),QString("A3"));
        QCOMPARE(primary->bytesAvailable(),qint64(0)); // No extra main-box connection, command or poll.
        c.demo=true; w.close(); c.stop(); // Never write user preferences from the test.
    }
    void supportRejectsSameEndpoint() {
        QTcpServer box; QVERIFY(box.listen(QHostAddress::LocalHost)); PanelClient c;
        c.settings.host="127.0.0.1"; c.settings.port=box.serverPort(); c.settings.supportHost=c.settings.host; c.settings.supportPort=c.settings.port;
        SupportWindow w(&c); w.start(); QTest::qWait(50); QVERIFY(!box.hasPendingConnections());
        QVERIFY(w.findChild<QLabel*>("supportWarning")->text().contains("same endpoint"));
    }
    void supportTxKeepsFeedInPlace() {
        PanelClient c; c.setDemo(); SupportWindow w(&c); w.start(); w.show(); QTest::qWait(20);
        auto *tx=w.findChild<QLabel*>("mainTxIndicator"); QVERIFY(tx);
        auto positions=[&] {
            QList<QRect> result;
            for(const auto *name:{"feedCombo","supportAntenna1","supportAntenna2","supportRxName","supportRxState"}) {
                auto *label=w.findChild<QLabel*>(name); if(label) result<<QRect(label->mapTo(&w,QPoint()),label->size());
            }
            return result;
        };
        // Check normal operation and an existing multi-line warning, also with a
        // long source name that can wrap. Only the TX indicator may change.
        for(const auto &name:{QString("B1"),QString("SJ2W main station operator")}) for(int supportBand:{3,5}) {
            c.settings.label=name; w.supportClient()->station.band=supportBand; c.station.ptt=0; w.refresh(); QTest::qWait(20);
            const auto before=positions(); QCOMPARE(before.size(),5); const auto size=w.size(); QVERIFY(!tx->isVisible());
            for(int ptt:{4,0,1,0,7,0}) {
                c.station.ptt=ptt; w.refresh(); QTest::qWait(10);
                QCOMPARE(tx->isVisible(),ptt!=0); QCOMPARE(positions(),before); QCOMPARE(w.size(),size);
            }
        }
        c.demo=false; c.station.received=c.now()-3000; w.refresh(); QVERIFY(!tx->isVisible()); c.demo=true;
    }
    void dragAndContextMenu() {
        QWidget first,second; first.setWindowFlags(Qt::Window|Qt::FramelessWindowHint); second.setWindowFlags(Qt::Window|Qt::FramelessWindowHint);
        first.resize(250,120); second.resize(250,120); first.move(40,40); second.move(400,40);
        PanelGestures firstGestures(&first),secondGestures(&second);
        QPushButton control("Control",&first); control.setGeometry(10,10,120,40);
        QLabel secondLabel("Support content",&second); secondLabel.setGeometry(10,10,180,40);
        QSignalSpy clicked(&control,&QPushButton::clicked),moved(&firstGestures,&PanelGestures::moved),menus(&firstGestures,&PanelGestures::menuRequested),secondMenus(&secondGestures,&PanelGestures::menuRequested);
        first.show(); second.show(); QTest::qWait(20);
        auto mouse=[](QWidget *target,QEvent::Type type,QPoint global,Qt::MouseButton button,Qt::MouseButtons held) {
            QMouseEvent event(type,target->mapFromGlobal(global),global,button,held,Qt::NoModifier); QApplication::sendEvent(target,&event);
        };
        auto point=control.mapToGlobal(QPoint(20,20));
        mouse(&control,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        mouse(&control,QEvent::MouseMove,point+QPoint(1,1),Qt::NoButton,Qt::LeftButton);
        mouse(&control,QEvent::MouseButtonRelease,point+QPoint(1,1),Qt::LeftButton,Qt::NoButton); QCOMPARE(clicked.count(),1);
        const auto firstBefore=first.pos(),secondBefore=second.pos();
        mouse(&control,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        mouse(&control,QEvent::MouseMove,point+QPoint(60,35),Qt::NoButton,Qt::LeftButton);
        mouse(&control,QEvent::MouseButtonRelease,point+QPoint(60,35),Qt::LeftButton,Qt::NoButton);
        QCOMPARE(first.pos(),firstBefore+QPoint(60,35)); QCOMPARE(second.pos(),secondBefore); QCOMPARE(clicked.count(),1); QCOMPARE(moved.count(),1); QVERIFY(!control.isDown());
        point=secondLabel.mapToGlobal(QPoint(10,10));
        mouse(&secondLabel,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        mouse(&secondLabel,QEvent::MouseMove,point+QPoint(-30,20),Qt::NoButton,Qt::LeftButton);
        mouse(&secondLabel,QEvent::MouseButtonRelease,point+QPoint(-30,20),Qt::LeftButton,Qt::NoButton);
        QCOMPARE(second.pos(),secondBefore+QPoint(-30,20)); QCOMPARE(first.pos(),firstBefore+QPoint(60,35));
        QContextMenuEvent context(QContextMenuEvent::Mouse,QPoint(10,10),control.mapToGlobal(QPoint(10,10)));
        QApplication::sendEvent(&control,&context); QCOMPARE(menus.count(),1); QCOMPARE(secondMenus.count(),0); QCOMPARE(clicked.count(),1);
        // Settings dialogs belong to their own window and retain normal input.
        QDialog dialog(&first); QPushButton dialogButton("Dialog control",&dialog); QSignalSpy dialogClicked(&dialogButton,&QPushButton::clicked);
        point=dialogButton.mapToGlobal(QPoint(5,5));
        mouse(&dialogButton,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
        mouse(&dialogButton,QEvent::MouseMove,point+QPoint(30,0),Qt::NoButton,Qt::LeftButton);
        mouse(&dialogButton,QEvent::MouseButtonRelease,point+QPoint(30,0),Qt::LeftButton,Qt::NoButton);
        QCOMPARE(dialogClicked.count(),1); QCOMPARE(moved.count(),1);
    }
    void socketAndAnalyzer() {
        QTcpServer box,analyzer; QVERIFY(box.listen(QHostAddress::LocalHost)); QVERIFY(analyzer.listen(QHostAddress::LocalHost));
        bool delivered=false; int recordQueries=0; QByteArray lastRequest;
        connect(&analyzer,&QTcpServer::newConnection,this,[&] {
            auto *peer=analyzer.nextPendingConnection(); auto incoming=std::make_shared<QByteArray>();
            connect(peer,&QTcpSocket::disconnected,peer,&QObject::deleteLater);
            connect(peer,&QTcpSocket::readyRead,peer,[&,peer,incoming] {
                *incoming+=peer->readAll(); if(!incoming->contains("\r\n\r\n")) return;
                lastRequest=*incoming; QJsonObject body;
                if(incoming->startsWith("GET /api/station")) {
                    body={{"state","live"},{"mode","live"},{"as_of",1000.0},{"total",delivered ? 52 : 50},{"source","test adapter"},
                          {"radios",QJsonArray{QJsonObject{{"address",3},{"band_id",3},{"power_meter","12"},{"power_scale_w",2000}}}}};
                } else {
                    ++recordQueries;
                    QJsonArray records;
                    if(!delivered && incoming->contains("source=12")) { records={sampleRecord(51,1000,12,1000.0),sampleRecord(52,100,12,1000.01)}; delivered=true; }
                    // A late/wrong-source reading must not be assigned to the newly selected pickup.
                    const bool wrongSource=incoming->contains("source=13");
                    if(wrongSource) records={sampleRecord(53,1500,12,1000.5)};
                    body={{"cursor",wrongSource ? 53 : 52},{"missed",0},{"more",false},{"records",records}};
                }
                const auto bytes=QJsonDocument(body).toJson(QJsonDocument::Compact);
                peer->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(bytes.size())+"\r\n\r\n"+bytes);
                peer->disconnectFromHost();
            });
        });
        PanelClient c; PanelSettings cfg; cfg.host="127.0.0.1"; cfg.port=box.serverPort(); cfg.samples=2;
        cfg.analyzer=QUrl(QString("http://127.0.0.1:%1").arg(analyzer.serverPort())); c.start(cfg);
        QTRY_VERIFY(box.hasPendingConnections()); QScopedPointer<QTcpSocket> peer(box.nextPendingConnection());
        QTRY_COMPARE(peer->bytesAvailable(),qint64(10)); const auto subscription=peer->readAll();
        QCOMPARE(subscription.left(5),QByteArray::fromHex("fefec10501")); const auto session=subscription.mid(5,4);
        const auto frame=framed(sampleState(session)); peer->write(frame.left(8)); QTest::qWait(20); QVERIFY(!c.ready());
        peer->write(frame.mid(8)); QTRY_VERIFY(c.ready());
        QTRY_VERIFY(c.power.valid); QCOMPARE(c.power.value,100.0); QCOMPARE(c.power.average,550.0); QCOMPARE(c.power.peak,1000.0);
        QCOMPARE(c.power.source,12); QVERIFY(recordQueries>=1); QVERIFY(lastRequest.contains("command=112"));
        c.power.received=c.now()-2100;
        peer->write(frame); QTest::qWait(150);
        QVERIFY(c.ready()); QVERIFY(!c.power.fresh(c.now())); // Neither HTTP nor box heartbeats renew sample age.
        c.sendCommand(0xb5,QByteArray(1,char(10))); QTRY_COMPARE(peer->bytesAvailable(),qint64(6)); QCOMPARE(peer->readAll(),QByteArray::fromHex("fefeb5010afd"));
        const auto oldContext=c.commandContext(); peer->write(framed(sampleState(session,10,2,13))); QTRY_COMPARE(c.station.band,10);
        QVERIFY(c.commandContext()!=oldContext); QVERIFY(!c.power.valid);
        QTest::qWait(250); QVERIFY(!c.power.valid); // Wrong source / previous-band samples cannot revive the meter.
        c.station.received=c.now()-3000; c.sendCommand(0xb5,QByteArray(1,char(3))); QTest::qWait(25); QCOMPARE(peer->bytesAvailable(),qint64(0));
        c.stop(); QVERIFY(!c.ready()); c.sendCommand(0xb5,QByteArray(1,char(3))); QVERIFY(!c.power.valid);
    }
    void reconnectDoesNotReplayActions() {
        QTcpServer box; QVERIFY(box.listen(QHostAddress::LocalHost)); PanelClient c; PanelSettings cfg;
        cfg.host="127.0.0.1"; cfg.port=box.serverPort(); c.start(cfg);
        QTRY_VERIFY(box.hasPendingConnections()); QScopedPointer<QTcpSocket> first(box.nextPendingConnection());
        QTRY_COMPARE(first->bytesAvailable(),qint64(10)); auto oldSession=first->readAll().mid(5,4);
        first->write(framed(sampleState(oldSession))); QTRY_VERIFY(c.ready());
        const auto oldContext=c.commandContext(); first->disconnectFromHost(); QTRY_VERIFY(!c.ready());
        c.sendCommand(0xb5,QByteArray(1,char(10)));
        QTRY_VERIFY_WITH_TIMEOUT(box.hasPendingConnections(),3000); QScopedPointer<QTcpSocket> second(box.nextPendingConnection());
        QTRY_COMPARE(second->bytesAvailable(),qint64(10)); const auto subscription=second->readAll(); const auto newSession=subscription.mid(5,4);
        QVERIFY(newSession!=oldSession); QVERIFY(c.commandContext()!=oldContext);
        second->write(framed(sampleState(oldSession))); QTest::qWait(50); QVERIFY(!c.ready());
        second->write(framed(sampleState(newSession))); QTRY_VERIFY(c.ready());
        QTest::qWait(50); QCOMPARE(second->bytesAvailable(),qint64(0)); c.stop();
    }
    void preview() {
        PanelClient c; PanelWindow w(&c); c.setDemo(); w.show(); QTest::qWait(100);
        QVERIFY(w.width()>=370); QVERIFY(w.height()>=390 && w.height()<440);
        const auto dir=QCoreApplication::applicationDirPath()+"/screenshots"+(qEnvironmentVariableIsSet("QT_SCALE_FACTOR") ? "/hidpi" : ""); QDir().mkpath(dir);
        QVERIFY(w.grab().save(dir+"/status-panel-rx.png"));
        w.showSupport(true); auto *support=w.findChild<SupportWindow*>(); QVERIFY(support); QTest::qWait(50);
        QVERIFY(support->grab().save(dir+"/support-panel-feed.png"));
        support->supportClient()->station.flags|=1; support->refresh(); QTest::qWait(50);
        QVERIFY(support->grab().save(dir+"/support-panel-beverage.png"));
        c.station.ptt=4; support->refresh(); QTest::qWait(20); QVERIFY(support->grab().save(dir+"/support-panel-main-tx.png"));
        c.station.ptt=0; support->refresh(); QTest::qWait(20);
        // A genuine pair of Qt windows, rendered side by side for the preview.
        QImage pair(780,qMax(w.height(),support->height()),QImage::Format_ARGB32_Premultiplied); pair.fill(QColor("#10161a"));
        { QPainter painter(&pair); painter.drawPixmap(0,0,w.grab()); painter.drawPixmap(400,0,support->grab()); }
        QVERIFY(pair.save(dir+"/status-and-support-panels.png"));
        bool menuCaptured=false;
        QTimer::singleShot(0,[&] {
            auto *menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(menu) { QTest::qWait(20); menuCaptured=menu->grab().save(dir+"/panel-context-menu.png"); menu->close(); }
        });
        QContextMenuEvent menuEvent(QContextMenuEvent::Mouse,QPoint(20,20),w.mapToGlobal(QPoint(20,20)));
        QApplication::sendEvent(&w,&menuEvent); QVERIFY(menuCaptured);
        w.showSupport(false);
        bool captured=false;
        QTimer::singleShot(0,[&] {
            auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if(dialog) {
                QTest::qWait(20); captured=dialog->grab().save(dir+"/status-panel-settings.png") && dialog->height()<=600;
                dialog->findChild<QTabWidget*>()->setCurrentIndex(1); dialog->findChild<QGroupBox*>()->setChecked(true); QTest::qWait(20);
                captured=captured && dialog->grab().save(dir+"/support-panel-settings.png");
                QTimer::singleShot(0,[&] {
                    auto *mapping=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    if(mapping) { QTest::qWait(20); captured=captured && mapping->grab().save(dir+"/support-panel-mapping.png") && mapping->height()<=600; mapping->reject(); }
                });
                dialog->findChild<QPushButton*>("feedMapping")->click(); dialog->reject();
            }
        });
        w.configure(); QVERIFY(captured);
        c.setDemo(true); QTest::qWait(100); QVERIFY(w.grab().save(dir+"/status-panel-tx.png"));
        c.stop(); w.refresh(); QTest::qWait(50); QVERIFY(w.grab().save(dir+"/status-panel-offline.png"));
    }
};
QTEST_MAIN(PanelTest)
#include "panel_test.moc"
