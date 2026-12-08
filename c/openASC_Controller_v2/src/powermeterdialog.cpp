// SPDX-License-Identifier: GPL-3.0-or-later
#include "powermeterdialog.h"
#include "windowcontrols.h"
#include <QToolButton>
#include "../../common/powerbar.h"
#include <QLabel>
#include <QLocale>
#include <QVBoxLayout>
#include <QShowEvent>

PowerMeterDialog::PowerMeterDialog(QWidget *parent):QDialog(parent) {
    setWindowTitle(tr("openASC Power meter")); setObjectName("powerMeterDialog");
    setStyleSheet("QDialog#powerMeterDialog{background:#151e29;}"
        "QLabel{background:transparent;color:#e3effb;}"
        "QLabel[meterMuted=\"true\"]{color:#a6c2dd;font-size:9pt;font-weight:400;}"
        "QLabel#labelFwdValue{font-size:20pt;font-weight:700;}"
        "QLabel#labelRefValue,QLabel#labelSWRValue{font-size:12pt;font-weight:600;}");
    auto *layout=new QVBoxLayout(this); layout->setContentsMargins(15,10,15,12); layout->setSpacing(6);
    auto label=[this](const QString &text,const char *name,bool muted=false) {
        auto *l=new QLabel(text,this); l->setObjectName(name); l->setTextFormat(Qt::PlainText);
        l->setProperty("meterMuted",muted); return l;
    };
    context=label(tr("No band selected"),"meterContext",true);
    auto *top=new QHBoxLayout; top->addWidget(context); top->addStretch(); top->addWidget(WindowControls::closeButton(this)); layout->addLayout(top);
    auto *forward=new QHBoxLayout;
    forward->addWidget(label(tr("Output power / Peak"),"forwardTitle",true)); forward->addStretch();
    forwardValue=label(QString(),"labelFwdValue"); forward->addWidget(forwardValue); layout->addLayout(forward);
    forwardBar=new PowerMeter::Bar(this); forwardBar->setObjectName("forwardBar"); layout->addWidget(forwardBar);
    auto *separator=new QWidget(this); separator->setFixedHeight(1); separator->setStyleSheet("background:#34424b;"); layout->addWidget(separator);
    auto *reverse=new QHBoxLayout;
    reverse->addWidget(label(tr("Reflected"),"reflectedTitle",true)); reflectedValue=label(QString(),"labelRefValue"); reverse->addWidget(reflectedValue);
    reverse->addStretch(); reverse->addWidget(label(tr("SWR"),"swrTitle",true)); swrValue=label(QString(),"labelSWRValue"); reverse->addWidget(swrValue);
    layout->addLayout(reverse); reflectedBar=new PowerMeter::Bar(this); reflectedBar->setObjectName("reflectedBar"); layout->addWidget(reflectedBar);
    forwardBar->setToolTip(tr("Live power with sample averaging. The light marker and power number hold the sampled peak."));
    clock.start(); textTimer.setInterval(100); barTimer.setInterval(100);
    connect(&textTimer,&QTimer::timeout,this,&PowerMeterDialog::timerUpdateTextUpdate);
    connect(&barTimer,&QTimer::timeout,this,&PowerMeterDialog::timerUpdateBargraphsUpdate);
    resize(410,225); clear();
}
void PowerMeterDialog::setTimers(unsigned int text,unsigned int bar) {
    textTimer.setInterval(int(qBound(50u,text,1000u))); barTimer.setInterval(int(qBound(50u,bar,1000u)));
}
void PowerMeterDialog::configure(int hold,int samples) {
    hold=qBound(0,hold,10000); samples=qBound(1,samples,16);
    if(power.hold==hold && power.samples==samples) return;
    power.hold=hold; power.samples=samples; clear();
}
void PowerMeterDialog::startTimers() { textTimer.start(); barTimer.start(); }
void PowerMeterDialog::stopTimers() { textTimer.stop(); barTimer.stop(); clear(); }
void PowerMeterDialog::clear() { power.clear(); timerUpdateTextUpdate(); timerUpdateBargraphsUpdate(); }
void PowerMeterDialog::setContext(const QString &band,int address,int scale) {
    pickup=address; fullScale=scale>0 ? scale : 2000;
    context->setText(address>0 ? tr("%1  ·  Pickup %2").arg(band).arg(address) : band);
    clear();
}
void PowerMeterDialog::setSourceStatus(const QString &text) { sourceStatus=text; context->setToolTip(text); }
void PowerMeterDialog::sample(int forward,int reflected,int swr,int scale,int address,qint64 age) {
    if(address!=pickup || !pickup || age<0 || age>=2000) return;
    const auto now=clock.elapsed(); power.sample(forward,scale,address,now-age,now,reflected,swr);
}
void PowerMeterDialog::timerUpdateTextUpdate() {
    const bool valid=power.fresh(clock.elapsed());
    const QLocale numbers(QLocale::English);
    forwardValue->setText(valid ? numbers.toString(qRound(power.held(clock.elapsed())))+" W" : QString::fromUtf8("— W"));
    reflectedValue->setText(valid ? numbers.toString(qRound(power.reflected))+" W" : QString::fromUtf8("— W"));
    swrValue->setText(valid && power.value>0 && power.swr>=100 ? QString::number(power.swr/100.)+":1" : QString::fromUtf8("—:1"));
    context->setToolTip(valid ? sourceStatus : tr("No fresh power sample. %1").arg(sourceStatus));
}
void PowerMeterDialog::timerUpdateBargraphsUpdate() {
    const bool valid=power.fresh(clock.elapsed()); const int scale=power.valid ? power.scale : fullScale;
    forwardBar->setValues(scale,power.average,power.held(clock.elapsed()),valid);
    reflectedBar->setValues(qMax(1,scale/10),power.reflected,0,valid);
}
void PowerMeterDialog::showEvent(QShowEvent *e) { timerUpdateTextUpdate(); timerUpdateBargraphsUpdate(); QDialog::showEvent(e); }
