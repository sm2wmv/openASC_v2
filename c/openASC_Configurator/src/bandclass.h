#ifndef __BANDCLASS_H__
#define __BANDCLASS_H__

#include <qsettings.h>

#include "main.h"
#include "commclass.h"

#define SUBMENU_NONE				0
#define SUBMENU_VERT_ARRAY	1
#define SUBMENU_STACK				2

typedef struct {
	int directionCount;
	QString directionName[8];
	QString directionOutputStr[8];
} structSubMenu4SQ;

typedef struct {
	int combinationCount;
	QString stackName;
	QString combinationName[6];
	QString combinationOutputStr[6];
} structSubMenuStack;

class BandClass
{
	public:
        BandClass();
        int getSegmentCount() const { return segmentCount; }
        void setSegmentCount(int count) { segmentCount=count; }
        int getSegmentLow(int index) const { return segmentLow[index]; }
        int getSegmentHigh(int index) const { return segmentHigh[index]; }
        QString getSegmentOutputs(int index) const { return segmentOutputs[index]; }
        bool getSegmentAmpTune(int index) const { return segmentAmpTune[index]; }
        void setSegmentAmpTune(int index,bool value) { segmentAmpTune[index]=value; }
        void setSegmentLow(int index,int value) { segmentLow[index]=value; }
        void setSegmentHigh(int index,int value) { segmentHigh[index]=value; }
        void setSegmentOutputs(int index,const QString &value) { segmentOutputs[index]=value; }
		void setIndex ( int new_index );
		int getIndex ( void );
		QString getBandName();
		
		void setCombinationAllowed(int combNr, bool state);
		bool getCombinationAllowed(int combNr);
				
		void setDefaultBandLimits();

		void setBandOutputStrHigh ( QString str );
		void setBandOutputStrLow ( QString str );
		QString getBandOutputStrHigh();
		QString getBandOutputStrLow();

		void setAntennaMultiband(int index, bool state);
		bool getAntennaMultiband(int index);
		int getFlagStatus(int index);
		
		QString getAntennaName ( int index );
		char setAntennaName ( int index, QString str );
		void setAntennaOutputStr ( int index, QString str );
		QString getAntennaOutputStr ( int index );

		void setBandLimitHighSegHighLimit ( int limit );
		int getBandLimitHighSegHighLimit ( void );
		void setBandLimitHighSegLowLimit ( int limit );
		int getBandLimitHighSegLowLimit ( void );
		void setBandLimitLowSegHighLimit ( int limit );
		int getBandLimitLowSegHighLimit ( void );
		void setBandLimitLowSegLowLimit ( int limit );
		int getBandLimitLowSegLowLimit ( void );

		void setSubMenuType(int ant_index, int type);
		int getSubMenuType(int ant_index);
		void setSubMenu4SQdirectionCount(int ant_index, int directions);
		int getSubMenu4SQdirectionCount(int ant_index);
		void setSubMenu4SQdirectionName(int ant_index, int index, QString str);
		QString getSubMenu4SQdirectionName(int ant_index, int index);
		void setSubMenu4SQdirectionOutputStr(int ant_index, int index, QString str);
		QString getSubMenu4SQdirectionOutputStr(int ant_index, int index);
		
		void setSubMenuStackCombinationCount(int ant_index, int combos);
		int getSubMenuStackCombinationCount(int ant_index);
		void setSubMenuStackName(int ant_index, QString str);
		QString getSubMenuStackName(int ant_index);
		void setSubMenuStackCombinationName(int ant_index, int index, QString str);
		QString getSubMenuStackCombinationName(int ant_index, int index);
		void setSubMenuStackCombinationOutputStr(int ant_index, int index, QString str);
		QString getSubMenuStackCombinationOutputStr(int ant_index, int index);
		
        int getBandLockConf();
        void setBandLockConf(int conf);

        void writeSettings(QSettings& settings,int segmentSlots);
		void loadSettings ( QSettings& settings );
        void sendSettings(CommClass& serialPort,int segmentSlots);
		
		void setDefaultAntenna(int index);
		int getDefaultAntenna();
		void setRotatorProperties(unsigned char antIndex, int index, unsigned char addr, unsigned char subAddr, int startHeading, unsigned int degrees);
		int getRotatorIndex(unsigned char antIndex);
		
		void setHasRotator(unsigned char ant_index, bool state);
	private:
		unsigned char rotatorAddress[4];
		unsigned char rotatorSubAddress[4];
		int rotatorIndex[4];
		int rotatorStartHeading[4];
		unsigned int rotatorDegrees[4];
		unsigned char rotatorDelay[4];
        int bandLockConf;
	protected:
		int bandIndex;
        int segmentCount=1;
        int segmentLow[BAND_SEGMENT_MAX]={},segmentHigh[BAND_SEGMENT_MAX]={};
        QString segmentOutputs[BAND_SEGMENT_MAX];
        bool segmentAmpTune[BAND_SEGMENT_MAX]={};
		structSubMenu4SQ subMenu4SQ[4];
		structSubMenuStack subMenuStack[4];
//		struct_antenna antenna_data;

		QString antennaOutputStr[15];
		QString antennaName[4];
		int defaultAntennaIndex;
		int antennaOutputStrLength[15];
		QString bandName;
		unsigned char antennaFlags[4];
		bool antennaOutputCombAllowed[16];
		bool multiband[4];
		bool hasRotator[4];
		//0 = none
		//1 = 4-SQ
		//2 = STACK
		int subMenuType[4];
};

#endif // __BANDCLASS_H__
