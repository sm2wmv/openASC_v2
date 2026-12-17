#ifndef ROTATORDIALOG_H
#define ROTATORDIALOG_H
//

#include <QDialog>
#include "ui_rotatorwindow.h"

#include <QGraphicsView>
#include <QHBoxLayout>
#include <QLabel>

#include <QMouseEvent>
#include <QColor>
#include <QBrush>
#include <QSettings>
#include <QElapsedTimer>
#include <QPointer>
#include "headinganimation.h"

#include "tcpclass.h"

#include "../../../uC/remote_commands.h"
#include "../../../uC/wmv_bus/bus_commands.h"

#define ANT_SEL_ROTATE_TIMEOUT 10000

#define CURRENT_RX_ANT_COLOR red

#define TARGET_DIR_BEAMWIDTH	1
#define TARGET_DIR_BEAMWIDTH_A1_COLOR	black
#define CURRENT_DIR_BEAMWIDTH_A1_COLOR	black

#define TARGET_DIR_BEAMWIDTH_A2_COLOR	blue
#define CURRENT_DIR_BEAMWIDTH_A2_COLOR	blue

#define TARGET_DIR_BEAMWIDTH_A3_COLOR	darkGreen
#define CURRENT_DIR_BEAMWIDTH_A3_COLOR	darkGreen

#define TARGET_DIR_BEAMWIDTH_A4_COLOR	darkRed
#define CURRENT_DIR_BEAMWIDTH_A4_COLOR	darkRed

class RotatorDialog : public QDialog, public Ui::Dialog
{
Q_OBJECT
public:
    RotatorDialog( QWidget * parent = 0, Qt::WindowFlags f = {} );
	void setTargetDir(int antIndex, int targetAngle);
	void setAntName(int antIndex, QString name);
	void loadBand(int bandIndex);
	void setRotatorAngle(int antIndex, unsigned int angle);
	int getTargetDir(unsigned char antIndex);
	void setRotatorFlag(unsigned char antIndex, unsigned char flags);
	void setCOMMPtr(TCPClass *ptr);
	void setRotatorStatusText(unsigned char index, unsigned char status);
  void keyPressEvent(QKeyEvent *e);
  void setupLayout();
  void setRXAntStatus(bool state);
  void updateRXAntenna(int index);
  void setAntennaUsedBy(qint8 antIndex, QString text);
  void stopManualRotation();
  void cancelCloseHold();
protected:
	void paintEvent(QPaintEvent *event);
	void mousePressEvent ( QMouseEvent * event );
  void hideEvent(QHideEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  bool event(QEvent *event) override;
  bool eventFilter(QObject *watched,QEvent *event) override;
private:
  QPointer<TCPClass> TCPComm;
	QString imagePath;
	int currAzimuthAngle[4] = {};
	int targetAzimuthAngle[4] = {};
  int antCount = 0;
  int currAntIndex = -1;
  int lastAntIndex = -1;
  int lastRotatedAntIndex = -1;
  int manualAntIndex = -1;
  unsigned char manualCommand = 0;
  bool targetKnown[4] = {};
  bool targetRotationSeen[4] = {};
  HeadingAnimation headings[4];
  QElapsedTimer animationClock;
  QTimer *animationTimer;
  QFrame *controlsDivider = nullptr;
  QTimer closeHoldTimer;
  bool closeClickSuppressed=false;
  void alignControls();
  void updateAnimation();
  bool canRotate(int index) const;
  int stopAntenna() const;
  void selectAntenna(int index);
  void startManualRotation(unsigned char command);
  void releaseManualRotation(unsigned char command);
	int sizeWidth;
	int sizeHeight;
	QImage image;
	QString bandName;
	QString antName[4];
  int rxAntStartDir[12] = {};
  int rxAntStopDir[12] = {};
  QString rxAntName[12];
	bool antExist[4] = {};
	bool antHasRotor[4] = {};
	bool antBiDirectional[4] = {};
    int antRotatorIndex[4] = {};
	bool antFixed[4] = {};
	int antBeamWidth[4] = {};
	int antFixedAngle[4] = {};
	bool antVerticalArray[4] = {};
	int presetButtonValue[5] = {};
	char rotatorStatus[4] = {};
	int verticalArrayNrDirs[4] = {};
	int verticalArrayDirAngle[4][4] = {};
	QString verticalArrayDirName[4][4];
  int lengthMapLabel = 220;
	void setStatusPresetButtons();
  QTimer *singleShotTimer;
  void selectRXAnt(int index);
  int convRXAnt(int heading);
  int currRXAntenna=0;
  int rxAntennaCalcAngle(int index);
private slots:
    void on_pushButtonRotateQuit_clicked();
    void on_pushButtonRX_clicked(bool checked);

signals:
    void quitRequested();
    void signalSelectRXAntenna(int index);
public slots:
	void pushButtonAnt1Clicked();
	void pushButtonAnt2Clicked();
	void pushButtonAnt3Clicked();
	void pushButtonAnt4Clicked();
	void pushButtonPreset1Clicked();
	void pushButtonPreset2Clicked();
	void pushButtonPreset3Clicked();
	void pushButtonPreset4Clicked();
	void pushButtonPreset5Clicked();
	void pushButtonSTOPClicked();
	void pushButtonRotateCWPressed();
	void pushButtonRotateCCWPressed();
	void pushButtonRotateCWReleased();
	void pushButtonRotateCCWReleased();
  void disableButtonAntSelection();
};
#endif





