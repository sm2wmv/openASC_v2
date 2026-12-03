#include <qmessagebox.h>
#include <qsettings.h>
#include <qfiledialog.h>
#include <QStatusBar>
#include <QVBoxLayout>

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

#define BAND_UNDEFINED	0
#define BAND_160M				1
#define BAND_80M				2
#define BAND_40M				3
#define BAND_30M				4
#define BAND_20M				5
#define BAND_17M				6
#define BAND_15M				7
#define BAND_12M				8
#define BAND_10M				9
#define BAND_MAX				BAND_10M

#define PIXMAP_BLANK QCoreApplication::applicationDirPath()+"/leds/led_blank_15x15.png"
#define PIXMAP_RED_ON QCoreApplication::applicationDirPath()+"/leds/led_red_on_15x15.png"
#define PIXMAP_GREEN_ON QCoreApplication::applicationDirPath()+"/leds/led_green_on_15x15.png"
#define PIXMAP_RED_OFF QCoreApplication::applicationDirPath()+"/leds/led_red_off_15x15.png"
#define PIXMAP_GREEN_OFF QCoreApplication::applicationDirPath()+"/leds/led_green_off_15x15.png"
#define PIXMAP_YELLOW_ON QCoreApplication::applicationDirPath()+"/leds/led_yellow_on_15x15.png"
#define PIXMAP_YELLOW_OFF QCoreApplication::applicationDirPath()+"/leds/led_yellow_off_15x15.png"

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
		case 9: bandName = "10m";
			break;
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

void MainWindowImpl::pushButtonMenuClicked() {
  if (TCPComm->isConnected()) {
      TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_MENU_BUTTON);
  }
}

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
  timerPollStatus->stop();
  timerPollRXQueue->stop();
  timerActivity->stop();

  powerMeterWindow->stopTimers();
  busClient->stopProcess();

	labelLEDRemote->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

	TCPComm->stopConnection();

	actionConnect->setEnabled(true);
	actionDisconnect->setEnabled(false);

  timerConnectionTimeoutCounter = 0;

  resetGUI();
}

void MainWindowImpl::actionConnectTriggered() {
  glcdPosX = frameDisplay->geometry().x();
  glcdPosY = frameDisplay->geometry().y();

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

  if (comboBoxBand->currentIndex() != 0)
    rotatorWindow->loadBand(comboBoxBand->currentIndex());

  if (settingsDialog->getPowerMeterEnabled()) {
    busClient->initClient(14, settingsDialog->getPowerMeterNetworkIPAddress(),settingsDialog->getPowerMeterNetworkPort());

    powerMeterWindow->setTimers(500,200);
    powerMeterWindow->startTimers();
  }
}

void MainWindowImpl::comboBoxBandIndexChanged(int index) {
	if (index < 10) {
		if (TCPComm->isConnected()) {
			TCPComm->addTXMessage(REMOTE_COMMAND_SET_NEW_BAND,comboBoxBand->currentIndex());
		}
	}
}

void MainWindowImpl::timerPollStatusUpdate(void) {
    if (TCPComm->isConnecting()) return;
    if (!TCPComm->isConnected()) { actionDisconnectTriggered(); return; }
    TCPComm->receiveMsg();
    if (TCPComm->transmitMsg() && settingsDialog->getActivityTimer())
        activityTimeoutCounter = 0;
}

void MainWindowImpl::pushButtonRXAntEnableClicked() {
	if (TCPComm->isConnected()) {  
    TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_RX_ANT_MODE);

    if (currStatus & (1<<LED_STATUS_RXANT))

    rotatorWindow->updateRXAntenna(currRXAntenna);
	}
}

void MainWindowImpl::pushButtonSubClicked(){
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_SUBMENU_BUTTON);
	}
}

void MainWindowImpl::actionTerminalTriggered() {
	terminalWindow->show();
}

void MainWindowImpl::setLEDStatus(unsigned int led_status, unsigned char led_ptt_status) {
  if (led_ptt_status == LED_PTT_STATUS_OK) {
		labelLEDPTT->setPixmap(QPixmap(PIXMAP_BLANK));
	}
	else if (led_ptt_status == LED_PTT_STATUS_INHIBIT) {
		labelLEDPTT->setPixmap(QPixmap(PIXMAP_RED_ON));
	}
	else if (led_ptt_status == LED_PTT_STATUS_ACTIVE) {
		labelLEDPTT->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	}

	if (led_status & (1<<LED_STATUS_ERROR))
		labelLEDError->setPixmap(QPixmap(PIXMAP_RED_ON));
	else
		labelLEDError->setPixmap(QPixmap(PIXMAP_RED_OFF));

	if (led_status & (1<<LED_STATUS_TX_ANT1))
		labelLEDTX1->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDTX1->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

	if (led_status & (1<<LED_STATUS_TX_ANT2))
		labelLEDTX2->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDTX2->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

	if (led_status & (1<<LED_STATUS_TX_ANT3))
		labelLEDTX3->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDTX3->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

	if (led_status & (1<<LED_STATUS_TX_ANT4))
		labelLEDTX4->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDTX4->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

	if (led_status & (1<<LED_STATUS_RX_ANT1))
		labelLEDRX1->setPixmap(QPixmap(PIXMAP_RED_ON));
	else
		labelLEDRX1->setPixmap(QPixmap(PIXMAP_RED_OFF));

	if (led_status & (1<<LED_STATUS_RX_ANT2))
		labelLEDRX2->setPixmap(QPixmap(PIXMAP_RED_ON));
	else
		labelLEDRX2->setPixmap(QPixmap(PIXMAP_RED_OFF));

	if (led_status & (1<<LED_STATUS_RX_ANT3))
		labelLEDRX3->setPixmap(QPixmap(PIXMAP_RED_ON));
	else
		labelLEDRX3->setPixmap(QPixmap(PIXMAP_RED_OFF));

	if (led_status & (1<<LED_STATUS_RX_ANT4))
		labelLEDRX4->setPixmap(QPixmap(PIXMAP_RED_ON));
	else
		labelLEDRX4->setPixmap(QPixmap(PIXMAP_RED_OFF));

	if (led_status & (1<<LED_STATUS_AUX))
		labelLEDAUX->setPixmap(QPixmap(PIXMAP_YELLOW_ON));
	else
		labelLEDAUX->setPixmap(QPixmap(PIXMAP_YELLOW_OFF));

	if (led_status & (1<<LED_STATUS_ROTATING))
		labelLEDRotating->setPixmap(QPixmap(PIXMAP_YELLOW_ON));
	else
		labelLEDRotating->setPixmap(QPixmap(PIXMAP_YELLOW_OFF));

	if (led_status & (1<<LED_STATUS_ROTATE))
		labelLEDRotate->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDRotate->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

	if (led_status & (1<<LED_STATUS_TXRX))
		labelLEDTXRX->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDTXRX->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

  if (led_status & (1<<LED_STATUS_RXANT)) {
		labelLEDRXMode->setPixmap(QPixmap(PIXMAP_GREEN_ON));

    if ((led_status & (1<<LED_STATUS_RXANT)) != (currStatus & (1<<LED_STATUS_RXANT))) {
      rotatorWindow->setRXAntStatus(true);
      rotatorWindow->updateRXAntenna(currRXAntenna);

    }
  }
  else {
		labelLEDRXMode->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

    if ((led_status & (1<<LED_STATUS_RXANT)) != (currStatus & (1<<LED_STATUS_RXANT))) {
      rotatorWindow->setRXAntStatus(false);
    }

  }

	if (led_status & (1<<LED_STATUS_SUB))
		labelLEDSub->setPixmap(QPixmap(PIXMAP_GREEN_ON));
	else
		labelLEDSub->setPixmap(QPixmap(PIXMAP_GREEN_OFF));

  currStatus = led_status;
}

void MainWindowImpl::timerPollRXQueueUpdate(void) {
    if (busClient->isConnected()) {
        busClient->receiveMsg();
        if (busClient->messageInRXQueue()) {
            const BUS_MESSAGE message = busClient->getMessageInRXQueue();
            const int band = comboBoxBand->currentIndex() - 1;
            if (band >= 0 && band < 9 && message.cmd == BUS_CMD_POWERMETER_STATUS &&
                message.length >= 7 && message.from_addr == settingsDialog->getPowerMeterPickupAddr(band)) {
                const int configuredType = settingsDialog->getPowerMeterPickupType(band);
                powerMeterWindow->setValues(configuredType ? configuredType - 1 : message.data[0],
                    message.data[2] + (message.data[1] << 8),
                    message.data[4] + (message.data[3] << 8),
                    message.data[6] + (message.data[5] << 8));
            }
        }
    }
    if (!TCPComm->isConnected() || !TCPComm->rxQueueSize()) return;
    const QByteArray message = TCPComm->getMessage();
    if (message.size() < 3) return;
    const auto byte = [&message](int i) { return quint8(message.at(i)); };
    const unsigned len = (unsigned(byte(1)) << 8) | byte(2);
    if (message.size() != int(len + 3)) return;
    switch (byte(0)) {
    case REMOTE_COMMAND_DISPLAY_DATA:
        if (len != 1024) return;
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 128; ++x) glcd_buffer[y][x] = ~byte(3 + 128*y + x);
        update();
        break;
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
            button->setStyleSheet("QPushButton:checked { background-color: green; }");
            rxAntennaLayout->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, id, button] {
                button->setChecked(currRXAntenna == id + 1);
                static const unsigned char commands[12] = {
                    EXT_CTRL_SEL_RX_ANT1, EXT_CTRL_SEL_RX_ANT2, EXT_CTRL_SEL_RX_ANT3,
                    EXT_CTRL_SEL_RX_ANT4, EXT_CTRL_SEL_RX_ANT5, EXT_CTRL_SEL_RX_ANT6,
                    EXT_CTRL_SEL_RX_ANT7, EXT_CTRL_SEL_RX_ANT8, EXT_CTRL_SEL_RX_ANT9,
                    EXT_CTRL_SEL_RX_ANT10, EXT_CTRL_SEL_RX_ANT11, EXT_CTRL_SEL_RX_ANT12};
                TCPComm->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT, commands[id]);
            });
        }
        pushButtonRXAnt[id]->setText(QString::fromLatin1(message.constData() + 4, len - 1));
        pushButtonRXAnt[id]->setChecked(currRXAntenna == id + 1);
        frameRXAntennas->show();
        break;
    }
    case REMOTE_COMMAND_STATUS: {
        if (len < 5) return;
        setLEDStatus((unsigned(byte(4)) << 8) | byte(5), byte(3));
        const int band = byte(6) <= 9 ? byte(6) : 0;
        if (currBand != band) {
            comboBoxBand->blockSignals(true);
            comboBoxBand->setCurrentIndex(band);
            comboBoxBand->blockSignals(false);
            rotatorWindow->loadBand(band);
            currBand = band;
        }
        if (len >= 6) {
            currRXAntenna = byte(8) <= 12 ? byte(8) : 0;
            rotatorWindow->updateRXAntenna(currRXAntenna);
            for (int i = 0; i < 12; ++i)
                if (pushButtonRXAnt[i]) pushButtonRXAnt[i]->setChecked(currRXAntenna == i + 1);
        }
        break;
    }
    case REMOTE_COMMAND_TERMINAL_DATA:
        terminalWindow->addNewMessage(message);
        break;
    case REMOTE_COMMAND_CONNECTED:
        labelLEDRemote->setPixmap(QPixmap(PIXMAP_GREEN_ON));
        actionConnect->setEnabled(false);
        actionDisconnect->setEnabled(true);
        break;
    case REMOTE_COMMAND_ROTATOR_SET_HEADING:
        if (len < 4 || byte(3) >= 4) return;
        rotatorWindow->setRotatorAngle(byte(3), (unsigned(byte(4)) << 8) | byte(5));
        rotatorWindow->setRotatorStatusText(byte(3), byte(6));
        break;
    case REMOTE_COMMAND_BAND_INFO:
        if (len < 12) return;
        for (int i = 0; i < 6; ++i) {
            currBandInfoAddr[i] = byte(3 + i);
            currBandInfoBand[i] = byte(9 + i);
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
    for (unsigned char i=0;i<6;i++) {
        if (settingsDialog->getBandInfoBoxAddr(i) == currBandInfoAddr[radioIndex]) {
            return(settingsDialog->getBandInfoBoxName(i));
        }
    }

    return(" ");
}

void MainWindowImpl::updateAntInfo() {
    rotatorWindow->setAntennaUsedBy(0," ");
    rotatorWindow->setAntennaUsedBy(1," ");
    rotatorWindow->setAntennaUsedBy(2," ");
    rotatorWindow->setAntennaUsedBy(3," ");

    unsigned char myRotatorIndexes[4];
    //Get the current antenna selection on this box from

    unsigned char myAntennaSelection = 0;

    if (currStatus & (1<<LED_STATUS_TX_ANT1))
        myAntennaSelection |= 1<<0;
    if (currStatus & (1<<LED_STATUS_TX_ANT2))
        myAntennaSelection |= 1<<1;
    if (currStatus & (1<<LED_STATUS_TX_ANT3))
        myAntennaSelection |= 1<<2;
    if (currStatus & (1<<LED_STATUS_TX_ANT4))
        myAntennaSelection |= 1<<3;

    //qDebug() << "ANT SEL: " << myAntennaSelection;

    if (currBand != 0) {
        myRotatorIndexes[0] = rotatorIndexList[currBand-1][0];
        myRotatorIndexes[1] = rotatorIndexList[currBand-1][1];
        myRotatorIndexes[2] = rotatorIndexList[currBand-1][2];
        myRotatorIndexes[3] = rotatorIndexList[currBand-1][3];

//        qDebug() << "ROT INDEX1: " << myRotatorIndexes[0];
       // qDebug() << "ROT INDEX2: " << myRotatorIndexes[1];
       // qDebug() << "ROT INDEX3: " << myRotatorIndexes[2];
        //qDebug() << "ROT INDEX4: " << myRotatorIndexes[3];


        QString usedByString[4] = {"","","",""};

        for (int radioIndex=5;radioIndex>=0;radioIndex--) {
           // qDebug() << "currBandInfoBand " << currBandInfoBand[radioIndex] << " Box Name " << translateBoxName(radioIndex);

            if (currBandInfoBand[radioIndex] != 0) {
                //If any antenna is selected, go through and see if it is some rotator we have
                if (currBandInfoAntComb[radioIndex] != 0) {
                    if (currBandInfoAntComb[radioIndex] & (1<<0)) {
                        for (int myAntIndex=0;myAntIndex<4;myAntIndex++)
                            if ((myRotatorIndexes[myAntIndex] != 0) && (myRotatorIndexes[myAntIndex] == rotatorIndexList[currBandInfoBand[radioIndex]-1][0]))
                                usedByString[myAntIndex].append(translateBoxName(radioIndex)+" ");
                    }

                    if (currBandInfoAntComb[radioIndex] & (1<<1)) {
                        for (int myAntIndex=0;myAntIndex<4;myAntIndex++)
                            if ((myRotatorIndexes[myAntIndex] != 0) && (myRotatorIndexes[myAntIndex] == rotatorIndexList[currBandInfoBand[radioIndex]-1][1]))
                                usedByString[myAntIndex].append(translateBoxName(radioIndex)+" ");
                    }

                    if (currBandInfoAntComb[radioIndex] & (1<<2)) {
                        for (int myAntIndex=0;myAntIndex<4;myAntIndex++)
                            if ((myRotatorIndexes[myAntIndex] != 0) && (myRotatorIndexes[myAntIndex] == rotatorIndexList[currBandInfoBand[radioIndex]-1][2]))
                                usedByString[myAntIndex].append(translateBoxName(radioIndex)+" ");
                    }

                    if (currBandInfoAntComb[radioIndex] & (1<<3)) {
                        for (int myAntIndex=0;myAntIndex<4;myAntIndex++)
                            if ((myRotatorIndexes[myAntIndex] != 0) && (myRotatorIndexes[myAntIndex] == rotatorIndexList[currBandInfoBand[radioIndex]-1][3]))
                                usedByString[myAntIndex].append(translateBoxName(radioIndex)+" ");
                    }



                    //if (myRotatorIndexes[0] == rotatorIndexList[currBandInfoBand[radioIndex]-1][0])
                }
            }
        }

        for (int antIndex=0;antIndex<4;antIndex++) {
            rotatorWindow->setAntennaUsedBy(antIndex,usedByString[antIndex]);
            //qDebug() << "STR -> " << usedByString[antIndex];
        }
    }
    else {
        rotatorWindow->setAntennaUsedBy(0," ");
        rotatorWindow->setAntennaUsedBy(1," ");
        rotatorWindow->setAntennaUsedBy(2," ");
        rotatorWindow->setAntennaUsedBy(3," ");
    }
}

void MainWindowImpl::updateBandInfo() {
    QPalette plt1;
    plt1.setColor(QPalette::WindowText, Qt::green);
    QPalette plt2;
    plt2.setColor(QPalette::WindowText, Qt::lightGray);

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
    qDebug() << "Quitting";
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

    TCPComm->stopConnection();

    QApplication::quit();
}

void MainWindowImpl::closeEvent ( QCloseEvent * event ) {
	event->ignore();

    quitProgram();

	event->accept();
};

void MainWindowImpl::actionReconnect() {
    QTimer::singleShot(0, this, SLOT(actionDisconnectTriggered()));
    QTimer::singleShot(1000, this, SLOT(actionConnectTriggered()));
}

void MainWindowImpl::actionRebootTriggered() {
	if (TCPComm->isConnected()) {
		TCPComm->addTXMessage(REMOTE_COMMAND_FORCE_RESET);

		QTimer::singleShot(1000, this, SLOT(actionDisconnectTriggered()));
		QTimer::singleShot(5000, this, SLOT(actionConnectTriggered()));
	}
}

void MainWindowImpl::updateDisplay() {

}

void MainWindowImpl::actionPowerMeterTriggered() {
  powerMeterWindow->show();
}

void MainWindowImpl::actionKeypadTriggered() {
  keypadWindow->show();
}

void MainWindowImpl::paintEvent(QPaintEvent *event) {
  QPainter painter(this);
  painter.setViewport(glcdPosX+settingsDialog->getGlcdPosXOffset(),glcdPosY+settingsDialog->getGlcdPosYOffset(),512,256);

	for (unsigned int y=0;y<8;y++) {
		for (unsigned int x=0;x<128;x++) {
			for (unsigned char row=0;row<8;row++){
				if ((glcd_buffer[y][x] & (1<<row)) == 0) {
					for (unsigned char x3=0;x3<3;x3++)
						for (unsigned char y3=0;y3<3;y3++)
							painter.drawPoint(3*x+x3,3*(y*8+row)+y3);
				}
			}
		}
	}
}

void MainWindowImpl::resetGUI() {
  currBand = BAND_UNDEFINED;
  currRXAntenna = 0;
  currStatus = 0;
  for (int i = 0; i < 6; ++i) {
      currBandInfoAddr[i] = currBandInfoBand[i] = currBandInfoAntComb[i] = 0;
      currBandInfoRXAnt[i] = currBandInfoPTTState[i] = 0;
  }
  for (auto &button : pushButtonRXAnt) button = nullptr;
  frameRXAntennas->hide();

  labelLEDPTT->setPixmap(QPixmap(PIXMAP_BLANK));
  labelLEDError->setPixmap(QPixmap(PIXMAP_RED_OFF));
  labelLEDTX1->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDTX2->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDTX3->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDTX4->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDRX1->setPixmap(QPixmap(PIXMAP_RED_OFF));
  labelLEDRX2->setPixmap(QPixmap(PIXMAP_RED_OFF));
  labelLEDRX3->setPixmap(QPixmap(PIXMAP_RED_OFF));
  labelLEDRX4->setPixmap(QPixmap(PIXMAP_RED_OFF));
  labelLEDAUX->setPixmap(QPixmap(PIXMAP_YELLOW_OFF));
  labelLEDRotating->setPixmap(QPixmap(PIXMAP_YELLOW_OFF));
  labelLEDRotate->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDTXRX->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDRXMode->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDSub->setPixmap(QPixmap(PIXMAP_GREEN_OFF));
  labelLEDRemote->setPixmap(QPixmap(PIXMAP_GREEN_OFF));



  if (rxAntennaLayout != nullptr) {
      QLayoutItem *child;
      while ((child = rxAntennaLayout->takeAt(0)) != nullptr) {
          delete child->widget(); // delete the widget
          delete child;   // delete the layout item
      }

      delete rxAntennaLayout;
      rxAntennaLayout = nullptr;
  }

  for (unsigned int y=0;y<8;y++)
    for (unsigned int x=0;x<128;x++)
      glcd_buffer[y][x] = 255;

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

void MainWindowImpl::enableRXAntenna(void) {
  if ((currStatus & (1<<LED_STATUS_RXANT)) == 0) {
    pushButtonRXAntEnableClicked();
  }
}

MainWindowImpl::MainWindowImpl ( QWidget * parent, Qt::WindowFlags f ) : QMainWindow ( parent, f ) {
	setupUi(this);

  settingsDialog = new SettingsDialog(this);
  settingsDialog->hide();

  terminalWindow = new terminalDialog(this);
  terminalWindow->hide();

  if (settingsDialog->getFrameRotatorWindow())
    rotatorWindow = new RotatorDialog(this);
  else
    rotatorWindow = new RotatorDialog(this,Qt::FramelessWindowHint);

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

  busClient = new WMVBusClient(this);

  auto *connectionDetails = new QWidget(this);
  auto *connectionLayout = new QVBoxLayout(connectionDetails);
  connectionLayout->setContentsMargins(0, 0, 0, 0);
  connectionLayout->setSpacing(0);
  statusBar()->addWidget(connectionDetails, 1);
  auto *connectionStatus = new QLabel(tr("Disconnected"), connectionDetails);
  connectionStatus->setObjectName(QStringLiteral("connectionStatus"));
  connectionStatus->setTextFormat(Qt::PlainText);
  connectionStatus->setWordWrap(true);
  connectionStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  connectionLayout->addWidget(connectionStatus);
  connect(TCPComm, &TCPClass::connectionStatusChanged, connectionStatus, &QLabel::setText);
  connect(TCPComm, &TCPClass::protocolError, connectionStatus, &QLabel::setText);
  auto *meterStatus = new QLabel(connectionDetails);
  meterStatus->setObjectName(QStringLiteral("powerMeterConnectionStatus"));
  meterStatus->setTextFormat(Qt::PlainText);
  meterStatus->setWordWrap(true);
  meterStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  meterStatus->hide();
  connectionLayout->addWidget(meterStatus);
  connect(busClient, &WMVBusClient::connectionStatusChanged, meterStatus,
          [this, meterStatus](const QString &message) {
              meterStatus->setVisible(settingsDialog->getPowerMeterEnabled());
              meterStatus->setText(tr("Power meter: %1").arg(message));
          });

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

	connect(actionReboot, SIGNAL(triggered()), this, SLOT(actionRebootTriggered()));
	connect(actionSettingsEdit, SIGNAL(triggered()), this, SLOT(actionSettingsEditTriggered()));
	connect(actionWindowsRotators, SIGNAL(triggered()), this, SLOT(WindowRotatorsTriggered()));
  connect(actionConnect, SIGNAL(triggered()), this, SLOT(actionConnectTriggered()));
	connect(actionDisconnect, SIGNAL(triggered()), this, SLOT(actionDisconnectTriggered()));
	connect(actionTerminal, SIGNAL(triggered()), this, SLOT(actionTerminalTriggered()));
  connect(actionKeypad, SIGNAL(triggered()), this, SLOT(actionKeypadTriggered()));
  connect(actionPowerMeter, SIGNAL(triggered()), this, SLOT(actionPowerMeterTriggered()));

	connect(comboBoxBand, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxBandIndexChanged(int)));

	connect(pushButtonTX1, SIGNAL(clicked()), this, SLOT(pushButtonTX1Clicked()));
	connect(pushButtonTX2, SIGNAL(clicked()), this, SLOT(pushButtonTX2Clicked()));
	connect(pushButtonTX3, SIGNAL(clicked()), this, SLOT(pushButtonTX3Clicked()));
	connect(pushButtonTX4, SIGNAL(clicked()), this, SLOT(pushButtonTX4Clicked()));
  connect(pushButtonRXAntEnable, SIGNAL(clicked()), this, SLOT(pushButtonRXAntEnableClicked()));

	connect(pushButtonMenu, SIGNAL(clicked()), this, SLOT(pushButtonMenuClicked()));
	connect(pushButtonMenuEnter, SIGNAL(clicked()), this, SLOT(pushButtonMenuEnterClicked()));
	connect(pushButtonMenuLeft, SIGNAL(clicked()), this, SLOT(pushButtonMenuLeftClicked()));
	connect(pushButtonMenuRight, SIGNAL(clicked()), this, SLOT(pushButtonMenuRightClicked()));
  connect(pushButtonSub, SIGNAL(clicked()), this, SLOT(pushButtonSubClicked()));

  connect(rotatorWindow, SIGNAL(quitProgram()), this, SLOT(quitProgram()));
  connect(rotatorWindow, SIGNAL(signalSelectRXAntenna(int)), this, SLOT(selectRXAntenna(int)));
  connect(rotatorWindow, SIGNAL(signalEnableRXAntenna()), this, SLOT(enableRXAntenna()));

  //Set the default pixmaps
  resetGUI();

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

  for (int bandIndex=0;bandIndex<9;bandIndex++) {
      settings.beginGroup(getBandName(bandIndex+1));

      int size = settings.beginReadArray("Ant");

      for (int i=0;i<size;i++) {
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
