#include "appearance.h"
#include "../../../uC/band_plan.h"
#include "rotatordialog.h"
#include <cmath>
#include <QHideEvent>
#include <QShowEvent>
#include <QResizeEvent>
#include <QtMath>
#include <QtDebug>
#include <QGraphicsDropShadowEffect>
#include <QDir>
#include <QFileInfo>

#include "mainwindowimpl.h"

namespace {
// Give a command time to reach the next one-second rotator report. A
// matching echo confirms it immediately, even before the grace period ends.
constexpr int localTargetGraceMs = 2000;
int bearing(int angle) { return ((angle % 360) + 360) % 360; }
bool turning(unsigned char flags) {
    return flags & ((1u<<FLAG_ROTATOR_ROTATION_CW) | (1u<<FLAG_ROTATOR_ROTATION_CCW));
}
}


void RotatorDialog::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.drawImage(0, 0, image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double width = sizeWidth * 0.94, height = sizeHeight * 0.94;
    const QRectF rectangle((sizeWidth-width)/2, (sizeHeight-height)/2, width-2, height-2);
    QPen centre(Qt::red, 5, Qt::SolidLine, Qt::RoundCap);
    painter.setPen(centre);
    painter.drawPoint(QPoint(sizeWidth/2-2, sizeHeight/2-2));
    const auto positionLabel = [this](QLabel *label, double heading) {
        const double radians = qDegreesToRadians(heading);
        label->move(qRound(sizeWidth/2.0-label->width()/2.0 + lengthMapLabel*qSin(radians)),
                    qRound(sizeHeight/2.0-label->height()/2.0 - lengthMapLabel*qCos(radians)));
    };
    const auto wedge = [&painter, &rectangle](double heading, double width) {
        painter.drawPie(rectangle, qRound((90-heading-width/2)*16), qRound(width*16));
    };
    const bool showRX = currRXAntenna >= 1 && currRXAntenna <= 12 &&
                       rxAntStartDir[currRXAntenna-1] >= 0 && rxAntStopDir[currRXAntenna-1] >= 0;
    labelMapNameRX->setVisible(showRX);
    if (showRX) {
        labelMapNameRX->setText(rxAntName[currRXAntenna-1]);
        labelMapNameRX->adjustSize();
        const int angle = rxAntennaCalcAngle(currRXAntenna);
        positionLabel(labelMapNameRX, angle);
        painter.setPen(Qt::CURRENT_RX_ANT_COLOR);
        painter.setBrush(QBrush(Qt::CURRENT_RX_ANT_COLOR, Qt::DiagCrossPattern));
        wedge(angle, 5); // Beverages deliberately use a thin, constant-width marker.
    }
    QLabel *labels[] = {labelMapNameAnt1, labelMapNameAnt2, labelMapNameAnt3, labelMapNameAnt4};
    const Qt::GlobalColor colors[] = {Qt::CURRENT_DIR_BEAMWIDTH_A1_COLOR, Qt::CURRENT_DIR_BEAMWIDTH_A2_COLOR,
                                      Qt::CURRENT_DIR_BEAMWIDTH_A3_COLOR, Qt::CURRENT_DIR_BEAMWIDTH_A4_COLOR};
    const qint64 now = animationClock.elapsed();
    for (int i=0; i<4; ++i) {
        if (!antExist[i] || antBeamWidth[i] <= 0) continue;
        const double angle = antVerticalArray[i] ? verticalArrayDirAngle[i][currAzimuthAngle[i]]
                                                : headings[i].value(now);
        positionLabel(labels[i], angle);
        painter.setPen(colors[i]);
        painter.setBrush(QBrush(colors[i], Qt::FDiagPattern));
        wedge(angle, antBeamWidth[i]);
        if (antBiDirectional[i]) wedge(angle+180, antBeamWidth[i]);
    }
    // Keep targets above every antenna beam, including overlapping antennas.
    for (int i=0; i<4; ++i) {
        if (canRotate(i) && antBeamWidth[i] > 0 && targets[i].angle >= 0) {
            const double radians = qDegreesToRadians(double(bearing(targets[i].angle)));
            const QPointF radius(rectangle.width()/2*qSin(radians), -rectangle.height()/2*qCos(radians));
            painter.setPen(QPen(colors[i], 3, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(rectangle.center(), rectangle.center()+radius);
        }
    }
}

void RotatorDialog::updateAnimation() {
    bool active = false;
    const qint64 now = animationClock.elapsed();
    for (const auto &heading : headings) active |= heading.active(now);
    if (active && isVisible()) {
        if (!animationTimer->isActive()) animationTimer->start();
    } else {
        animationTimer->stop();
    }
    update(); // Coalesce reports and animation frames, instead of synchronous repaints.
}

void RotatorDialog::hideEvent(QHideEvent *event) {
    cancelCloseHold();
    stopManualRotation();
    for (auto &heading : headings) heading.finish();
    animationTimer->stop();
    QDialog::hideEvent(event);
}

void RotatorDialog::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    alignControls();
}

void RotatorDialog::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    alignControls();
}

void RotatorDialog::alignControls() {
    if (!controlsDivider) return;
    frameRight->layout()->invalidate();
    frameRight->layout()->activate();
    const auto inMap = [this](QWidget *widget) { return QRect(widget->mapTo(this,QPoint()),widget->size()); };
    // Use the column's margins so alignment is stable even when no band/antenna is selected.
    const QRect content = frameRight->contentsRect().marginsRemoved(frameRight->layout()->contentsMargins());
    const QRect column(frameRight->mapTo(this,content.topLeft()),content.size());
    const int dividerX = inMap(frameRight).left()-1;
    controlsDivider->setGeometry(dividerX,column.top()+1,1,qMax(0,column.height()-2));
    controlsDivider->raise();
    const int gap = column.left()-dividerX-1;
    const int right = dividerX-gap-1;
    const int rxOffsetX = right-inMap(pushButtonRX).right();
    const int rxOffsetY = column.top()-inMap(pushButtonRX).top();
    pushButtonRX->move(pushButtonRX->pos()+QPoint(rxOffsetX,rxOffsetY));
    labelLEDRXMode->move(labelLEDRXMode->pos()+QPoint(rxOffsetX,rxOffsetY));
    pushButtonRotateQuit->move(pushButtonRotateQuit->x(),
        pushButtonRotateQuit->y()+column.top()-inMap(pushButtonRotateQuit).top());
    auto *row = pushButtonReconnect->parentWidget();
    const int rowWidth = right-inMap(row).left()+row->layout()->contentsMargins().right()+1;
    row->resize(rowWidth,row->height());
    row->layout()->invalidate(); row->layout()->activate();
    row->move(row->x(),row->y()+column.bottom()-inMap(pushButtonReconnect).bottom());
}

bool RotatorDialog::event(QEvent *event) {
    if (event->type() == QEvent::WindowDeactivate) { stopManualRotation(); cancelCloseHold(); }
    return QDialog::event(event);
}

void RotatorDialog::cancelCloseHold() {
    closeHoldTimer.stop(); closeClickSuppressed=true;
    if(pushButtonRotateQuit) pushButtonRotateQuit->setDown(false);
}

bool RotatorDialog::eventFilter(QObject *watched,QEvent *event) {
    if(watched==pushButtonRotateQuit && (event->type()==QEvent::Leave || event->type()==QEvent::Hide ||
        (event->type()==QEvent::EnabledChange && !pushButtonRotateQuit->isEnabled()))) cancelCloseHold();
    return QDialog::eventFilter(watched,event);
}

void RotatorDialog::setRotatorStatusText(unsigned char index, unsigned char status) {
    if (index >= 4) return;
    rotatorStatus[index] = status;
    QLabel *labels[] = {labelAnt1Status, labelAnt2Status, labelAnt3Status, labelAnt4Status};
    QString text;
    if (antFixed[index]) text = tr("Fixed");
    else if (canRotate(index)) {
        if (status & (1u<<FLAG_ROTATOR_ROTATION_CCW)) text = tr("Turning CCW");
        else if (status & (1u<<FLAG_ROTATOR_ROTATION_CW)) text = tr("Turning CW");
        else text = tr("Stopped");
    }
    labels[index]->setText(text);
    if (turning(status)) {
        if (targets[index].angle >= 0) targets[index].motionSeen = true;
    } else {
        headings[index].finish();
        // A queued idle report can arrive before a new command starts moving.
        // Retire its target only after movement has actually been reported.
        if (targets[index].motionSeen) targets[index] = {};
    }
    updateAnimation();
}

void RotatorDialog::mousePressEvent(QMouseEvent *event) {
    // Include the degree scale and the gutter up to the control divider.
    // On smaller maps the separate row below the map remains a control area.
    const QRect mapArea(0, 0, qMin(width(), controlsDivider->x()), qMin(height(), sizeHeight));
    if (event->button() != Qt::LeftButton || !mapArea.contains(event->pos())) {
        QDialog::mousePressEvent(event);
        return;
    }
    // A disabled overlay button can let its mouse press propagate to us.
    for (auto *widget = childAt(event->pos()); widget; widget = widget->parentWidget()) {
        if (qobject_cast<QAbstractButton *>(widget) || widget == labelLEDRXMode)
            return;
        if (widget == this) break;
    }
    const double dx = event->pos().x()-sizeWidth/2.0;
    const double dy = sizeHeight/2.0-event->pos().y();
    if (dx*dx + dy*dy < 16) return; // A centre click has no useful bearing.
    const int angle = bearing(qRound(qRadiansToDegrees(std::atan2(dx, dy))));
    if (pushButtonRX->isChecked()) selectRXAnt(convRXAnt(angle));
    else if (currAntIndex != -1) setTargetDir(currAntIndex, angle);
}

void RotatorDialog::updateRXAntenna(int index) {
    currRXAntenna = index >= 1 && index <= 12 ? index : 0;
    if (!currRXAntenna) labelMapNameRX->hide();
    update();
}

int RotatorDialog::rxAntennaCalcAngle(int index) {
    if (index < 1 || index > 12) return 0;
    const int start = rxAntStartDir[index-1], stop = rxAntStopDir[index-1];
    return bearing(start + bearing(stop-start)/2);
}

void RotatorDialog::selectRXAnt(int index) {
  // Direct selection already enables RX in the panel. A preceding toggle can
  // turn it off when the displayed status has not caught up with a prior click.
  if (index >= 1 && index <= 12) emit signalSelectRXAntenna(index);
}

int RotatorDialog::convRXAnt(int heading) {
    heading = bearing(heading);
    for (int i=0; i<12; ++i) {
        const int start = rxAntStartDir[i], stop = rxAntStopDir[i];
        if (start < 0 || stop < 0) continue;
        // Include north for a wrapped range, and handle an exact single bearing.
        if (start <= stop ? heading >= start && heading <= stop
                          : heading >= start || heading <= stop) return i+1;
    }
    return 0;
}

void RotatorDialog::setTargetDir(int antIndex, int targetAngle) {
    if (antIndex < 0 || antIndex >= 4 || !antExist[antIndex] || targetAngle < 0 ||
        targetAngle > 65535 || !TCPComm || !TCPComm->canSendActions()) return;
    if (canRotate(antIndex)) {
        stopManualRotation();
        QByteArray payload;
        payload.append(char(antIndex));
        payload.append(char(targetAngle >> 8)); payload.append(char(targetAngle));
        TCPComm->addTXMessage(REMOTE_COMMAND_ROTATOR_SET_HEADING, payload.size(), payload);
        targets[antIndex] = {targetAngle, false, animationClock.elapsed()+localTargetGraceMs};
        lastRotatedAntIndex = antIndex;
        setStatusPresetButtons();
    } else if (antVerticalArray[antIndex]) {
        for (int i=0; i<verticalArrayNrDirs[antIndex]; ++i) {
            const double distance = qAbs(std::remainder(double(verticalArrayDirAngle[antIndex][i])-targetAngle, 360.0));
            if (distance <= antBeamWidth[antIndex]/2.0) {
                QByteArray payload; payload.append(char(antIndex)); payload.append(char(i));
                TCPComm->addTXMessage(REMOTE_COMMAND_SET_ARRAY_DIR, payload.size(), payload);
                break;
            }
        }
    }
    update();
}

void RotatorDialog::clearTargets() {
    for (auto &target : targets) target = {};
    update();
}

void RotatorDialog::setReportedTarget(int index, int angle) {
    // Passive telemetry must never select an antenna, send a command, or
    // change the remembered destination of the operator's STOP button.
    if (!canRotate(index) || antBeamWidth[index] <= 0) return;
    auto &target = targets[index];
    if (angle < 0 || angle >= 360 || !turning(rotatorStatus[index]) || manualAntIndex == index)
        angle = -1;
    const int displayed = target.angle < 0 ? -1 : bearing(target.angle);
    if (target.localUntil > animationClock.elapsed() && displayed != angle) return;
    target = {angle, angle >= 0, 0};
    if (displayed != angle) update();
}

int RotatorDialog::getTargetDir(unsigned char antIndex) {
    return antIndex < 4 ? targets[antIndex].angle : 0;
}

void RotatorDialog::setRotatorFlag(unsigned char antIndex, unsigned char flags) {
    setRotatorStatusText(antIndex, flags);
}

void RotatorDialog::setAntName(int antIndex, QString name) {
    if (antIndex >= 0 && antIndex < 4) antName[antIndex] = name;
}

bool RotatorDialog::canRotate(int index) const {
    return index >= 0 && index < 4 && antExist[index] && antHasRotor[index] &&
           !antVerticalArray[index] && !antFixed[index];
}

int RotatorDialog::stopAntenna() const {
    if (manualAntIndex >= 0) return manualAntIndex;
    if (canRotate(currAntIndex)) return currAntIndex;
    return canRotate(lastRotatedAntIndex) ? lastRotatedAntIndex : -1;
}

void RotatorDialog::setStatusPresetButtons() {
    const bool enabled = canRotate(currAntIndex);
    for (auto *button : {pushButtonPreset1, pushButtonPreset2, pushButtonPreset3,
                         pushButtonPreset4, pushButtonPreset5}) button->setEnabled(enabled);
    // A held button must still receive its release after selection expires.
    pushButtonRotateCW->setEnabled(enabled || manualCommand == REMOTE_COMMAND_ROTATOR_TURN_CW);
    pushButtonRotateCCW->setEnabled(enabled || manualCommand == REMOTE_COMMAND_ROTATOR_TURN_CCW);
    const int stop = stopAntenna();
    pushButtonSTOP->setEnabled(stop >= 0);
    pushButtonSTOP->setToolTip(stop >= 0 ? tr("Stop %1").arg(antName[stop]) : QString());
}

void RotatorDialog::loadBand(int bandIndex) {
    // Antenna indices belong to a band. Never carry a remembered STOP or a
    // mouse release into another band's mapping (or a new connection).
    currAntIndex = lastAntIndex = lastRotatedAntIndex = manualAntIndex = -1;
    manualCommand = 0;
    pushButtonRotateCW->setDown(false); pushButtonRotateCCW->setDown(false);
    singleShotTimer->stop(); animationTimer->stop();
    if (bandIndex < 0 || bandIndex > BAND_MAX) bandIndex = 0;
    static const char *names[] = {"None", "160m", "80m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "60m", "6m"};
    bandName = names[bandIndex];
    antCount = 0;
    QSettings settings("rotator_settings.ini", QSettings::IniFormat);
    settings.beginGroup(bandName);
    const int count = qBound(0, settings.beginReadArray("Ant"), 4);
    for (int i=0; i<4; ++i) {
        headings[i].reset(); targets[i] = {};
        currAzimuthAngle[i] = rotatorStatus[i] = 0;
        const bool present = bandIndex && i < count;
        settings.setArrayIndex(i);
        antName[i] = present ? settings.value("Name").toString() : QString();
        antExist[i] = present && settings.value("Exist").toBool();
        antHasRotor[i] = present && settings.value("HasRotor").toBool();
        antVerticalArray[i] = present && settings.value("VerticalArray").toBool();
        antFixed[i] = present && settings.value("AntennaFixed").toBool();
        antBiDirectional[i] = present && settings.value("AntennaBiDirectional").toBool();
        antBeamWidth[i] = present ? qBound(0, settings.value("BeamWidth").toInt(), 360) : 0;
        antFixedAngle[i] = present ? bearing(settings.value("AntennaFixedAngle").toInt()) : 0;
        antRotatorIndex[i] = present ? settings.value("RotatorIndex").toInt() : 0;
        verticalArrayNrDirs[i] = antVerticalArray[i] ? qBound(0, settings.value("VerticalArrayNrDirs").toInt(), 4) : 0;
        for (int d=0; d<4; ++d) {
            verticalArrayDirAngle[i][d] = present ? bearing(settings.value(QString("VerticalArrayDir%1Angle").arg(d+1)).toInt()) : 0;
            verticalArrayDirName[i][d] = present ? settings.value(QString("VerticalArrayDir%1Name").arg(d+1)).toString() : QString();
        }
        if (antExist[i]) ++antCount;
    }
    settings.endArray(); settings.endGroup();
    settings.beginGroup("PresetButtons");
    QPushButton *presets[] = {pushButtonPreset1, pushButtonPreset2, pushButtonPreset3, pushButtonPreset4, pushButtonPreset5};
    for (int i=0; i<5; ++i) {
        presets[i]->setText(settings.value(QString("Preset%1Text").arg(i+1)).toString());
        presetButtonValue[i] = settings.value(QString("Preset%1Angle").arg(i+1)).toInt();
    }
    settings.endGroup();
    settings.beginGroup("RXAntennas");
    for (int i=0; i<12; ++i) {
        rxAntName[i] = settings.value(QString("RXAnt%1Name").arg(i+1)).toString();
        const int start = settings.value(QString("RXAnt%1StartDir").arg(i+1), -1).toInt();
        const int stop = settings.value(QString("RXAnt%1StopDir").arg(i+1), -1).toInt();
        rxAntStartDir[i] = start >= 0 && start <= 360 ? bearing(start) : -1;
        rxAntStopDir[i] = stop >= 0 && stop <= 360 ? bearing(stop) : -1;
    }
    settings.endGroup();
    pushButtonRX->setChecked(false);
    QPushButton *buttons[] = {pushButtonAnt1, pushButtonAnt2, pushButtonAnt3, pushButtonAnt4};
    QFrame *frames[] = {frameAnt1, frameAnt2, frameAnt3, frameAnt4};
    QLabel *titles[] = {labelAnt1Title, labelAnt2Title, labelAnt3Title, labelAnt4Title};
    QLabel *labels[] = {labelMapNameAnt1, labelMapNameAnt2, labelMapNameAnt3, labelMapNameAnt4};
    QLabel *directions[] = {labelAnt1Dir, labelAnt2Dir, labelAnt3Dir, labelAnt4Dir};
    QLabel *owners[] = {labelAnt1UsedBy, labelAnt2UsedBy, labelAnt3UsedBy, labelAnt4UsedBy};
    for (int i=0; i<4; ++i) {
        const bool selectable = antExist[i] && (canRotate(i) || antVerticalArray[i]);
        frames[i]->setVisible(antExist[i]); buttons[i]->setVisible(antExist[i]);
        buttons[i]->setEnabled(selectable); buttons[i]->setChecked(false);
        buttons[i]->setText(QString("#%1").arg(i+1));
        titles[i]->setText(antName[i]); labels[i]->setText(antName[i]); labels[i]->adjustSize();
        labels[i]->setVisible(antExist[i] && antBeamWidth[i] > 0);
        directions[i]->clear(); owners[i]->clear();
        setRotatorStatusText(i, 0);
        if (antFixed[i]) setRotatorAngle(i, antFixedAngle[i]);
        else if (antVerticalArray[i]) setRotatorAngle(i, 0);
        if (antCount == 1 && selectable && antVerticalArray[i]) {
            currAntIndex = lastAntIndex = i;
            buttons[i]->setChecked(true);
        }
    }
    if (!bandIndex) updateRXAntenna(0);
    setStatusPresetButtons();
    alignControls();
    update();
}

void RotatorDialog::setRotatorAngle(int index, unsigned int angle) {
    if (index < 0 || index >= 4 || !antExist[index]) return;
    QLabel *labels[] = {labelAnt1Dir, labelAnt2Dir, labelAnt3Dir, labelAnt4Dir};
    if (antVerticalArray[index]) {
        if (angle >= unsigned(verticalArrayNrDirs[index])) return;
        currAzimuthAngle[index] = angle;
        labels[index]->setText(verticalArrayDirName[index][angle]);
    } else {
        if (angle > 65535) return;
        if (antFixed[index]) angle = antFixedAngle[index];
        currAzimuthAngle[index] = angle;
        headings[index].sample(angle, animationClock.elapsed(),
                               canRotate(index) && turning(rotatorStatus[index]) && isVisible());
        labels[index]->setText(QString::number(angle) + "\u00b0");
    }
    updateAnimation();
}

void RotatorDialog::startManualRotation(unsigned char command) {
    if (!canRotate(currAntIndex) || !TCPComm || !TCPComm->canSendActions()) return;
    if (manualAntIndex >= 0) stopManualRotation();
    manualAntIndex = lastRotatedAntIndex = currAntIndex;
    manualCommand = command;
    targets[manualAntIndex] = {};
    update();
    TCPComm->addTXMessage(command, manualAntIndex);
    setStatusPresetButtons();
}

void RotatorDialog::stopManualRotation() {
    if (manualAntIndex < 0) return;
    const int index = manualAntIndex;
    manualAntIndex = -1; manualCommand = 0;
    targets[index] = {-1, false, animationClock.elapsed()+localTargetGraceMs};
    pushButtonRotateCW->setDown(false); pushButtonRotateCCW->setDown(false);
    if (TCPComm && TCPComm->isConnected()) TCPComm->addTXMessage(REMOTE_COMMAND_ROTATOR_STOP, index);
    setStatusPresetButtons();
}

void RotatorDialog::releaseManualRotation(unsigned char command) {
    if (manualCommand == command) stopManualRotation();
}

void RotatorDialog::pushButtonRotateCWPressed() { startManualRotation(REMOTE_COMMAND_ROTATOR_TURN_CW); }
void RotatorDialog::pushButtonRotateCCWPressed() { startManualRotation(REMOTE_COMMAND_ROTATOR_TURN_CCW); }
void RotatorDialog::pushButtonRotateCWReleased() { releaseManualRotation(REMOTE_COMMAND_ROTATOR_TURN_CW); }
void RotatorDialog::pushButtonRotateCCWReleased() { releaseManualRotation(REMOTE_COMMAND_ROTATOR_TURN_CCW); }

void RotatorDialog::disableButtonAntSelection() {
    if (currAntIndex >= 0 && antVerticalArray[currAntIndex]) return;
    currAntIndex = -1;
    for (auto *button : {pushButtonAnt1, pushButtonAnt2, pushButtonAnt3, pushButtonAnt4}) button->setChecked(false);
    setStatusPresetButtons();
}

void RotatorDialog::selectAntenna(int index) {
    if (index < 0 || index >= 4 || !antExist[index] || (!canRotate(index) && !antVerticalArray[index])) return;
    singleShotTimer->stop();
    pushButtonRX->setChecked(false);
    QPushButton *buttons[] = {pushButtonAnt1, pushButtonAnt2, pushButtonAnt3, pushButtonAnt4};
    for (int i=0; i<4; ++i) buttons[i]->setChecked(i == index);
    currAntIndex = lastAntIndex = index;
    singleShotTimer->start();
    setStatusPresetButtons();
}

void RotatorDialog::pushButtonAnt1Clicked() { selectAntenna(0); }
void RotatorDialog::pushButtonAnt2Clicked() { selectAntenna(1); }
void RotatorDialog::pushButtonAnt3Clicked() { selectAntenna(2); }
void RotatorDialog::pushButtonAnt4Clicked() { selectAntenna(3); }

void RotatorDialog::setCOMMPtr(TCPClass *ptr) {
	TCPComm = ptr;
}

void RotatorDialog::pushButtonPreset1Clicked() {
    if (currAntIndex != -1)
        setTargetDir(currAntIndex,presetButtonValue[0]);
}

void RotatorDialog::pushButtonPreset2Clicked() {
    if (currAntIndex != -1)
        setTargetDir(currAntIndex,presetButtonValue[1]);
}

void RotatorDialog::pushButtonPreset3Clicked() {
    if (currAntIndex != -1)
        setTargetDir(currAntIndex,presetButtonValue[2]);
}

void RotatorDialog::pushButtonPreset4Clicked() {
    if (currAntIndex != -1)
        setTargetDir(currAntIndex,presetButtonValue[3]);
}

void RotatorDialog::pushButtonPreset5Clicked() {
    if (currAntIndex != -1)
        setTargetDir(currAntIndex,presetButtonValue[4]);
}

void RotatorDialog::pushButtonSTOPClicked() {
    if (manualAntIndex >= 0) { stopManualRotation(); return; }
    const int index = stopAntenna();
    if (index >= 0 && TCPComm && TCPComm->isConnected()) {
        TCPComm->addTXMessage(REMOTE_COMMAND_ROTATOR_STOP, index);
        targets[index] = {-1, false, animationClock.elapsed()+localTargetGraceMs};
        update();
    }
}

void RotatorDialog::keyPressEvent(QKeyEvent *e) {
  if (e->type() == QEvent::KeyPress) {
    Qt::Key keyPressed = (Qt::Key)e->key();

    if(keyPressed == Qt::Key_Q) //Hide the window
      this->hide();
    else if (keyPressed == Qt::Key_S) //Set the position to the left upper corner of the monitor
      this->setGeometry(QRect(0,0,this->width(),this->height()));
  }
}

void RotatorDialog::setupLayout() {
  QSettings settings("rotator_settings.ini",QSettings::IniFormat,0);

  settings.beginGroup("MapSettings");

  if (settings.contains("ImagePath")) {
    imagePath = settings.value("ImagePath").toString();
    sizeWidth = qBound(300, settings.value("MapWidth", 600).toInt(), 2000);
    sizeHeight = qBound(400, settings.value("MapHeight", 600).toInt(), 2000);
  }
  else {
    imagePath = "maps/map2.png";
    sizeWidth = 600;
    sizeHeight = 600;

    settings.setValue("ImagePath",imagePath);
    settings.setValue("MapWidth",sizeWidth);
    settings.setValue("MapHeight",sizeHeight);
  }

  settings.endGroup();

  // Load once per layout change. Keep custom paths relative to the settings
  // directory, with bundled maps available even when launched elsewhere.
  QString resolvedImage = imagePath;
  if (QDir::isRelativePath(resolvedImage) && !QFileInfo::exists(resolvedImage))
    resolvedImage = QDir(QCoreApplication::applicationDirPath()).filePath(resolvedImage);
  image = QImage(resolvedImage).convertToFormat(QImage::Format_ARGB32_Premultiplied, Qt::ColorOnly);
  image = ControllerAppearance::mapSurface(image, palette().color(QPalette::Window));

  this->setMinimumWidth(sizeWidth+200);
  this->setMinimumHeight(sizeHeight);
  this->resize(sizeWidth+200,sizeHeight);

  imageLabel->setGeometry(0,0,sizeWidth,sizeHeight);
  pushButtonAnt1->setGeometry(sizeWidth+5,10,55,96);
  pushButtonAnt2->setGeometry(sizeWidth+5,110,55,96);
  pushButtonAnt3->setGeometry(sizeWidth+5,210,55,96);
  pushButtonAnt4->setGeometry(sizeWidth+5,310,55,96);
  frameAnt1->setGeometry(sizeWidth+65,10,130,96);
  frameAnt2->setGeometry(sizeWidth+65,110,130,96);
  frameAnt3->setGeometry(sizeWidth+65,210,130,96);
  frameAnt4->setGeometry(sizeWidth+65,310,130,96);
  pushButtonRotateCCW->setGeometry(sizeWidth-120,sizeHeight-60,55,55);
  pushButtonRotateCW->setGeometry(sizeWidth-60,sizeHeight-60,55,55);
  pushButtonReconnect->setGeometry(5,sizeHeight-60,121,55);
  pushButtonPreset1->setGeometry(sizeWidth+5,sizeHeight-185,90,55);
  pushButtonPreset2->setGeometry(sizeWidth+5,sizeHeight-120,90,55);
  pushButtonPreset3->setGeometry(sizeWidth+5,sizeHeight-55,90,55);
  pushButtonPreset4->setGeometry(sizeWidth+105,sizeHeight-185,90,55);
  pushButtonPreset5->setGeometry(sizeWidth+105,sizeHeight-120,90,55);
  pushButtonSTOP->setGeometry(sizeWidth+105,sizeHeight-55,90,55);

  for (auto *button : {pushButtonPreset1, pushButtonPreset2, pushButtonPreset3, pushButtonPreset4, pushButtonPreset5})
    button->setVisible(sizeWidth >= 600 && sizeHeight >= 600);
  if ((sizeWidth < 600) || (sizeHeight < 600)) {
    pushButtonPreset1->setVisible(false);
    pushButtonPreset2->setVisible(false);
    pushButtonPreset3->setVisible(false);
    pushButtonPreset4->setVisible(false);
    pushButtonPreset5->setVisible(false);

    this->setMinimumWidth(sizeWidth+200);
    this->setMinimumHeight(sizeHeight+70);
    this->resize(sizeWidth+200,sizeHeight+70);

    pushButtonRotateCCW->setGeometry(sizeWidth-120,sizeHeight-60+70,55,55);
    pushButtonRotateCW->setGeometry(sizeWidth-60,sizeHeight-60+70,55,55);
    pushButtonSTOP->setGeometry(sizeWidth+105,sizeHeight-55+70,90,55);
    pushButtonReconnect->setGeometry(5,sizeHeight-60+70,121,55);
  }

  alignControls();
  update();
}

RotatorDialog::RotatorDialog( QWidget * parent, Qt::WindowFlags f) : QDialog(parent, f) {
  setupUi(this);
  setStyleSheet({});
  frameLeft->setStyleSheet({});
  controlsDivider = new QFrame(this);
  controlsDivider->setObjectName("mapControlsDivider");
  controlsDivider->setAttribute(Qt::WA_TransparentForMouseEvents);

  imagePath = "maps/map2.png";
  sizeWidth = 600;
  sizeHeight = 600;

  animationClock.start();
  animationTimer = new QTimer(this);
  animationTimer->setObjectName("rotatorAnimationTimer");
  animationTimer->setInterval(33);
  connect(animationTimer, &QTimer::timeout, this, &RotatorDialog::updateAnimation);
  setupLayout();

  currAntIndex = -1;

  // Physical rotators always lose their selection after the timeout, including
  // a lone yagi. Only an array retains selection for subsequent map clicks.
  singleShotTimer = new QTimer(this);
  singleShotTimer->setSingleShot(true);
  singleShotTimer->setInterval(ANT_SEL_ROTATE_TIMEOUT);
  connect(singleShotTimer,SIGNAL(timeout()),this,SLOT(disableButtonAntSelection()));

  // The labels follow the beams. A tap belongs to the map even if a label
  // moves under the pointer between the press and the release.
  for (auto *label : {labelMapNameAnt1, labelMapNameAnt2, labelMapNameAnt3, labelMapNameAnt4, labelMapNameRX}) {
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->hide();
    auto *effect = new QGraphicsDropShadowEffect(label);
    effect->setColor(Qt::black);
    effect->setBlurRadius(20);
    effect->setOffset(3, 3);
    label->setGraphicsEffect(effect);
  }

  QPalette plt;
  plt.setColor(QPalette::WindowText, Qt::CURRENT_DIR_BEAMWIDTH_A1_COLOR);
  plt.setColor(QPalette::ButtonText, Qt::CURRENT_DIR_BEAMWIDTH_A1_COLOR);
  plt.setColor(QPalette::Button, Qt::lightGray);
  labelMapNameAnt1->setPalette(plt);
  labelAnt1Title->setPalette(plt);
  labelAnt1Dir->setPalette(plt);
  labelAnt1Status->setPalette(plt);
  pushButtonAnt1->setPalette(plt);
  labelAnt1UsedBy->setPalette(plt);

  plt.setColor(QPalette::WindowText, Qt::CURRENT_DIR_BEAMWIDTH_A2_COLOR);
  plt.setColor(QPalette::ButtonText, Qt::CURRENT_DIR_BEAMWIDTH_A2_COLOR);
  plt.setColor(QPalette::Button, Qt::lightGray);
  labelMapNameAnt2->setPalette(plt);
  labelAnt2Title->setPalette(plt);
  labelAnt2Dir->setPalette(plt);
  labelAnt2Status->setPalette(plt);
  labelAnt2UsedBy->setPalette(plt);
  pushButtonAnt2->setPalette(plt);

  plt.setColor(QPalette::WindowText, Qt::CURRENT_DIR_BEAMWIDTH_A3_COLOR);
  plt.setColor(QPalette::ButtonText, Qt::CURRENT_DIR_BEAMWIDTH_A3_COLOR);
  plt.setColor(QPalette::Button, Qt::lightGray);
  labelMapNameAnt3->setPalette(plt);
  labelAnt3Title->setPalette(plt);
  labelAnt3Dir->setPalette(plt);
  labelAnt3Status->setPalette(plt);
  pushButtonAnt3->setPalette(plt);
  labelAnt3UsedBy->setPalette(plt);

  plt.setColor(QPalette::WindowText, Qt::CURRENT_DIR_BEAMWIDTH_A4_COLOR);
  plt.setColor(QPalette::ButtonText, Qt::CURRENT_DIR_BEAMWIDTH_A4_COLOR);
  plt.setColor(QPalette::Button, Qt::lightGray);
  labelMapNameAnt4->setPalette(plt);
  labelAnt4Title->setPalette(plt);
  labelAnt4Dir->setPalette(plt);
  labelAnt4Status->setPalette(plt);
  pushButtonAnt4->setPalette(plt);
  labelAnt4UsedBy->setPalette(plt);

  plt.setColor(QPalette::WindowText, Qt::black);
  plt.setColor(QPalette::ButtonText, Qt::CURRENT_RX_ANT_COLOR);
  plt.setColor(QPalette::Button, Qt::CURRENT_RX_ANT_COLOR);
  labelMapNameRX->setPalette(plt);

  lengthMapLabel = 220;

/*  this->pushButtonAnt1->setStyleSheet("QPushButton {\nbackground-color:lightGray;\ncolor:"+QString(STRING_DIR_BEAMWIDTH_A1_COLOR)+";\n}");
  this->pushButtonAnt2->setStyleSheet("QPushButton {\nbackground-color:lightGray;\ncolor:"+QString(STRING_DIR_BEAMWIDTH_A2_COLOR)+";\n}");
  this->pushButtonAnt3->setStyleSheet("QPushButton {\nbackground-color:lightGray;\ncolor:"+QString(STRING_DIR_BEAMWIDTH_A3_COLOR)+";\n}");
  this->pushButtonAnt4->setStyleSheet("QPushButton {\nbackground-color:lightGray;\ncolor:"+QString(STRING_DIR_BEAMWIDTH_A4_COLOR)+";\n}");

  this->frameAnt1->setStyleSheet("QFrame {\nbackground-color:lightGray;\ncolor"+QString(STRING_DIR_BEAMWIDTH_A1_COLOR)+";\n}");
  this->frameAnt2->setStyleSheet("QFrame {\nbackground-color:lightGray;\ncolor"+QString(STRING_DIR_BEAMWIDTH_A2_COLOR)+";\n}");
  this->frameAnt3->setStyleSheet("QFrame {\nbackground-color:lightGray;\ncolor"+QString(STRING_DIR_BEAMWIDTH_A3_COLOR)+";\n}");
  this->frameAnt4->setStyleSheet("QFrame {\nbackground-color:lightGray;\ncolor"+QString(STRING_DIR_BEAMWIDTH_A4_COLOR)+";\n}");
*/

  connect(pushButtonAnt1, SIGNAL(clicked()), this, SLOT(pushButtonAnt1Clicked()));
  connect(pushButtonAnt2, SIGNAL(clicked()), this, SLOT(pushButtonAnt2Clicked()));
  connect(pushButtonAnt3, SIGNAL(clicked()), this, SLOT(pushButtonAnt3Clicked()));
  connect(pushButtonAnt4, SIGNAL(clicked()), this, SLOT(pushButtonAnt4Clicked()));

  connect(pushButtonPreset1, SIGNAL(clicked()), this, SLOT(pushButtonPreset1Clicked()));
  connect(pushButtonPreset2, SIGNAL(clicked()), this, SLOT(pushButtonPreset2Clicked()));
  connect(pushButtonPreset3, SIGNAL(clicked()), this, SLOT(pushButtonPreset3Clicked()));
  connect(pushButtonPreset4, SIGNAL(clicked()), this, SLOT(pushButtonPreset4Clicked()));
  connect(pushButtonPreset5, SIGNAL(clicked()), this, SLOT(pushButtonPreset5Clicked()));
  connect(pushButtonSTOP, SIGNAL(clicked()), this, SLOT(pushButtonSTOPClicked()));

  connect(pushButtonRotateCCW, SIGNAL(pressed()), this, SLOT(pushButtonRotateCCWPressed()));
  pushButtonRotateCCW->setProperty("windowDragBlocked",true);
  pushButtonRotateCW->setProperty("windowDragBlocked",true);
  pushButtonRotateQuit->setText(tr("Close"));
  pushButtonRotateQuit->setToolTip(tr("Close this window. Hold for 3 seconds to quit the Controller."));
  pushButtonRotateQuit->setAccessibleName(tr("Close rotator window"));
  pushButtonRotateQuit->setProperty("windowDragBlocked",true);
  imageLabel->parentWidget()->setProperty("windowNoMove",true);
  closeHoldTimer.setSingleShot(true); closeHoldTimer.setInterval(3000); closeHoldTimer.setTimerType(Qt::PreciseTimer);
  pushButtonRotateQuit->installEventFilter(this);
  connect(pushButtonRotateQuit,&QPushButton::pressed,this,[this] { closeClickSuppressed=false; closeHoldTimer.start(); });
  connect(pushButtonRotateQuit,&QPushButton::released,&closeHoldTimer,&QTimer::stop);
  connect(&closeHoldTimer,&QTimer::timeout,this,[this] {
      if(pushButtonRotateQuit->isDown() && isVisible() && !QApplication::activePopupWidget()) {
          closeClickSuppressed=true; emit quitRequested();
      }
  });
  connect(pushButtonRotateCW, SIGNAL(pressed()), this, SLOT(pushButtonRotateCWPressed()));
  connect(pushButtonRotateCCW, SIGNAL(released()), this, SLOT(pushButtonRotateCCWReleased()));
  connect(pushButtonRotateCW, SIGNAL(released()), this, SLOT(pushButtonRotateCWReleased()));

  connect(pushButtonReconnect, SIGNAL(clicked()), parent, SLOT(actionReconnect()));

  labelLEDRXMode->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

  pushButtonAnt1->setChecked(false);
  pushButtonAnt2->setChecked(false);
  pushButtonAnt3->setChecked(false);
  pushButtonAnt4->setChecked(false);



  loadBand(0);

  for (unsigned char i=0;i<4;i++)
    rotatorStatus[i] = 0;
}
//

void RotatorDialog::on_pushButtonRotateQuit_clicked()
{
    if(!closeClickSuppressed) close();
}

void RotatorDialog::setRXAntStatus(bool state) {
  if (state) {
    labelLEDRXMode->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
  }
  else {
    currRXAntenna = 0;
    labelMapNameRX->setVisible(false);
    labelLEDRXMode->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
    // The RX button selects what a map click edits. Hardware RX status must
    // not cancel that choice while the operator is about to select a beverage.
  }

  update();
}

void RotatorDialog::on_pushButtonRX_clicked(bool checked) {
    if (checked) {
        singleShotTimer->stop();
        currAntIndex = -1;
        for (auto *button : {pushButtonAnt1, pushButtonAnt2, pushButtonAnt3, pushButtonAnt4}) button->setChecked(false);
    } else {
        pushButtonRX->setChecked(false);
        if (lastAntIndex >= 0 && antVerticalArray[lastAntIndex]) selectAntenna(lastAntIndex);
    }
    setStatusPresetButtons();
}

void RotatorDialog::setAntennaUsedBy(qint8 antIndex, QString text) {
    switch (antIndex) {
      case 0:
        labelAnt1UsedBy->setText(text);
      break;
      case 1:
        labelAnt2UsedBy->setText(text);
        break;
      case 2:
        labelAnt3UsedBy->setText(text);
        break;
      case 3:
        labelAnt4UsedBy->setText(text);
        break;
      default:
        break;
    }
}
