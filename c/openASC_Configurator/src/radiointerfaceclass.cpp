/***************************************************************************
 *   Copyright (C) 2009 by Mikael Larsmark, SM2WMV   *
 *   mike@sm3wmv.com   *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************/

#include "radiointerfaceclass.h"

RadioInterfaceClass::RadioInterfaceClass() {
	radioType = 0;
	radioMode = 0;
	radioBaudrate = 1;
	radioStopbits = 1;
	radioCIVAddress = 0x04;
	radioPollInterval = 100;
	radioSenseInput = 0;
	radioCATEnabled = false;
}

void RadioInterfaceClass::writeSettings(QSettings& settings) {
	settings.beginGroup("RadioInterface");
		settings.setValue("radioType",radioType);
		settings.setValue("radioMode",radioMode);
		settings.setValue("radioBaudrate",radioBaudrate);
		settings.setValue("radioStopbits",radioStopbits);
		settings.setValue("radioCIVAddress",radioCIVAddress);
		settings.setValue("radioPollInterval",radioPollInterval);
		settings.setValue("radioCATEnabled",radioCATEnabled);
		settings.setValue("radioSenseInput", radioSenseInput);
		settings.setValue("radioNoPollDuringTX",radioNoPollDuringTX);
        settings.setValue("radioRXPreamp",radioRXPreamp);
        settings.setValue("radioCATConnection",radioCATConnection);
        settings.setValue("PowerEnabled",radioPowerEnabled);
        settings.setValue("FrequencyPopupSeconds",frequencySeconds);
        settings.setValue("SegmentPopupSeconds",segmentSeconds);
        for(int i=0;i<BAND_MAX;++i) settings.setValue(QString("BandPowerW[%1]").arg(i),bandPower[i]);
	settings.endGroup();
}

void RadioInterfaceClass::loadSettings(QSettings& settings) {
    const bool legacy=settings.value("Format/Version",0).toInt()==0;
	settings.beginGroup("RadioInterface");
		radioType = settings.value("radioType",radioType).toInt();
		radioMode = settings.value("radioMode",radioMode).toInt();
		radioBaudrate = settings.value("radioBaudrate",radioBaudrate).toInt();
		radioStopbits = settings.value("radioStopbits",legacy ? 0 : 1).toInt()+(legacy ? 1 : 0);
		radioCIVAddress = settings.value("radioCIVAddress",radioCIVAddress).toInt();
		radioPollInterval = settings.value("radioPollInterval",radioPollInterval).toInt();
		radioCATEnabled = settings.value("radioCATEnabled",radioCATEnabled).toBool();
		radioSenseInput = settings.value("radioSenseInput",radioSenseInput).toInt();
        const auto txPolicy=settings.value("radioNoPollDuringTX",true).toString().trimmed().toLower();
        radioNoPollDuringTX = txPolicy!="false" && txPolicy!="0";
        radioRXPreamp=settings.value("radioRXPreamp",0).toInt();
        radioCATConnection=settings.value("radioCATConnection",0).toInt();
        radioPowerEnabled=settings.value("PowerEnabled",false).toBool();
        frequencySeconds=settings.value("FrequencyPopupSeconds",0).toInt();
        segmentSeconds=settings.value("SegmentPopupSeconds",3).toInt();
        for(int i=0;i<BAND_MAX;++i) bandPower[i]=settings.value(QString("BandPowerW[%1]").arg(i),0).toInt();
	settings.endGroup();	
}

void RadioInterfaceClass::sendSettings(CommClass& serialPort) {
	unsigned char tx_buff[20];
	
	tx_buff[0] = CTRL_SET_RADIO_SETTINGS_ALL;
	tx_buff[1] = radioType;
	tx_buff[2] = radioMode;

	if (radioCATEnabled)
			tx_buff[3] = 1;
	else
			tx_buff[3] = 0;

	tx_buff[4] = radioBaudrate;
	tx_buff[5] = radioStopbits;
	tx_buff[6] = radioCIVAddress;
	tx_buff[7] = radioPollInterval;
	tx_buff[8] = radioSenseInput;
	
	serialPort.addTXMessage(CTRL_SET_RADIO_SETTINGS,9,tx_buff);

	//Save the settings to the EEPROM
	tx_buff[0] = CTRL_SET_RADIO_SETTINGS_SAVE;
	serialPort.addTXMessage(CTRL_SET_RADIO_SETTINGS,1,tx_buff);
}

void RadioInterfaceClass::setSenseInput(unsigned char index) {
		radioSenseInput = index;
}

unsigned char RadioInterfaceClass::getSenseInput() {
		return(radioSenseInput);
}

unsigned char RadioInterfaceClass::setCATEnable(bool state) {
		radioCATEnabled = state;
		return state ? 1 : 0;
}

bool RadioInterfaceClass::getCATEnabled() {
		return(radioCATEnabled);
}

void RadioInterfaceClass::setRadioType(unsigned char type) {
	radioType = type;
}

void RadioInterfaceClass::setRadioMode(unsigned char mode) {
	radioMode = mode;
}

unsigned char RadioInterfaceClass::getRadioType() {
	return(radioType);
}

unsigned char RadioInterfaceClass::getRadioMode() {
	return(radioMode);
}

void RadioInterfaceClass::setBaudrate(unsigned char baudrate) {
	radioBaudrate = baudrate;
}

unsigned char RadioInterfaceClass::getBaudrate() {
	return(radioBaudrate);
}

void RadioInterfaceClass::setStopbits(unsigned char stopbits) {
	radioStopbits = stopbits;
}

unsigned char RadioInterfaceClass::getStopbits() {
	return(radioStopbits);
}

void RadioInterfaceClass::setCIVAddress(unsigned char address) {
	radioCIVAddress = address;
}

unsigned char RadioInterfaceClass::getCIVAddress() {
	return(radioCIVAddress);
}

void RadioInterfaceClass::setPollInterval(unsigned char interval) {
	radioPollInterval = interval;
}

unsigned char RadioInterfaceClass::getPollInterval() {
	return(radioPollInterval);
}
