#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H
#include "../../../uC/band_plan.h"

#include <QDialog>
#include <QUrl>

#include <QMainWindow>
#include <qsettings.h>

#include "ui_settingsdialog.h"

namespace Ui {
    class SettingsDialog;
}

class SettingsDialog : public QDialog {
    Q_OBJECT
    Q_DISABLE_COPY(SettingsDialog)
public:
	explicit SettingsDialog(QWidget *parent = 0);
	virtual ~SettingsDialog();

  QString getNetworkIPAddress(void);
  QString getPowerMeterNetworkIPAddress(void);
  unsigned int getNetworkPort(void);
  unsigned int getPowerMeterNetworkPort(void);

	int getPosMainWindowX();
	int getPosMainWindowY();
	int getPosKeypadWindowX();
	int getPosKeypadWindowY();
	int getPosRotatorWindowX();
	int getPosRotatorWindowY();
	int getPosTerminalWindowX();
	int getPosTerminalWindowY();
  int getPosPowerMeterWindowX();
  int getPosPowerMeterWindowY();

	void setPosMainWindowX(int pos);
	void setPosMainWindowY(int pos);
	void setPosKeypadWindowX(int pos);
	void setPosKeypadWindowY(int pos);
	void setPosRotatorWindowX(int pos);
	void setPosRotatorWindowY(int pos);
	void setPosTerminalWindowX(int pos);
	void setPosTerminalWindowY(int pos);
  void setPosPowerMeterWindowX(int pos);
  void setPosPowerMeterWindowY(int pos);

	void setKeypadWindowOpen(bool state);
	void setRotatorWindowOpen(bool state);
	void setTerminalWindowOpen(bool state);
  void setPowerMeterWindowOpen(bool state);
	bool getTerminalWindowOpen();
	bool getRotatorWindowOpen();
	bool getKeypadWindowOpen();
  bool getPowerMeterWindowOpen();

  bool getPowerMeterEnabled();
  enum PowerSource { AnalyzerSource=0, LegacyGateway=1 };
  PowerSource getPowerMeterSource() const { return powerSource; }
  QUrl getPowerMeterAnalyzerUrl() const { return QUrl(analyzerUrl); }
  int getPowerMeterPeakHold() const { return peakHold; }
  int getPowerMeterAveraging() const { return averaging; }
  enum FrameWindow { MainFrame,RotatorFrame,MeterFrame,KeypadFrame,TerminalFrame,SettingsFrame,FrameCount };
  bool getWindowFrame(FrameWindow window) const { return window>=0 && window<FrameCount ? windowFrames[window] : true; }
  void setWindowFrame(FrameWindow window,bool visible);

  bool getConnectOnStart();
  bool getFrameRotatorWindowStartOnTop();

  bool getActivityTimer();
  int  getActivityTimerTimeoutLimit();

  bool getShowMousePointer();
  unsigned char getPowerMeterPickupAddr(unsigned char band);

  QString getBandInfoBoxName(int boxIndex);
  int getBandInfoBoxAddr(int boxIndex);

  unsigned int getPowerMeterBargraphsUpdateRate();
  unsigned int getPowerMeterTextUpdateRate();

  unsigned char getPowerMeterPickupType(unsigned char band);
  int getPowerMeterFullScale(unsigned char band);

  void saveSettings();
signals:
  void settingsApplied();
  void windowFramesChanged();
protected:
	virtual void changeEvent(QEvent *e);
private:
	Ui::SettingsDialog *m_ui;
	QString strNetworkIPAddress;
  QString strPowerMeterNetworkIPAddress;
  unsigned int iNetworkPort;
  unsigned int iPowerMeterNetworkPort;
  bool bPowerMeterEnabled = false;
  PowerSource powerSource=AnalyzerSource;
  QString analyzerUrl;
  int peakHold=500,averaging=1;
  QComboBox *powerSourceControl;
  QLineEdit *analyzerControl;
  QSpinBox *peakControl,*averagingControl;
  bool windowFrames[FrameCount]{true,true,true,true,true,true};
  QCheckBox *frameControls[FrameCount]{};

  unsigned int iBargraphsUpdateRate;
  unsigned int iTextUpdateRate;

  int mainWindowPosX;
	int mainWindowPosY;
	int keypadWindowPosX;
	int keypadWindowPosY;
	int rotatorWindowPosX;
	int rotatorWindowPosY;
	int terminalWindowPosX;
	int terminalWindowPosY;
  int powerMeterWindowPosX;
  int powerMeterWindowPosY;

	bool keypadWindowOpen;
	bool rotatorWindowOpen;
	bool terminalWindowOpen;
  bool powerMeterWindowOpen;

  bool frameRotatorWindowStartOnTop;
  bool connectOnStart;

  bool activityTimer;
  int activityTimerTimeoutLimit;
  bool showMousePointer;

  unsigned char cPickupAddr[BAND_MAX]{};
  unsigned char cPickupType[BAND_MAX]{};
  unsigned char savedPickupAddr[BAND_MAX]{},savedPickupType[BAND_MAX]{};
  void restoreControls();
  bool powerMeterAllBands;

  QString bandInfoBoxName[6];
  int bandInfoBoxAddr[6];
public slots:
  void reject() override;
	void groupboxNetworkClicked(bool state);
	void btnOKClicked();
	void btnCancelClicked();
private slots:
  void on_pushButtonOK_clicked();
  void on_pushButtonCancel_clicked();
  void on_comboBoxPowerMeterBand_currentIndexChanged(int index);
  void on_spinBoxPowerMeterAddress_valueChanged(int arg1);
  void on_comboBoxPowerMeterScaling_currentIndexChanged(int index);
  void on_checkBoxPowerMeterAllBands_clicked(bool checked);
};

#endif // SETTINGSDIALOG_H
