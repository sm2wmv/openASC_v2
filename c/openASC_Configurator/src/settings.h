#ifndef __SETTINGS_CLASS_H__
#define __SETTINGS_CLASS_H__

#include <qsettings.h>
#include "main.h"

#include "commclass.h"

class SettingsClass {
	public:
		SettingsClass();
		void writeSettings ( QSettings& settings );
		void loadSettings ( QSettings& settings );
		void sendSettings(CommClass& serialPort);
		bool getTXRXEnabled() const { return txrxEnabled; }
		void setTXRXEnabled(bool enabled) { txrxEnabled=enabled; }
        bool getAllowBandFollowers() const { return allowBandFollowers; }
        void setAllowBandFollowers(bool enabled) { allowBandFollowers=enabled; }
        bool getSK3WButtons() const { return sk3wButtons; }
        void setSK3WButtons(bool enabled) { sk3wButtons=enabled; }
		
		void setNetworkAddress(int value);
		int getNetworkAddress();
		void setDeviceIsMaster(bool state);
		bool getDeviceIsMaster();
		void setNumberOfDevices(int deviceCount);
		int getNumberOfDevices();

		void setPowerMeterAddress(unsigned char band, unsigned char address);
		unsigned char getPowerMeterAddress(unsigned char band);
		void setPowerMeterVSWRAlarm(unsigned char band, float swr);
		float getPowerMeterVSWRAlarm(unsigned char band);
		void setPowerMeterRefPower(unsigned char band, unsigned int power);
		unsigned int getPowerMeterRefPower(unsigned char band);
        unsigned int getPowerMeterFullScale(unsigned char band) const { return band<BAND_MAX ? powerMeterFullScale[band] : 0; }
        void setPowerMeterFullScale(unsigned char band,unsigned int watts) {
            if(band<BAND_MAX) powerMeterFullScale[band]=watts;
            else if(band==99) for(auto &value:powerMeterFullScale) value=watts;
        }
		void setPowerMeterUpdateRateText(unsigned int rate);
		void setPowerMeterUpdateRateBargraph(unsigned int rate);
		unsigned int getPowerMeterUpdateRateText(void);
		unsigned int getPowerMeterUpdateRateBargraph(void);
		unsigned int getPowerMeterTextHold() const { return powerMeterTextHold; }
		unsigned int getPowerMeterMarkerHold() const { return powerMeterMarkerHold; }
		void setPowerMeterTextHold(unsigned int ms) { powerMeterTextHold=ms; }
		void setPowerMeterMarkerHold(unsigned int ms) { powerMeterMarkerHold=ms; }
		unsigned int getPowerMeterBarSamples() const { return powerMeterBarSamples; }
		void setPowerMeterBarSamples(unsigned int samples) { powerMeterBarSamples=samples; }
		int getPowerMeterTextView();
		void setPowerMeterTextView(int value);
		void setPTTInterlockInput(unsigned char);
		unsigned char getPTTInterlockInput(void);
		bool getAmpFuncStatus(unsigned char index);
		void setAmpFuncStatus(unsigned char index, bool state);
		void setAmpControlEnabled(bool state);
		bool getAmpControlEnabled();
		void setAmpAddr(unsigned char addr);
		void setAmpSubAddr(unsigned char addr);
		unsigned char getAmpAddr();
		unsigned char getAmpSubAddr();
		unsigned char getAmpBandSegmentCount();
		void setAmpBandSegmentCount(unsigned char segments);
		void setEthernetIPAddr(QString address);
		void setEthernetSubmask(QString address);
    void setEthernetGateway(QString address);
		void setEthernetPort(unsigned int port);
		QString getEthernetIPAddr(void);
		QString getEthernetSubmask(void);
    QString getEthernetGateway(void);
		unsigned int getEthernetPort(void);
		bool getEthernetEnabled(void);
		void setEthernetEnabled(bool state);
		void setStatusFieldIndex(int index);
		int getStatusFieldIndex();
    bool getEthernetLocalMode();
    void setEthernetLocalMode(bool state);
	private:
		bool txrxEnabled=true;
        bool sk3wButtons=false;
        bool allowBandFollowers=false;
		int networkAddress;
		bool deviceIsMaster;
		int nrOfDevices;
		unsigned char powerMeterAddress[BAND_MAX];
		float powerMeterVSWRAlarmValue[BAND_MAX];
		unsigned int powerMeterRefPowerValue[BAND_MAX];
        unsigned int powerMeterFullScale[BAND_MAX]={}; // Zero: meter-reported range.
		unsigned int powerMeterUpdateRateText;
		unsigned int powerMeterUpdateRateBargraph;
		unsigned int powerMeterTextHold=1000, powerMeterMarkerHold=1000;
		unsigned int powerMeterBarSamples=1;
		unsigned char pttInterlockInput; //0 = disabled, 1-7 -> ptt inputs
		bool ampControlEnabled;
		unsigned char ampAddr;
		unsigned char ampSubAddr;
		unsigned int ampFuncStatus;
		unsigned char ampBandSegmentCount;
		bool ethernetEnabled;
		QString ethernetIPAddr;
		QString ethernetSubmask;
    QString ethernetGateway;
    bool ethernetLocalMode;
		unsigned int ethernetPort;
    int statusFieldIndex;
	protected:
};

#endif
