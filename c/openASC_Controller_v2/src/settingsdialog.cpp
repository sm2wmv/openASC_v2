#include <QSignalBlocker>
#include "appearance.h"
#include "settingsdialog.h"
#include "ui_settingsdialog.h"
#include "mainwindowimpl.h"
namespace {
const char *frameKeys[]{"frameMainWindow","frameRotatorWindow","framePowerMeterWindow","frameKeypadWindow","frameTerminalWindow","frameSettingsWindow"};
const char *frameNames[]{"Main window","Rotator","Power meter","Keypad","Terminal","Settings"};
}

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent), m_ui(new Ui::SettingsDialog) {
  m_ui->setupUi(this);
  m_ui->comboBoxPowerMeterBand->addItems({"60m","6m"});

  m_ui->tabWidget->setCurrentIndex(0);

  for (unsigned char i=0;i<BAND_MAX;i++)
    cPickupAddr[i] = 0;

  bool bSaveSettings = false;

  QSettings settings("settings.ini",QSettings::IniFormat,0);

  settings.beginGroup("Settings");

  strNetworkIPAddress = settings.value("networkIPAddress").toString().trimmed();
  iNetworkPort = settings.value("networkPort").toInt();
  strPowerMeterNetworkIPAddress = settings.value("powerMeterNetworkIPAddress").toString().trimmed();
  iPowerMeterNetworkPort = settings.value("powerMeterNetworkPort").toInt();

  if (settings.contains("mainWindowPosX")) {
    mainWindowPosX = settings.value("mainWindowPosX").toInt();
    mainWindowPosY = settings.value("mainWindowPosY").toInt();
    keypadWindowPosX = settings.value("keypadWindowPosX").toInt();
    keypadWindowPosY = settings.value("keypadWindowPosY").toInt();
    rotatorWindowPosX = settings.value("rotatorWindowPosX").toInt();
    rotatorWindowPosY = settings.value("rotatorWindowPosY").toInt();
    terminalWindowPosX = settings.value("terminalWindowPosX").toInt();
    terminalWindowPosY = settings.value("terminalWindowPosY").toInt();
    powerMeterWindowPosX = settings.value("powerMeterWindowPosX").toInt();
    powerMeterWindowPosY = settings.value("powerMeterWindowPosY").toInt();

    terminalWindowOpen = settings.value("terminalWindowOpen").toBool();
    rotatorWindowOpen = settings.value("rotatorWindowOpen").toBool();
    keypadWindowOpen = settings.value("keypadWindowOpen").toBool();
    powerMeterWindowOpen = settings.value("powerMeterWindowOpen").toBool();

    frameRotatorWindowStartOnTop = settings.value("frameRotatorWindowStartOnTop").toBool();
    connectOnStart = settings.value("connectOnStart").toBool();
    activityTimer = settings.value("activityTimer").toBool();
    activityTimerTimeoutLimit = settings.value("activityTimerTimeoutLimit").toInt();
    showMousePointer = settings.value("showMousePointer").toBool();
    bPowerMeterEnabled = settings.value("powerMeterEnabled").toBool();

    bandInfoBoxName[0] = settings.value("BoxAName").toString();
    bandInfoBoxName[1] = settings.value("BoxBName").toString();
    bandInfoBoxName[2] = settings.value("BoxCName").toString();
    bandInfoBoxName[3] = settings.value("BoxDName").toString();
    bandInfoBoxName[4] = settings.value("BoxEName").toString();
    bandInfoBoxName[5] = settings.value("BoxFName").toString();
    bandInfoBoxAddr[0] = settings.value("BoxANetworkAddr").toInt();
    bandInfoBoxAddr[1] = settings.value("BoxBNetworkAddr").toInt();
    bandInfoBoxAddr[2] = settings.value("BoxCNetworkAddr").toInt();
    bandInfoBoxAddr[3] = settings.value("BoxDNetworkAddr").toInt();
    bandInfoBoxAddr[4] = settings.value("BoxENetworkAddr").toInt();
    bandInfoBoxAddr[5] = settings.value("BoxFNetworkAddr").toInt();

    for(int i=0;i<BAND_MAX;++i) cPickupAddr[i]=qBound(0,settings.value(QString("PickupAddr%1").arg(i),0).toInt(),254);

    for(int i=0;i<BAND_MAX;++i) cPickupType[i]=qBound(0,settings.value(QString("PickupType%1").arg(i),0).toInt(),9);

    powerMeterAllBands = settings.value("PowerMeterAllBands").toBool();

    iBargraphsUpdateRate = qBound(50,settings.value("BargraphsUpdateRate",100).toInt(),1000);
    iTextUpdateRate = qBound(50,settings.value("TextUpdateRate",100).toInt(),1000);
  }
  else {
    strNetworkIPAddress = "127.0.0.1";
    strPowerMeterNetworkIPAddress = "127.0.0.1";
    iNetworkPort = 34554;
    iPowerMeterNetworkPort = 34555;
    mainWindowPosX = 100;
    mainWindowPosY = 100;
    keypadWindowPosX = 100;
    keypadWindowPosY = 100;
    rotatorWindowPosX = 100;
    rotatorWindowPosY = 100;
    terminalWindowPosX = 100;
    terminalWindowPosY = 100;
    powerMeterWindowPosX = 100;
    powerMeterWindowPosY = 100;

    powerMeterWindowOpen = false;
    terminalWindowOpen = false;
    rotatorWindowOpen = false;
    keypadWindowOpen = false;
    frameRotatorWindowStartOnTop = false;
    connectOnStart = false;
    activityTimer = true;

    activityTimerTimeoutLimit = 1800;
    showMousePointer = true;

    for (unsigned char i=0;i<6;i++)
      bandInfoBoxAddr[i] = 0;

    bandInfoBoxName[0] = "Radio 1";
    bandInfoBoxName[1] = "Radio 2";
    bandInfoBoxName[2] = "Radio 3";
    bandInfoBoxName[3] = "Radio 4";
    bandInfoBoxName[4] = "Radio 5";
    bandInfoBoxName[5] = "Radio 6";

    for (unsigned char i=0;i<BAND_MAX;i++) {
      cPickupAddr[i] = 0;
      cPickupType[i] = 0;
    }

    powerMeterAllBands = true;

    iBargraphsUpdateRate = 100;
    iTextUpdateRate = 100;

    bSaveSettings = true;
  }

  // Preserve working TCP installations; new installations use the Pi analyzer.
  powerSource=settings.value("PowerMeterSource",bPowerMeterEnabled ? "gateway" : "analyzer").toString()=="gateway" ? LegacyGateway : AnalyzerSource;
  analyzerUrl=settings.value("PowerMeterAnalyzerUrl").toString().trimmed();
  peakHold=qBound(0,settings.value("PowerMeterPeakHold",500).toInt(),10000);
  averaging=qBound(1,settings.value("PowerMeterAveraging",1).toInt(),16);
  for(int i=0;i<FrameCount;++i) {
    windowFrames[i]=settings.value(frameKeys[i],true).toBool();
    frameControls[i]=new QCheckBox(tr(frameNames[i]),this);
    frameControls[i]->setObjectName(frameKeys[i]); frameControls[i]->setChecked(windowFrames[i]);
  }
  settings.endGroup();

  // Keep the stored range identifiers stable when inserting 100 W in display order.
  { QSignalBlocker scaling(m_ui->comboBoxPowerMeterScaling);
    for(int i=0;i<m_ui->comboBoxPowerMeterScaling->count();++i) m_ui->comboBoxPowerMeterScaling->setItemData(i,i);
    m_ui->comboBoxPowerMeterScaling->insertItem(1,tr("100W"),9);
  }

  for(int i=0;i<BAND_MAX;++i) { savedPickupAddr[i]=cPickupAddr[i]; savedPickupType[i]=cPickupType[i]; }
  powerSourceControl=new QComboBox(this); powerSourceControl->setObjectName("powerMeterSource");
  powerSourceControl->addItems({tr("Raspberry Pi analyzer"),tr("Legacy bus gateway")}); powerSourceControl->setCurrentIndex(powerSource);
  powerSourceControl->setToolTip(tr("Choose Raspberry Pi analyzer to use the bus-analyzer website. Legacy bus gateway is for a separate existing TCP gateway; do not let both services open the same serial adapter."));
  analyzerControl=new QLineEdit(analyzerUrl,this); analyzerControl->setObjectName("powerMeterAnalyzerUrl");
  analyzerControl->setPlaceholderText("http://pi-host:port");
  analyzerControl->setToolTip(tr("The same HTTP or HTTPS address used by the Status Panel for the bus analyzer. Reads captured traffic only."));
  peakControl=new QSpinBox(this); peakControl->setObjectName("powerMeterPeakHold"); peakControl->setRange(0,10000); peakControl->setSingleStep(100); peakControl->setValue(peakHold);
  peakControl->setToolTip(tr("Hold the sampled peak number and marker. Zero disables peak hold; the filled bar remains live."));
  averagingControl=new QSpinBox(this); averagingControl->setObjectName("powerMeterAveraging"); averagingControl->setRange(1,16); averagingControl->setValue(averaging);
  averagingControl->setToolTip(tr("Average this many samples for the filled bar. Peak hold uses the unaveraged samples."));
  m_ui->spinBoxPowerMeterAddress->setMaximum(254);
  for(auto *spin:{m_ui->spinBoxPowerMeterUpdateRateText,m_ui->spinBoxPowerMeterUpdateRateBargraph}) { spin->setRange(50,1000); spin->setSingleStep(50); }

  if (activityTimerTimeoutLimit <= 0)
    activityTimerTimeoutLimit = 1800;

  m_ui->groupBoxNetwork->setChecked(true);
  m_ui->groupBoxPowerMeterNetwork->setChecked(bPowerMeterEnabled);
  m_ui->lineEditIP->setText(strNetworkIPAddress);
  m_ui->lineEditPowerMeterIP->setText(strPowerMeterNetworkIPAddress);
  m_ui->spinBoxPort->setValue(iNetworkPort);
  m_ui->spinBoxPowerMeterPort->setValue(iPowerMeterNetworkPort);
  m_ui->checkBoxRotatorWindowStartOnStop->setChecked(frameRotatorWindowStartOnTop);
  m_ui->checkBoxConnectOnStartup->setChecked(connectOnStart);
  m_ui->checkBoxActivityTimer->setChecked(activityTimer);
  m_ui->checkBoxRotatorShowMousePointer->setChecked(showMousePointer);

  m_ui->spinBoxPowerMeterUpdateRateBargraph->setValue(iBargraphsUpdateRate);
  m_ui->spinBoxPowerMeterUpdateRateText->setValue(iTextUpdateRate);

  m_ui->checkBoxPowerMeterAllBands->setChecked(powerMeterAllBands);

  //Set combobox to show 160m
  m_ui->comboBoxPowerMeterBand->setCurrentIndex(0);
  on_comboBoxPowerMeterBand_currentIndexChanged(0);

  if (bSaveSettings)
    saveSettings();

  ControllerAppearance::arrangeSettings(*this);
}

unsigned int SettingsDialog::getPowerMeterBargraphsUpdateRate() {
  return(iBargraphsUpdateRate);
}

unsigned int SettingsDialog::getPowerMeterTextUpdateRate() {
  return(iTextUpdateRate);
}

int SettingsDialog::getActivityTimerTimeoutLimit() {
  return(activityTimerTimeoutLimit);
}

SettingsDialog::~SettingsDialog() {
  delete m_ui;
}


bool SettingsDialog::getActivityTimer() {
  return(activityTimer);
}

void SettingsDialog::changeEvent(QEvent *e) {
  switch (e->type()) {
  case QEvent::LanguageChange:
      m_ui->retranslateUi(this);
      break;
  default:
      break;
  }
}

void SettingsDialog::groupboxNetworkClicked(bool state) {
}

void SettingsDialog::saveSettings() {
	QSettings settings("settings.ini",QSettings::IniFormat,0);

  bPowerMeterEnabled = m_ui->groupBoxPowerMeterNetwork->isChecked();
  powerSource=PowerSource(powerSourceControl->currentIndex()); analyzerUrl=analyzerControl->text().trimmed();
  analyzerControl->setText(analyzerUrl); peakHold=peakControl->value(); averaging=averagingControl->value();
  strPowerMeterNetworkIPAddress = m_ui->lineEditPowerMeterIP->text().trimmed();
  m_ui->lineEditPowerMeterIP->setText(strPowerMeterNetworkIPAddress);
  iPowerMeterNetworkPort = m_ui->spinBoxPowerMeterPort->value();
  strNetworkIPAddress = m_ui->lineEditIP->text().trimmed();
  m_ui->lineEditIP->setText(strNetworkIPAddress);
  iNetworkPort = m_ui->spinBoxPort->value();
  frameRotatorWindowStartOnTop = m_ui->checkBoxRotatorWindowStartOnStop->isChecked();
  connectOnStart = m_ui->checkBoxConnectOnStartup->isChecked();
  activityTimer = m_ui->checkBoxActivityTimer->isChecked();
  showMousePointer = m_ui->checkBoxRotatorShowMousePointer->isChecked();
  iBargraphsUpdateRate = m_ui->spinBoxPowerMeterUpdateRateBargraph->value();
  iTextUpdateRate = m_ui->spinBoxPowerMeterUpdateRateText->value();
  powerMeterAllBands = m_ui->checkBoxPowerMeterAllBands->isChecked();
  for(int i=0;i<FrameCount;++i) windowFrames[i]=frameControls[i]->isChecked();
  for(int i=0;i<BAND_MAX;++i) { savedPickupAddr[i]=cPickupAddr[i]; savedPickupType[i]=cPickupType[i]; }

	settings.beginGroup("Settings");

	settings.setValue("networkIPAddress",strNetworkIPAddress);
	settings.setValue("networkPort",iNetworkPort);
  settings.setValue("powerMeterNetworkIPAddress",strPowerMeterNetworkIPAddress);
  settings.setValue("powerMeterNetworkPort",iPowerMeterNetworkPort);
  settings.setValue("powerMeterEnabled",bPowerMeterEnabled);
  settings.setValue("PowerMeterSource",powerSource==AnalyzerSource ? "analyzer" : "gateway");
  settings.setValue("PowerMeterAnalyzerUrl",analyzerUrl);
  settings.setValue("PowerMeterPeakHold",peakHold); settings.setValue("PowerMeterAveraging",averaging);

	settings.setValue("mainWindowPosX",mainWindowPosX);
	settings.setValue("mainWindowPosY",mainWindowPosY);
	settings.setValue("keypadWindowPosX",keypadWindowPosX);
	settings.setValue("keypadWindowPosY",keypadWindowPosY);
	settings.setValue("rotatorWindowPosX",rotatorWindowPosX);
	settings.setValue("rotatorWindowPosY",rotatorWindowPosY);
	settings.setValue("terminalWindowPosX",terminalWindowPosX);
	settings.setValue("terminalWindowPosY",terminalWindowPosY);
  settings.setValue("powerMeterWindowPosX",powerMeterWindowPosX);
  settings.setValue("powerMeterWindowPosY",powerMeterWindowPosY);

	settings.setValue("keypadWindowOpen",keypadWindowOpen);
	settings.setValue("rotatorWindowOpen",rotatorWindowOpen);
	settings.setValue("terminalWindowOpen",terminalWindowOpen);
  settings.setValue("powerMeterWindowOpen",powerMeterWindowOpen);

  for(int i=0;i<FrameCount;++i) settings.setValue(frameKeys[i],windowFrames[i]);
  settings.setValue("frameRotatorWindowStartOnTop",frameRotatorWindowStartOnTop);
  settings.setValue("connectOnStart",connectOnStart);
  settings.setValue("activityTimer",activityTimer);
  settings.setValue("activityTimerTimeoutLimit",activityTimerTimeoutLimit);
  settings.setValue("showMousePointer",showMousePointer);

  settings.setValue("BoxAName",bandInfoBoxName[0]);
  settings.setValue("BoxBName",bandInfoBoxName[1]);
  settings.setValue("BoxCName",bandInfoBoxName[2]);
  settings.setValue("BoxDName",bandInfoBoxName[3]);
  settings.setValue("BoxEName",bandInfoBoxName[4]);
  settings.setValue("BoxFName",bandInfoBoxName[5]);

  settings.setValue("BoxANetworkAddr",bandInfoBoxAddr[0]);
  settings.setValue("BoxBNetworkAddr",bandInfoBoxAddr[1]);
  settings.setValue("BoxCNetworkAddr",bandInfoBoxAddr[2]);
  settings.setValue("BoxDNetworkAddr",bandInfoBoxAddr[3]);
  settings.setValue("BoxENetworkAddr",bandInfoBoxAddr[4]);
  settings.setValue("BoxFNetworkAddr",bandInfoBoxAddr[5]);

  for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("PickupAddr%1").arg(i),cPickupAddr[i]);

  for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("PickupType%1").arg(i),cPickupType[i]);

  settings.setValue("PowerMeterAllBands",powerMeterAllBands);

  settings.setValue("BargraphsUpdateRate",iBargraphsUpdateRate);
  settings.setValue("TextUpdateRate",iTextUpdateRate);
  // The LCD widget owns its position; discard obsolete offsets in older files.
  settings.remove("glcdPosXOffset");
  settings.remove("glcdPosYOffset");

  settings.endGroup();
  emit windowFramesChanged();
  emit settingsApplied();
}

void SettingsDialog::setWindowFrame(FrameWindow window,bool visible) {
  if(window<0 || window>=FrameCount) return;
  windowFrames[window]=visible; frameControls[window]->setChecked(visible);
  // A context-menu change only saves this preference, never pending settings edits.
  QSettings settings("settings.ini",QSettings::IniFormat);
  settings.setValue(QString("Settings/")+frameKeys[window],visible);
  emit windowFramesChanged();
}

bool SettingsDialog::getConnectOnStart() {
  return(connectOnStart);
}

bool SettingsDialog::getFrameRotatorWindowStartOnTop() {
  return(frameRotatorWindowStartOnTop);
}

void SettingsDialog::btnOKClicked() {
  saveSettings();

  this->hide();
}

void SettingsDialog::btnCancelClicked() {
  reject();
}

void SettingsDialog::restoreControls() {
  for(int i=0;i<FrameCount;++i) frameControls[i]->setChecked(windowFrames[i]);
  m_ui->lineEditIP->setText(strNetworkIPAddress); m_ui->spinBoxPort->setValue(iNetworkPort);
  m_ui->lineEditPowerMeterIP->setText(strPowerMeterNetworkIPAddress); m_ui->spinBoxPowerMeterPort->setValue(iPowerMeterNetworkPort);
  m_ui->groupBoxPowerMeterNetwork->setChecked(bPowerMeterEnabled);
  powerSourceControl->setCurrentIndex(powerSource); analyzerControl->setText(analyzerUrl);
  peakControl->setValue(peakHold); averagingControl->setValue(averaging);
  m_ui->spinBoxPowerMeterUpdateRateBargraph->setValue(iBargraphsUpdateRate); m_ui->spinBoxPowerMeterUpdateRateText->setValue(iTextUpdateRate);
  m_ui->checkBoxPowerMeterAllBands->setChecked(powerMeterAllBands);
  for(int i=0;i<BAND_MAX;++i) { cPickupAddr[i]=savedPickupAddr[i]; cPickupType[i]=savedPickupType[i]; }
  on_comboBoxPowerMeterBand_currentIndexChanged(m_ui->comboBoxPowerMeterBand->currentIndex());
  m_ui->checkBoxRotatorWindowStartOnStop->setChecked(frameRotatorWindowStartOnTop);
  m_ui->checkBoxConnectOnStartup->setChecked(connectOnStart); m_ui->checkBoxActivityTimer->setChecked(activityTimer);
  m_ui->checkBoxRotatorShowMousePointer->setChecked(showMousePointer);
}
void SettingsDialog::reject() { restoreControls(); QDialog::reject(); }

QString SettingsDialog::getNetworkIPAddress(void) {
	return(strNetworkIPAddress);
}

unsigned int SettingsDialog::getNetworkPort(void) {
	return(iNetworkPort);
}

int SettingsDialog::getPosMainWindowX() {
	return(mainWindowPosX);
}

int SettingsDialog::getPosMainWindowY() {
	return(mainWindowPosY);
}

int SettingsDialog::getPosKeypadWindowX() {
	return(keypadWindowPosX);
}

int SettingsDialog::getPosKeypadWindowY() {
	return(keypadWindowPosY);
}

int SettingsDialog::getPosRotatorWindowX() {
	return(rotatorWindowPosX);
}

int SettingsDialog::getPosRotatorWindowY() {
	return(rotatorWindowPosY);
}

int SettingsDialog::getPosTerminalWindowX() {
	return(terminalWindowPosX);
}

int SettingsDialog::getPosTerminalWindowY() {
	return(terminalWindowPosY);
}

int SettingsDialog::getPosPowerMeterWindowX() {
  return(powerMeterWindowPosX);
}

int SettingsDialog::getPosPowerMeterWindowY() {
  return(powerMeterWindowPosY);
}

void SettingsDialog::setPosMainWindowX(int pos) {
	mainWindowPosX = pos;
}

void SettingsDialog::setPosMainWindowY(int pos) {
	mainWindowPosY = pos;
}

void SettingsDialog::setPosKeypadWindowX(int pos) {
	keypadWindowPosX = pos;
}

void SettingsDialog::setPosKeypadWindowY(int pos) {
	keypadWindowPosY = pos;
}

void SettingsDialog::setPosRotatorWindowX(int pos) {
	rotatorWindowPosX = pos;
}

void SettingsDialog::setPosRotatorWindowY(int pos) {
	rotatorWindowPosY = pos;
}

void SettingsDialog::setPosTerminalWindowX(int pos) {
	terminalWindowPosX = pos;
}

void SettingsDialog::setPosTerminalWindowY(int pos) {
	terminalWindowPosY = pos;
}

void SettingsDialog::setPosPowerMeterWindowX(int pos) {
  powerMeterWindowPosX = pos;
}

void SettingsDialog::setPosPowerMeterWindowY(int pos) {
  powerMeterWindowPosY = pos;
}

void SettingsDialog::setKeypadWindowOpen(bool state) {
	keypadWindowOpen = state;
}

void SettingsDialog::setRotatorWindowOpen(bool state) {
	rotatorWindowOpen = state;
}

void SettingsDialog::setTerminalWindowOpen(bool state) {
	terminalWindowOpen = state;
}

void SettingsDialog::setPowerMeterWindowOpen(bool state) {
  powerMeterWindowOpen = state;
}

bool SettingsDialog::getTerminalWindowOpen() {
	return(terminalWindowOpen);
}

bool SettingsDialog::getRotatorWindowOpen() {
	return(rotatorWindowOpen);
}

bool SettingsDialog::getKeypadWindowOpen() {
	return(keypadWindowOpen);
}

QString SettingsDialog::getPowerMeterNetworkIPAddress(void) {
  return(strPowerMeterNetworkIPAddress);
}

unsigned int SettingsDialog::getPowerMeterNetworkPort(void) {
  return(iPowerMeterNetworkPort);
}

bool SettingsDialog::getPowerMeterWindowOpen() {
  return(powerMeterWindowOpen);
}

bool SettingsDialog::getShowMousePointer()  {
  return(showMousePointer);
}

QString SettingsDialog::getBandInfoBoxName(int boxIndex) {
    return(bandInfoBoxName[boxIndex]);
}

int SettingsDialog::getBandInfoBoxAddr(int boxIndex) {
    return(bandInfoBoxAddr[boxIndex]);
}

bool SettingsDialog::getPowerMeterEnabled() {
  return(bPowerMeterEnabled);
}

unsigned char SettingsDialog::getPowerMeterPickupType(unsigned char band) {
  return band < BAND_MAX ? savedPickupType[band] : 0;
}
int SettingsDialog::getPowerMeterFullScale(unsigned char band) {
  static const int ranges[]{0,200,1000,1500,2000,3000,5000,10000,15000,100};
  return ranges[getPowerMeterPickupType(band)];
}

unsigned char SettingsDialog::getPowerMeterPickupAddr(unsigned char band) {
  return band < BAND_MAX ? savedPickupAddr[band] : 0;
}

//

void SettingsDialog::on_pushButtonOK_clicked() {
  saveSettings();
  this->hide();
}

void SettingsDialog::on_pushButtonCancel_clicked() {
  reject();
}

void SettingsDialog::on_comboBoxPowerMeterBand_currentIndexChanged(int index) {
  if (index < 0 || index >= BAND_MAX) return;
  QSignalBlocker address(m_ui->spinBoxPowerMeterAddress),scaling(m_ui->comboBoxPowerMeterScaling);
  m_ui->spinBoxPowerMeterAddress->setValue(cPickupAddr[index]);
  m_ui->comboBoxPowerMeterScaling->setCurrentIndex(m_ui->comboBoxPowerMeterScaling->findData(cPickupType[index]));
}

void SettingsDialog::on_spinBoxPowerMeterAddress_valueChanged(int arg1) {
  if(m_ui->comboBoxPowerMeterBand->currentIndex()<0 || m_ui->comboBoxPowerMeterBand->currentIndex()>=BAND_MAX) return;
  if (m_ui->checkBoxPowerMeterAllBands->isChecked()) {
    for(unsigned char i=0;i<BAND_MAX;i++)
      cPickupAddr[i] = arg1;
  }
  else
    cPickupAddr[m_ui->comboBoxPowerMeterBand->currentIndex()] = arg1;
}

void SettingsDialog::on_comboBoxPowerMeterScaling_currentIndexChanged(int index) {
  if(index<0) return;
  const int type=m_ui->comboBoxPowerMeterScaling->itemData(index).toInt();
  if(m_ui->comboBoxPowerMeterBand->currentIndex()<0 || m_ui->comboBoxPowerMeterBand->currentIndex()>=BAND_MAX) return;
  if (m_ui->checkBoxPowerMeterAllBands->isChecked()) {
    for(unsigned char i=0;i<BAND_MAX;i++)
      cPickupType[i] = type;
  }
  else
    cPickupType[m_ui->comboBoxPowerMeterBand->currentIndex()] = type;
}

void SettingsDialog::on_checkBoxPowerMeterAllBands_clicked(bool checked) {
  if(checked) {
    for (unsigned char i=0;i<BAND_MAX;i++) {
      cPickupAddr[i] = m_ui->spinBoxPowerMeterAddress->value();
      cPickupType[i] = m_ui->comboBoxPowerMeterScaling->currentData().toInt();
    }
  }
}
