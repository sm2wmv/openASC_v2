#include "appearance.h"
#include "windowcontrols.h"
#include "../../../uC/panel_protocol.h"
#include "nativeview.h"
#include <qmessagebox.h>
#include <qsettings.h>
#include <qfiledialog.h>
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <QSet>
#include <QStringList>

#include "mainwindowimpl.h"
#include "tcpclass.h"
#include "generic.h"
#include "terminaldialog.h"
#include "powermeterdialog.h"
#include "../../../uC/remote_commands.h"
#include "../../../uC/ext_events.h"
#include "../../../uC/front_panel/led_control.h"

//! Band changes are done manually
#define BAND_CHANGE_MODE_MANUAL		0
//! Band changes are done automatically
#define BAND_CHANGE_MODE_AUTO			1

#include "../../../uC/band_plan.h"
#define BAND_AUTO_INDEX (BAND_MAX+1)


QPalette antSelPal(QColor(Qt::darkGreen));
QPalette antNotSelPal(QColor(Qt::white));

QString MainWindowImpl::getBandName(int bandIndex) {
	QString bandName = "None";

	switch(bandIndex) {
		case 0: bandName="None";
			break;
		case 1: bandName = "160m";
			break;
		case 2: bandName = "80m";
			break;
		case 3: bandName = "40m";
			break;
		case 4: bandName = "30m";
			break;
		case 5: bandName = "20m";
			break;
		case 6: bandName = "17m";
			break;
		case 7: bandName = "15m";
			break;
		case 8: bandName = "12m";
			break;
		case 9: bandName = "10m"; break;
        case BAND_60M: bandName="60m"; break;
        case BAND_6M: bandName="6m"; break;
	}

	return(bandName);
}

void MainWindowImpl::WindowRotatorsTriggered() {
	if (rotatorWindow->isVisible())
		rotatorWindow->hide();
	else
		rotatorWindow->show();
}
  
void MainWindowImpl::pushButtonTX1Clicked() {
  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_TX_ANT1);
	}
}

void MainWindowImpl::pushButtonTX2Clicked() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_TX_ANT2);
	}
}

void MainWindowImpl::pushButtonTX3Clicked() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_TX_ANT3);
	}
}

void MainWindowImpl::pushButtonTX4Clicked() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_TX_ANT4);
	}
}

void MainWindowImpl::pushButtonRXAnt1Clicked() {
  if (pushButtonRXAnt[0]) pushButtonRXAnt[0]->setChecked(false);

	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT1);
	}
}

void MainWindowImpl::pushButtonRXAnt2Clicked() {
  if (pushButtonRXAnt[1]) pushButtonRXAnt[1]->setChecked(false);

	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT2);
  }
}

void MainWindowImpl::pushButtonRXAnt3Clicked() {
  if (pushButtonRXAnt[2]) pushButtonRXAnt[2]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT3);
  }
}

void MainWindowImpl::pushButtonRXAnt4Clicked() {
  if (pushButtonRXAnt[3]) pushButtonRXAnt[3]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT4);
  }
}

void MainWindowImpl::pushButtonRXAnt5Clicked() {
  if (pushButtonRXAnt[4]) pushButtonRXAnt[4]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT5);
	}
}

void MainWindowImpl::pushButtonRXAnt6Clicked() {
  if (pushButtonRXAnt[5]) pushButtonRXAnt[5]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT6);
	}
}

void MainWindowImpl::pushButtonRXAnt7Clicked() {
  if (pushButtonRXAnt[6]) pushButtonRXAnt[6]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT7);
	}
}

void MainWindowImpl::pushButtonRXAnt8Clicked() {
  if (pushButtonRXAnt[7]) pushButtonRXAnt[7]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT8);
	}
}

void MainWindowImpl::pushButtonRXAnt9Clicked() {
  if (pushButtonRXAnt[8]) pushButtonRXAnt[8]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT9);
	}
}

void MainWindowImpl::pushButtonRXAnt10Clicked() {
  if (pushButtonRXAnt[9]) pushButtonRXAnt[9]->setChecked(false);

  if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT10);
	}
}

void MainWindowImpl::pushButtonRXAnt11Clicked() {
  if (pushButtonRXAnt[10]) pushButtonRXAnt[10]->setChecked(false);

  if (TCPComm->isConnected()) {
      TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT11);
  }
}

void MainWindowImpl::pushButtonRXAnt12Clicked() {
  if (pushButtonRXAnt[11]) pushButtonRXAnt[11]->setChecked(false);

  if (TCPComm->isConnected()) {
      TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_SEL_RX_ANT12);
  }
}

void MainWindowImpl::pushButtonMenuClicked() { activityTimeoutCounter=0; boxMenu->openPage(); }

void MainWindowImpl::pushButtonMenuEnterClicked() {
	if (TCPComm->isConnected()) {
    TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_KNOB_BUTTON);
	}
}

void MainWindowImpl::pushButtonMenuLeftClicked() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_KNOB_ROTATE_CCW);
	}
}

void MainWindowImpl::pushButtonMenuRightClicked() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_KNOB_ROTATE_CW);
    }
}

void MainWindowImpl::actionSettingsEditTriggered() {
	settingsDialog->show();
}

void MainWindowImpl::actionDisconnectTriggered() {
  if(quitting) return;
  reconnectTimer.stop(); rebootDisconnectTimer.stop();
  timerPollStatus->stop();
  timerPollRXQueue->stop();
  timerActivity->stop();

  stopPowerMeter();

	labelLEDRemote->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

	TCPComm->stopConnection();

	actionConnect->setEnabled(true);
	actionDisconnect->setEnabled(false);

  timerConnectionTimeoutCounter = 0;

  resetGUI();
}

void MainWindowImpl::actionConnectTriggered() {
  if(quitting) return;
  reconnectTimer.stop(); rebootDisconnectTimer.stop();
  actionConnect->setEnabled(false);
  actionDisconnect->setEnabled(true); // Lookup/connection attempts can be cancelled too.
  TCPComm->connectToHost(settingsDialog->getNetworkIPAddress(),settingsDialog->getNetworkPort());

  timerPollRXQueue->setInterval(10);
  timerPollRXQueue->start();

  timerPollStatus->setInterval(10);
  timerPollStatus->start();

  if (settingsDialog->getActivityTimer()) {
    activityTimeoutCounter = 0;

    timerActivity->setInterval(1000);
    timerActivity->start();
  }

  if (currBand > 0 && currBand <= BAND_MAX)
    rotatorWindow->loadBand(currBand);

  stopPowerMeter();
}

void MainWindowImpl::stopPowerMeter() {
    powerStatusAge.invalidate(); powerContext.clear();
    powerAnalyzer->stop(); busClient->stopProcess(); powerMeterWindow->stopTimers();
    powerMeterWindow->setContext(tr("No band selected"),0);
}
void MainWindowImpl::updatePowerMeter() {
    if(quitting) return;
    const bool ready=TCPComm->isConnected() && powerStatusAge.isValid() && powerStatusAge.elapsed()<15000;
    const int band=ready && currBand>0 && currBand<=BAND_MAX ? currBand : 0;
    const int pickup=band && settingsDialog->getPowerMeterEnabled() ? settingsDialog->getPowerMeterPickupAddr(band-1) : 0;
    const auto source=settingsDialog->getPowerMeterSource();
    const int scale=band ? settingsDialog->getPowerMeterFullScale(band-1) : 0;
    const QString key=QString("%1/%2/%3/%4").arg(band).arg(pickup).arg(scale).arg(source);
    if(powerContext!=key) {
        powerContext=key; powerAnalyzer->stop(); busClient->stopProcess(); powerMeterWindow->stopTimers();
        powerMeterWindow->setTimers(settingsDialog->getPowerMeterTextUpdateRate(),settingsDialog->getPowerMeterBargraphsUpdateRate());
        powerMeterWindow->configure(settingsDialog->getPowerMeterPeakHold(),settingsDialog->getPowerMeterAveraging());
        powerMeterWindow->setContext(!settingsDialog->getPowerMeterEnabled() ? tr("Power meter disabled") :
            !band ? tr("No band selected") : !pickup ? tr("%1 · No pickup configured").arg(getBandName(band)) : getBandName(band),pickup,scale);
        legacyAttempt.invalidate();
        if(pickup) powerMeterWindow->startTimers();
    }
    if(!pickup) return;
    if(source==SettingsDialog::AnalyzerSource) {
        powerAnalyzer->start(settingsDialog->getPowerMeterAnalyzerUrl(),pickup,scale);
        powerMeterWindow->setSourceStatus(powerAnalyzer->status());
    } else if(!busClient->isConnected() && !busClient->isConnecting() && (!legacyAttempt.isValid() || legacyAttempt.elapsed()>=5000)) {
        legacyAttempt.start();
        busClient->initClient(14,settingsDialog->getPowerMeterNetworkIPAddress(),settingsDialog->getPowerMeterNetworkPort());
    }
}

void MainWindowImpl::comboBoxBandIndexChanged(int index) {
    if (!TCPComm->isConnected()) return;
    rotatorWindow->stopManualRotation();
    if (index >= 0 && index <= BAND_MAX)
        TCPComm->addTXMessage(REMOTE_COMMAND_SET_NEW_BAND, static_cast<unsigned char>(index));
    else if (index == BAND_AUTO_INDEX)
        TCPComm->addTXMessage(REMOTE_COMMAND_SET_BAND_MODE, BAND_CHANGE_MODE_AUTO);
}

void MainWindowImpl::timerPollStatusUpdate(void) {
    if (TCPComm->isConnecting()) return;
    if (!TCPComm->isConnected()) {
        // A requested box reboot is expected to close TCP before its delayed
        // reconnect. Only an explicit user disconnect cancels that operation.
        if(!rebootDisconnectTimer.isActive()) actionDisconnectTriggered();
        return;
    }
    TCPComm->receiveMsg();
    TCPComm->transmitMsg();
}

void MainWindowImpl::pushButtonRXAntEnableClicked() {
	if (TCPComm->isConnected()) {  
    TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_RX_ANT_MODE);

    if (currStatus & (1<<LED_STATUS_RXANT))

    rotatorWindow->updateRXAntenna(currRXAntenna);
	}
}

void MainWindowImpl::pushButtonSubClicked() {
    if(boxClient->hasSubmenu()) { activityTimeoutCounter=0; boxMenu->openPage(1); }
}

void MainWindowImpl::actionTerminalTriggered() {
	terminalWindow->show();
}

void MainWindowImpl::setLEDStatus(unsigned int led_status, unsigned char led_ptt_status) {
  if (led_ptt_status == LED_PTT_STATUS_OK) {
		labelLEDPTT->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Neutral, false));
	}
	else if (led_ptt_status == LED_PTT_STATUS_INHIBIT) {
		labelLEDPTT->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, true));
	}
	else if (led_ptt_status == LED_PTT_STATUS_ACTIVE) {
		labelLEDPTT->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	}

	if (led_status & (1<<LED_STATUS_ERROR))
		labelLEDError->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, true));
	else
		labelLEDError->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));

	if (led_status & (1<<LED_STATUS_TX_ANT1))
		labelLEDTX1->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDTX1->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

	if (led_status & (1<<LED_STATUS_TX_ANT2))
		labelLEDTX2->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDTX2->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

	if (led_status & (1<<LED_STATUS_TX_ANT3))
		labelLEDTX3->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDTX3->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

	if (led_status & (1<<LED_STATUS_TX_ANT4))
		labelLEDTX4->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDTX4->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

	if (led_status & (1<<LED_STATUS_RX_ANT1))
		labelLEDRX1->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, true));
	else
		labelLEDRX1->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));

	if (led_status & (1<<LED_STATUS_RX_ANT2))
		labelLEDRX2->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, true));
	else
		labelLEDRX2->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));

	if (led_status & (1<<LED_STATUS_RX_ANT3))
		labelLEDRX3->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, true));
	else
		labelLEDRX3->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));

	if (led_status & (1<<LED_STATUS_RX_ANT4))
		labelLEDRX4->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, true));
	else
		labelLEDRX4->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));

	if (led_status & (1<<LED_STATUS_AUX))
		labelLEDAUX->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Yellow, true));
	else
		labelLEDAUX->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Yellow, false));

	if (led_status & (1<<LED_STATUS_ROTATING))
		labelLEDRotating->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Yellow, true));
	else
		labelLEDRotating->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Yellow, false));

	if (led_status & (1<<LED_STATUS_ROTATE))
		labelLEDRotate->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDRotate->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

	if (led_status & (1<<LED_STATUS_TXRX))
		labelLEDTXRX->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDTXRX->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

  if (led_status & (1<<LED_STATUS_RXANT)) {
		labelLEDRXMode->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));

    if ((led_status & (1<<LED_STATUS_RXANT)) != (currStatus & (1<<LED_STATUS_RXANT))) {
      rotatorWindow->setRXAntStatus(true);
      rotatorWindow->updateRXAntenna(currRXAntenna);

    }
  }
  else {
		labelLEDRXMode->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

    if ((led_status & (1<<LED_STATUS_RXANT)) != (currStatus & (1<<LED_STATUS_RXANT))) {
      rotatorWindow->setRXAntStatus(false);
    }

  }

	if (led_status & (1<<LED_STATUS_SUB))
		labelLEDSub->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, true));
	else
		labelLEDSub->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));

  currStatus = led_status;
}

void MainWindowImpl::timerPollRXQueueUpdate(void) {
    if (TCPComm->isConnected() && busClient->isConnected()) {
        busClient->receiveMsg();
        for(int count=0;count<64 && busClient->messageInRXQueue();++count) {
            const BUS_MESSAGE message = busClient->getMessageInRXQueue();
            const int band = currBand - 1;
            if (band >= 0 && band < BAND_MAX && message.cmd == BUS_CMD_POWERMETER_STATUS &&
                message.length == 7 && message.from_addr == settingsDialog->getPowerMeterPickupAddr(band)) {
                const int configuredScale = settingsDialog->getPowerMeterFullScale(band);
                powerMeterWindow->sample(
                    message.data[2] + (message.data[1] << 8),
                    message.data[4] + (message.data[3] << 8),
                    message.data[6] + (message.data[5] << 8),
                    configuredScale ? configuredScale : PowerMeter::pickupScale(message.data[0]),message.from_addr);
            }
        }
    }
    // Consume a bounded batch so terminal/metadata bursts do not delay current
    // state by one 10 ms timer interval for every preceding packet.
    for(int count=0;count<8 && TCPComm->isConnected() && TCPComm->rxQueueSize();++count)
        receiveControllerMessage(TCPComm->getMessage());
}

void MainWindowImpl::receiveControllerMessage(const QByteArray &message) {
    if (message.size() < 3) return;
    const auto byte = [&message](int i) { return quint8(message.at(i)); };
    const unsigned len = (unsigned(byte(1)) << 8) | byte(2);
    if (message.size() != int(len + 3)) return;
    switch (byte(0)) {
    case PANEL_STATUS: case CONTROLLER_STATUS: case CONTROLLER_REPLY:
        boxClient->receive(byte(0),message.mid(3)); break;
    case REMOTE_COMMAND_DISPLAY_DATA: break; // No framebuffer transport.
    case REMOTE_COMMAND_RX_ANT_INFO: {
        if (len < 1 || len > 14 || byte(3) >= 12) return;
        const unsigned id = byte(3);
        if (!rxAntennaLayout) {
            rxAntennaLayout = new QVBoxLayout(frameRXAntennas);
            labelRXAntennas = new QLabel(tr("RX Antennas"), frameRXAntennas);
            rxAntennaLayout->addWidget(labelRXAntennas);
        }
        if (!pushButtonRXAnt[id]) {
            auto *button = new QPushButton(frameRXAntennas);
            pushButtonRXAnt[id] = button;
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            button->setCheckable(true);
            button->setProperty("rxAntenna", true);
            rxAntennaLayout->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, id, button] {
                button->setChecked(boxClient->ready() && (BoxClient::byte(boxClient->panel,10)&1) && currRXAntenna == id + 1);
                static const unsigned char commands[12] = {
                    EXT_CTRL_SEL_RX_ANT1, EXT_CTRL_SEL_RX_ANT2, EXT_CTRL_SEL_RX_ANT3,
                    EXT_CTRL_SEL_RX_ANT4, EXT_CTRL_SEL_RX_ANT5, EXT_CTRL_SEL_RX_ANT6,
                    EXT_CTRL_SEL_RX_ANT7, EXT_CTRL_SEL_RX_ANT8, EXT_CTRL_SEL_RX_ANT9,
                    EXT_CTRL_SEL_RX_ANT10, EXT_CTRL_SEL_RX_ANT11, EXT_CTRL_SEL_RX_ANT12};
                TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT, commands[id]);
            });
        }
        pushButtonRXAnt[id]->setText(QString::fromLatin1(message.constData() + 4, len - 1));
        pushButtonRXAnt[id]->setEnabled(boxClient->ready() && !boxClient->busy());
        pushButtonRXAnt[id]->setChecked(boxClient->ready() && (BoxClient::byte(boxClient->panel,10)&1) && currRXAntenna == id + 1);
        frameRXAntennas->show();
        break;
    }
    case REMOTE_COMMAND_STATUS: break; // Session-bound native state owns the UI.
    case REMOTE_COMMAND_TERMINAL_DATA:
        terminalWindow->addNewMessage(message);
        break;
    case REMOTE_COMMAND_CONNECTED:
        actionConnect->setEnabled(false);
        actionDisconnect->setEnabled(true);
        break;
    case REMOTE_COMMAND_ROTATOR_SET_HEADING: break; // Native bearings include context and source age.
    case REMOTE_COMMAND_BAND_INFO:
        if (len < 12) return;
        for (int i = 0; i < 6; ++i) {
            currBandInfoAddr[i] = byte(3 + i);
            currBandInfoBand[i] = byte(9 + i)<=BAND_MAX ? byte(9 + i) : 0;
            currBandInfoAntComb[i] = len >= 24 ? byte(15 + i) : 0;
            currBandInfoRXAnt[i] = len >= 24 ? byte(21 + i) & 0x7f : 0;
            currBandInfoPTTState[i] = len >= 24 && (byte(21 + i) & 0x80);
        }
        updateBandInfo();
        updateAntInfo();
        break;
    default:
        break;
    }
}

QString MainWindowImpl::translateBoxName(int radioIndex) {
    if (radioIndex<0 || radioIndex>=6 || !currBandInfoAddr[radioIndex] || currBandInfoAddr[radioIndex]==255)
        return {};
    for (unsigned char i=0;i<6;i++) {
        if (settingsDialog->getBandInfoBoxAddr(i) == currBandInfoAddr[radioIndex]) {
            return(settingsDialog->getBandInfoBoxName(i));
        }
    }

    return(" ");
}

void MainWindowImpl::updateAntInfo() {
    QStringList names[4];
    QSet<unsigned char> owners[4];
    if (currBand > 0 && currBand <= BAND_MAX) {
        for (int radio=5;radio>=0;--radio) {
            const auto band=currBandInfoBand[radio], address=currBandInfoAddr[radio];
            const QString name=translateBoxName(radio).trimmed();
            if (!band || band>BAND_MAX || name.isEmpty()) continue;
            for (int antenna=0;antenna<4;++antenna) {
                const auto rotator=rotatorIndexList[currBand-1][antenna];
                if (!rotator || owners[antenna].contains(address)) continue;
                for (int other=0;other<4;++other) {
                    if ((currBandInfoAntComb[radio]&(1u<<other)) && rotator==rotatorIndexList[band-1][other]) {
                        // Several selected antennas can share one physical rotator.
                        names[antenna].append(name); owners[antenna].insert(address);
                        break;
                    }
                }
            }
        }
    }
    for (int antenna=0;antenna<4;++antenna)
        rotatorWindow->setAntennaUsedBy(antenna,names[antenna].join(' '));
}

void MainWindowImpl::updateBandInfo() {
    QPalette plt1;
    plt1.setColor(QPalette::WindowText, Qt::green);
    QPalette plt2;
    plt2.setColor(QPalette::WindowText, Qt::lightGray);

    // This is a complete snapshot. A peer removed from it must not keep its
    // old band in the footer while the antenna map has already cleared it.
    QLabel *names[]{labelBoxAName,labelBoxBName,labelBoxCName,labelBoxDName,labelBoxEName,labelBoxFName};
    QLabel *bands[]{labelBoxABand,labelBoxBBand,labelBoxCBand,labelBoxDBand,labelBoxEBand,labelBoxFBand};
    for(int i=0;i<6;++i) {
        const bool configured=settingsDialog->getBandInfoBoxAddr(i)!=0;
        names[i]->setText(configured ? tr("Radio %1:").arg(settingsDialog->getBandInfoBoxName(i)) : QString());
        bands[i]->setText(configured ? tr("N/A") : QString()); bands[i]->setPalette(plt2);
    }

    for (unsigned char i=0;i<6;i++) {
        if ((settingsDialog->getBandInfoBoxAddr(0) != 0) && (settingsDialog->getBandInfoBoxAddr(0) == currBandInfoAddr[i])) {
            if (currBandInfoBand[i] != 0)
                labelBoxABand->setPalette(plt1);
            else
                labelBoxABand->setPalette(plt2);

            labelBoxABand->setText(getBandName(currBandInfoBand[i]));
        }
        else if ((settingsDialog->getBandInfoBoxAddr(1) != 0) && (settingsDialog->getBandInfoBoxAddr(1) == currBandInfoAddr[i])) {
            if (currBandInfoBand[i] != 0)
                labelBoxBBand->setPalette(plt1);
            else
                labelBoxBBand->setPalette(plt2);
            labelBoxBBand->setText(getBandName(currBandInfoBand[i]));
        }
        else if ((settingsDialog->getBandInfoBoxAddr(2) != 0) && (settingsDialog->getBandInfoBoxAddr(2) == currBandInfoAddr[i])) {
            if (currBandInfoBand[i] != 0)
                labelBoxCBand->setPalette(plt1);
            else
                labelBoxCBand->setPalette(plt2);

          labelBoxCBand->setText(getBandName(currBandInfoBand[i]));
        }
        else if ((settingsDialog->getBandInfoBoxAddr(3) != 0) && (settingsDialog->getBandInfoBoxAddr(3) == currBandInfoAddr[i])) {
            if (currBandInfoBand[i] != 0)
                labelBoxDBand->setPalette(plt1);
            else
                labelBoxDBand->setPalette(plt2);

          labelBoxDBand->setText(getBandName(currBandInfoBand[i]));
        }
        else if ((settingsDialog->getBandInfoBoxAddr(4) != 0) && (settingsDialog->getBandInfoBoxAddr(4) == currBandInfoAddr[i])) {
            if (currBandInfoBand[i] != 0)
                labelBoxEBand->setPalette(plt1);
            else
                labelBoxEBand->setPalette(plt2);

          labelBoxEBand->setText(getBandName(currBandInfoBand[i]));
        }
        else if ((settingsDialog->getBandInfoBoxAddr(5) != 0) && (settingsDialog->getBandInfoBoxAddr(5) == currBandInfoAddr[i])) {
            if (currBandInfoBand[i] != 0)
                labelBoxFBand->setPalette(plt1);
            else
                labelBoxFBand->setPalette(plt2);

          labelBoxFBand->setText(getBandName(currBandInfoBand[i]));
        }
    }
}

void MainWindowImpl::quitProgram() {
    if(quitting) return;
    quitting=true;
    reconnectTimer.stop(); rebootDisconnectTimer.stop();
    releaseAux();
    qApp->setQuitOnLastWindowClosed(false);
    timerPollStatus->stop(); timerPollRXQueue->stop(); timerActivity->stop();
    stopPowerMeter();
    rotatorWindow->stopManualRotation();
    settingsDialog->reject(); // Quit must not apply unconfirmed edits.
    settingsDialog->setPosMainWindowX(geometry().x());
    settingsDialog->setPosMainWindowY(geometry().y());
    settingsDialog->setPosKeypadWindowX(keypadWindow->geometry().x());
    settingsDialog->setPosKeypadWindowY(keypadWindow->geometry().y());
    settingsDialog->setPosRotatorWindowX(rotatorWindow->geometry().x());
    settingsDialog->setPosRotatorWindowY(rotatorWindow->geometry().y());
    settingsDialog->setPosTerminalWindowX(terminalWindow->geometry().x());
    settingsDialog->setPosTerminalWindowY(terminalWindow->geometry().y());
    settingsDialog->setPosPowerMeterWindowX(powerMeterWindow->geometry().x());
    settingsDialog->setPosPowerMeterWindowY(powerMeterWindow->geometry().y());

    settingsDialog->setPowerMeterWindowOpen(powerMeterWindow->isVisible());
    settingsDialog->setRotatorWindowOpen(rotatorWindow->isVisible());
    settingsDialog->setTerminalWindowOpen(terminalWindow->isVisible());
    settingsDialog->setKeypadWindowOpen(keypadWindow->isVisible());

    settingsDialog->saveSettings();

    connect(TCPComm,&TCPClass::shutdownFinished,qApp,&QApplication::quit,Qt::QueuedConnection);
    TCPComm->finishConnection();
}

void MainWindowImpl::closeEvent ( QCloseEvent * event ) {
	event->ignore();

    quitProgram();

	event->accept();
};

void MainWindowImpl::actionReconnect() {
    if(quitting) return;
    actionDisconnectTriggered();
    reconnectTimer.start(1000);
}

void MainWindowImpl::actionRebootTriggered() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_FORCE_RESET);

        reconnectTimer.stop(); rebootDisconnectTimer.start(1000);
	}
}

void MainWindowImpl::updateDisplay() {

}
void MainWindowImpl::sendAux(int index,bool pressed) {
    if(index<0 || index>1 || (pressed && (auxHeld[index] || !boxClient->ready() || boxClient->busy()))) return;
    if(!pressed && !auxHeld[index]) return;
    auxHeld[index]=pressed;
    TCPComm->addTXMessage(REMOTE_COMMAND_AUX_BUTTON,2,QByteArray(1,char(index))+char(pressed));
    activityTimeoutCounter=0;
}
void MainWindowImpl::releaseAux() {
    for(int i=0;i<2;++i) if(auxHeld[i]) {
        sendAux(i,false);
        auxButtons[i]->setDown(false);
    }
}
bool MainWindowImpl::event(QEvent *event) {
    if(event->type()==QEvent::WindowDeactivate || event->type()==QEvent::Hide) releaseAux();
    return QMainWindow::event(event);
}
void MainWindowImpl::updateNativeState() {
    const bool ready=boxClient->ready(),usable=ready && !boxClient->busy();
    if(!usable) {
        releaseAux();
        rotatorWindow->stopManualRotation();
    }
    for(auto *button:auxButtons) if(button) button->setEnabled(usable);
    const int band=ready ? boxClient->band() : 0;
    if(ready && currBand!=band) {
        currBand=band; nativeDirections={}; rotatorWindow->loadBand(band); updateAntInfo();
    }
    if(ready) {
        powerStatusAge.restart();
        const unsigned flags=BoxClient::byte(boxClient->panel,10),selection=BoxClient::byte(boxClient->panel,7);
        const unsigned receive=(flags&2) ? selection>>4 : selection&15;
        unsigned leds=BoxClient::word(boxClient->details,21)&((1u<<LED_STATUS_ERROR)|(1u<<LED_STATUS_AUX)|(1u<<LED_STATUS_ROTATING));
        leds|=(selection&15)<<LED_STATUS_TX_ANT1; leds|=receive<<LED_STATUS_RX_ANT1;
        if(flags&1) leds|=1u<<LED_STATUS_RXANT;
        if(flags&2) leds|=1u<<LED_STATUS_TXRX;
        if(band && rotatorWindow->isVisible()) leds|=1u<<LED_STATUS_ROTATE;
        if(boxMenu->isVisible() && boxMenu->currentPage()==1) leds|=1u<<LED_STATUS_SUB;
        setLEDStatus(leds,BoxClient::byte(boxClient->details,23));
        currRXAntenna=BoxClient::byte(boxClient->panel,11);
        rotatorWindow->updateRXAntenna(currRXAntenna);
        rotatorWindow->setRXAntStatus(BoxClient::byte(boxClient->panel,10)&1);
        const QSignalBlocker blocker(comboBoxBand);
        comboBoxBand->setItemText(BAND_AUTO_INDEX,tr("Auto (%1)").arg(getBandName(band)));
        comboBoxBand->setCurrentIndex(BoxClient::byte(boxClient->panel,9) ? BAND_AUTO_INDEX : band);
    } else { powerStatusAge.invalidate(); setLEDStatus(0,LED_PTT_STATUS_OK); }
    labelLEDRemote->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green,ready));
    labelLEDRemote->setToolTip(boxClient->statusText()); comboBoxBand->setEnabled(usable);
    pushButtonTXRXMode->setEnabled(usable && band && (BoxClient::byte(boxClient->panel,10)&4));
    pushButtonTXRXMode->setCheckable(true); pushButtonTXRXMode->setChecked(ready && (BoxClient::byte(boxClient->panel,10)&2));
    pushButtonRXAntEnable->setEnabled(usable); pushButtonRotate->setEnabled(usable && band); pushButtonSub->setEnabled(boxClient->hasSubmenu());
    for(int i=0;i<12;i++) if(pushButtonRXAnt[i]) { pushButtonRXAnt[i]->setEnabled(usable); pushButtonRXAnt[i]->setChecked(ready && currRXAntenna==i+1 && (BoxClient::byte(boxClient->panel,10)&1)); }
    const int mask=BoxClient::byte(boxClient->panel,7),rxmask=(BoxClient::byte(boxClient->panel,10)&2)?mask>>4:mask&15;
    NativeAntennaButton *tx[]{pushButtonTX1,pushButtonTX2,pushButtonTX3,pushButtonTX4};
    NativeAntennaButton *rx[]{pushButtonRX1,pushButtonRX2,pushButtonRX3,pushButtonRX4};
    QStringList txNames,rxNames;
    for(int i=0;i<4;i++) {
        const auto &a=boxClient->antennas[i]; const QString name=a.known ? a.name : tr("A%1").arg(i+1);
        tx[i]->setAntenna(QString("TX A%1").arg(i+1),name,boxClient->heading(i),false,ready && (mask&(1<<i)));
        rx[i]->setAntenna(QString("RX A%1").arg(i+1),name,boxClient->heading(i),true,ready && (rxmask&(1<<i)));
        tx[i]->setEnabled(usable && band && a.known && (a.flags&1));
        rx[i]->setEnabled(tx[i]->isEnabled() && (BoxClient::byte(boxClient->panel,10)&2));
        if(mask&(1<<i)) txNames.append(name);
        if(rxmask&(1<<i)) rxNames.append(name);
        const int offset=16+7*i; const auto direction=boxClient->panel.mid(offset,6);
        if(ready && band && direction!=nativeDirections[i] && BoxClient::byte(boxClient->panel,offset+6)<50) {
            nativeDirections[i]=direction;
            rotatorWindow->setRotatorStatusText(i,BoxClient::byte(boxClient->panel,offset+5));
            rotatorWindow->setRotatorAngle(i,BoxClient::word(boxClient->panel,offset+3));
        }
    }
    QString name=tr("Box %1").arg(boxClient->address());
    for(int i=0;i<6;i++) if(settingsDialog->getBandInfoBoxAddr(i)==boxClient->address()) name=settingsDialog->getBandInfoBoxName(i);
    QString warning;
    const int errors=BoxClient::word(boxClient->details,17);
    if(!ready || boxClient->busy()) warning=boxClient->statusText();
    else if(errors&(1<<8)) warning=tr("BAND IN USE (%1) · Box %2").arg(getBandName(BoxClient::byte(boxClient->details,19))).arg(BoxClient::byte(boxClient->details,20));
    else if(errors) warning=tr("Box error — see Box menu");
    const QString rxName=(ready && (BoxClient::byte(boxClient->panel,10)&1)) ?
        (currRXAntenna>0 && pushButtonRXAnt[currRXAntenna-1] ? pushButtonRXAnt[currRXAntenna-1]->text() : tr("RX antenna %1").arg(currRXAntenna)) : rxNames.join(" + ");
    frameDisplay->setStatus(ready ? name+" · "+getBandName(band)+(BoxClient::byte(boxClient->panel,9)?" Auto":"") : tr("openASC"),
        (ready && band ? tr("S%1 - ").arg(BoxClient::byte(boxClient->panel,14) ? QString::number(BoxClient::byte(boxClient->panel,14)) : QString("-")) : QString())+boxClient->frequencyText(),txNames.join(" + "),rxName,warning);
    findChild<QLabel*>("labelCurrentSegment")->setText(QString());
    findChild<QLabel*>("labelAmplifierStatus")->setText(boxClient->ampText());
    updatePowerMeter();
}

void MainWindowImpl::actionPowerMeterTriggered() {
  powerMeterWindow->show();
}

void MainWindowImpl::actionKeypadTriggered() {
  keypadWindow->show();
}

void MainWindowImpl::resetGUI() {
  boxClient->reset(); nativeDirections={};
  currBand = BAND_UNDEFINED;
  currRXAntenna = 0;
  currStatus = 0;
  for (int i = 0; i < 6; ++i) {
      currBandInfoAddr[i] = currBandInfoBand[i] = currBandInfoAntComb[i] = 0;
      currBandInfoRXAnt[i] = currBandInfoPTTState[i] = 0;
  }
  for (auto &button : pushButtonRXAnt) button = nullptr;
  frameRXAntennas->hide();

  labelLEDPTT->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Neutral, false));
  labelLEDError->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));
  labelLEDTX1->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDTX2->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDTX3->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDTX4->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDRX1->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));
  labelLEDRX2->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));
  labelLEDRX3->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));
  labelLEDRX4->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Red, false));
  labelLEDAUX->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Yellow, false));
  labelLEDRotating->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Yellow, false));
  labelLEDRotate->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDTXRX->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDRXMode->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDSub->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));
  labelLEDRemote->setPixmap(ControllerAppearance::indicator(ControllerAppearance::IndicatorColor::Green, false));



  if (rxAntennaLayout != nullptr) {
      QLayoutItem *child;
      while ((child = rxAntennaLayout->takeAt(0)) != nullptr) {
          delete child->widget(); // delete the widget
          delete child;   // delete the layout item
      }

      delete rxAntennaLayout;
      rxAntennaLayout = nullptr;
  }

  frameDisplay->clear();

  QPalette plt;
  plt.setColor(QPalette::WindowText, Qt::red);

  for (unsigned char i=0;i<6;i++) {
      if (settingsDialog->getBandInfoBoxAddr(i) != 0) {
      if (i == 0) {
        labelBoxAName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxABand->setPalette(plt);
        labelBoxABand->setText("N/A");
      }
      else if (i == 1) {
        labelBoxBName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxBBand->setPalette(plt);
        labelBoxBBand->setText("N/A");
      }
      else if (i == 2) {
        labelBoxCName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxCBand->setPalette(plt);
        labelBoxCBand->setText("N/A");
      }
      else if (i == 3) {
        labelBoxDName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxDBand->setPalette(plt);
        labelBoxDBand->setText("N/A");
      }
      else if (i == 4) {
        labelBoxEName->setText(settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxEBand->setPalette(plt);
        labelBoxEBand->setText("N/A");
      }
      else if (i == 5) {
        labelBoxFName->setText(settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxFBand->setPalette(plt);
        labelBoxFBand->setText("N/A");
      }
    }
  }


  repaint();

  updateBandInfo();
  rotatorWindow->loadBand(0);
}

void MainWindowImpl::timerActivityUpdate() {
  if (!settingsDialog->getActivityTimer() || !TCPComm->isConnected()) return;
  activityTimeoutCounter++;

  if (activityTimeoutCounter >= settingsDialog->getActivityTimerTimeoutLimit()) {
    actionDisconnectTriggered();
    activityTimeoutCounter = 0;

    QMessageBox::warning(
      this,
      tr("Disconnected"),
      tr("You were disconnected because of inactivity")
    );
  }
}

void MainWindowImpl::selectRXAntenna(int index) {
  switch (index) {
    case 1:
      pushButtonRXAnt1Clicked();

      break;
    case 2:
      pushButtonRXAnt2Clicked();
      break;
    case 3:
      pushButtonRXAnt3Clicked();
      break;
    case 4:
      pushButtonRXAnt4Clicked();
      break;
    case 5:
      pushButtonRXAnt5Clicked();
      break;
    case 6:
      pushButtonRXAnt6Clicked();
      break;
    case 7:
      pushButtonRXAnt7Clicked();
      break;
    case 8:
      pushButtonRXAnt8Clicked();
      break;
    case 9:
      pushButtonRXAnt9Clicked();
      break;
    case 10:
      pushButtonRXAnt10Clicked();
      break;
    case 11:
      pushButtonRXAnt11Clicked();
      break;
    case 12:
      pushButtonRXAnt12Clicked();
      break;
    default:
      break;
  }
}

MainWindowImpl::MainWindowImpl ( QWidget * parent, Qt::WindowFlags f ) : QMainWindow ( parent, f ) {
	setupUi(this);
    frameStatus->setFixedWidth(220);
    frameMenu->setMinimumWidth(150);
    pushButtonMenuLeft->hide(); pushButtonMenuRight->hide(); pushButtonMenuEnter->hide();
    gridLayout_6->removeWidget(pushButtonMenu); gridLayout_6->addWidget(pushButtonMenu,0,0,1,2);
    pushButtonMenu->setText(tr("Box menu…")); pushButtonMenu->setMinimumHeight(24);
    for(int i=0;i<2;++i) {
        auxButtons[i]=new QPushButton(tr("AUX%1").arg(i+1),frameMenu);
        auxButtons[i]->setObjectName(QString("pushButtonAux%1").arg(i+1));
        auxButtons[i]->setMinimumHeight(24); gridLayout_6->addWidget(auxButtons[i],1,i);
        connect(auxButtons[i],&QPushButton::pressed,this,[this,i] { sendAux(i,true); });
        connect(auxButtons[i],&QPushButton::released,this,[this,i] { sendAux(i,false); });
    }
    auto *auxKeepalive=new QTimer(this); auxKeepalive->setInterval(1000);
    connect(auxKeepalive,&QTimer::timeout,this,[this] {
        for(int i=0;i<2;++i) if(auxHeld[i] && boxClient->ready() && !boxClient->busy())
            TCPComm->addTXMessage(REMOTE_COMMAND_AUX_BUTTON,2,QByteArray(1,char(i))+char(1));
    });
    auxKeepalive->start();
    ControllerAppearance::arrangeRadioStatus(*frameRadioInfo);
    comboBoxBand->insertItem(BAND_60M,"60m"); comboBoxBand->insertItem(BAND_6M,"6m");

  settingsDialog = new SettingsDialog(this);
  settingsDialog->hide();

  terminalWindow = new terminalDialog(this);
  terminalWindow->hide();

  rotatorWindow = new RotatorDialog(this);

	rotatorWindow->hide();

  rotatorWindow->setAntennaUsedBy(0," ");
  rotatorWindow->setAntennaUsedBy(1," ");
  rotatorWindow->setAntennaUsedBy(2," ");
  rotatorWindow->setAntennaUsedBy(3," ");

  powerMeterWindow = new PowerMeterDialog(this);
  powerMeterWindow->hide();

  keypadWindow = new Keypad(this);
  keypadWindow->hide();

  TCPComm = new TCPClass(this);
  boxClient=new BoxClient(TCPComm,this); boxMenu=new BoxMenu(boxClient,TCPComm,this);
  connect(TCPComm,&TCPClass::userCommandQueued,this,[this] { activityTimeoutCounter=0; });

  busClient = new WMVBusClient(this);
  powerAnalyzer = new PowerMeter::Analyzer(this);
  connect(powerAnalyzer,&PowerMeter::Analyzer::sampleReceived,powerMeterWindow,&PowerMeterDialog::sample);
  connect(powerAnalyzer,&PowerMeter::Analyzer::readingsCleared,powerMeterWindow,&PowerMeterDialog::clear);
  connect(powerAnalyzer,&PowerMeter::Analyzer::statusChanged,powerMeterWindow,&PowerMeterDialog::setSourceStatus);
  connect(busClient,&WMVBusClient::connectionStatusChanged,this,[this](const QString &message) {
      if(settingsDialog->getPowerMeterSource()!=SettingsDialog::LegacyGateway) return;
      powerMeterWindow->setSourceStatus(message);
      if(!busClient->isConnected()) powerMeterWindow->clear();
  });
  connect(settingsDialog,&SettingsDialog::settingsApplied,this,[this] {
      powerContext.clear(); updatePowerMeter();
  });
  auto *powerWatch=new QTimer(this); powerWatch->setInterval(100);
  connect(powerWatch,&QTimer::timeout,this,&MainWindowImpl::updatePowerMeter); powerWatch->start();

  labelLEDRemote->setToolTip(tr("Disconnected"));
  const auto showConnectionStatus = [this](const QString &message) {
      labelLEDRemote->setToolTip(message);
      actionConnect->setToolTip(message);
  };
  connect(TCPComm, &TCPClass::connectionStatusChanged, this, showConnectionStatus);
  connect(TCPComm, &TCPClass::protocolError, this, showConnectionStatus);

  keypadWindow->setCOMMPtr(TCPComm);

  terminalWindow->setCOMMPtr(TCPComm);
  rotatorWindow->setCOMMPtr(TCPComm);

  if (settingsDialog->getShowMousePointer() == false) {
    rotatorWindow->setCursor(QCursor( Qt::BlankCursor ));
    this->setCursor(QCursor( Qt::BlankCursor));
  }

  for (int i=0;i<12;i++)
    pushButtonRXAnt[i] = nullptr;

  rxAntennaLayout = nullptr;

  timerActivity = new QTimer(this);
  connect(timerActivity, SIGNAL(timeout()), this, SLOT(timerActivityUpdate()));


	timerPollRXQueue = new QTimer(this);
	connect(timerPollRXQueue, SIGNAL(timeout()), this, SLOT(timerPollRXQueueUpdate()));

	timerPollStatus = new QTimer(this);
	connect(timerPollStatus, SIGNAL(timeout()), this, SLOT(timerPollStatusUpdate()));
    reconnectTimer.setSingleShot(true); rebootDisconnectTimer.setSingleShot(true);
    connect(&reconnectTimer,&QTimer::timeout,this,&MainWindowImpl::actionConnectTriggered);
    connect(&rebootDisconnectTimer,&QTimer::timeout,this,[this] {
        actionDisconnectTriggered();
        if(!quitting) reconnectTimer.start(4000);
    });

	connect(actionReboot, SIGNAL(triggered()), this, SLOT(actionRebootTriggered()));
	connect(actionSettingsEdit, SIGNAL(triggered()), this, SLOT(actionSettingsEditTriggered()));
	connect(actionWindowsRotators, SIGNAL(triggered()), this, SLOT(WindowRotatorsTriggered()));
  connect(actionConnect, SIGNAL(triggered()), this, SLOT(actionConnectTriggered()));
	connect(actionDisconnect, SIGNAL(triggered()), this, SLOT(actionDisconnectTriggered()));
	connect(actionTerminal, SIGNAL(triggered()), this, SLOT(actionTerminalTriggered()));
  connect(actionKeypad, SIGNAL(triggered()), this, SLOT(actionKeypadTriggered()));
  connect(actionPowerMeter, SIGNAL(triggered()), this, SLOT(actionPowerMeterTriggered()));

    // User activation also fires when selecting the already displayed band or
    // None; status-driven updates must never send a command back to the panel.
    connect(comboBoxBand, QOverload<int>::of(&QComboBox::activated), this, &MainWindowImpl::comboBoxBandIndexChanged);

	connect(pushButtonTX1, SIGNAL(clicked()), this, SLOT(pushButtonTX1Clicked()));
	connect(pushButtonTX2, SIGNAL(clicked()), this, SLOT(pushButtonTX2Clicked()));
	connect(pushButtonTX3, SIGNAL(clicked()), this, SLOT(pushButtonTX3Clicked()));
	connect(pushButtonTX4, SIGNAL(clicked()), this, SLOT(pushButtonTX4Clicked()));
    // These are panel button events, using the same firmware actions as the
    // physical controls. RX A1-A4 select the receive side of TX/RX combinations.
    const struct { QPushButton *button; unsigned char command; } panelButtons[] = {
        {pushButtonTXRXMode, EXT_CTRL_TOGGLE_TXRX_MODE},
        {pushButtonRX1, EXT_CTRL_TOGGLE_RX_ANT1},
        {pushButtonRX2, EXT_CTRL_TOGGLE_RX_ANT2},
        {pushButtonRX3, EXT_CTRL_TOGGLE_RX_ANT3},
        {pushButtonRX4, EXT_CTRL_TOGGLE_RX_ANT4}
    };
    for (const auto &binding : panelButtons) {
        connect(binding.button, &QPushButton::clicked, this, [this, command=binding.command] {
            if (TCPComm->isConnected()) TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT, command);
            updateNativeState();
        });
    }
  connect(pushButtonRotate,&QPushButton::clicked,this,[this] { if(boxClient->ready() && boxClient->band()) { activityTimeoutCounter=0; rotatorWindow->show(); rotatorWindow->raise(); } });
  connect(pushButtonRXAntEnable, SIGNAL(clicked()), this, SLOT(pushButtonRXAntEnableClicked()));

	connect(pushButtonMenu, SIGNAL(clicked()), this, SLOT(pushButtonMenuClicked()));
	connect(pushButtonMenuEnter, SIGNAL(clicked()), this, SLOT(pushButtonMenuEnterClicked()));
	connect(pushButtonMenuLeft, SIGNAL(clicked()), this, SLOT(pushButtonMenuLeftClicked()));
	connect(pushButtonMenuRight, SIGNAL(clicked()), this, SLOT(pushButtonMenuRightClicked()));
  connect(pushButtonSub, SIGNAL(clicked()), this, SLOT(pushButtonSubClicked()));

  connect(rotatorWindow, SIGNAL(signalSelectRXAntenna(int)), this, SLOT(selectRXAntenna(int)));

  //Set the default pixmaps
  resetGUI();
  connect(boxClient,&BoxClient::changed,this,&MainWindowImpl::updateNativeState);
  connect(boxClient,&BoxClient::contextChanged,this,[this] {
      releaseAux();
      rotatorWindow->stopManualRotation();
      terminalWindow->resetDestination();
  });
  updateNativeState();

	currBand = BAND_UNDEFINED;


//    pushButtonRXAnt1->hide();
//    pushButtonRXAnt2->hide();
//    pushButtonRXAnt3->hide();
//    pushButtonRXAnt4->hide();
//    pushButtonRXAnt5->hide();
//    pushButtonRXAnt6->hide();
//    pushButtonRXAnt7->hide();
//    pushButtonRXAnt8->hide();
//    pushButtonRXAnt9->hide();
//    pushButtonRXAnt10->hide();
//    pushButtonRXAnt11->hide();
//    pushButtonRXAnt12->hide();


    auto *quitAction=new QAction(tr("&Quit"),this); quitAction->setObjectName("actionQuit");
    quitAction->setShortcut(QKeySequence::Quit); quitAction->setShortcutContext(Qt::ApplicationShortcut);
    menubar->addAction(quitAction);
    connect(quitAction,&QAction::triggered,this,&QWidget::close);
    connect(rotatorWindow,&RotatorDialog::quitRequested,quitAction,&QAction::trigger);
    const QList<QWidget*> framedWindows{this,rotatorWindow,powerMeterWindow,keypadWindow,terminalWindow,settingsDialog};
    for(int i=0;i<framedWindows.size();++i) {
        auto *window=framedWindows[i]; const auto id=SettingsDialog::FrameWindow(i);
        auto *controls=new WindowControls(window,quitAction,window==this,settingsDialog->getWindowFrame(id));
        connect(controls,&WindowControls::menuOpening,rotatorWindow,&RotatorDialog::stopManualRotation);
        connect(controls,&WindowControls::menuOpening,rotatorWindow,&RotatorDialog::cancelCloseHold);
        connect(controls,&WindowControls::frameChanged,settingsDialog,[this,id](bool visible) { settingsDialog->setWindowFrame(id,visible); });
        connect(settingsDialog,&SettingsDialog::windowFramesChanged,controls,[this,controls,id] {
            if(!quitting) controls->setFrameVisible(settingsDialog->getWindowFrame(id));
        });
    }
    setGeometry(QRect(settingsDialog->getPosMainWindowX(),settingsDialog->getPosMainWindowY(),566,600));
	keypadWindow->setGeometry(QRect(settingsDialog->getPosKeypadWindowX(),settingsDialog->getPosKeypadWindowY(),keypadWindow->width(),keypadWindow->height()));
	rotatorWindow->setGeometry(QRect(settingsDialog->getPosRotatorWindowX(),settingsDialog->getPosRotatorWindowY(),rotatorWindow->width(),rotatorWindow->height()));
	terminalWindow->setGeometry(QRect(settingsDialog->getPosTerminalWindowX(),settingsDialog->getPosTerminalWindowY(),terminalWindow->width(),terminalWindow->height()));
    powerMeterWindow->setGeometry(QRect(settingsDialog->getPosPowerMeterWindowX(),settingsDialog->getPosPowerMeterWindowY(),powerMeterWindow->width(),powerMeterWindow->height()));

	if (settingsDialog->getRotatorWindowOpen())
		rotatorWindow->show();
	else
		rotatorWindow->hide();

	if (settingsDialog->getTerminalWindowOpen())
		terminalWindow->show();
	else
		terminalWindow->hide();

  if (settingsDialog->getPowerMeterWindowOpen())
    powerMeterWindow->show();
  else
    powerMeterWindow->hide();

	if (settingsDialog->getKeypadWindowOpen())
		keypadWindow->show();
	else
		keypadWindow->hide();

  if (settingsDialog->getConnectOnStart())
    actionConnectTriggered();

  if (settingsDialog->getFrameRotatorWindowStartOnTop()) {
    rotatorWindow->show();
  }

  for (unsigned char i=0;i<6;i++) {
      QPalette plt;
      plt.setColor(QPalette::WindowText, Qt::red);

      if (settingsDialog->getBandInfoBoxAddr(i) != 0) {
      if (i == 0) {
        labelBoxAName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxABand->setPalette(plt);
        labelBoxABand->setText("N/A");
      }
      else if (i == 1) {
        labelBoxBName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxBBand->setPalette(plt);
        labelBoxBBand->setText("N/A");
      }
      else if (i == 2) {
        labelBoxCName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxCBand->setPalette(plt);
        labelBoxCBand->setText("N/A");
      }
      else if (i == 3) {
        labelBoxDName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxDBand->setPalette(plt);
        labelBoxDBand->setText("N/A");
      }
      else if (i == 4) {
        labelBoxEName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxEBand->setPalette(plt);
        labelBoxEBand->setText("N/A");
      }
      else if (i == 5) {
        labelBoxFName->setText("Radio " + settingsDialog->getBandInfoBoxName(i)+":");
        labelBoxFBand->setPalette(plt);
        labelBoxFBand->setText("N/A");
      }
    }
  }

  //Creating an index of which rotators are used for which antennas
  //so that we are able to write what radio is using what dependent antennas
  QSettings settings("rotator_settings.ini",QSettings::IniFormat,0);

  QStringList groups = settings.childGroups();

  for (int bandIndex=0;bandIndex<BAND_MAX;bandIndex++) {
      settings.beginGroup(getBandName(bandIndex+1));

      int size = settings.beginReadArray("Ant");

      for (int i=0;i<qMin(size,4);i++) {
        settings.setArrayIndex(i);

        rotatorIndexList[bandIndex][i] = settings.value("RotatorIndex").toInt();
      }

      settings.endArray();

      settings.endGroup();
  }

  updateBandInfo();

  repaint();
}
//

MainWindowImpl::~MainWindowImpl() { delete busClient; }
