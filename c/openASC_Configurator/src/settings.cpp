#include "settings.h"

SettingsClass::SettingsClass() {
	//Set the default values
	networkAddress = 0x01;
	deviceIsMaster = false;
	nrOfDevices = 10;

	for (int i=0;i<BAND_MAX;i++) {
		powerMeterAddress[i] = 0;
		powerMeterVSWRAlarmValue[i] = 0;
		powerMeterRefPowerValue[i] = 0;
	}


	powerMeterUpdateRateText = 100;
	powerMeterUpdateRateBargraph = 50;

	pttInterlockInput = 0;

	//Default amplifier status
	ampControlEnabled = false;
	ampAddr = 1;
	ampSubAddr = 0;
	ampFuncStatus = 0;
	ampBandSegmentCount = 1;

    /*! Ethernet */
    ethernetPort = 4750;
    ethernetIPAddr = "192.168.1.130";
    ethernetSubmask = "255.255.255.0";
    ethernetGateway = "192.168.1.1";
    ethernetEnabled = false;
    ethernetLocalMode = false;

	statusFieldIndex = 0;
}

void SettingsClass::writeSettings(QSettings& settings) {
	settings.beginGroup("Settings");
    settings.setValue("TXRXEnabled",txrxEnabled);
    settings.setValue("SK3WButtons",sk3wButtons);
    settings.setValue("AllowBandFollowers",allowBandFollowers);
    for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("PowerMeterFullScale[%1]").arg(i),powerMeterFullScale[i]);

	settings.setValue("networkAddress",networkAddress);

	if (deviceIsMaster == true)
		settings.setValue("deviceIsMaster",1);
	else
		settings.setValue("deviceIsMaster",0);
	
	settings.setValue("nrOfDevices",nrOfDevices);
	
    for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("PowerMeterAddress[%1]").arg(i),powerMeterAddress[i]);

    for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("PowerMeterVSWRAlarmValue[%1]").arg(i),QString::number(powerMeterVSWRAlarmValue[i],'f',2));

    for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("PowerMeterRefPowerValue[%1]").arg(i),powerMeterRefPowerValue[i]);


	settings.setValue("PowerMeterDisplayUpdateRateText",powerMeterUpdateRateText);
	settings.setValue("PowerMeterDisplayUpdateRateBargraph",powerMeterUpdateRateBargraph);
	settings.setValue("PowerMeterTextHoldMs",powerMeterTextHold);
	settings.setValue("PowerMeterMarkerHoldMs",powerMeterMarkerHold);
	settings.setValue("PowerMeterBarSamples",powerMeterBarSamples);

	settings.setValue("PTTInterlockInput",pttInterlockInput);

	settings.setValue("AmpControlEnabled",ampControlEnabled);
	settings.setValue("AmpAddr",ampAddr);
	settings.setValue("AmpSubAddr",ampSubAddr);
	settings.setValue("AmpFuncStatus",ampFuncStatus);
	settings.setValue("AmpBandSegmentCount",ampBandSegmentCount);

  settings.setValue("EthernetEnabled",ethernetEnabled);
  settings.setValue("EthernetIPAddr",ethernetIPAddr);
  settings.setValue("EthernetSubmask",ethernetSubmask);
  settings.setValue("EthernetIPGateway",ethernetGateway);
  settings.setValue("EthernetPort",ethernetPort);
  settings.remove("EthernetLocalMode");

	settings.setValue("StatusFieldIndex",statusFieldIndex);

	settings.endGroup();
}

void SettingsClass::loadSettings(QSettings& settings) {
	settings.beginGroup("Settings");
    const auto txrx=settings.value("TXRXEnabled",true).toString().trimmed().toLower();
    txrxEnabled=txrx!="false" && txrx!="0";
    const auto sk3w=settings.value("SK3WButtons",false).toString().trimmed().toLower();
    sk3wButtons=sk3w=="true" || sk3w=="1";
    const auto followers=settings.value("AllowBandFollowers",false).toString().trimmed().toLower();
    allowBandFollowers=followers=="true" || followers=="1";
    for(int i=0;i<BAND_MAX;++i) powerMeterFullScale[i]=settings.value(QString("PowerMeterFullScale[%1]").arg(i),0).toUInt();

	networkAddress = settings.value("networkAddress",networkAddress).toInt();
	
	if (settings.value("deviceIsMaster").toInt() == 1)
		deviceIsMaster = true;
	else
		deviceIsMaster = false;
	
    for(int i=0;i<BAND_MAX;++i) powerMeterAddress[i]=settings.value(QString("PowerMeterAddress[%1]").arg(i),powerMeterAddress[i]).toInt();

    for(int i=0;i<BAND_MAX;++i) powerMeterVSWRAlarmValue[i]=settings.value(QString("PowerMeterVSWRAlarmValue[%1]").arg(i),powerMeterVSWRAlarmValue[i]).toDouble();

    for(int i=0;i<BAND_MAX;++i) powerMeterRefPowerValue[i]=settings.value(QString("PowerMeterRefPowerValue[%1]").arg(i),powerMeterRefPowerValue[i]).toInt();


	powerMeterUpdateRateText = settings.value("PowerMeterDisplayUpdateRateText",powerMeterUpdateRateText).toInt();
	powerMeterUpdateRateBargraph = settings.value("PowerMeterDisplayUpdateRateBargraph",powerMeterUpdateRateBargraph).toInt();
	powerMeterTextHold = settings.value("PowerMeterTextHoldMs",powerMeterTextHold).toUInt();
	powerMeterMarkerHold = settings.value("PowerMeterMarkerHoldMs",powerMeterMarkerHold).toUInt();
	powerMeterBarSamples = settings.value("PowerMeterBarSamples",powerMeterBarSamples).toUInt();

	pttInterlockInput = settings.value("PTTInterlockInput",pttInterlockInput).toInt();

	nrOfDevices = settings.value("nrOfDevices",nrOfDevices).toInt();
	
	ampControlEnabled = settings.value("AmpControlEnabled",ampControlEnabled).toBool();
	ampAddr = settings.value("AmpAddr",ampAddr).toInt();
	ampSubAddr = settings.value("AmpSubAddr",ampSubAddr).toInt();
	ampFuncStatus = settings.value("AmpFuncStatus",ampFuncStatus).toInt();
	ampBandSegmentCount = settings.value("AmpBandSegmentCount",ampBandSegmentCount).toInt();

    ethernetEnabled = settings.value("EthernetEnabled",ethernetEnabled).toBool();
    ethernetIPAddr = settings.value("EthernetIPAddr",ethernetIPAddr).toString();
    ethernetSubmask = settings.value("EthernetSubmask",ethernetSubmask).toString();
    ethernetGateway = settings.value("EthernetIPGateway",ethernetGateway).toString();
    ethernetPort = settings.value("EthernetPort",ethernetPort).toInt();
    ethernetLocalMode = false;

	statusFieldIndex = settings.value("StatusFieldIndex",statusFieldIndex).toInt();

	settings.endGroup();
}

void SettingsClass::sendSettings(CommClass& serialPort) {
	unsigned char tx_buff[60];
		
	tx_buff[0] = CTRL_SET_DEVICE_SETTINGS_NETWORK;
	tx_buff[1] = networkAddress;
	tx_buff[2] = nrOfDevices;

	if (deviceIsMaster)
		tx_buff[3] = 1;
	else
		tx_buff[3] = 0;
	
	serialPort.addTXMessage(CTRL_SET_DEVICE_SETTINGS, 4, tx_buff);

    for(int i=0;i<BAND_MAX;++i) {
        const unsigned int swr=qRound(powerMeterVSWRAlarmValue[i]*100);
        tx_buff[0]=10; tx_buff[1]=i; tx_buff[2]=powerMeterAddress[i];
        tx_buff[3]=swr>>8; tx_buff[4]=swr&255;
        tx_buff[5]=powerMeterRefPowerValue[i]>>8; tx_buff[6]=powerMeterRefPowerValue[i]&255;
        serialPort.addTXMessage(CTRL_SET_DEVICE_SETTINGS,7,tx_buff);
    }
    tx_buff[0]=11; tx_buff[1]=powerMeterUpdateRateText>>8; tx_buff[2]=powerMeterUpdateRateText&255;
    tx_buff[3]=powerMeterUpdateRateBargraph>>8; tx_buff[4]=powerMeterUpdateRateBargraph&255;
    serialPort.addTXMessage(CTRL_SET_DEVICE_SETTINGS,5,tx_buff);

	tx_buff[0] = CTRL_SET_DEVICE_SETTINGS_OTHER;
	tx_buff[1] = pttInterlockInput;

	if (ampControlEnabled)
		tx_buff[2] = 1;
	else
		tx_buff[2] = 0;

	tx_buff[3] = ampAddr;	// Amp addr
	tx_buff[4] = ampSubAddr; // Amp sub addr
	tx_buff[5] = ampFuncStatus & 0x00FF; // Amp functions lower bits
	tx_buff[6] = (ampFuncStatus & 0xFF00) >> 8; // Amp functions higher bits
	tx_buff[7] = ampBandSegmentCount; // The number of band segments the amplifier has got
	tx_buff[8] = statusFieldIndex & 0x00FF;

	serialPort.addTXMessage(CTRL_SET_DEVICE_SETTINGS, 9, tx_buff);


    QStringList listIP = ethernetIPAddr.split('.');
    QStringList listSubmask = ethernetSubmask.split('.');
    QStringList listGateway = ethernetGateway.split('.');

    tx_buff[0] = CTRL_SET_DEVICE_SETTINGS_ETHERNET;

    if (listIP.size() == 4) {
      tx_buff[1] = listIP.takeFirst().toInt();
      tx_buff[2] = listIP.takeFirst().toInt();
      tx_buff[3] = listIP.takeFirst().toInt();
      tx_buff[4] = listIP.takeFirst().toInt();
    }
    else
    {
      tx_buff[1] = 0;
      tx_buff[2] = 0;
      tx_buff[3] = 0;
      tx_buff[4] = 0;
    }

    if (listSubmask.size() == 4) {
        tx_buff[5] = listSubmask.takeFirst().toInt();
        tx_buff[6] = listSubmask.takeFirst().toInt();
        tx_buff[7] = listSubmask.takeFirst().toInt();
        tx_buff[8] = listSubmask.takeFirst().toInt();
    }
    else
    {
      tx_buff[5] = 0;
      tx_buff[6] = 0;
      tx_buff[7] = 0;
      tx_buff[8] = 0;
    }

    if (listGateway.size() == 4) {
      tx_buff[9] = listGateway.takeFirst().toInt();
      tx_buff[10] = listGateway.takeFirst().toInt();
      tx_buff[11] = listGateway.takeFirst().toInt();
      tx_buff[12] = listGateway.takeFirst().toInt();
    }
    else
    {
      tx_buff[9] = 0;
      tx_buff[10] = 0;
      tx_buff[11] = 0;
      tx_buff[12] = 0;
    }

    tx_buff[13] = (ethernetPort >> 8) & 0xFF; //Upper byte
    tx_buff[14] = ethernetPort & 0xFF;       //Lower byte

    if (ethernetLocalMode)
        tx_buff[15] = 1;
    else
        tx_buff[15] = 0;

    serialPort.addTXMessage(CTRL_SET_DEVICE_SETTINGS, 16, tx_buff);

    tx_buff[0] = CTRL_SET_DEVICE_SETTINGS_SAVE;
    serialPort.addTXMessage(CTRL_SET_DEVICE_SETTINGS, 1, tx_buff);
}

bool SettingsClass::getEthernetLocalMode(){
    return(ethernetLocalMode);
}

void SettingsClass::setEthernetLocalMode(bool state){
    Q_UNUSED(state);
    ethernetLocalMode = false;
}

void SettingsClass::setPTTInterlockInput(unsigned char value) {
		pttInterlockInput = value;
}

unsigned char SettingsClass::getPTTInterlockInput(void) {
		return(pttInterlockInput);
}

void SettingsClass::setPowerMeterAddress(unsigned char band, unsigned char address) {
	if (band == 99) {
		for (int i=0;i<BAND_MAX;i++)
			powerMeterAddress[i] = address;
	}
	else
		powerMeterAddress[band] = address;
}

unsigned char SettingsClass::getPowerMeterAddress(unsigned char band) {
		return(powerMeterAddress[band]);
}

void SettingsClass::setPowerMeterVSWRAlarm(unsigned char band, float swr) {
	if (band == 99)	{
		for (unsigned char i=0;i<BAND_MAX;i++)
			powerMeterVSWRAlarmValue[i] = swr;
	}
	else
		powerMeterVSWRAlarmValue[band] = swr;
}

void SettingsClass::setPowerMeterRefPower(unsigned char band, unsigned int power) {
	if (band == 99)	{
		for (unsigned char i=0;i<BAND_MAX;i++)
			powerMeterRefPowerValue[i] = power;
	}
	else
		powerMeterRefPowerValue[band] = power;
}

unsigned int SettingsClass::getPowerMeterRefPower(unsigned char band) {
	return(powerMeterRefPowerValue[band]);
}

float SettingsClass::getPowerMeterVSWRAlarm(unsigned char band) {
		return(powerMeterVSWRAlarmValue[band]);
}

void SettingsClass::setPowerMeterUpdateRateText(unsigned int rate) {
		powerMeterUpdateRateText = rate;
}

void SettingsClass::setPowerMeterUpdateRateBargraph(unsigned int rate) {
		powerMeterUpdateRateBargraph = rate;
}

unsigned int SettingsClass::getPowerMeterUpdateRateText(void) {
		return(powerMeterUpdateRateText);
}

unsigned int SettingsClass::getPowerMeterUpdateRateBargraph(void) {
		return(powerMeterUpdateRateBargraph);
}

void SettingsClass::setNetworkAddress(int value) {
	networkAddress = value;
}

int SettingsClass::getNetworkAddress() {
	return(networkAddress);
}

void SettingsClass::setDeviceIsMaster(bool state) {
	deviceIsMaster = state;
}

bool SettingsClass::getDeviceIsMaster() {
	return(deviceIsMaster);
}

void SettingsClass::setNumberOfDevices(int deviceCount) {
	nrOfDevices = deviceCount;
}

int SettingsClass::getNumberOfDevices() {
	return(nrOfDevices);
}

void SettingsClass::setAmpFuncStatus(unsigned char index, bool state) {
	if (state)
		ampFuncStatus |= (1<<index);
	else
		ampFuncStatus &= ~(1<<index);
}

bool SettingsClass::getAmpFuncStatus(unsigned char index) {
	if (ampFuncStatus & (1<<index))
		return(true);
	else
		return(false);
}

void SettingsClass::setAmpControlEnabled(bool state) {
	ampControlEnabled = state;
}

bool SettingsClass::getAmpControlEnabled() {
	return(ampControlEnabled);
}

void SettingsClass::setAmpAddr(unsigned char addr) {
	ampAddr = addr;
}

void SettingsClass::setAmpSubAddr(unsigned char addr) {
	ampSubAddr = addr;
}

unsigned char SettingsClass::getAmpAddr() {
	return(ampAddr);
}

unsigned char SettingsClass::getAmpSubAddr() {
	return(ampSubAddr);
}

unsigned char SettingsClass::getAmpBandSegmentCount() {
	return(ampBandSegmentCount);
}

void SettingsClass::setAmpBandSegmentCount(unsigned char segments) {
	ampBandSegmentCount = segments;
}

void SettingsClass::setEthernetIPAddr(QString address) {
  ethernetIPAddr = address;
}

void SettingsClass::setEthernetSubmask(QString address) {
	ethernetSubmask = address;
}

void SettingsClass::setEthernetGateway(QString address) {
  ethernetGateway = address;
}

void SettingsClass::setEthernetPort(unsigned int port) {
  ethernetPort = port;
}

QString SettingsClass::getEthernetIPAddr(void) {
  return(ethernetIPAddr);
}

QString SettingsClass::getEthernetSubmask(void) {
	return(ethernetSubmask);
}

QString SettingsClass::getEthernetGateway(void) {
  return(ethernetGateway);
}

unsigned int SettingsClass::getEthernetPort(void) {
  return(ethernetPort);
}

bool SettingsClass::getEthernetEnabled(void) {
  return(ethernetEnabled);
}

void SettingsClass::setEthernetEnabled(bool state) {
  ethernetEnabled = state;
}

void SettingsClass::setStatusFieldIndex(int index) {
	statusFieldIndex = index;
}

int SettingsClass::getStatusFieldIndex() {
	return(statusFieldIndex);
}
