// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../common/powermeter.h"
#include <QDialog>
#include <QElapsedTimer>
#include <QTimer>
class QLabel;
namespace PowerMeter { class Bar; }
class PowerMeterDialog : public QDialog {
    Q_OBJECT
public:
    explicit PowerMeterDialog(QWidget *parent=nullptr);
    void setTimers(unsigned int text,unsigned int bargraph);
    void configure(int hold,int samples);
    void startTimers();
    void stopTimers();
    void clear();
    void setContext(const QString &band,int pickup,int scale=0);
    void setSourceStatus(const QString &text);
    void sample(int forward,int reflected,int swr,int scale,int pickup,qint64 age=0,int intervalPeak=0);
    const PowerMeter::Power &reading() const { return power; }
public slots:
    void timerUpdateBargraphsUpdate();
    void timerUpdateTextUpdate();
protected:
    void showEvent(QShowEvent *) override;
private:
    PowerMeter::Power power;
    QElapsedTimer clock;
    QTimer textTimer,barTimer;
    QLabel *forwardValue,*reflectedValue,*swrValue;
    PowerMeter::Bar *forwardBar,*reflectedBar;
    QString sourceStatus,contextText;
    int pickup=0,fullScale=2000;
};
