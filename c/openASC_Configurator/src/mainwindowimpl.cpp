#include <QHeaderView>
#include <QDialogButtonBox>
#include <QSpinBox>
#include "busprogress.h"
#include "busscan.h"
#include <qmessagebox.h>
#include <qsettings.h>
#include <qfiledialog.h>
#include <QStringList>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QFormLayout>
#include <QGroupBox>
#include "../../../uC/front_panel/radio_interface.h"
#include <memory>
#include <vector>

#include "mainwindowimpl.h"
#include "submenuimpl.h"
#include "generic.h"
#include "bandclass.h"
#include "sequencerclass.h"
#include "radiointerfaceclass.h"
#include "commclass.h"
#include "rxantennaclass.h"
#include "settings.h"
#include "serialports.h"
#include "appearance.h"

#define STATUSBAR_MESSAGE_TIME 10000

// Block programmatic refresh signals, preserving each widget's previous state.
// This also prevents "all bands" updates while displaying one band's values.
class RefreshGuard {
    std::vector<std::unique_ptr<QSignalBlocker>> blockers;
public:
    explicit RefreshGuard(QWidget *root) {
        for(auto *child:root->findChildren<QWidget*>()) blockers.emplace_back(new QSignalBlocker(child));
    }
};

using namespace std;

void MainWindowImpl::listExtButtonFunctionsLoad() {
		listExtButtonFunctions << "None" << "Select RX Antenna 1" << "Select RX Antenna 2" << "Select RX Antenna 3" << "Select RX Antenna 4" << "Select RX Antenna 5"
                        << "Select RX Antenna 6" << "Select RX Antenna 7" << "Select RX Antenna 8" << "Select RX Antenna 9" << "Select RX Antenna 10"
                        << "Select RX Antenna 11" << "Select RX Antenna 12";

		listExtButtonFunctions << "Toggle TX antenna 1" << "Toggle TX antenna 2" << "Toggle TX antenna 3" << "Toggle TX antenna 4" << "Toggle RX antenna 1"
						<< "Toggle RX antenna 2" << "Toggle RX antenna 3" << "Toggle RX antenna 4";

		listExtButtonFunctions << "Toggle RX Ant mode" << "Toggle TX/RX Ant mode";

		listExtButtonFunctions << "Set Array dir 1" << "Set Array dir 2" << "Set Array dir 3" << "Set Array dir 4" << "Set Array dir 5" << "Set Array dir 6" << "Set Array dir 7" << "Set Array dir 8";
		listExtButtonFunctions << "Set Stack comb 1" << "Set Stack comb 2" << "Set Stack comb 3" << "Set Stack comb 4" << "Set Stack comb 5" << "Set Stack comb 6";


                listExtButtonFunctions << "Amp toggle ON/OFF" << "Amp toggle standby" << "Unused (choose amp segment)" << "Amp reset";

		listExtButtonFunctions << "Rotate last antenna CW" << "Rotate last antenna CCW" << "Rotator stop";

		listExtButtonFunctions << "Select band portion" << "Change band up" << "Change band down" << "Set RX Ant none";

                listExtButtonFunctions << "Unused (legacy amp selection 1)";
                listExtButtonFunctions << "Unused (legacy amp selection 2)";
                listExtButtonFunctions << "Unused (legacy amp selection 3)";
                listExtButtonFunctions << "Unused (legacy amp selection 4)";
                listExtButtonFunctions << "Unused (legacy amp selection 5)";
                listExtButtonFunctions << "Unused (legacy amp selection 6)";

                listExtButtonFunctions << "Amp tune to segment 1";
                listExtButtonFunctions << "Amp tune to segment 2";
                listExtButtonFunctions << "Amp tune to segment 3";
                listExtButtonFunctions << "Amp tune to segment 4";
                listExtButtonFunctions << "Amp tune to segment 5";
                listExtButtonFunctions << "Amp tune to segment 6";
        listExtButtonFunctions << "Rotate button" << "Sub button" << "Menu button"
            << "Knob clockwise" << "Knob counterclockwise" << "Knob press"
            << "Previous band segment" << "Next band segment";
        listExtButtonFunctions << "Select segment 1" << "Select segment 2" << "Select segment 3" << "Select segment 4" << "Select segment 5";

		comboBoxExtKeypadFunc->addItems(listExtButtonFunctions);
		comboBoxButtonAUX1->addItems(listExtButtonFunctions);
		comboBoxButtonAUX2->addItems(listExtButtonFunctions);
}

void MainWindowImpl::reloadCurrentRotatorProperties() {
    RefreshGuard refreshing(this);
	unsigned char index = comboBoxBand->currentIndex();
	
	unsigned char found = 0;
	
	//Go through all rotators and see if any index matches the one stored in the bandData class
	for (int i=0;i<rotators.getRotatorCount();i++) {
		if (rotators.getRotatorIndex(i) == bandData[index].getRotatorIndex(0)) {
			found = 1;
			comboBoxAntennaRotator1->setCurrentIndex(i+1);
		}
	}	
	
	if (found == 0)
		comboBoxAntennaRotator1->setCurrentIndex(0);
	
	//Go through all rotators and see if any index matches the one stored in the bandData class
	found = 0;
	for (int i=0;i<rotators.getRotatorCount();i++) {
		if (rotators.getRotatorIndex(i) == bandData[index].getRotatorIndex(1)) {
			found = 1;
			comboBoxAntennaRotator2->setCurrentIndex(i+1);
		}
	}
	
	if (found == 0)
		comboBoxAntennaRotator2->setCurrentIndex(0);
	
	//Go through all rotators and see if any index matches the one stored in the bandData class
	found = 0;
	for (int i=0;i<rotators.getRotatorCount();i++) {
		if (rotators.getRotatorIndex(i) == bandData[index].getRotatorIndex(2)) {
			found = 1;
			comboBoxAntennaRotator3->setCurrentIndex(i+1);
		}
	}
	
	if (found == 0)
		comboBoxAntennaRotator3->setCurrentIndex(0);
	
		//Go through all rotators and see if any index matches the one stored in the bandData class
	found = 0;
	for (int i=0;i<rotators.getRotatorCount();i++) {
		if (rotators.getRotatorIndex(i) == bandData[index].getRotatorIndex(3)) {
			found = 1;
			comboBoxAntennaRotator4->setCurrentIndex(i+1);
		}
	}
	
	if (found == 0)
		comboBoxAntennaRotator4->setCurrentIndex(0);
}

void MainWindowImpl::reloadAllRotatorProperties() {
    //Goes through all the rotators and compares with the band data information
    //and saves all into the band data variables to make sure its updated
    for (int bandIndex=0;bandIndex<BAND_MAX;bandIndex++) {
        for (int antIndex=0;antIndex<4;antIndex++) {
            for (int rotatorIndex=0;rotatorIndex < rotators.getRotatorCount(); rotatorIndex++)
                if (rotators.getRotatorIndex(rotatorIndex) == bandData[bandIndex].getRotatorIndex(antIndex)) {
                    bandData[bandIndex].setRotatorProperties(antIndex,rotators.getRotatorIndex(rotatorIndex), rotators.getRotatorAddress(rotatorIndex), rotators.getRotatorSubAddress(rotatorIndex), rotators.getRotatorStartHeading(rotatorIndex), rotators.getRotatorDegrees(rotatorIndex));                }
        }
    }
}

void MainWindowImpl::loadInitialGUIValues() {
    refreshSegments();
    RefreshGuard refreshing(this);
    checkBoxTXRXEnabled->setChecked(settingsClass.getTXRXEnabled());
    checkBoxSK3WButtons->setChecked(settingsClass.getSK3WButtons());
    checkBoxAllowBandFollowers->setChecked(settingsClass.getAllowBandFollowers());

	comboBoxBandCurrentIndexChanged(comboBoxBand->currentIndex());
	
	comboBoxSequencerSelectCurrentIndexChanged(comboBoxSequencerSelect->currentIndex());
	
	/* RADIO INTERFACE */
	comboBoxRadioType->setCurrentIndex(radioInterface.getRadioType());
	comboBoxRadioMode->setCurrentIndex(radioInterface.getRadioMode());
	comboBoxRadioBaudRate->setCurrentIndex(radioInterface.getBaudrate());
	comboBoxRadioStopbits->setCurrentIndex(radioInterface.getStopbits()==2 ? 1 : 0);
	spinBoxCIVAddress->setValue(radioInterface.getCIVAddress());
	sliderPollInterval->setValue(radioInterface.getPollInterval());
    checkBoxRadioNoPollDuringTX->setChecked(radioInterface.getNoPollDuringTX());
    sliderPollIntervalChanged(radioInterface.getPollInterval());
	groupBoxCAT->setChecked(radioInterface.getCATEnabled());
    comboBoxRXPreamp->setCurrentIndex(radioInterface.getRXPreamp()); refreshRXPreamp();
    comboBoxCATConnection->setCurrentIndex(radioInterface.getCATConnection());
    radioPowerCheck->setChecked(radioInterface.getPowerEnabled());
    frequencyPopup->setValue(radioInterface.getFrequencySeconds());
    segmentPopup->setValue(radioInterface.getSegmentSeconds());
    for(int i=0;i<BAND_MAX;++i) radioPower[i]->setValue(radioInterface.getBandPower(i));
    refreshRadioFeatures();
	comboBoxRadioSenseInput->setCurrentIndex(radioInterface.getSenseInput());
	
	checkBoxCombinationAllowed->setChecked(bandData[comboBoxBand->currentIndex()].getCombinationAllowed(comboBoxAntennaCombination->currentIndex()));	
	
	lineEditRXAntennaName1->setText(rxAntennas.getAntennaName(0));
	lineEditRXAntennaName2->setText(rxAntennas.getAntennaName(1));
	lineEditRXAntennaName3->setText(rxAntennas.getAntennaName(2));
	lineEditRXAntennaName4->setText(rxAntennas.getAntennaName(3));
	lineEditRXAntennaName5->setText(rxAntennas.getAntennaName(4));
	lineEditRXAntennaName6->setText(rxAntennas.getAntennaName(5));
	lineEditRXAntennaName7->setText(rxAntennas.getAntennaName(6));
	lineEditRXAntennaName8->setText(rxAntennas.getAntennaName(7));
	lineEditRXAntennaName9->setText(rxAntennas.getAntennaName(8));
	lineEditRXAntennaName10->setText(rxAntennas.getAntennaName(9));
    lineEditRXAntennaName11->setText(rxAntennas.getAntennaName(10));
    lineEditRXAntennaName12->setText(rxAntennas.getAntennaName(11));
	
	lineEditRXAntennaOutputs1->setText(rxAntennas.getAntennaOutputStr(0));
	lineEditRXAntennaOutputs2->setText(rxAntennas.getAntennaOutputStr(1));
	lineEditRXAntennaOutputs3->setText(rxAntennas.getAntennaOutputStr(2));
	lineEditRXAntennaOutputs4->setText(rxAntennas.getAntennaOutputStr(3));
	lineEditRXAntennaOutputs5->setText(rxAntennas.getAntennaOutputStr(4));
	lineEditRXAntennaOutputs6->setText(rxAntennas.getAntennaOutputStr(5));
	lineEditRXAntennaOutputs7->setText(rxAntennas.getAntennaOutputStr(6));
	lineEditRXAntennaOutputs8->setText(rxAntennas.getAntennaOutputStr(7));
	lineEditRXAntennaOutputs9->setText(rxAntennas.getAntennaOutputStr(8));
	lineEditRXAntennaOutputs10->setText(rxAntennas.getAntennaOutputStr(9));
    lineEditRXAntennaOutputs11->setText(rxAntennas.getAntennaOutputStr(10));
    lineEditRXAntennaOutputs12->setText(rxAntennas.getAntennaOutputStr(11));
	
	lineEditRXAntennaOutputStr160M->setText(rxAntennas.getBandOutputString(0));
	lineEditRXAntennaOutputStr80M->setText(rxAntennas.getBandOutputString(1));
	lineEditRXAntennaOutputStr40M->setText(rxAntennas.getBandOutputString(2));
	lineEditRXAntennaOutputStr30M->setText(rxAntennas.getBandOutputString(3));
    lineEditRXAntennaOutputStr60M->setText(rxAntennas.getBandOutputString(4));
	
	spinBoxNetworkAddress->setValue(settingsClass.getNetworkAddress());
	checkBoxNetworkIsMaster->setChecked(settingsClass.getDeviceIsMaster());
	spinBoxNetworkNrOfDevices->setValue(settingsClass.getNumberOfDevices());
	
	checkBoxPowerMeterAllBands->setChecked(false);
    comboBoxPowerMeterBand->setCurrentIndex(0);
	spinBoxPowerMeterAddress->setValue(settingsClass.getPowerMeterAddress(0));
	spinBoxPowerMeterRefPower->setValue(settingsClass.getPowerMeterRefPower(0));
    spinBoxPowerMeterFullScale->setValue(settingsClass.getPowerMeterFullScale(0));

	doubleSpinBoxPowerMeterSWR->setValue(settingsClass.getPowerMeterVSWRAlarm(0));
	spinBoxPowerMeterUpdateRateText->setValue(settingsClass.getPowerMeterUpdateRateText());
	spinBoxPowerMeterUpdateRateBargraph->setValue(settingsClass.getPowerMeterUpdateRateBargraph());
	spinBoxPowerMeterTextHold->setValue(settingsClass.getPowerMeterTextHold());
	spinBoxPowerMeterMarkerHold->setValue(settingsClass.getPowerMeterMarkerHold());
	spinBoxPowerMeterBarSamples->setValue(settingsClass.getPowerMeterBarSamples());

	if (settingsClass.getPTTInterlockInput() == 0)
			radioButtonPTTInterlockNone->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 1)
			radioButtonPTTInterlockInput1->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 2)
			radioButtonPTTInterlockInput2->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 3)
			radioButtonPTTInterlockInput3->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 4)
			radioButtonPTTInterlockInput4->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 5)
			radioButtonPTTInterlockInput5->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 6)
			radioButtonPTTInterlockInput6->setChecked(true);
	else if (settingsClass.getPTTInterlockInput() == 7)
			radioButtonPTTInterlockInput7->setChecked(true);

	comboBoxButtonAUX1->setCurrentIndex(extInput.getAUXFunc(1));
	comboBoxButtonAUX2->setCurrentIndex(extInput.getAUXFunc(2));
	comboBoxLEDAUX->setCurrentIndex(extInput.getAUXFunc(3));

	comboBoxRotatorsReload();

	/* Load amplifier information */
	groupBoxAmplifierControl->setChecked(settingsClass.getAmpControlEnabled());
	spinBoxAmplifierAddress->setValue(settingsClass.getAmpAddr());
	spinBoxAmplifierSubAddress->setValue(settingsClass.getAmpSubAddr());
	spinBoxAmplifierSegCount->setValue(settingsClass.getAmpBandSegmentCount());

	checkBoxAmplifierPowerControl->setChecked(settingsClass.getAmpFuncStatus(0));
	checkBoxAmplifierStandbyControl->setChecked(settingsClass.getAmpFuncStatus(1));
	checkBoxAmplifierBandControl->setChecked(settingsClass.getAmpFuncStatus(2));
	checkBoxAmplifierReset->setChecked(settingsClass.getAmpFuncStatus(3));
	checkBoxAmplifierTune->setChecked(settingsClass.getAmpFuncStatus(4));
    checkBoxAmplifierAntennaPresets->setChecked(settingsClass.getAmpFuncStatus(5));

    groupBoxEthernet->setChecked(settingsClass.getEthernetEnabled());
    lineEditEthernetIP->setText(settingsClass.getEthernetIPAddr());
    lineEditEthernetSubmask->setText(settingsClass.getEthernetSubmask());
    lineEditEthernetGateway->setText(settingsClass.getEthernetGateway());
    spinBoxEthernetPort->setValue(settingsClass.getEthernetPort());

    comboBoxStatusField->setCurrentIndex(settingsClass.getStatusFieldIndex());
    comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
    radioButtonInhibitPolarityActiveHigh->setChecked(inhibitActiveHigh);
    radioButtonInhibitPolarityActiveLow->setChecked(!inhibitActiveHigh);
}

void MainWindowImpl::pushButtonDefaultBandLimitsPressed() {
    bandData[comboBoxBand->currentIndex()].setDefaultBandLimits();
    refreshSegments();
}
void MainWindowImpl::refreshSegments() {
    RefreshGuard refreshing(this);
    auto &band=bandData[comboBoxBand->currentIndex()];
    spinBoxSegmentCount->setValue(band.getSegmentCount());
    for(int i=0;i<BAND_SEGMENT_MAX;++i) {
        for(int col=0;col<2;++col) {
            auto *spin=qobject_cast<QSpinBox*>(tableBandSegments->cellWidget(i,col));
            spin->setValue(col ? band.getSegmentHigh(i) : band.getSegmentLow(i));
            spin->setEnabled(i<band.getSegmentCount());
        }
        auto *outputs=qobject_cast<QLineEdit*>(tableBandSegments->cellWidget(i,2));
        outputs->setText(band.getSegmentOutputs(i)); outputs->setEnabled(i<band.getSegmentCount());
        auto *tune=tableBandSegments->cellWidget(i,3)->findChild<QCheckBox*>();
        tune->setChecked(band.getSegmentAmpTune(i)); tune->setEnabled(i<band.getSegmentCount());
    }
}
void MainWindowImpl::setupSegmentEditor() {
    for(auto *combo:{comboBoxBand,comboBoxPowerMeterBand}) {
        combo->insertItem(BAND_LEGACY_COUNT,"60m"); combo->insertItem(BAND_LEGACY_COUNT+1,"6m");
    }
    tableBandSegments->setRowCount(BAND_SEGMENT_MAX); tableBandSegments->setColumnCount(4);
    tableBandSegments->setHorizontalHeaderLabels({tr("From kHz"),tr("To kHz"),tr("Outputs (e.g. 2,3,4@5)"),tr("AMP TUNE")});
    tableBandSegments->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tableBandSegments->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);
    tableBandSegments->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Fixed);
    tableBandSegments->setColumnWidth(0,100); tableBandSegments->setColumnWidth(1,100);
    tableBandSegments->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tableBandSegments->setSelectionMode(QAbstractItemView::NoSelection);
    for(int i=0;i<BAND_SEGMENT_MAX;++i) {
        for(int col=0;col<2;++col) {
            auto *spin=new QSpinBox(tableBandSegments); spin->setRange(0,65535); spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
            spin->setObjectName(QString("segment%1%2").arg(i+1).arg(col ? "High" : "Low"));
            tableBandSegments->setCellWidget(i,col,spin);
            connect(spin,&QSpinBox::valueChanged,this,[this,i,col](int value) {
                auto &band=bandData[comboBoxBand->currentIndex()];
                if(col) band.setSegmentHigh(i,value); else band.setSegmentLow(i,value);
            });
        }
        auto *outputs=new QLineEdit(tableBandSegments);
        outputs->setObjectName(QString("segment%1Outputs").arg(i+1)); tableBandSegments->setCellWidget(i,2,outputs);
        connect(outputs,&QLineEdit::textChanged,this,[this,i](const QString &text) { bandData[comboBoxBand->currentIndex()].setSegmentOutputs(i,text); });
        auto *cell=new QWidget(tableBandSegments); auto *layout=new QHBoxLayout(cell);
        layout->setContentsMargins(0,0,0,0); layout->setAlignment(Qt::AlignCenter);
        auto *tune=new QCheckBox(cell); tune->setObjectName(QString("segment%1AmpTune").arg(i+1));
        tune->setToolTip(tr("Recall this preset when entering the segment or switching to Operate. The amplifier must be on and in Operate. Automatic selection requires fresh CAT data. A Select segment key overrides CAT. Each segment uses the shared A1 preset unless Antenna presets is checked."));
        layout->addWidget(tune); tableBandSegments->setCellWidget(i,3,cell);
        connect(tune,&QCheckBox::toggled,this,[this,i](bool enabled) { bandData[comboBoxBand->currentIndex()].setSegmentAmpTune(i,enabled); });
    }
    connect(spinBoxSegmentCount,&QSpinBox::valueChanged,this,[this](int value) {
        bandData[comboBoxBand->currentIndex()].setSegmentCount(value); refreshSegments();
    });
}

void MainWindowImpl::comboBoxBandCurrentIndexChanged(int index) {
    if(index<0) return;
    RefreshGuard refreshing(this);
    refreshSegments();
	comboBoxAntennaCombination->setCurrentIndex(0);

	
	lineEditAntennaName1->setText(bandData[index].getAntennaName(0));
	lineEditAntennaName2->setText(bandData[index].getAntennaName(1));
	lineEditAntennaName3->setText(bandData[index].getAntennaName(2));
	lineEditAntennaName4->setText(bandData[index].getAntennaName(3));
	
	lineEditAntennaOutputStr->setText(bandData[comboBoxBand->currentIndex()].getAntennaOutputStr(comboBoxAntennaCombination->currentIndex()));

	if (bandData[index].getCombinationAllowed(comboBoxAntennaCombination->currentIndex()))
		checkBoxCombinationAllowed->setChecked(true);
	else
		checkBoxCombinationAllowed->setChecked(false);

	
    QCheckBox *locks[]={ checkBoxBandLock160m,checkBoxBandLock80m,checkBoxBandLock40m,checkBoxBandLock30m,checkBoxBandLock20m,checkBoxBandLock17m,checkBoxBandLock15m,checkBoxBandLock12m,checkBoxBandLock10m,checkBoxBandLock60m,checkBoxBandLock6m };
    for(int i=0;i<BAND_MAX;++i) locks[i]->setChecked(bandData[index].getBandLockConf()&(1<<i));



    for(auto *button:{radioButtonAntennaDefault1,radioButtonAntennaDefault2,radioButtonAntennaDefault3,radioButtonAntennaDefault4}) {
        button->setAutoExclusive(false); button->setChecked(false); button->setAutoExclusive(true);
    }
    int defaultAntennaIndex = bandData[comboBoxBand->currentIndex()].getDefaultAntenna();
	
	if (defaultAntennaIndex == 0)
		radioButtonAntennaDefault1->setChecked(true);
	else if (defaultAntennaIndex == 1)
		radioButtonAntennaDefault2->setChecked(true);
	else if (defaultAntennaIndex == 2)
		radioButtonAntennaDefault3->setChecked(true);
	else if (defaultAntennaIndex == 3)
		radioButtonAntennaDefault4->setChecked(true);
	
    QCheckBox *submenus[]={checkBoxSubMenuEnabledAnt1,checkBoxSubMenuEnabledAnt2,checkBoxSubMenuEnabledAnt3,checkBoxSubMenuEnabledAnt4};
    for(int i=0;i<4;++i) submenus[i]->setChecked(bandData[index].getSubMenuType(i)!=SUBMENU_NONE);

	reloadCurrentRotatorProperties();
}

void MainWindowImpl::comboBoxAntennaCombinationCurrentIndexChanged(int index) {
    if(index<0) return;
    RefreshGuard refreshing(this);
	if (index < 15) {
		lineEditAntennaOutputStr->setEnabled(true);
		lineEditAntennaOutputStr->setText(bandData[comboBoxBand->currentIndex()].getAntennaOutputStr(index));
	}
	else {
		lineEditAntennaOutputStr->setEnabled(false);
		lineEditAntennaOutputStr->clear();
	}

	checkBoxCombinationAllowed->setChecked(bandData[comboBoxBand->currentIndex()].getCombinationAllowed(comboBoxAntennaCombination->currentIndex()));
}

void MainWindowImpl::lineEditAntennaName1Changed(QString str) {
	if (str.length() <= ANTENNA_TEXT_SIZE)
		bandData[comboBoxBand->currentIndex()].setAntennaName(0,str);
	else {
		QMessageBox::warning(0,"Warning!","Too many characters entered!");
		lineEditAntennaName1->setText(bandData[comboBoxBand->currentIndex()].getAntennaName(0));
	}
}

void MainWindowImpl::lineEditAntennaName2Changed(QString str) {
	if (str.length() <= ANTENNA_TEXT_SIZE)
		bandData[comboBoxBand->currentIndex()].setAntennaName(1,str);
	else {
		QMessageBox::warning(0,"Warning!","Too many characters entered!");
		lineEditAntennaName2->setText(bandData[comboBoxBand->currentIndex()].getAntennaName(0));
	}
}

void MainWindowImpl::lineEditAntennaName3Changed(QString str) {
	if (str.length() <= ANTENNA_TEXT_SIZE)
		bandData[comboBoxBand->currentIndex()].setAntennaName(2,str);
	else {
		QMessageBox::warning(0,"Warning!","Too many characters entered!");
		lineEditAntennaName3->setText(bandData[comboBoxBand->currentIndex()].getAntennaName(0));
	}
}

void MainWindowImpl::lineEditAntennaName4Changed(QString str) {
	if (str.length() <= ANTENNA_TEXT_SIZE)
		bandData[comboBoxBand->currentIndex()].setAntennaName(3,str);
	else {
		QMessageBox::warning(0,"Warning!","Too many characters entered!");
		lineEditAntennaName4->setText(bandData[comboBoxBand->currentIndex()].getAntennaName(0));
	}
}

void MainWindowImpl::checkBoxCombinationAllowedClicked(bool state) {
	bandData[comboBoxBand->currentIndex()].setCombinationAllowed(comboBoxAntennaCombination->currentIndex(),state);
}

void MainWindowImpl::lineEditAntennaOutputStrChanged(QString str) {
	if (strIsValidOutputStr(str)) {
		bandData[comboBoxBand->currentIndex()].setAntennaOutputStr(comboBoxAntennaCombination->currentIndex(),str);
	}
	else {		
		lineEditAntennaOutputStr->setText(bandData[comboBoxBand->currentIndex()].getAntennaOutputStr(comboBoxAntennaCombination->currentIndex()));
	}	
}

void MainWindowImpl::collectGUIValues() {
    preferredPort=selectedSerialPort(comboBoxDevicePort);
    settingsClass.setEthernetEnabled(true);
    settingsClass.setEthernetIPAddr(lineEditEthernetIP->text());
    settingsClass.setEthernetSubmask(lineEditEthernetSubmask->text());
    settingsClass.setEthernetGateway(lineEditEthernetGateway->text());
    settingsClass.setEthernetPort(spinBoxEthernetPort->value());
    reloadAllRotatorProperties();
}
void MainWindowImpl::applyDocument(const ConfigDocument &document) {
    const auto currentPort=selectedSerialPort(comboBoxDevicePort);
    static_cast<ConfigDocument&>(*this)=document;
    if(preferredPort.isEmpty()) preferredPort=currentPort;
    if(!serialPort.isOpen() && !preferredPort.isEmpty()) {
        comboBoxDevicePort->setCurrentIndex(-1);
        comboBoxDevicePort->setEditText(preferredPort);
        refreshSerialPorts(comboBoxDevicePort);
    }
    loadInitialGUIValues();
}
bool MainWindowImpl::loadFromFile(const QString &path,QString &error) {
    if(path.isEmpty()) return false;
    QSettings settings(path,QSettings::IniFormat);
    ConfigDocument candidate;
    if(!candidate.load(settings,error)) return false;
    applyDocument(candidate); configFile=path; return true;
}
bool MainWindowImpl::saveToFile(const QString &path,QString &error) {
    if(path.isEmpty()) return false;
    collectGUIValues();
    if(!validate(error)) return false;
    // Serialize locally: QTemporaryDir requests an explicit owner on Windows,
    // which a network share may reject even when ordinary file writes work.
    // QSaveFile below still stages the final replacement beside the destination.
    QTemporaryDir temporary;
    if(!temporary.isValid()) { error=tr("Could not create a temporary folder: %1").arg(temporary.errorString()); return false; }
    const QString tempPath=temporary.filePath("settings.ini");
    {
        QSettings settings(tempPath,QSettings::IniFormat);
        ConfigDocument::save(settings); settings.sync();
        if(settings.status()!=QSettings::NoError) { error="Could not serialize the configuration."; return false; }
    }
    QFile source(tempPath);
    if(!source.open(QIODevice::ReadOnly)) { error=tr("Could not read the temporary settings file: %1").arg(source.errorString()); return false; }
    const auto data=source.readAll();
    if(source.error()!=QFileDevice::NoError) { error=tr("Could not read the temporary settings file: %1").arg(source.errorString()); return false; }
    QSaveFile target(path);
    if(!target.open(QIODevice::WriteOnly) || target.write(data)!=data.size() || !target.commit()) {
        error=tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path),target.errorString()); return false;
    }
    configFile=path; return true;
}
void MainWindowImpl::actionSaveTriggered() {
    QString path=QFileDialog::getSaveFileName(this,tr("Save configuration"),configFile,tr("Config file (*.ini *.INI);;All Files (*)"));
    if(path.isEmpty()) return;
    if(QFileInfo(path).suffix().isEmpty()) path+=".ini";
    QString error;
    if(!saveToFile(path,error)) QMessageBox::warning(this,tr("Cannot save settings"),error);
    else statusbar->showMessage(tr("Saved configuration to: ")+path,STATUSBAR_MESSAGE_TIME);
}
void MainWindowImpl::actionOpenTriggered() {
    const auto path=QFileDialog::getOpenFileName(this,tr("Open configuration"),configFile,tr("Config file (*.ini *.INI);;All Files (*)"));
    if(path.isEmpty()) return;
    QString error;
    if(!loadFromFile(path,error)) QMessageBox::warning(this,tr("Cannot load settings"),error);
    else {
        statusbar->showMessage(tr("Loaded configuration from: ")+path,STATUSBAR_MESSAGE_TIME);
        if(!error.isEmpty()) QMessageBox::warning(this,tr("Settings need correction"),error+tr("\nThe file is open for editing. No settings have been sent to the box."));
    }
}
void MainWindowImpl::actionQuitTriggered() { close(); }
void MainWindowImpl::actionExitConfModeTriggered() {
    if(serialPort.isOpen() && !serialPort.isBusy() && !readback.isActive()) {
        serialPort.addTXMessage(CTRL_REBOOT,0,nullptr);
        statusbar->showMessage(tr("Leaving configuration mode…"));
    }
}
void MainWindowImpl::actionConnectTriggered() {
    if(serialPort.isBusy()) return;
    if(selectedSerialPort(comboBoxDevicePort).isEmpty()) { QMessageBox::information(this,tr("Select serial port"),tr("Choose a serial port first.")); return; }
    if(serialPort.openPort(selectedSerialPort(comboBoxDevicePort))) QMessageBox::critical(this,tr("Serial port error"),serialPort.errorString());
    else addDebugLine(tr("Serial port opened: ")+selectedSerialPort(comboBoxDevicePort));
    updateTransferState();
}
void MainWindowImpl::actionDisconnectTriggered() {
    if(serialPort.isBusy() || readback.isActive()) serialPort.cancel(); else serialPort.closePort();
    updateTransferState();
    statusbar->showMessage(tr("Serial port connection closed"),STATUSBAR_MESSAGE_TIME);
}
void MainWindowImpl::beginTransfer(const QString &title) {
    transferTime.start();
    if(!transferProgress) {
        transferProgress=new QProgressDialog(this);
        transferProgress->setWindowModality(Qt::WindowModal);
        transferProgress->setMinimumDuration(0);
        transferProgress->setAutoClose(false); transferProgress->setAutoReset(false);
        connect(transferProgress,&QProgressDialog::canceled,&serialPort,&CommClass::cancel);
    }
    transferProgress->setLabelText(title); transferProgress->setRange(0,0); transferProgress->show();
}
void MainWindowImpl::actionReadSettingsTriggered() {
    if(!serialPort.isOpen() || serialPort.isBusy() || readback.isActive()) return;
    beginTransfer(tr("Reading settings from the box…")); readback.start(); updateTransferState();
}
void MainWindowImpl::actionSendSettingsTriggered() {
    if(!serialPort.isOpen() || serialPort.isBusy() || readback.isActive()) return;
    collectGUIValues(); QString error;
    if(!validate(error)) { QMessageBox::warning(this,tr("Check settings"),error); return; }
    beginTransfer(tr("Writing settings to the box…"));
    ConfigDocument::send(serialPort); updateTransferState();
}
void MainWindowImpl::actionGetFirmwareRevTriggered() {
    if(serialPort.isOpen() && !serialPort.isBusy() && !readback.isActive()) serialPort.addTXMessage(CTRL_GET_FIRMWARE_REV,0,nullptr);
}
void MainWindowImpl::updateBusFirmware() {
    if(!serialPort.isOpen() || serialPort.isBusy() || readback.isActive() || firmware.isActive() || busUpdate.isActive()) return;
    BusScanDialog scan(serialPort,this);
    scan.scan();
    if(scan.exec()!=QDialog::Accepted || !serialPort.isOpen() || serialPort.isBusy()) return;
    const auto path=QFileDialog::getOpenFileName(this,tr("Update bus unit"),{},tr("openASC firmware (*.ascfw)"));
    if(path.isEmpty()) return;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { QMessageBox::warning(this,tr("Update bus unit"),file.errorString()); return; }
    const auto image=file.read(FW_MB_BOOT+1);
    const auto error=BusUpdate::validate(image);
    if(!error.isEmpty()) { QMessageBox::warning(this,tr("Update bus unit"),error); return; }
    const quint8 profile=quint8(image[5]);
    if(!scan.recovering() && (profile!=scan.profile() || !gw_target_valid(profile,scan.address()))) {
        QMessageBox::warning(this,tr("Update bus unit"),
            tr("Unit %1 requires a %2 image. No transfer was started.").arg(scan.address()).arg(BusUpdate::boardName(scan.profile())));
        return;
    }
    const bool sj2w=profile==FW_GENIO_SJ2W;
    QDialog confirm(this);
    confirm.setWindowTitle(tr("Update a unit on the openASC bus"));
    QFormLayout form(&confirm);
    QSpinBox target;
    target.setRange(sj2w ? 10 : 2,sj2w ? 25 : 15);
    QLineEdit list;
    list.setPlaceholderText(tr("All addresses, including the connected panel and target"));
    if(!scan.recovering()) {
        target.setValue(scan.address()); target.setReadOnly(true);
        target.setButtonSymbols(QAbstractSpinBox::NoButtons);
        list.setText(scan.addresses()); list.setReadOnly(true);
    }
    auto *instructions=new QLabel(scan.recovering() ?
        tr("Recovery requires the original target and complete address list, including this panel and any silent unit in its bootloader.") :
        tr("Confirm every station address. Powered-off or silent units can be missing. If the list is incomplete, cancel and rescan."));
    instructions->setWordWrap(true);
    instructions->setMinimumWidth(505);
    form.addRow(instructions);
    form.addRow(tr("Board"),new QLabel(BusUpdate::boardName(profile)));
    auto *filename=new QLabel(QFileInfo(path).fileName());
    filename->setTextFormat(Qt::PlainText);
    form.addRow(tr("File"),filename);
    const auto checksum=fw_get(reinterpret_cast<const uint8_t *>(image.constData())+12);
    form.addRow(tr("File CRC-32"),new QLabel(QString("%1").arg(checksum,8,16,QChar('0')).toUpper()));
    form.addRow(tr("Target address"),&target);
    form.addRow(tr("Station addresses"),&list);
    auto *advice=new QLabel(tr("Isolate RF and release all PTT inputs. Stop motion and power down the target amplifier. "
        "Controls will be held across the station. A failed transfer can leave the station inhibited until recovery."));
    advice->setWordWrap(true);
    form.addRow(advice);
    QCheckBox acknowledge(tr("The station is off air and the list is complete."));
    form.addRow(&acknowledge);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons.button(QDialogButtonBox::Ok)->setText(tr("Start update"));
    auto check=[&] {
        const auto entries=BusUpdate::addresses(list.text());
        buttons.button(QDialogButtonBox::Ok)->setEnabled(acknowledge.isChecked() && entries.contains(char(target.value())));
    };
    connect(&list,&QLineEdit::textChanged,&confirm,check);
    connect(&target,&QSpinBox::valueChanged,&confirm,check);
    connect(&acknowledge,&QCheckBox::toggled,&confirm,check);
    connect(&buttons,&QDialogButtonBox::accepted,&confirm,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&confirm,&QDialog::reject);
    form.addRow(&buttons);
    check();
    if(confirm.exec()!=QDialog::Accepted) return;
    const auto entries=BusUpdate::addresses(list.text());
    if(!busDialog) {
        busDialog=new QDialog(this);
        busDialog->setWindowTitle(tr("openASC bus update"));
        busDialog->setWindowModality(Qt::WindowModal);
        auto *layout=new QVBoxLayout(busDialog);
        layout->setContentsMargins(0,0,0,0);
        layout->addWidget(busProgress=new BusProgress(busDialog));
        connect(busDialog,&QDialog::rejected,this,[this] {
            if(busUpdate.isActive()) serialPort.abort(tr("Bus transfer interrupted. Keep the station off air. "
                "Reconnect and repeat with the same image, target and station list to recover."));
        });
    }
    busProgress->setBoard(profile,target.value(),QFileInfo(path).fileName());
    busProgress->setProgress(GW_IDLE,0,entries.size(),0,(image.size()-FW_HEADER+255)/256);
    transferTime.start();
    if(!busUpdate.start(image,target.value(),entries)) {
        QMessageBox::warning(this,tr("Update bus unit"),tr("Check the serial connection, target address and station list."));
        return;
    }
    busDialog->adjustSize();
    busDialog->show();
    updateTransferState();
}
void MainWindowImpl::updateFirmware(quint8 target,bool isolated) {
    if(!serialPort.isOpen() || serialPort.isBusy() || readback.isActive() || firmware.isActive() || busUpdate.isActive()) return;
    const auto board=target==FW_FRONT ? tr("Front panel") : tr("Motherboard");
    const auto title=isolated ? tr("USB recovery — %1") : tr("Update %1 — enter live setup before selecting the file");
    const auto path=QFileDialog::getOpenFileName(this,title.arg(board),{},
                                                 tr("openASC firmware (*.ascfw)"));
    if(path.isEmpty()) return;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { QMessageBox::warning(this,board,file.errorString()); return; }
    const auto image=file.read(FW_FRONT_BOOT+1);
    const auto error=FirmwareUpdate::validate(image,target);
    if(!error.isEmpty()) { QMessageBox::warning(this,board,error); return; }
    if(!serialPort.isOpen() || serialPort.isBusy()) return;
    if(!isolated) {
        BusScanDialog check(serialPort,this);
        check.checkBoxFirmware(path,image);
        if(!serialPort.isOpen() || check.exec()!=QDialog::Accepted) return;
        if(!serialPort.isOpen() || serialPort.isBusy()) return;
    }
    const auto checksum=fw_get(reinterpret_cast<const uint8_t *>(image.constData())+12);
    auto prompt=tr("Install %1 on the %2 via %3?\n\n%4 bytes   ·   CRC32 %5\n\n"
                         "Take the station off air, isolate radio and amplifier keying and release PTT. Stop CAT software. "
                         "Both boards need the one-time ISP installation. Bus service will pause. Keep power and USB connected until verification finishes.")
        .arg(QFileInfo(path).fileName(),board,selectedSerialPort(comboBoxDevicePort))
        .arg(image.size()-FW_HEADER).arg(checksum,8,16,QChar('0'));
    if(isolated) prompt.prepend(tr("Bus compatibility has NOT been checked. Use only for an isolated box or USB bootloader recovery. "
                                   "Keep the box disconnected from the bus until all boards are verified.\n\n"));
    if(QMessageBox::question(this,tr("Install firmware"),prompt,QMessageBox::Yes|QMessageBox::Cancel,
                             QMessageBox::Cancel)!=QMessageBox::Yes) return;
    if(!serialPort.isOpen() || serialPort.isBusy()) return;
    beginTransfer(board);
    if(!firmware.start(image,target)) transferProgress->hide();
    updateTransferState();
}
void MainWindowImpl::updateTransferState() {
    const bool busy=serialPort.isBusy() || readback.isActive() || firmware.isActive() || busUpdate.isActive(), connected=serialPort.isOpen();
    if(busDialog && !busUpdate.isActive()) busDialog->hide();
    updateMenu->setEnabled(connected && !busy);
    actionScanBus->setEnabled(connected && !busy);
    actionEnterSetup->setEnabled(connected && !busy);
    comboBoxDevicePort->setEnabled(!connected && !busy); pushButtonRefreshPorts->setEnabled(!connected && !busy);
    actionConnect->setEnabled(!connected && !busy); actionDisconnect->setEnabled(connected);
    actionSendSettings->setEnabled(connected && !busy); actionReadSettings->setEnabled(connected && !busy);
    actionGetFirmwareRev->setEnabled(connected && !busy); actionExitConfMode->setEnabled(connected && !busy);
    actionOpen->setEnabled(!busy); actionSave->setEnabled(!busy); actionNew_2->setEnabled(!busy);
    tabWidgetSettings->setEnabled(!busy);
    if(!busy && transferProgress) transferProgress->hide();
}

void MainWindowImpl::addDebugLine(QString str) {
    qInfo().noquote() << str;
}

void MainWindowImpl::groupBoxSequencerPTTRadioClicked(bool state) {
	if (comboBoxSequencerSelect->currentIndex() == 0) {
		sequencerFootswitch.setRadioPTTEnabled(state);
	}
	else if (comboBoxSequencerSelect->currentIndex() == 1) {
		sequencerComputer.setRadioPTTEnabled(state);
	}
	else if (comboBoxSequencerSelect->currentIndex() == 2) {
		sequencerRadioSense.setRadioPTTEnabled(state);
	}
}

void MainWindowImpl::groupBoxSequencerPTTAmpClicked(bool state) {
	if (comboBoxSequencerSelect->currentIndex() == 0) {
		sequencerFootswitch.setAmpPTTEnabled(state);
	}
	else if (comboBoxSequencerSelect->currentIndex() == 1) {
		sequencerComputer.setAmpPTTEnabled(state);
	}
	else if (comboBoxSequencerSelect->currentIndex() == 2) {
		sequencerRadioSense.setAmpPTTEnabled(state);
	}
}

void MainWindowImpl::groupBoxSequencerInhibitClicked(bool state) {
	if (comboBoxSequencerSelect->currentIndex() == 0) {
		sequencerFootswitch.setInhibitEnabled(state);
	}
	else if (comboBoxSequencerSelect->currentIndex() == 1) {
		sequencerComputer.setInhibitEnabled(state);
	}
    else if(comboBoxSequencerSelect->currentIndex()==2) sequencerRadioSense.setInhibitEnabled(state);
}

void MainWindowImpl::comboBoxSequencerSelectCurrentIndexChanged(int index) {
    if(index<0) return;
    RefreshGuard refreshing(this);
	if (index == 0) {
		groupBoxSequencer->setTitle("Footswitch");
		
		spinBoxSequencerPTTRadioPreDelay->setValue(sequencerFootswitch.getRadioPreDelay());
		spinBoxSequencerPTTRadioPostDelay->setValue(sequencerFootswitch.getRadioPostDelay());
		spinBoxSequencerPTTAmpPreDelay->setValue(sequencerFootswitch.getAmpPreDelay());
		spinBoxSequencerPTTAmpPostDelay->setValue(sequencerFootswitch.getAmpPostDelay());
		spinBoxSequencerInhibitPredelay->setValue(sequencerFootswitch.getInhibitPreDelay());
		spinBoxSequencerInhibitPostdelay->setValue(sequencerFootswitch.getInhibitPostDelay());
		spinBoxSequencerAntennaPostDelay->setValue(sequencerFootswitch.getAntennaPostDelay());
		
		groupBoxSequencerPTTRadio->setChecked(sequencerFootswitch.getRadioPTTEnabled());
		groupBoxSequencerPTTAmp->setChecked(sequencerFootswitch.getAmpPTTEnabled());
		groupBoxSequencerInhibitEnabled->setChecked(sequencerFootswitch.getInhibitEnabled());
		
		groupBoxSequencerInhibitEnabled->setEnabled(true);
	}
	else if (index == 1) {
		groupBoxSequencer->setTitle("Computer");
		
		spinBoxSequencerPTTRadioPreDelay->setValue(sequencerComputer.getRadioPreDelay());
		spinBoxSequencerPTTRadioPostDelay->setValue(sequencerComputer.getRadioPostDelay());
		spinBoxSequencerPTTAmpPreDelay->setValue(sequencerComputer.getAmpPreDelay());
		spinBoxSequencerPTTAmpPostDelay->setValue(sequencerComputer.getAmpPostDelay());
		spinBoxSequencerInhibitPredelay->setValue(sequencerComputer.getInhibitPreDelay());
		spinBoxSequencerInhibitPostdelay->setValue(sequencerComputer.getInhibitPostDelay());
		spinBoxSequencerAntennaPostDelay->setValue(sequencerComputer.getAntennaPostDelay());
		
		groupBoxSequencerPTTRadio->setChecked(sequencerComputer.getRadioPTTEnabled());
		groupBoxSequencerPTTAmp->setChecked(sequencerComputer.getAmpPTTEnabled());
		groupBoxSequencerInhibitEnabled->setChecked(sequencerComputer.getInhibitEnabled());		
		
		groupBoxSequencerInhibitEnabled->setEnabled(true);
	}
	else if (index == 2) {
		groupBoxSequencer->setTitle("Radio sense");

		spinBoxSequencerPTTRadioPreDelay->setValue(sequencerRadioSense.getRadioPreDelay());
		spinBoxSequencerPTTRadioPostDelay->setValue(sequencerRadioSense.getRadioPostDelay());
		spinBoxSequencerPTTAmpPreDelay->setValue(sequencerRadioSense.getAmpPreDelay());
		spinBoxSequencerPTTAmpPostDelay->setValue(sequencerRadioSense.getAmpPostDelay());
		spinBoxSequencerAntennaPostDelay->setValue(sequencerRadioSense.getAntennaPostDelay());
		
		groupBoxSequencerPTTRadio->setChecked(sequencerRadioSense.getRadioPTTEnabled());
		groupBoxSequencerPTTAmp->setChecked(sequencerRadioSense.getAmpPTTEnabled());
			
		spinBoxSequencerInhibitPredelay->setValue(sequencerRadioSense.getInhibitPreDelay());
		spinBoxSequencerInhibitPostdelay->setValue(sequencerRadioSense.getInhibitPostDelay());
		groupBoxSequencerInhibitEnabled->setChecked(sequencerRadioSense.getInhibitEnabled());
		
		groupBoxSequencerInhibitEnabled->setEnabled(true);
	}
	
	checkBoxPTTInputFootswitch->setChecked(sequencerFootswitch.getInputEnabled());
	checkBoxPTTInputRadioSense->setChecked(sequencerRadioSense.getInputEnabled());
	checkBoxPTTInputComputerRTS->setChecked(sequencerComputer.getInputEnabled());
	checkBoxPTTInputRadioSenseInverted->setChecked(sequencerRadioSense.getInputInverted());
	checkBoxPTTInputComputerRTSInverted->setChecked(sequencerComputer.getInputInverted());	
}

void MainWindowImpl::spinBoxSequencerPTTRadioPreDelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setRadioPreDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setRadioPreDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 2)
		sequencerRadioSense.setRadioPreDelay(value);
}

void MainWindowImpl::spinBoxSequencerPTTRadioPostDelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setRadioPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setRadioPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 2)
		sequencerRadioSense.setRadioPostDelay(value);
}

void MainWindowImpl::spinBoxSequencerPTTAmpPreDelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setAmpPreDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setAmpPreDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 2)
		sequencerRadioSense.setAmpPreDelay(value);
}

void MainWindowImpl::spinBoxSequencerPTTAmpPostDelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setAmpPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setAmpPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 2)
		sequencerRadioSense.setAmpPostDelay(value);
}

void MainWindowImpl::spinBoxSequencerInhibitPredelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setInhibitPreDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setInhibitPreDelay(value);
    else if(comboBoxSequencerSelect->currentIndex()==2) sequencerRadioSense.setInhibitPreDelay(value);
}

void MainWindowImpl::spinBoxSequencerInhibitPostdelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setInhibitPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setInhibitPostDelay(value);
    else if(comboBoxSequencerSelect->currentIndex()==2) sequencerRadioSense.setInhibitPostDelay(value);
}

void MainWindowImpl::spinBoxSequencerAntennaPostDelayValueChanged(int value) {
	if (comboBoxSequencerSelect->currentIndex() == 0)
		sequencerFootswitch.setAntennaPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 1)
		sequencerComputer.setAntennaPostDelay(value);
	else if (comboBoxSequencerSelect->currentIndex() == 2)
		sequencerRadioSense.setAntennaPostDelay(value);
}

void MainWindowImpl::checkBoxPTTInputFootswitchClicked(bool state) {
	sequencerFootswitch.setInputEnabled(state);
}

void MainWindowImpl::checkBoxPTTInputComputerRTSClicked(bool state) {
	sequencerComputer.setInputEnabled(state);
}

void MainWindowImpl::checkBoxPTTInputRadioSenseClicked(bool state) {
	sequencerRadioSense.setInputEnabled(state);
}

void MainWindowImpl::checkBoxPTTInputComputerRTSInvertedClicked(bool state) {
	sequencerComputer.setInputInverted(state);
}

void MainWindowImpl::checkBoxPTTInputRadioSenseInvertedClicked(bool state) {
	sequencerRadioSense.setInputInverted(state);
}

void MainWindowImpl::radioButtonInhibitPolarityActiveLowClicked(bool state) {
	if(state) inhibitActiveHigh=false;
}

void MainWindowImpl::radioButtonInhibitPolarityActiveHighClicked(bool state) {
	if(state) inhibitActiveHigh=true;
}

void MainWindowImpl::comboBoxRadioTypeCurrentIndexChanged(int index) {
    if(index>=0) radioInterface.setRadioType(index);
    refreshRXPreamp();
}
void MainWindowImpl::refreshRXPreamp() {
    const bool supported=radioInterface.getRadioType()==RADIO_MODEL_FTDX101 || radioInterface.getRadioType()==RADIO_MODEL_ELECRAFT_K3;
    // Keep Disabled available when changing to another profile or turning CAT off.
    auto *model=qobject_cast<QStandardItemModel*>(comboBoxRXPreamp->model());
    if(model) for(int i=1;i<4;++i) model->item(i)->setEnabled(supported && radioInterface.getCATEnabled());
    refreshRadioFeatures();
}
void MainWindowImpl::refreshRadioFeatures() {
    if(!radioPowerCheck) return;
    const bool yaesu=radioInterface.getRadioType()==RADIO_MODEL_FTDX101;
    const bool k3=radioInterface.getRadioType()==RADIO_MODEL_ELECRAFT_K3;
    // Keep an imported enabled policy visible/editable so it can be disabled
    // after changing models. Validation prevents sending unsupported settings.
    radioPowerCheck->setEnabled(radioInterface.getPowerEnabled() || ((yaesu || k3) && radioInterface.getCATEnabled()));
    radioPowerHelp->setText(yaesu ? tr("FTDX101D: 5–100 W. FTDX101MP: 5–200 W. A level above the radio's limit will fail verification and keep PTT inhibited.") :
        k3 ? tr("K3: 1–110 W, within the radio's active power range. QRP/PA bypass is preserved. Transverter power in mW is not supported.") :
        tr("Power control is available for FTDX101D/MP and Elecraft K3 with CAT enabled."));
}
void MainWindowImpl::setupRadioFeatures() {
    auto *page=new QWidget(tabWidgetSettings); page->setObjectName("tabRadioFeatures");
    auto *columns=new QHBoxLayout(page);
    auto *powerGroup=new QGroupBox(tr("Radio power at band changes"),page);
    auto *powerLayout=new QVBoxLayout(powerGroup);
    radioPowerCheck=new QCheckBox(tr("Enable automatic radio power setting"),powerGroup);
    radioPowerCheck->setObjectName("checkBoxRadioPowerEnabled"); powerLayout->addWidget(radioPowerCheck);
    radioPowerHelp=new QLabel(powerGroup); radioPowerHelp->setWordWrap(true); powerLayout->addWidget(radioPowerHelp);
    auto *table=new QTableWidget(BAND_MAX,2,powerGroup); table->setObjectName("tableRadioPower");
    table->setHorizontalHeaderLabels({tr("Band"),tr("Radio power")}); table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch); table->setSelectionMode(QAbstractItemView::NoSelection);
    for(int i=0;i<BAND_MAX;++i) {
        auto *label=new QTableWidgetItem(bandData[i].getBandName()); label->setFlags(Qt::ItemIsEnabled); table->setItem(i,0,label);
        auto *spin=radioPower[i]=new QSpinBox(table); spin->setObjectName(QString("spinBoxRadioPower%1").arg(i));
        spin->setRange(0,200); spin->setSuffix(tr(" W")); spin->setSpecialValueText(tr("Unchanged"));
        spin->setToolTip(tr("Zero leaves this band's radio power unchanged. Other values are verified after a band change. Later changes on the radio are left alone."));
        table->setCellWidget(i,1,spin); table->setRowHeight(i,qMax(28,spin->sizeHint().height()+4));
        connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[this,i](int value) { radioInterface.setBandPower(i,value); });
    }
    powerLayout->addWidget(table,1);
    auto *powerNote=new QLabel(tr("PTT stays inhibited until the radio confirms the setting. The box menu can disable the feature, retry verification, or edit the current band's saved power."),powerGroup);
    powerNote->setWordWrap(true); powerLayout->addWidget(powerNote);
    auto *statusGroup=new QGroupBox(tr("Front-panel status field"),page);
    auto *statusLayout=new QVBoxLayout(statusGroup); auto *form=new QFormLayout;
    frequencyPopup=new QSpinBox(statusGroup); frequencyPopup->setObjectName("spinBoxFrequencyPopupSeconds");
    segmentPopup=new QSpinBox(statusGroup); segmentPopup->setObjectName("spinBoxSegmentPopupSeconds");
    for(auto *spin:{frequencyPopup,segmentPopup}) { spin->setRange(0,60); spin->setSuffix(tr(" s")); spin->setSpecialValueText(tr("Disabled")); }
    form->addRow(tr("Frequency change:"),frequencyPopup); form->addRow(tr("Manual segment:"),segmentPopup); statusLayout->addLayout(form);
    auto *statusNote=new QLabel(tr("Show frequency temporarily after tuning, then restore the normal status field. For permanent frequency, select Radio CAT frequency under Misc.\n\nAssign Previous band segment and Next band segment to AUX buttons under External control. These select relays without sending a frequency command to the radio.\n\nWith BCD band decoding and CAT enabled, BCD chooses the band and matching CAT frequency chooses the segment. Missing CAT keeps the last segment; a new BCD band starts at segment 1 until matching CAT arrives."),statusGroup);
    statusNote->setWordWrap(true); statusLayout->addWidget(statusNote); statusLayout->addStretch();
    columns->addWidget(powerGroup,1); columns->addWidget(statusGroup,1);
    tabWidgetSettings->insertTab(1,page,tr("Radio features"));
    connect(radioPowerCheck,&QCheckBox::toggled,this,[this](bool value) { radioInterface.setPowerEnabled(value); refreshRadioFeatures(); });
    connect(frequencyPopup,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int value) { radioInterface.setFrequencySeconds(value); });
    connect(segmentPopup,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int value) { radioInterface.setSegmentSeconds(value); });
    refreshRadioFeatures();
}

void MainWindowImpl::groupBoxCATClicked(bool state) {
		radioInterface.setCATEnable(state);
        refreshRXPreamp();
}

void MainWindowImpl::comboBoxRadioSenseInputCurrentIndexChanged(int index) {
		radioInterface.setSenseInput(index);
}

void MainWindowImpl::comboBoxRadioModeCurrentIndexChanged(int index) {
	radioInterface.setRadioMode(index);
}

void MainWindowImpl::comboBoxRadioBaudRateCurrentIndexChanged(int index) {
	radioInterface.setBaudrate(index);
}

void MainWindowImpl::comboBoxRadioStopbitsCurrentIndexChanged(int index) {
	radioInterface.setStopbits(index+1);
}

void MainWindowImpl::spinBoxCIVAddressValueChanged(int value) {
	radioInterface.setCIVAddress(value);
}

void MainWindowImpl::sliderPollIntervalChanged(int value){
	labelRadioInterfacePoll->setText(QString::number(value*10)+"ms");
	
	radioInterface.setPollInterval(value);
}

void MainWindowImpl::lineEditRXAntennaOutputs(QString str, int index) {
	if (strIsValidOutputStr(str)) {
		rxAntennas.setAntennaOutputStr(index-1,str);
	}
	else {
		if (index == 1)
			lineEditRXAntennaOutputs1->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 2)
			lineEditRXAntennaOutputs2->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 3)
			lineEditRXAntennaOutputs3->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 4)
			lineEditRXAntennaOutputs4->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 5)
			lineEditRXAntennaOutputs5->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 6)
			lineEditRXAntennaOutputs6->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 7)
			lineEditRXAntennaOutputs7->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 8)
			lineEditRXAntennaOutputs8->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 9)
			lineEditRXAntennaOutputs9->setText(rxAntennas.getAntennaOutputStr(index-1));
		else if (index == 10)
			lineEditRXAntennaOutputs10->setText(rxAntennas.getAntennaOutputStr(index-1));
        else if (index == 11)
            lineEditRXAntennaOutputs11->setText(rxAntennas.getAntennaOutputStr(index-1));
        else if (index == 12)
            lineEditRXAntennaOutputs12->setText(rxAntennas.getAntennaOutputStr(index-1));

	}
}

void MainWindowImpl::lineEditRXAntennaOutputs1Changed(QString str) {
	lineEditRXAntennaOutputs(str,1);
}

void MainWindowImpl::lineEditRXAntennaOutputs2Changed(QString str) {
	lineEditRXAntennaOutputs(str,2);
}

void MainWindowImpl::lineEditRXAntennaOutputs3Changed(QString str) {
	lineEditRXAntennaOutputs(str,3);
}

void MainWindowImpl::lineEditRXAntennaOutputs4Changed(QString str) {
	lineEditRXAntennaOutputs(str,4);
}

void MainWindowImpl::lineEditRXAntennaOutputs5Changed(QString str) {
	lineEditRXAntennaOutputs(str,5);
}

void MainWindowImpl::lineEditRXAntennaOutputs6Changed(QString str) {
	lineEditRXAntennaOutputs(str,6);
}

void MainWindowImpl::lineEditRXAntennaOutputs7Changed(QString str) {
	lineEditRXAntennaOutputs(str,7);
}

void MainWindowImpl::lineEditRXAntennaOutputs8Changed(QString str) {
	lineEditRXAntennaOutputs(str,8);
}

void MainWindowImpl::lineEditRXAntennaOutputs9Changed(QString str) {
	lineEditRXAntennaOutputs(str,9);
}

void MainWindowImpl::lineEditRXAntennaOutputs10Changed(QString str) {
	lineEditRXAntennaOutputs(str,10);
}

void MainWindowImpl::lineEditRXAntennaOutputs11Changed(QString str) {
    lineEditRXAntennaOutputs(str,11);
}

void MainWindowImpl::lineEditRXAntennaOutputs12Changed(QString str) {
    lineEditRXAntennaOutputs(str,12);
}

void MainWindowImpl::lineEditRXAntennaName1Changed(QString str) {
	rxAntennas.setAntennaName(0,str);
}

void MainWindowImpl::lineEditRXAntennaName2Changed(QString str) {
	rxAntennas.setAntennaName(1,str);
}

void MainWindowImpl::lineEditRXAntennaName3Changed(QString str) {
	rxAntennas.setAntennaName(2,str);
}

void MainWindowImpl::lineEditRXAntennaName4Changed(QString str) {
	rxAntennas.setAntennaName(3,str);
}

void MainWindowImpl::lineEditRXAntennaName5Changed(QString str) {
	rxAntennas.setAntennaName(4,str);
}

void MainWindowImpl::lineEditRXAntennaName6Changed(QString str) {
	rxAntennas.setAntennaName(5,str);
}

void MainWindowImpl::lineEditRXAntennaName7Changed(QString str) {
	rxAntennas.setAntennaName(6,str);
}

void MainWindowImpl::lineEditRXAntennaName8Changed(QString str) {
	rxAntennas.setAntennaName(7,str);
}

void MainWindowImpl::lineEditRXAntennaName9Changed(QString str) {
	rxAntennas.setAntennaName(8,str);
}

void MainWindowImpl::lineEditRXAntennaName10Changed(QString str) {
	rxAntennas.setAntennaName(9,str);
}

void MainWindowImpl::lineEditRXAntennaName11Changed(QString str) {
    rxAntennas.setAntennaName(10,str);
}

void MainWindowImpl::lineEditRXAntennaName12Changed(QString str) {
    rxAntennas.setAntennaName(11,str);
}

void MainWindowImpl::lineEditRXAntennaOutputStr160MChanged(QString str) {
	if (strIsValidOutputStr(str)) {
		rxAntennas.setBandOutputString(0,str);
	}
	else {
		lineEditRXAntennaOutputStr160M->setText(rxAntennas.getBandOutputString(0));
	}
}

void MainWindowImpl::lineEditRXAntennaOutputStr80MChanged(QString str) {
	if (strIsValidOutputStr(str)) {
		rxAntennas.setBandOutputString(1,str);
	}
	else {
		lineEditRXAntennaOutputStr80M->setText(rxAntennas.getBandOutputString(1));
	}
}

void MainWindowImpl::lineEditRXAntennaOutputStr40MChanged(QString str) {
	if (strIsValidOutputStr(str)) {
		rxAntennas.setBandOutputString(2,str);
	}
	else {
		lineEditRXAntennaOutputStr40M->setText(rxAntennas.getBandOutputString(2));
	}
}

void MainWindowImpl::lineEditRXAntennaOutputStr30MChanged(QString str) {
	if (strIsValidOutputStr(str)) {
		rxAntennas.setBandOutputString(3,str);
	}
	else {
		lineEditRXAntennaOutputStr30M->setText(rxAntennas.getBandOutputString(3));
	}
}

void MainWindowImpl::pushButtonSubMenuAnt1Pressed() {

	
	SubMenuImpl subMenu(this);
	subMenu.setAntenna(bandData[comboBoxBand->currentIndex()],0);
	subMenu.exec();
    comboBoxBandCurrentIndexChanged(comboBoxBand->currentIndex());
}

void MainWindowImpl::pushButtonSubMenuAnt2Pressed() {

	
	SubMenuImpl subMenu(this);
	subMenu.setAntenna(bandData[comboBoxBand->currentIndex()],1);
	subMenu.exec();
    comboBoxBandCurrentIndexChanged(comboBoxBand->currentIndex());
}

void MainWindowImpl::pushButtonSubMenuAnt3Pressed() {

	
	SubMenuImpl subMenu(this);
	subMenu.setAntenna(bandData[comboBoxBand->currentIndex()],2);
	subMenu.exec();
    comboBoxBandCurrentIndexChanged(comboBoxBand->currentIndex());
}

void MainWindowImpl::pushButtonSubMenuAnt4Pressed() {

	
	SubMenuImpl subMenu(this);
	subMenu.setAntenna(bandData[comboBoxBand->currentIndex()],3);
	subMenu.exec();
    comboBoxBandCurrentIndexChanged(comboBoxBand->currentIndex());
}

void MainWindowImpl::checkBoxSubMenuEnabledAnt1Clicked(bool state) {
    if(state) { pushButtonSubMenuAnt1Pressed(); return; }
	if (state == false) {
		bandData[comboBoxBand->currentIndex()].setSubMenuType(0,SUBMENU_NONE);
	}
}

void MainWindowImpl::checkBoxSubMenuEnabledAnt2Clicked(bool state) {
    if(state) { pushButtonSubMenuAnt2Pressed(); return; }
	if (state == false) {
		bandData[comboBoxBand->currentIndex()].setSubMenuType(1,SUBMENU_NONE);
	}
}

void MainWindowImpl::checkBoxSubMenuEnabledAnt3Clicked(bool state) {
    if(state) { pushButtonSubMenuAnt3Pressed(); return; }
	if (state == false) {
		bandData[comboBoxBand->currentIndex()].setSubMenuType(2,SUBMENU_NONE);
	}
}

void MainWindowImpl::checkBoxSubMenuEnabledAnt4Clicked(bool state) {
    if(state) { pushButtonSubMenuAnt4Pressed(); return; }
	if (state == false) {
		bandData[comboBoxBand->currentIndex()].setSubMenuType(3,SUBMENU_NONE);
	}
}

void MainWindowImpl::radioButtonAntennaDefault1Clicked(bool state) {
	if (state == true) {
		bandData[comboBoxBand->currentIndex()].setDefaultAntenna(0);
	}
}

void MainWindowImpl::radioButtonAntennaDefault2Clicked(bool state) {
	if (state == true) {
		bandData[comboBoxBand->currentIndex()].setDefaultAntenna(1);
	}
}

void MainWindowImpl::radioButtonAntennaDefault3Clicked(bool state) {
	if (state == true) {
		bandData[comboBoxBand->currentIndex()].setDefaultAntenna(2);
	}	
}

void MainWindowImpl::radioButtonAntennaDefault4Clicked(bool state) {
	if (state == true) {
		bandData[comboBoxBand->currentIndex()].setDefaultAntenna(3);
	}
}

void MainWindowImpl::pushButtonExt0Pressed() {
	extInput.setCurrSelectedButton(0);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 0 function");
}

void MainWindowImpl::pushButtonExt1Pressed() {
	extInput.setCurrSelectedButton(1);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 1 function");
}

void MainWindowImpl::pushButtonExt2Pressed() {
	extInput.setCurrSelectedButton(2);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 2 function");
}

void MainWindowImpl::pushButtonExt3Pressed() {
	extInput.setCurrSelectedButton(3);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 3 function");
}

void MainWindowImpl::pushButtonExt4Pressed() {
	extInput.setCurrSelectedButton(4);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 4 function");
}

void MainWindowImpl::pushButtonExt5Pressed() {
	extInput.setCurrSelectedButton(5);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 5 function");
}

void MainWindowImpl::pushButtonExt6Pressed() {
	extInput.setCurrSelectedButton(6);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 6 function");
}

void MainWindowImpl::pushButtonExt7Pressed() {
	extInput.setCurrSelectedButton(7);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 7 function");
}

void MainWindowImpl::pushButtonExt8Pressed() {
	extInput.setCurrSelectedButton(8);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 8 function");
}

void MainWindowImpl::pushButtonExt9Pressed() {
	extInput.setCurrSelectedButton(9);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key 9 function");
}


void MainWindowImpl::pushButtonExtAPressed() {
	extInput.setCurrSelectedButton(10);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key A function");
}

void MainWindowImpl::pushButtonExtBPressed() {
	extInput.setCurrSelectedButton(11);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key B function");
}

void MainWindowImpl::pushButtonExtCPressed() {
	extInput.setCurrSelectedButton(12);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key C function");
}

void MainWindowImpl::pushButtonExtDPressed() {
	extInput.setCurrSelectedButton(13);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key D function");
}

void MainWindowImpl::pushButtonExtEPressed() {
	extInput.setCurrSelectedButton(14);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key E function");
}

void MainWindowImpl::pushButtonExtFPressed() {
	extInput.setCurrSelectedButton(15);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key F function");
}

void MainWindowImpl::pushButtonExtGPressed() {
	extInput.setCurrSelectedButton(16);
	
	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key G function");
}

void MainWindowImpl::pushButtonExtE1Pressed() {
  extInput.setCurrSelectedButton(17);

	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key E1 function");
}

void MainWindowImpl::pushButtonExtE2Pressed() {
	extInput.setCurrSelectedButton(18);

	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key E2 function");
}

void MainWindowImpl::pushButtonExtE3Pressed() {
	extInput.setCurrSelectedButton(19);

	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key E3 function");
}

void MainWindowImpl::pushButtonExtE4Pressed() {
	extInput.setCurrSelectedButton(20);

	comboBoxExtKeypadFunc->setCurrentIndex(extInput.getButtonFunction());
	labelExtKeyPadFunc->setText("Key E4 function");
}

void MainWindowImpl::comboBoxExtKeypadFuncIndexChanged(int funcIndex) {
		extInput.setButtonFunction(funcIndex);
}

void MainWindowImpl::spinBoxNetworkAddressValueChanged(int newValue) {
	settingsClass.setNetworkAddress(newValue);
}

void MainWindowImpl::checkBoxNetworkIsMasterClicked(bool state) {
	settingsClass.setDeviceIsMaster(state);
}
		
void MainWindowImpl::spinBoxNetworkNrOfDevicesValueChanged(int newValue) {
	settingsClass.setNumberOfDevices(newValue);
}

void MainWindowImpl::comboBoxRotatorsIndexChanged(int index) {
	if ((index > 0) && (index <= rotators.getRotatorCount())) {
		lineEditRotatorName->setText(rotators.getRotatorName(index-1));
		spinBoxRotatorSubAddress->setValue(rotators.getRotatorSubAddress(index-1));
		spinBoxRotatorAddress->setValue(rotators.getRotatorAddress(index-1));
		spinBoxRotatorStartAzimuth->setValue(rotators.getRotatorStartHeading(index-1));
		spinBoxRotatorDegreesAzimuth->setValue(rotators.getRotatorDegrees(index-1));
	}
	else if (index == 0) {
		lineEditRotatorName->setText("");
		spinBoxRotatorAddress->setValue(spinBoxRotatorAddress->value()+1);
		spinBoxRotatorSubAddress->setValue(0);
		spinBoxRotatorStartAzimuth->setValue(0);
		spinBoxRotatorDegreesAzimuth->setValue(360);
	}
}

void MainWindowImpl::comboBoxRotatorsReload() {
    RefreshGuard refreshing(this);

	comboBoxRotators->clear();
	
	comboBoxRotators->addItem("None");
	comboBoxRotators->addItems(rotators.getNameList());





	comboBoxAntennaRotator1->clear();
	comboBoxAntennaRotator2->clear();
	comboBoxAntennaRotator3->clear();
	comboBoxAntennaRotator4->clear();
	
	comboBoxAntennaRotator1->addItem("None");
	comboBoxAntennaRotator2->addItem("None");
	comboBoxAntennaRotator3->addItem("None");
	comboBoxAntennaRotator4->addItem("None");
	
	comboBoxAntennaRotator1->addItems(rotators.getNameList());
	comboBoxAntennaRotator2->addItems(rotators.getNameList());
	comboBoxAntennaRotator3->addItems(rotators.getNameList());
	comboBoxAntennaRotator4->addItems(rotators.getNameList());




	reloadCurrentRotatorProperties();
}

void MainWindowImpl::pushButtonRotatorAddPressed() {
	rotators.addRotator(lineEditRotatorName->text(), spinBoxRotatorAddress->value(), spinBoxRotatorSubAddress->value(), spinBoxRotatorStartAzimuth->value(), spinBoxRotatorDegreesAzimuth->value());

	comboBoxRotatorsReload();
	comboBoxRotators->setCurrentIndex(comboBoxRotators->count()-1);
}

void MainWindowImpl::pushButtonRotatorSavePressed() {
	int tempIndex = comboBoxRotators->currentIndex();
	
	rotators.changeRotatorProperties(tempIndex-1, lineEditRotatorName->text(), spinBoxRotatorAddress->value(), spinBoxRotatorSubAddress->value(), spinBoxRotatorStartAzimuth->value(), spinBoxRotatorDegreesAzimuth->value());
	
	comboBoxRotatorsReload();
	comboBoxRotators->setCurrentIndex(tempIndex);
	
    reloadAllRotatorProperties();
}
	
void MainWindowImpl::pushButtonRotatorDeletePressed() {
	const int id=rotators.getRotatorIndex(comboBoxRotators->currentIndex()-1);
    if(id<0) return;
    for(auto &band:bandData) for(int i=0;i<4;++i) if(band.getRotatorIndex(i)==id) {
        band.setRotatorProperties(i,-1,0,0,0,0); band.setHasRotator(i,false);
    }
    rotators.deleteRotator(comboBoxRotators->currentIndex()-1);
	
	comboBoxRotatorsReload();
}

void MainWindowImpl::comboBoxAntennaRotator1IndexChanged(int newIndex) {
	if (newIndex > 0) {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(0,rotators.getRotatorIndex(newIndex-1), rotators.getRotatorAddress(newIndex-1), rotators.getRotatorSubAddress(newIndex-1), rotators.getRotatorStartHeading(newIndex-1), rotators.getRotatorDegrees(newIndex-1));
		bandData[comboBoxBand->currentIndex()].setHasRotator(0,true);
	}
	else {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(0,-1,0,0,0,0);
		bandData[comboBoxBand->currentIndex()].setHasRotator(0,false);
	}
}

void MainWindowImpl::comboBoxAntennaRotator2IndexChanged(int newIndex) {
	if (newIndex > 0) {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(1,rotators.getRotatorIndex(newIndex-1), rotators.getRotatorAddress(newIndex-1), rotators.getRotatorSubAddress(newIndex-1), rotators.getRotatorStartHeading(newIndex-1), rotators.getRotatorDegrees(newIndex-1));
		bandData[comboBoxBand->currentIndex()].setHasRotator(1,true);
	}
	else {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(1,-1,0,0,0,0);
		bandData[comboBoxBand->currentIndex()].setHasRotator(1,false);
	}
}

void MainWindowImpl::comboBoxAntennaRotator3IndexChanged(int newIndex) {
	if (newIndex > 0) {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(2,rotators.getRotatorIndex(newIndex-1), rotators.getRotatorAddress(newIndex-1), rotators.getRotatorSubAddress(newIndex-1), rotators.getRotatorStartHeading(newIndex-1), rotators.getRotatorDegrees(newIndex-1));
		bandData[comboBoxBand->currentIndex()].setHasRotator(2,true);
	}
	else {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(2,-1,0,0,0,0);
		bandData[comboBoxBand->currentIndex()].setHasRotator(2,false);
	}
}
	
void MainWindowImpl::comboBoxAntennaRotator4IndexChanged(int newIndex) {
	if (newIndex > 0) {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(3,rotators.getRotatorIndex(newIndex-1), rotators.getRotatorAddress(newIndex-1), rotators.getRotatorSubAddress(newIndex-1), rotators.getRotatorStartHeading(newIndex-1), rotators.getRotatorDegrees(newIndex-1));
		bandData[comboBoxBand->currentIndex()].setHasRotator(3,true);
	}
	else {
		bandData[comboBoxBand->currentIndex()].setRotatorProperties(3,-1,0,0,0,0);
		bandData[comboBoxBand->currentIndex()].setHasRotator(3,false);
	}
}

void MainWindowImpl::spinBoxPowerMeterAdressValueChanged(int value) {
	if (checkBoxPowerMeterAllBands->isChecked())
		settingsClass.setPowerMeterAddress(99,value);
	else
		settingsClass.setPowerMeterAddress(comboBoxPowerMeterBand->currentIndex(),value);
}

void MainWindowImpl::spinBoxPowerMeterSWRValueChanged(double value) {
	if (checkBoxPowerMeterAllBands->isChecked())
		settingsClass.setPowerMeterVSWRAlarm(99,value);
	else
		settingsClass.setPowerMeterVSWRAlarm(comboBoxPowerMeterBand->currentIndex(),value);
}

void MainWindowImpl::spinBoxPowerMeterRefPowerValueChanged(int value) {
	if (checkBoxPowerMeterAllBands->isChecked())
		settingsClass.setPowerMeterRefPower(99,value);
	else
		settingsClass.setPowerMeterRefPower(comboBoxPowerMeterBand->currentIndex(),value);
}

void MainWindowImpl::spinBoxPowerMeterUpdateRateTextValueChanged(int rate) {
		settingsClass.setPowerMeterUpdateRateText(rate);
}

void MainWindowImpl::spinBoxPowerMeterUpdateRateBargraphValueChanged(int rate) {
		settingsClass.setPowerMeterUpdateRateBargraph(rate);
}

void MainWindowImpl::radioButtonPTTInterlockNoneClicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(0);
}

void MainWindowImpl::radioButtonPTTInterlockInput1Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(1);
}

void MainWindowImpl::radioButtonPTTInterlockInput2Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(2);
}

void MainWindowImpl::radioButtonPTTInterlockInput3Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(3);
}

void MainWindowImpl::radioButtonPTTInterlockInput4Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(4);
}

void MainWindowImpl::radioButtonPTTInterlockInput5Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(5);
}

void MainWindowImpl::radioButtonPTTInterlockInput6Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(6);
}

void MainWindowImpl::radioButtonPTTInterlockInput7Clicked(bool state) {
		if (state == true)
				settingsClass.setPTTInterlockInput(7);
}

void MainWindowImpl::comboBoxButtonAUX1IndexChanged(int funcIndex) {
	extInput.setAUXFunc(1,funcIndex);
}

void MainWindowImpl::comboBoxButtonAUX2IndexChanged(int funcIndex) {
	extInput.setAUXFunc(2,funcIndex);
}

void MainWindowImpl::comboBoxLEDAUXIndexChanged(int funcIndex) {
	extInput.setAUXFunc(3,funcIndex);
}

void MainWindowImpl::checkBoxPowerMeterAllBandsClicked(bool state) {
	if (state == true) {
		settingsClass.setPowerMeterAddress(99,spinBoxPowerMeterAddress->value());
		settingsClass.setPowerMeterVSWRAlarm(99,doubleSpinBoxPowerMeterSWR->value());
		settingsClass.setPowerMeterRefPower(99,spinBoxPowerMeterRefPower->value());
        settingsClass.setPowerMeterFullScale(99,spinBoxPowerMeterFullScale->value());
	}
}

void MainWindowImpl::comboBoxPowerMeterBandChanged(int index) {
    if(index<0) return;
    RefreshGuard refreshing(this);
	spinBoxPowerMeterAddress->setValue(settingsClass.getPowerMeterAddress(index));
	doubleSpinBoxPowerMeterSWR->setValue(settingsClass.getPowerMeterVSWRAlarm(index));
	spinBoxPowerMeterRefPower->setValue(settingsClass.getPowerMeterRefPower(index));
    spinBoxPowerMeterFullScale->setValue(settingsClass.getPowerMeterFullScale(index));
}

void MainWindowImpl::groupBoxAmplifierControlClicked(bool state) {
	settingsClass.setAmpControlEnabled(state);
}

void MainWindowImpl::spinBoxAmplifierAddressValueChanged(int value) {
	settingsClass.setAmpAddr(value);
}

void MainWindowImpl::spinBoxAmplifierSubAddressValueChanged(int value) {
	settingsClass.setAmpSubAddr(value);
}

void MainWindowImpl::spinBoxAmplifierSegCountValueChanged(int value) {
	settingsClass.setAmpBandSegmentCount(value);
}

void MainWindowImpl::checkBoxAmplifierPowerControlClicked(bool state) {
	settingsClass.setAmpFuncStatus(0,state);
}

void MainWindowImpl::checkBoxAmplifierStandbyControlClicked(bool state) {
	settingsClass.setAmpFuncStatus(1,state);
}

void MainWindowImpl::checkBoxAmplifierBandControlClicked(bool state) {
	settingsClass.setAmpFuncStatus(2,state);
}

void MainWindowImpl::checkBoxAmplifierResetClicked(bool state) {
	settingsClass.setAmpFuncStatus(3,state);
}

void MainWindowImpl::checkBoxAmplifierTuneClicked(bool state) {
	settingsClass.setAmpFuncStatus(4,state);
}

void MainWindowImpl::comboBoxStatusFieldIndexChanged(int index) {
	settingsClass.setStatusFieldIndex(index);
}

void MainWindowImpl::checkBoxBandLockClicked() {
    QCheckBox *locks[]={ checkBoxBandLock160m,checkBoxBandLock80m,checkBoxBandLock40m,checkBoxBandLock30m,checkBoxBandLock20m,checkBoxBandLock17m,checkBoxBandLock15m,checkBoxBandLock12m,checkBoxBandLock10m,checkBoxBandLock60m,checkBoxBandLock6m };
    int mask=0;
    for(int i=0;i<BAND_MAX;++i) if(locks[i]->isChecked()) mask|=1<<i;
    bandData[comboBoxBand->currentIndex()].setBandLockConf(mask);
}

void MainWindowImpl::setupConnections() {
    connect(lineEditRXAntennaOutputStr60M,&QLineEdit::textChanged,this,[this](const QString &text) { rxAntennas.setBandOutputString(4,text); });
    connect(checkBoxBandLock60m,&QCheckBox::clicked,this,&MainWindowImpl::checkBoxBandLockClicked);
    connect(checkBoxBandLock6m,&QCheckBox::clicked,this,&MainWindowImpl::checkBoxBandLockClicked);
	/* RADIO INTERFACE START */
	connect(comboBoxRadioType, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxRadioTypeCurrentIndexChanged(int)));
	connect(comboBoxRadioMode, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxRadioModeCurrentIndexChanged(int)));
	connect(comboBoxRadioBaudRate, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxRadioBaudRateCurrentIndexChanged(int)));
	connect(comboBoxRadioStopbits, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxRadioStopbitsCurrentIndexChanged(int)));
	connect(spinBoxCIVAddress, SIGNAL(valueChanged(int)), this, SLOT(spinBoxCIVAddressValueChanged(int)));
	connect(sliderPollInterval, SIGNAL(valueChanged(int)), this, SLOT(sliderPollIntervalChanged(int)));
    connect(checkBoxRadioNoPollDuringTX,&QCheckBox::toggled,this,[this](bool checked) { radioInterface.setNoPollDuringTX(checked); });
    connect(checkBoxTXRXEnabled,&QCheckBox::toggled,this,[this](bool checked) { settingsClass.setTXRXEnabled(checked); });
    connect(checkBoxAllowBandFollowers,&QCheckBox::toggled,this,[this](bool checked) { settingsClass.setAllowBandFollowers(checked); });
    connect(checkBoxSK3WButtons,&QCheckBox::toggled,this,[this](bool checked) { settingsClass.setSK3WButtons(checked); });
    connect(comboBoxRXPreamp,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int value) { radioInterface.setRXPreamp(value); });
    connect(comboBoxCATConnection,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int value) { radioInterface.setCATConnection(value); });
	connect(groupBoxCAT, SIGNAL(clicked(bool)), this, SLOT(groupBoxCATClicked(bool)));
	connect(comboBoxRadioSenseInput, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxRadioSenseInputCurrentIndexChanged(int)));
	/* RADIO INTERFACE END */
	
	/* BAND LIMITS START */
	connect(comboBoxBand, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxBandCurrentIndexChanged(int)));
	connect(pushButtonDefaultBandLimits, SIGNAL(pressed()), this, SLOT(pushButtonDefaultBandLimitsPressed()));
	/* BAND LIMITS END */
	
	/* TX ANTENNAS START */
	connect(lineEditAntennaName1, SIGNAL(textChanged(QString)), this, SLOT(lineEditAntennaName1Changed(QString)));
	connect(lineEditAntennaName2, SIGNAL(textChanged(QString)), this, SLOT(lineEditAntennaName2Changed(QString)));
	connect(lineEditAntennaName3, SIGNAL(textChanged(QString)), this, SLOT(lineEditAntennaName3Changed(QString)));
	connect(lineEditAntennaName4, SIGNAL(textChanged(QString)), this, SLOT(lineEditAntennaName4Changed(QString)));
	connect(lineEditAntennaOutputStr, SIGNAL(textChanged(QString)), this, SLOT(lineEditAntennaOutputStrChanged(QString)));	
	connect(comboBoxAntennaCombination, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxAntennaCombinationCurrentIndexChanged(int)));	
	connect(checkBoxCombinationAllowed, SIGNAL(clicked(bool)), this, SLOT(checkBoxCombinationAllowedClicked(bool)));
	
	connect(comboBoxBand, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxBandCurrentIndexChanged(int)));
	
	connect(lineEditRXAntennaName1, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName1Changed(QString)));
	connect(lineEditRXAntennaName2, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName2Changed(QString)));
	connect(lineEditRXAntennaName3, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName3Changed(QString)));
	connect(lineEditRXAntennaName4, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName4Changed(QString)));
	connect(lineEditRXAntennaName5, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName5Changed(QString)));
	connect(lineEditRXAntennaName6, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName6Changed(QString)));
	connect(lineEditRXAntennaName7, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName7Changed(QString)));
	connect(lineEditRXAntennaName8, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName8Changed(QString)));
	connect(lineEditRXAntennaName9, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName9Changed(QString)));
	connect(lineEditRXAntennaName10, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName10Changed(QString)));
    connect(lineEditRXAntennaName11, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName11Changed(QString)));
    connect(lineEditRXAntennaName12, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaName12Changed(QString)));


	connect(lineEditRXAntennaOutputs1, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs1Changed(QString)));
	connect(lineEditRXAntennaOutputs2, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs2Changed(QString)));
	connect(lineEditRXAntennaOutputs3, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs3Changed(QString)));
	connect(lineEditRXAntennaOutputs4, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs4Changed(QString)));
	connect(lineEditRXAntennaOutputs5, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs5Changed(QString)));
	connect(lineEditRXAntennaOutputs6, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs6Changed(QString)));
	connect(lineEditRXAntennaOutputs7, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs7Changed(QString)));
	connect(lineEditRXAntennaOutputs8, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs8Changed(QString)));
	connect(lineEditRXAntennaOutputs9, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs9Changed(QString)));
	connect(lineEditRXAntennaOutputs10, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs10Changed(QString)));
    connect(lineEditRXAntennaOutputs11, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs11Changed(QString)));
    connect(lineEditRXAntennaOutputs12, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputs12Changed(QString)));

	connect(lineEditRXAntennaOutputStr160M, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputStr160MChanged(QString)));
	connect(lineEditRXAntennaOutputStr80M, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputStr80MChanged(QString)));
	connect(lineEditRXAntennaOutputStr40M, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputStr40MChanged(QString)));
	connect(lineEditRXAntennaOutputStr30M, SIGNAL(textChanged(QString)), this, SLOT(lineEditRXAntennaOutputStr30MChanged(QString)));
	
	connect(radioButtonAntennaDefault1, SIGNAL(clicked(bool)), this, SLOT(radioButtonAntennaDefault1Clicked(bool)));
	connect(radioButtonAntennaDefault2, SIGNAL(clicked(bool)), this, SLOT(radioButtonAntennaDefault2Clicked(bool)));
	connect(radioButtonAntennaDefault3, SIGNAL(clicked(bool)), this, SLOT(radioButtonAntennaDefault3Clicked(bool)));
	connect(radioButtonAntennaDefault4, SIGNAL(clicked(bool)), this, SLOT(radioButtonAntennaDefault4Clicked(bool)));
	
    connect(checkBoxBandLock160m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock80m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock40m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock30m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock20m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock17m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock15m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock12m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));
    connect(checkBoxBandLock10m, SIGNAL(clicked()), this, SLOT(checkBoxBandLockClicked()));

	/* TX ANTENNAS END */
	
	/* MENU START */
	connect(actionSave, SIGNAL(triggered()), this, SLOT(actionSaveTriggered()));
	connect(actionOpen, SIGNAL(triggered()), this, SLOT(actionOpenTriggered()));	
	connect(actionQuit, SIGNAL(triggered()), this, SLOT(actionQuitTriggered()));
	connect(actionConnect, SIGNAL(triggered()), this, SLOT(actionConnectTriggered()));
	connect(actionDisconnect, SIGNAL(triggered()), this, SLOT(actionDisconnectTriggered()));
	connect(actionGetFirmwareRev, SIGNAL(triggered()), this, SLOT(actionGetFirmwareRevTriggered()));
	connect(actionExitConfMode, SIGNAL(triggered()), this, SLOT(actionExitConfModeTriggered()));
	connect(actionSendSettings, SIGNAL(triggered()), this, SLOT(actionSendSettingsTriggered()));
	/* MENU END */
	
	/* SEQUENCER START */
	connect(groupBoxSequencerPTTRadio, SIGNAL(clicked(bool)), this, SLOT(groupBoxSequencerPTTRadioClicked(bool)));
	connect(groupBoxSequencerPTTAmp, SIGNAL(clicked(bool)), this, SLOT(groupBoxSequencerPTTAmpClicked(bool)));
	connect(groupBoxSequencerInhibitEnabled, SIGNAL(clicked(bool)), this, SLOT(groupBoxSequencerInhibitClicked(bool)));
	connect(spinBoxSequencerPTTRadioPreDelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerPTTRadioPreDelayValueChanged(int)));
	connect(spinBoxSequencerPTTRadioPostDelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerPTTRadioPostDelayValueChanged(int)));
	connect(spinBoxSequencerPTTAmpPreDelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerPTTAmpPreDelayValueChanged(int)));
	connect(spinBoxSequencerPTTAmpPostDelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerPTTAmpPostDelayValueChanged(int)));
	connect(spinBoxSequencerInhibitPredelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerInhibitPredelayValueChanged(int)));
	connect(spinBoxSequencerInhibitPostdelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerInhibitPostdelayValueChanged(int)));
	connect(spinBoxSequencerAntennaPostDelay, SIGNAL(valueChanged(int)), this, SLOT(spinBoxSequencerAntennaPostDelayValueChanged(int)));
	connect(checkBoxPTTInputFootswitch, SIGNAL(clicked(bool)), this, SLOT(checkBoxPTTInputFootswitchClicked(bool)));
	connect(checkBoxPTTInputComputerRTS, SIGNAL(clicked(bool)), this, SLOT(checkBoxPTTInputComputerRTSClicked(bool)));
	connect(checkBoxPTTInputRadioSense, SIGNAL(clicked(bool)), this, SLOT(checkBoxPTTInputRadioSenseClicked(bool)));
	connect(checkBoxPTTInputComputerRTSInverted, SIGNAL(clicked(bool)), this, SLOT(checkBoxPTTInputComputerRTSInvertedClicked(bool)));
	connect(checkBoxPTTInputRadioSenseInverted, SIGNAL(clicked(bool)), this, SLOT(checkBoxPTTInputRadioSenseInvertedClicked(bool)));
	connect(radioButtonInhibitPolarityActiveLow, SIGNAL(clicked(bool)), this, SLOT(radioButtonInhibitPolarityActiveLowClicked(bool)));
	connect(radioButtonInhibitPolarityActiveHigh, SIGNAL(clicked(bool)), this, SLOT(radioButtonInhibitPolarityActiveHighClicked(bool)));
	connect(comboBoxSequencerSelect, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxSequencerSelectCurrentIndexChanged(int)));
	/* SEQUENCER END */	
	
	/* SUB MENUS */
	connect(pushButtonSubMenuAnt1, SIGNAL(pressed()), this, SLOT(pushButtonSubMenuAnt1Pressed()));
	connect(pushButtonSubMenuAnt2, SIGNAL(pressed()), this, SLOT(pushButtonSubMenuAnt2Pressed()));
	connect(pushButtonSubMenuAnt3, SIGNAL(pressed()), this, SLOT(pushButtonSubMenuAnt3Pressed()));
	connect(pushButtonSubMenuAnt4, SIGNAL(pressed()), this, SLOT(pushButtonSubMenuAnt4Pressed()));	
	connect(checkBoxSubMenuEnabledAnt1, SIGNAL(clicked(bool)), this, SLOT(checkBoxSubMenuEnabledAnt1Clicked(bool)));
	connect(checkBoxSubMenuEnabledAnt2, SIGNAL(clicked(bool)), this, SLOT(checkBoxSubMenuEnabledAnt2Clicked(bool)));
	connect(checkBoxSubMenuEnabledAnt3, SIGNAL(clicked(bool)), this, SLOT(checkBoxSubMenuEnabledAnt3Clicked(bool)));
	connect(checkBoxSubMenuEnabledAnt4, SIGNAL(clicked(bool)), this, SLOT(checkBoxSubMenuEnabledAnt4Clicked(bool)));
	
	/* External keypad */
	connect(pushButtonExt0, SIGNAL(pressed()), this, SLOT(pushButtonExt0Pressed()));
	connect(pushButtonExt1, SIGNAL(pressed()), this, SLOT(pushButtonExt1Pressed()));
	connect(pushButtonExt2, SIGNAL(pressed()), this, SLOT(pushButtonExt2Pressed()));
	connect(pushButtonExt3, SIGNAL(pressed()), this, SLOT(pushButtonExt3Pressed()));
	connect(pushButtonExt4, SIGNAL(pressed()), this, SLOT(pushButtonExt4Pressed()));
	connect(pushButtonExt5, SIGNAL(pressed()), this, SLOT(pushButtonExt5Pressed()));
	connect(pushButtonExt6, SIGNAL(pressed()), this, SLOT(pushButtonExt6Pressed()));
	connect(pushButtonExt7, SIGNAL(pressed()), this, SLOT(pushButtonExt7Pressed()));
	connect(pushButtonExt8, SIGNAL(pressed()), this, SLOT(pushButtonExt8Pressed()));
	connect(pushButtonExt9, SIGNAL(pressed()), this, SLOT(pushButtonExt9Pressed()));
	
	connect(pushButtonExtA, SIGNAL(pressed()), this, SLOT(pushButtonExtAPressed()));
	connect(pushButtonExtB, SIGNAL(pressed()), this, SLOT(pushButtonExtBPressed()));
	connect(pushButtonExtC, SIGNAL(pressed()), this, SLOT(pushButtonExtCPressed()));
	connect(pushButtonExtD, SIGNAL(pressed()), this, SLOT(pushButtonExtDPressed()));
	connect(pushButtonExtE, SIGNAL(pressed()), this, SLOT(pushButtonExtEPressed()));
	connect(pushButtonExtF, SIGNAL(pressed()), this, SLOT(pushButtonExtFPressed()));
	connect(pushButtonExtG, SIGNAL(pressed()), this, SLOT(pushButtonExtGPressed()));

	connect(pushButtonExtE1, SIGNAL(pressed()), this, SLOT(pushButtonExtE1Pressed()));
	connect(pushButtonExtE2, SIGNAL(pressed()), this, SLOT(pushButtonExtE2Pressed()));
	connect(pushButtonExtE3, SIGNAL(pressed()), this, SLOT(pushButtonExtE3Pressed()));
	connect(pushButtonExtE4, SIGNAL(pressed()), this, SLOT(pushButtonExtE4Pressed()));
	
	connect(comboBoxExtKeypadFunc, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxExtKeypadFuncIndexChanged(int)));
	
	connect(comboBoxButtonAUX1, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxButtonAUX1IndexChanged(int)));
	connect(comboBoxButtonAUX2, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxButtonAUX2IndexChanged(int)));
	connect(comboBoxLEDAUX,SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxLEDAUXIndexChanged(int)));

	connect(spinBoxNetworkAddress, SIGNAL(valueChanged(int)), this, SLOT(spinBoxNetworkAddressValueChanged(int)));
	connect(checkBoxNetworkIsMaster, SIGNAL(clicked(bool)), this, SLOT(checkBoxNetworkIsMasterClicked(bool)));
	connect(spinBoxNetworkNrOfDevices, SIGNAL(valueChanged(int)), this, SLOT(spinBoxNetworkNrOfDevicesValueChanged(int)));
	
	connect(checkBoxPowerMeterAllBands, SIGNAL(clicked(bool)), this, SLOT(checkBoxPowerMeterAllBandsClicked(bool)));
	connect(comboBoxPowerMeterBand, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxPowerMeterBandChanged(int)));
	connect(spinBoxPowerMeterAddress, SIGNAL(valueChanged(int)), this, SLOT(spinBoxPowerMeterAdressValueChanged(int)));
	connect(doubleSpinBoxPowerMeterSWR, SIGNAL(valueChanged(double)), this, SLOT(spinBoxPowerMeterSWRValueChanged(double)));
	connect(spinBoxPowerMeterRefPower, SIGNAL(valueChanged(int)), this, SLOT(spinBoxPowerMeterRefPowerValueChanged(int)));
	connect(spinBoxPowerMeterUpdateRateText, SIGNAL(valueChanged(int)), this, SLOT(spinBoxPowerMeterUpdateRateTextValueChanged(int)));
	connect(spinBoxPowerMeterUpdateRateBargraph, SIGNAL(valueChanged(int)), this, SLOT(spinBoxPowerMeterUpdateRateBargraphValueChanged(int)));
    connect(spinBoxPowerMeterTextHold,qOverload<int>(&QSpinBox::valueChanged),this,[this](int ms) { settingsClass.setPowerMeterTextHold(ms); });
    connect(spinBoxPowerMeterMarkerHold,qOverload<int>(&QSpinBox::valueChanged),this,[this](int ms) { settingsClass.setPowerMeterMarkerHold(ms); });
    connect(spinBoxPowerMeterBarSamples,qOverload<int>(&QSpinBox::valueChanged),this,[this](int samples) { settingsClass.setPowerMeterBarSamples(samples); });
    connect(spinBoxPowerMeterFullScale,qOverload<int>(&QSpinBox::valueChanged),this,[this](int watts) {
        settingsClass.setPowerMeterFullScale(checkBoxPowerMeterAllBands->isChecked() ? 99 : comboBoxPowerMeterBand->currentIndex(),watts);
    });

	connect(radioButtonPTTInterlockNone, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockNoneClicked(bool)));
	connect(radioButtonPTTInterlockInput1, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput1Clicked(bool)));
	connect(radioButtonPTTInterlockInput2, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput2Clicked(bool)));
	connect(radioButtonPTTInterlockInput3, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput3Clicked(bool)));
	connect(radioButtonPTTInterlockInput4, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput4Clicked(bool)));
	connect(radioButtonPTTInterlockInput5, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput5Clicked(bool)));
	connect(radioButtonPTTInterlockInput6, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput6Clicked(bool)));
	connect(radioButtonPTTInterlockInput7, SIGNAL(clicked(bool)), this, SLOT(radioButtonPTTInterlockInput7Clicked(bool)));


	connect(comboBoxRotators, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxRotatorsIndexChanged(int)));
	connect(pushButtonRotatorAdd, SIGNAL(pressed()), this, SLOT(pushButtonRotatorAddPressed()));
	connect(pushButtonRotatorSave, SIGNAL(pressed()), this, SLOT(pushButtonRotatorSavePressed()));
	connect(pushButtonRotatorDelete, SIGNAL(pressed()), this, SLOT(pushButtonRotatorDeletePressed()));
	
	connect(comboBoxAntennaRotator1, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxAntennaRotator1IndexChanged(int)));
	connect(comboBoxAntennaRotator2, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxAntennaRotator2IndexChanged(int)));
	connect(comboBoxAntennaRotator3, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxAntennaRotator3IndexChanged(int)));
	connect(comboBoxAntennaRotator4, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxAntennaRotator4IndexChanged(int)));

	/* Amplifier control */
	connect(groupBoxAmplifierControl, SIGNAL(clicked(bool)), this, SLOT(groupBoxAmplifierControlClicked(bool)));
	connect(spinBoxAmplifierAddress, SIGNAL(valueChanged(int)), this, SLOT(spinBoxAmplifierAddressValueChanged(int)));
	connect(spinBoxAmplifierSubAddress, SIGNAL(valueChanged(int)), this, SLOT(spinBoxAmplifierSubAddressValueChanged(int)));
	connect(spinBoxAmplifierSegCount, SIGNAL(valueChanged(int)), this, SLOT(spinBoxAmplifierSegCountValueChanged(int)));
	connect(checkBoxAmplifierPowerControl, SIGNAL(clicked(bool)), this, SLOT(checkBoxAmplifierPowerControlClicked(bool)));
	connect(checkBoxAmplifierStandbyControl, SIGNAL(clicked(bool)), this, SLOT(checkBoxAmplifierStandbyControlClicked(bool)));
	connect(checkBoxAmplifierTune, SIGNAL(clicked(bool)), this, SLOT(checkBoxAmplifierTuneClicked(bool)));
    connect(checkBoxAmplifierAntennaPresets, &QCheckBox::clicked, this, [this](bool checked) { settingsClass.setAmpFuncStatus(5,checked); });
	connect(checkBoxAmplifierBandControl, SIGNAL(clicked(bool)), this, SLOT(checkBoxAmplifierBandControlClicked(bool)));
	connect(checkBoxAmplifierReset, SIGNAL(clicked(bool)), this, SLOT(checkBoxAmplifierResetClicked(bool)));

	connect(comboBoxStatusField, SIGNAL(currentIndexChanged(int)), this, SLOT(comboBoxStatusFieldIndexChanged(int)));
}

void MainWindowImpl::serialPortEventReceieved(char id, QString str) {
    updateTransferState();
    if (id == EVENT_TYPE_TRANSMISSION_DONE) {
        const auto message=tr("Settings sent successfully in %1 seconds.").arg(transferTime.elapsed()/1000.0,0,'f',1);
        statusbar->showMessage(message); addDebugLine(message);
        QMessageBox::information(this,tr("Transfer complete"),message);
    }
    else if (id == EVENT_TYPE_REV_INFO) {
        QMessageBox::information(this, tr("Information"),str,QMessageBox::Ok);
    }
}

MainWindowImpl::MainWindowImpl( QWidget * parent, Qt::WindowFlags f) : QMainWindow(parent, f), configFile(QDir::currentPath() + "/openasc.ini") {
	setupUi(this);
    setupSegmentEditor();
    setupRadioFeatures();

	tabWidgetSettings->setCurrentIndex(0);

	listExtButtonFunctionsLoad();

    actionNew_2->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/new.ico"));
    actionOpen->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/open.ico"));
    actionSave->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/save.ico"));
    actionQuit->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/quit.ico"));
    actionConnect->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/connect.ico"));
    actionDisconnect->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/disconnect.ico"));
    actionSendSettings->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/send.ico"));
    actionGetFirmwareRev->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/get_rev.ico"));
    actionExitConfMode->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/quit.ico"));

	//! Set the sequencer names, used for saving settings etc */
	sequencerComputer.setName("SequencerComputer");
	sequencerRadioSense.setName("SequencerRadioSense");
	sequencerFootswitch.setName("SequencerFootswitch");
	
    actionReadSettings=new QAction(tr("Read settings from box"),this);
    actionReadSettings->setObjectName("actionReadSettings");
    menuDevice->insertAction(actionSendSettings,actionReadSettings);
    actionEnterSetup=new QAction(tr("Enter setup remotely"),this);
    menuDevice->insertAction(actionReadSettings,actionEnterSetup);
    connect(actionEnterSetup,&QAction::triggered,this,[this] {
        if(!serialPort.isOpen() || serialPort.isBusy()) return;
        if(QMessageBox::question(this,tr("Enter setup remotely"),
            tr("Request setup over the front-panel USB port? Stop CAT software and release PTT first. The box will clear its routes and inhibit transmission."),
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
        if(!serialPort.isOpen()) return;
        beginTransfer(tr("Waiting for setup over USB1 DTR…")); serialPort.requestSetup();
    });
    connect(&serialPort,&CommClass::setupReady,this,[this] {
        statusbar->showMessage(tr("Setup confirmed. You can now update firmware or settings."));
    });
    actionScanBus=new QAction(tr("Scan bus…"),this);
    actionScanBus->setObjectName("scanBus");
    connect(actionScanBus,&QAction::triggered,this,&MainWindowImpl::updateBusFirmware);
    menuDevice->insertAction(actionExitConfMode,actionScanBus);
    updateMenu=new QMenu(tr("Update firmware"),menuDevice);
    menuDevice->insertMenu(actionExitConfMode,updateMenu);
    updateMenu->addAction(tr("Front panel…"),this,[this]{ updateFirmware(FW_FRONT); })->setObjectName("updateFrontPanel");
    updateMenu->addAction(tr("Motherboard…"),this,[this]{ updateFirmware(FW_MOTHERBOARD); })->setObjectName("updateMotherboard");
    updateMenu->addSeparator();
    updateMenu->addAction(tr("Bus unit…"),this,&MainWindowImpl::updateBusFirmware)->setObjectName("updateBusUnit");
    updateMenu->addSeparator();
    auto *recoveryMenu=updateMenu->addMenu(tr("Isolated box / USB recovery"));
    recoveryMenu->addAction(tr("Front panel without bus check…"),this,[this]{ updateFirmware(FW_FRONT,true); });
    recoveryMenu->addAction(tr("Motherboard without bus check…"),this,[this]{ updateFirmware(FW_MOTHERBOARD,true); });
    connect(&busUpdate,&BusUpdate::progress,this,[this](int phase,int confirmed,int count,int pages,int total) {
        if(busProgress) busProgress->setProgress(phase,confirmed,count,pages,total);
    });
    connect(&busUpdate,&BusUpdate::completed,this,[this](quint32 crc) {
        updateTransferState();
        QMessageBox::information(this,tr("Bus update complete"),
            tr("Bus update completed in %1 seconds. The restarted unit confirmed the image size and CRC-32 %2. "
               "All listed units confirmed release. Check the station before transmitting.")
                .arg(transferTime.elapsed()/1000.0,0,'f',1).arg(QString("%1").arg(crc,8,16,QChar('0')).toUpper()));
    });
    connect(actionReadSettings,&QAction::triggered,this,&MainWindowImpl::actionReadSettingsTriggered);
    connect(actionNew_2,&QAction::triggered,this,[this] { applyDocument(ConfigDocument()); });
    refreshSerialPorts(comboBoxDevicePort);
    connect(pushButtonRefreshPorts,&QPushButton::clicked,this,[this] { refreshSerialPorts(comboBoxDevicePort); });
    setupConnections();

	QRegularExpressionValidator *v = new QRegularExpressionValidator(this);
	QRegularExpression rx("((1{0,1}[0-9]{0,2}|2[0-4]{1,1}[0-9]{1,1}|25[0-5]{1,1})\\.){3,3}(1{0,1}[0-9]{0,2}|2[0-4]{1,1}[0-9]{1,1}|25[0-5]{1,1})");
	v->setRegularExpression(rx);
	lineEditEthernetIP->setValidator(v);
	lineEditEthernetSubmask->setValidator(v);
  lineEditEthernetGateway->setValidator(v);

	lineEditEthernetIP->setText("192.168.1.130");
	lineEditEthernetSubmask->setText("255.255.255.0");
  lineEditEthernetGateway->setText("192.168.1.1");

	groupBoxEthernet->setChecked(false);

	//Set the index of the class	
	for (int i=0;i<BAND_MAX;i++) {
		bandData[i].setIndex(i);
		bandData[i].setDefaultBandLimits();
	}

	comboBoxStatusField->clear();
	comboBoxStatusField->addItem("None");
	comboBoxStatusField->addItem("Amplifier On/Off");
	comboBoxStatusField->addItem("Amplifier Opr/Stby");
	comboBoxStatusField->addItem("Amplifier status");
	comboBoxStatusField->addItem("Amplifier band+segment");
	comboBoxStatusField->addItem("Antenna rotator focus"); //Shows the name of the antenna which has got rotator focus
	comboBoxStatusField->addItem("Radio PTT ON/OFF");
	comboBoxStatusField->addItem("Amplifier PTT ON/OFF");
    comboBoxStatusField->addItem("Radio CAT frequency");

    connect(&serialPort,SIGNAL(eventReceieved(char,QString)),this,SLOT(serialPortEventReceieved(char,QString)));
    connect(&serialPort,&CommClass::stateChanged,this,&MainWindowImpl::updateTransferState);
    connect(&serialPort,&CommClass::failed,this,[this](const QString &message) {
        updateTransferState(); addDebugLine(message);
        QMessageBox::warning(this,tr("Transfer stopped"),message);
    });
    connect(&serialPort,&CommClass::progress,this,[this](int done,int total) {
        if(transferProgress && !readback.isActive() && !firmware.isActive() && !busUpdate.isActive()) { transferProgress->setRange(0,total); transferProgress->setValue(done); }
    });
    connect(&firmware,&FirmwareUpdate::progress,this,[this](const QString &phase,int done,int total) {
        if(!transferProgress) return;
        transferProgress->setLabelText(phase);
        transferProgress->setRange(0,total); transferProgress->setValue(done);
    });
    connect(&firmware,&FirmwareUpdate::completed,this,[this] {
        updateTransferState();
        QMessageBox::information(this,tr("Firmware verified"),
            tr("The bootloader verified the image. Wait for setup to return and reconnect. Keep outputs isolated. "
               "Choose Device > Exit conf mode, then re-enter live setup before checking the next board."));
    });
    connect(&readback,&SettingsReadback::progress,this,[this](const QString &message) { if(transferProgress) transferProgress->setLabelText(message); });
    connect(&readback,&SettingsReadback::completed,this,[this] {
        applyDocument(readback.document()); updateTransferState();
        const auto message=tr("Settings read in %1 seconds. Review them, then use File > Save to save an INI file.").arg(transferTime.elapsed()/1000.0,0,'f',1);
        statusbar->showMessage(message); addDebugLine(message);
    });
    groupBoxEthernet->setCheckable(false);
    frameRadioInterface->setMinimumWidth(180);
    comboBoxRadioSenseInput->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    comboBoxRadioSenseInput->setMinimumWidth(comboBoxRadioSenseInput->sizeHint().width());
    comboBoxRadioBaudRate->setMinimumContentsLength(6);
    comboBoxRadioBaudRate->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    comboBoxDevicePort->setMinimumContentsLength(12);
    comboBoxDevicePort->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    sliderPollInterval->setMinimum(0);
    spinBoxCIVAddress->setMinimum(0);
    spinBoxNetworkAddress->setMaximum(254);
    spinBoxNetworkNrOfDevices->setMinimum(0);
    spinBoxPowerMeterRefPower->setMaximum(65535);
    doubleSpinBoxPowerMeterSWR->setMaximum(655.35);
    spinBoxPowerMeterUpdateRateText->setMaximum(65535);
    spinBoxPowerMeterUpdateRateBargraph->setMaximum(65535);
    for(auto *field:findChildren<QLineEdit*>()) {
        if(field->objectName().startsWith("lineEditRXAntennaName")) field->setMaxLength(13);
        if(field->objectName().startsWith("lineEditAntennaName")) field->setMaxLength(10);
    }
    loadInitialGUIValues(); updateTransferState();
    ConfiguratorAppearance::arrange(*this);
}
