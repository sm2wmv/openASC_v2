// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "appearance.h"
#include <QTcpServer>
#include <QTemporaryDir>
#include <QDir>
#include <QFontDatabase>
#include <memory>
#include "rotatordialog.h"

namespace {
QByteArray command(quint8 type, const QByteArray &payload) {
    QByteArray result(2, char(0xfe)); result += char(type); result += char(payload.size());
    result += payload; result += char(0xfd); return result;
}
QByteArray stop(int antenna) { return command(REMOTE_COMMAND_ROTATOR_STOP, QByteArray(1, char(antenna))); }
}

class RotatorTest : public QObject {
    Q_OBJECT
    QString previousDirectory;
    std::unique_ptr<QTemporaryDir> directory;
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        const int font = QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/segoeuib.ttf");
        if (font >= 0) QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 11));
#endif
        ControllerAppearance::applyTheme();
    }
    void init() {
        previousDirectory = QDir::currentPath();
        directory = std::make_unique<QTemporaryDir>(); QVERIFY(directory->isValid());
        QVERIFY(QDir::setCurrent(directory->path()));
        QSettings settings("rotator_settings.ini", QSettings::IniFormat);
        settings.beginGroup("40m"); settings.beginWriteArray("Ant", 4);
        for (int i=0; i<4; ++i) {
            settings.setArrayIndex(i); settings.setValue("Name", QString("A%1").arg(i+1));
            settings.setValue("Exist", true); settings.setValue("HasRotor", i<3);
            settings.setValue("BeamWidth", 40); settings.setValue("VerticalArray", i==3);
            if (i==3) {
                settings.setValue("VerticalArrayNrDirs", 2);
                settings.setValue("VerticalArrayDir1Angle", 355); settings.setValue("VerticalArrayDir1Name", "North");
                settings.setValue("VerticalArrayDir2Angle", 175); settings.setValue("VerticalArrayDir2Name", "South");
                settings.setValue("AntennaBiDirectional", true);
            }
        }
        settings.endArray(); settings.endGroup();
        settings.setValue("PresetButtons/Preset1Text", "East");
        settings.setValue("PresetButtons/Preset1Angle", 90);
        settings.setValue("RXAntennas/RXAnt1Name", "North beverage");
        settings.setValue("RXAntennas/RXAnt1StartDir", 330); settings.setValue("RXAntennas/RXAnt1StopDir", 30);
        settings.setValue("RXAntennas/RXAnt2Name", "East beverage");
        settings.setValue("RXAntennas/RXAnt2StartDir", 80); settings.setValue("RXAntennas/RXAnt2StopDir", 100);
    }
    void cleanup() { QVERIFY(QDir::setCurrent(previousDirectory)); directory.reset(); }
    void themeAndTouchLayout() {
        const QImage original=QImage(":/appearance/map2.png").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QVERIFY(!original.isNull());
        const QColor background=QApplication::palette().color(QPalette::Window);
        const QImage themed=ControllerAppearance::mapSurface(original,background);
        QCOMPARE(themed.pixelColor(0,0),background);
        // The circular map artwork stays byte-for-byte identical.
        for(int y=0;y<600;++y) for(int x=0;x<600;++x)
            if((x-300)*(x-300)+(y-300)*(y-300)<=282*282)
                QCOMPARE(themed.pixel(x,y),original.pixel(x,y));
        QImage custom=original; custom.setPixelColor(300,300,Qt::magenta);
        QCOMPARE(ControllerAppearance::mapSurface(custom,background),custom);
        RotatorDialog map; map.loadBand(3); map.show(); QCoreApplication::processEvents();
        auto *divider=map.findChild<QFrame*>("mapControlsDivider"); QVERIFY(divider);
        QVERIFY(qGray(map.labelMapNameAnt1->palette().color(QPalette::WindowText).rgb())<128);
        const auto rect=[&map](QWidget *widget) { return QRect(widget->mapTo(&map,QPoint()),widget->size()); };
        const auto bottom=rect(map.pushButtonSTOP).bottom();
        const auto top=rect(map.pushButtonAnt1).top();
        map.setRotatorStatusText(0,1u<<FLAG_ROTATOR_ROTATION_CCW);
        map.setRotatorAngle(0,359); QCoreApplication::processEvents();
        QVERIFY(map.labelAnt1Status->fontMetrics().horizontalAdvance(map.labelAnt1Status->text())<=map.labelAnt1Status->contentsRect().width());
        for(int band:{3,0,3}) {
            map.loadBand(band); QCoreApplication::processEvents();
            QCOMPARE(map.size(),QSize(800,600));
            for(auto *button:{map.pushButtonReconnect,map.pushButtonRotateCCW,map.pushButtonRotateCW})
                QCOMPARE(rect(button).bottom(),bottom);
            for(auto *button:{map.pushButtonRotateQuit,map.pushButtonRX}) QCOMPARE(rect(button).top(),top);
            const int gap=rect(map.pushButtonPreset3).left()-divider->geometry().right()-1;
            QVERIFY(gap>0);
            for(auto *button:{map.pushButtonRX,map.pushButtonRotateCW})
                QCOMPARE(divider->x()-rect(button).right()-1,gap);
        }
    }
    void interpolationTimingAndWrap() {
        HeadingAnimation h;
        h.sample(359, 0, true); QCOMPARE(h.value(0), 359.0); QVERIFY(!h.active(0));
        h.sample(1, 1000, true);
        QCOMPARE(h.value(1000), 359.0); QCOMPARE(h.value(1500), 360.0);
        h.sample(1, 1600, true); // A duplicate must not restart or extend the movement.
        QCOMPARE(h.value(2000), 361.0); QVERIFY(!h.active(2000));
        QCOMPARE(h.value(10000), 361.0); // No extrapolation on loss of telemetry.
        h.reset(); h.sample(1, 0, true); h.sample(359, 1000, true);
        QCOMPARE(h.value(1500), 0.0); QCOMPARE(h.value(2000), -1.0);
        h.reset(); h.sample(359, 0, true); h.sample(361, 1000, true);
        QCOMPARE(h.value(1500), 360.0);
        const double before = h.value(1700);
        h.sample(363, 1700, true); QCOMPARE(h.value(1700), before); // Retarget without a jump.
        h.sample(364, 1800, false); QCOMPARE(h.value(1800), 364.0); QVERIFY(!h.active(1800));
        h.sample(410, 6000, true); QCOMPARE(h.value(6000), 410.0); QVERIFY(!h.active(6000));
    }
    void smoothMapAndImmediateReadout() {
        RotatorDialog map; map.loadBand(3); map.show(); QTest::qWait(30);
        auto *timer = map.findChild<QTimer*>("rotatorAnimationTimer"); QVERIFY(timer);
        map.setRotatorStatusText(0, 1u<<FLAG_ROTATOR_ROTATION_CW);
        map.setRotatorAngle(0, 90); QCoreApplication::processEvents();
        const QPoint initial = map.labelMapNameAnt1->pos();
        QTest::qWait(300);
        map.setRotatorAngle(0, 110);
        QCOMPARE(map.labelAnt1Dir->text(), QStringLiteral("110\u00b0")); QVERIFY(timer->isActive());
        QTest::qWait(100); QVERIFY(map.labelMapNameAnt1->pos() != initial);
        const QPoint intermediate = map.labelMapNameAnt1->pos();
        QTRY_VERIFY(!timer->isActive());
        QCoreApplication::processEvents(); QVERIFY(map.labelMapNameAnt1->pos() != intermediate);
        map.setRotatorStatusText(0, 0); map.setRotatorAngle(0, 115);
        QVERIFY(!timer->isActive()); QCOMPARE(map.labelAnt1Status->text(), QStringLiteral("Stopped"));
        map.setupLayout(); QCOMPARE(map.labelAnt1Dir->text(), QStringLiteral("115\u00b0"));
        QCOMPARE(map.size(), QSize(800,600));
        map.setRotatorFlag(2, 1u<<FLAG_ROTATOR_ROTATION_CCW);
        QCOMPARE(map.labelAnt3Status->text(), QStringLiteral("Turning CCW"));
        map.setRotatorStatusText(0, 1u<<FLAG_ROTATOR_ROTATION_CW);
        map.setRotatorAngle(0, 120); QVERIFY(timer->isActive());
        map.hide(); QVERIFY(!timer->isActive());
        map.show(); map.loadBand(0); QVERIFY(!timer->isActive());
        QVERIFY(map.labelAnt1Dir->text().isEmpty()); QVERIFY(!map.pushButtonSTOP->isEnabled());
    }
    void northCrossingRXAndInvalidClicks() {
        RotatorDialog map; map.loadBand(3); map.show();
        QSignalSpy selected(&map, &RotatorDialog::signalSelectRXAntenna);
        QTest::mouseClick(map.pushButtonRX, Qt::LeftButton);
        map.setRXAntStatus(false);
        QVERIFY(map.pushButtonRX->isChecked());
        QTest::mouseClick(&map, Qt::LeftButton, Qt::NoModifier, QPoint(300,100));
        QCOMPARE(selected.count(), 1); QCOMPARE(selected.takeFirst()[0].toInt(), 1);
        QTest::mouseClick(&map, Qt::LeftButton, Qt::NoModifier, QPoint(450,300));
        QCOMPARE(selected.count(), 1); QCOMPARE(selected.takeFirst()[0].toInt(), 2);
        for (const QPoint point : {QPoint(300,500), QPoint(300,300), QPoint(100,300), QPoint(5,5)})
            QTest::mouseClick(&map, Qt::LeftButton, Qt::NoModifier, point);
        QTest::mouseClick(&map, Qt::RightButton, Qt::NoModifier, QPoint(300,100));
        QCOMPARE(selected.count(), 0);
        map.updateRXAntenna(1); QCoreApplication::processEvents();
        QCOMPARE(map.labelMapNameRX->text(), QStringLiteral("North beverage"));
        QVERIFY(map.labelMapNameRX->isVisible());
        map.updateRXAntenna(255); QCoreApplication::processEvents(); QVERIFY(!map.labelMapNameRX->isVisible());
        map.updateRXAntenna(12); QCoreApplication::processEvents(); QVERIFY(!map.labelMapNameRX->isVisible());
    }
    void printedScaleAndMapGutterAcceptHeadings() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; client.connectToHost("127.0.0.1",server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        RotatorDialog map; map.setCOMMPtr(&client); map.loadBand(3); map.show();
        QCoreApplication::processEvents();
        QTest::mouseClick(map.pushButtonAnt1,Qt::LeftButton);
        auto *divider=map.findChild<QFrame*>("mapControlsDivider"); QVERIFY(divider);
        const int boundary=divider->mapTo(&map,QPoint()).x();
        const auto tap=[&](QPoint point) {
            auto *target=map.childAt(point);
            if(!target) target=&map;
            QTest::mouseClick(target,Qt::LeftButton,Qt::NoModifier,target->mapFrom(&map,point));
        };
        struct Tap { QPoint point; int angle; };
        const Tap scale[]={
            {QPoint(0,300),270}, {QPoint(3,352),260}, {QPoint(300,0),0},
            {QPoint(boundary-1,300),90}
        };
        for(const auto &item:scale) {
            tap(item.point);
            QVERIFY(client.transmitMsg()); QVERIFY(!client.transmitMsg());
            const auto payload=QByteArray(1,char(0))+char(item.angle>>8)+char(item.angle);
            const auto expected=command(REMOTE_COMMAND_ROTATOR_SET_HEADING,payload);
            QTRY_COMPARE(peer->bytesAvailable(),qint64(expected.size()));
            QCOMPARE(peer->readAll(),expected);
        }
        for(const QPoint point:{QPoint(boundary,300),QPoint(boundary+1,300),QPoint(300,300)}) {
            tap(point);
            QVERIFY(!client.transmitMsg());
        }
    }
    void loneRotatorRequiresExplicitSelection() {
        QSettings settings("rotator_settings.ini",QSettings::IniFormat);
        settings.beginGroup("40m"); settings.beginWriteArray("Ant",4);
        for(int i=0;i<4;i++) { settings.setArrayIndex(i); settings.setValue("Exist",i==0); }
        settings.endArray(); settings.endGroup(); settings.sync();
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; client.connectToHost("127.0.0.1",server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        RotatorDialog map; map.setCOMMPtr(&client); map.loadBand(3); map.show(); QCoreApplication::processEvents();
        QVERIFY(!map.pushButtonAnt1->isChecked());
        QTest::mouseClick(&map,Qt::LeftButton,Qt::NoModifier,QPoint(450,300)); QVERIFY(!client.transmitMsg());
        QTest::mouseClick(map.pushButtonAnt1,Qt::LeftButton);
        QTest::mouseClick(&map,Qt::LeftButton,Qt::NoModifier,QPoint(450,300)); QVERIFY(client.transmitMsg());
        const auto expected=command(REMOTE_COMMAND_ROTATOR_SET_HEADING,QByteArray::fromHex("00005a"));
        QTRY_COMPARE(peer->bytesAvailable(),qint64(expected.size())); QCOMPARE(peer->readAll(),expected);
        map.disableButtonAntSelection(); QVERIFY(!map.pushButtonAnt1->isChecked());
        QTest::mouseClick(&map,Qt::LeftButton,Qt::NoModifier,QPoint(150,300)); QVERIFY(!client.transmitMsg());
        map.pushButtonSTOPClicked(); QVERIFY(client.transmitMsg()); // Last rotated target still available.
        QTRY_COMPARE(peer->bytesAvailable(),qint64(stop(0).size())); QCOMPARE(peer->readAll(),stop(0));
        settings.beginGroup("40m"); settings.beginWriteArray("Ant",4); settings.setArrayIndex(0);
        settings.setValue("HasRotor",false); settings.setValue("VerticalArray",true);
        settings.setValue("VerticalArrayNrDirs",2); settings.endArray(); settings.endGroup(); settings.sync();
        map.loadBand(3); QVERIFY(map.pushButtonAnt1->isChecked());
        map.disableButtonAntSelection(); QVERIFY(map.pushButtonAnt1->isChecked());
        QCOMPARE(map.size(),QSize(800,600));
    }
    void sharedTargetColors() {
        QSettings settings("rotator_settings.ini", QSettings::IniFormat);
        settings.setValue("40m/Ant/4/HasRotor",true); settings.setValue("40m/Ant/4/VerticalArray",false);
        settings.sync();
        RotatorDialog map; map.loadBand(3); map.show();
        for(int i=0;i<4;i++) {
            map.setRotatorStatusText(i,1u<<FLAG_ROTATOR_ROTATION_CW);
            map.setRotatorAngle(i,45); map.setReportedTarget(i,i*90);
        }
        QCoreApplication::processEvents();
        const auto image=map.grab().toImage();
        const auto color=[&](int x,int y) {
            return image.pixelColor(qRound(x*image.devicePixelRatio()),qRound(y*image.devicePixelRatio()));
        };
        QCOMPARE(color(299,150),QColor(Qt::black));
        QCOMPARE(color(450,299),QColor(Qt::blue));
        QCOMPARE(color(299,450),QColor(Qt::darkGreen));
        QCOMPARE(color(150,299),QColor(Qt::darkRed));
        QVERIFY(!map.pushButtonSTOP->isEnabled());
        QCOMPARE(map.size(),QSize(800,600));
    }
    void targetMarkerSurvivesQueuedIdleReport() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; client.connectToHost("127.0.0.1", server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        RotatorDialog map; map.setCOMMPtr(&client); map.loadBand(3); map.show();
        map.setRotatorAngle(0,90); QCoreApplication::processEvents();
        const auto south = [&map] { return map.grab(QRect(292,430,16,50)).toImage(); };
        const QImage withoutTarget = south();
        map.setTargetDir(0,180);
        QVERIFY(south()!=withoutTarget); // Immediate feedback before the motor starts.
        map.setRotatorStatusText(0,0);
        map.setRotatorAngle(0,90); // The old stopped position was already in flight.
        map.setReportedTarget(0,-1);
        QVERIFY(south()!=withoutTarget);
        map.setRotatorStatusText(0,1u<<FLAG_ROTATOR_ROTATION_CW);
        map.setReportedTarget(0,270); QCOMPARE(map.getTargetDir(0),180); // Pre-command report.
        map.setReportedTarget(0,180);
        map.disableButtonAntSelection();
        QVERIFY(south()!=withoutTarget); // Still visible after button selection expires.
        map.setRotatorStatusText(0,0);
        QCOMPARE(south(),withoutTarget); // End of an observed turn clears it.
        map.setTargetDir(0,180);
        QVERIFY(south()!=withoutTarget);
        map.pushButtonSTOPClicked();
        QCOMPARE(south(),withoutTarget); // STOP also cancels a not-yet-started target.
        map.setTargetDir(0,180);
        map.pushButtonAnt1Clicked(); map.pushButtonRotateCWPressed();
        QCOMPARE(south(),withoutTarget); // Manual rotation has no target heading.
        map.pushButtonRotateCWReleased();
        map.setTargetDir(0,180); map.loadBand(3); map.setRotatorAngle(0,90);
        QCOMPARE(south(),withoutTarget); // Targets never survive a band/connection reset.
        QCOMPARE(map.size(),QSize(800,600));
    }
    void stopRemembersRotationAndLatchesManualTarget() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; client.connectToHost("127.0.0.1", server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        RotatorDialog map; map.setCOMMPtr(&client); map.loadBand(3); map.show(); QTest::qWait(30);
        const auto expect = [&](const QByteArray &expected) {
            while (client.transmitMsg()) {}
            QTRY_COMPARE(peer->bytesAvailable(), qint64(expected.size()));
            QCOMPARE(peer->readAll(), expected);
        };
        QVERIFY(!map.pushButtonSTOP->isEnabled()); map.pushButtonSTOPClicked(); QVERIFY(!client.transmitMsg());
        QTest::mouseClick(map.pushButtonAnt1, Qt::LeftButton);
        QTest::mouseClick(map.pushButtonPreset1, Qt::LeftButton);
        expect(command(REMOTE_COMMAND_ROTATOR_SET_HEADING, QByteArray::fromHex("00005a")));
        map.disableButtonAntSelection(); QVERIFY(!map.pushButtonAnt1->isChecked());
        map.setRotatorStatusText(1,1u<<FLAG_ROTATOR_ROTATION_CCW);
        map.setReportedTarget(1,235); // Observing another tower must not change the local STOP destination.
        QVERIFY(map.pushButtonSTOP->isEnabled()); QTest::mouseClick(map.pushButtonSTOP, Qt::LeftButton); expect(stop(0));
        QTest::mouseClick(map.pushButtonAnt2, Qt::LeftButton);
        QTest::mouseClick(map.pushButtonSTOP, Qt::LeftButton); expect(stop(1)); // Selected antenna wins.
        map.disableButtonAntSelection();
        QTest::mouseClick(map.pushButtonSTOP, Qt::LeftButton); expect(stop(0)); // Selection alone is not rotation.
        QTest::mouseClick(map.pushButtonAnt1, Qt::LeftButton);
        QTest::mousePress(map.pushButtonRotateCW, Qt::LeftButton);
        map.pushButtonAnt2Clicked();
        QTest::mouseRelease(map.pushButtonRotateCW, Qt::LeftButton);
        expect(command(REMOTE_COMMAND_ROTATOR_TURN_CW, QByteArray(1, char(0)))+stop(0));
        QVERIFY(map.pushButtonRotateCW->isEnabled()); // Repeated manual turns need no reselect.
        QTest::mousePress(map.pushButtonRotateCCW, Qt::LeftButton);
        map.disableButtonAntSelection();
        QVERIFY(map.pushButtonRotateCCW->isEnabled());
        QTest::mouseRelease(map.pushButtonRotateCCW, Qt::LeftButton);
        expect(command(REMOTE_COMMAND_ROTATOR_TURN_CCW, QByteArray(1, char(1)))+stop(1));
        QTest::mouseClick(map.pushButtonRX, Qt::LeftButton);
        QTest::mouseClick(map.pushButtonSTOP, Qt::LeftButton); expect(stop(1));
        map.pushButtonAnt1Clicked(); QTest::mousePress(map.pushButtonRotateCW, Qt::LeftButton);
        map.hide(); expect(command(REMOTE_COMMAND_ROTATOR_TURN_CW, QByteArray(1, char(0)))+stop(0));
        map.loadBand(0); map.pushButtonRotateCWReleased(); map.pushButtonSTOPClicked();
        QVERIFY(!map.pushButtonSTOP->isEnabled()); QVERIFY(!client.transmitMsg());
    }
    void arrayBearingsAndInvalidCommands() {
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost));
        TCPClass client; client.connectToHost("127.0.0.1", server.serverPort());
        QTRY_VERIFY(client.isConnected()); QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        RotatorDialog map; map.setCOMMPtr(&client); map.loadBand(3); map.show();
        map.setTargetDir(3, 5); QVERIFY(client.transmitMsg());
        const auto expected = command(REMOTE_COMMAND_SET_ARRAY_DIR, QByteArray::fromHex("0300"));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(expected.size())); QCOMPARE(peer->readAll(), expected);
        map.setRotatorAngle(3, 1); QCoreApplication::processEvents();
        QCOMPARE(map.labelAnt4Dir->text(), QStringLiteral("South"));
        QVERIFY(map.labelMapNameAnt4->y() > 450);
        map.setRotatorAngle(3, 2); QCOMPARE(map.labelAnt4Dir->text(), QStringLiteral("South"));
        QVERIFY(!map.findChild<QTimer*>("rotatorAnimationTimer")->isActive());
        map.setTargetDir(-1, 0); map.setTargetDir(4, 0); map.setTargetDir(0, -1); map.setTargetDir(0, 65536);
        map.setRotatorAngle(255, 0); map.setRotatorFlag(255, 0); map.setAntName(255, "invalid");
        QCOMPARE(map.getTargetDir(255), 0); QVERIFY(!client.transmitMsg());
        map.loadBand(0); map.setTargetDir(0, 90); QVERIFY(!client.transmitMsg());
    }
};
QTEST_MAIN(RotatorTest)
#include "rotator_test.moc"
