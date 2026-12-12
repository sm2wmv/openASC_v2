#ifndef MAINWINDOWIMPL_H
#define MAINWINDOWIMPL_H
#include "../../../uC/band_plan.h"
//
#include <QMainWindow>
#include "ui_mainwindow.h"
#include "rotatordialog.h"
#include "settingsdialog.h"
#include "terminaldialog.h"
#include "tcpclass.h"
#include "keypad.h"
#include "powermeterdialog.h"
#include "wmvbusclient.h"
#include "../../common/analyzerpower.h"
#include "boxclient.h"
#include "boxmenu.h"

#include <QtNetwork>
#include <QTcpSocket>
#include <QTimer>
#include <QImage>
#include <QProgressBar>
#include <QCheckBox>
#include <QMessageBox>
#include <QMutex>


typedef struct {
	unsigned char currentBand;
	unsigned char currentAntennas;
	unsigned char currentRXAntennas;
	unsigned char subMenuType[4];
	unsigned char antennaFlags[4];
	unsigned char antSubOptSelected[4];
//struct_sub_menu_array subMenuArray;
//	struct_sub_menu_stack subMenuStack;
} status_struct;

class MainWindowImpl : public QMainWindow, public Ui::MainWindowImpl {
Q_OBJECT
public:
  MainWindowImpl( QWidget * parent = 0, Qt::WindowFlags f = {} );
  ~MainWindowImpl() override;
  QMessageBox *msgBox;
  RotatorDialog *rotatorWindow;
  SettingsDialog *settingsDialog;
  terminalDialog *terminalWindow;
  PowerMeterDialog *powerMeterWindow;
  void pushButtonPressed(unsigned char button);
  QString getBandName(int bandIndex);
  TCPClass *TCPComm;
  BoxClient *boxClient;
  BoxMenu *boxMenu;
  WMVBusClient *busClient;
  Keypad *keypadWindow;
  void updateDisplay();
  void closeEvent ( QCloseEvent * event );
  void setLEDStatus(unsigned int led_status, unsigned char led_ptt_status);
private:
  int interfaceType;
  QTimer *timerPollRXQueue;
  QTimer *timerPollStatus;
  QTimer *timerActivity;
  status_struct status;
  int currBand;
  int activityTimeoutCounter = 0;
  void resetGUI();
  void receiveControllerMessage(const QByteArray &message);
  QTimer reconnectTimer,rebootDisconnectTimer;
  unsigned char currBandInfoAddr[6];
  unsigned char currBandInfoBand[6];
  unsigned char currBandInfoAntComb[6];
  unsigned char currBandInfoRXAnt[6];
  unsigned char currBandInfoPTTState[6];
  unsigned char rotatorIndexList[BAND_MAX][4]{};
  void updateBandInfo();
  void updateAntInfo();
  QMutex mutex;
  QPushButton *pushButtonRXAnt[12];
  QLabel *labelRXAntennas;
  QVBoxLayout *rxAntennaLayout;
  int timerConnectionTimeoutCounter = 0;
  unsigned int currStatus = 0;
  int currRXAntenna = 0;
  bool quitting=false;
  PowerMeter::Analyzer *powerAnalyzer;
  QString powerContext;
  QElapsedTimer powerStatusAge,legacyAttempt;
  void updatePowerMeter();
  void stopPowerMeter();
  QString translateBoxName(int radioIndex);
  void updateNativeState();
  QPushButton *auxButtons[2]{};
  bool auxHeld[2]{};
  void sendAux(int index,bool pressed);
  void releaseAux();
  bool event(QEvent *event) override;
  std::array<QByteArray,4> nativeDirections;
private slots:
public slots:
  void actionRebootTriggered();
  void WindowRotatorsTriggered();
  void actionConnectTriggered();
  void actionDisconnectTriggered();
  void actionSettingsEditTriggered();
  void actionTerminalTriggered();
  void actionKeypadTriggered();
  void actionPowerMeterTriggered();
  void actionReconnect();

  void pushButtonTX1Clicked();
  void pushButtonTX2Clicked();
  void pushButtonTX3Clicked();
  void pushButtonTX4Clicked();

  void comboBoxBandIndexChanged(int index);

  void pushButtonRXAnt1Clicked();
  void pushButtonRXAnt2Clicked();
  void pushButtonRXAnt3Clicked();
  void pushButtonRXAnt4Clicked();
  void pushButtonRXAnt5Clicked();
  void pushButtonRXAnt6Clicked();
  void pushButtonRXAnt7Clicked();
  void pushButtonRXAnt8Clicked();
  void pushButtonRXAnt9Clicked();
  void pushButtonRXAnt10Clicked();
  void pushButtonRXAnt11Clicked();
  void pushButtonRXAnt12Clicked();

  void pushButtonRXAntEnableClicked();

  void timerPollRXQueueUpdate();
  void timerPollStatusUpdate();
  void timerActivityUpdate();

  void pushButtonMenuClicked();
  void pushButtonMenuEnterClicked();
  void pushButtonMenuLeftClicked();
  void pushButtonMenuRightClicked();

  void pushButtonSubClicked();
  void quitProgram(void);
  void selectRXAntenna(int index);
};
#endif





