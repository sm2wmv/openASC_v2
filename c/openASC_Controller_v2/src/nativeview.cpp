// SPDX-License-Identifier: GPL-3.0-or-later
#include "nativeview.h"
#include <QPainter>
#include <QStyle>
#include <QStylePainter>
#include <QStyleOptionButton>
static void paintText(QPainter &p,QRect rect,const QString &value,int pixels,const QColor &color,bool bold=false,int align=Qt::AlignLeft|Qt::AlignVCenter) {
    QFont f=p.font(); f.setPixelSize(pixels); f.setBold(bold); p.setFont(f); p.setPen(color);
    p.drawText(rect,align,p.fontMetrics().elidedText(value,Qt::ElideRight,rect.width()));
}
void NativeDisplay::setStatus(QString t,QString f,QString x,QString r,QString w) {
    title=t; frequency=f; tx=x; rx=r; warning=w; update();
    setAccessibleName(t+" "+f);
    setToolTip(w.isEmpty() ? QString("TX: %1\nRX: %2").arg(x,r) : w);
}
void NativeDisplay::clear() { setStatus(tr("Disconnected"),{},{},{}); }
void NativeDisplay::paintEvent(QPaintEvent *) {
    QPainter p(this); p.fillRect(rect(),QColor("#101923")); p.setPen(QColor("#354557")); p.drawRect(rect().adjusted(0,0,-1,-1));
    const int right=width()-12;
    paintText(p,{11,4,width()-223,27},title,17,QColor("#e1e8f0"),true);
    paintText(p,{width()-212,4,200,27},frequency,21,QColor("#e1e8f0"),true,Qt::AlignRight|Qt::AlignVCenter);
    p.setPen(QColor("#354557")); p.drawLine(11,35,right,35);
    if(!warning.isEmpty()) { paintText(p,{11,43,width()-22,43},warning,13,QColor("#ffbc74"),true); return; }
    paintText(p,{11,39,28,21},"TX",11,QColor("#ffb88c"),true);
    paintText(p,{43,39,width()-55,21},tx,15,QColor("#e1e8f0"),true);
    paintText(p,{11,65,28,21},"RX",11,QColor("#72dfb3"),true);
    paintText(p,{43,65,width()-55,21},rx,15,QColor("#e1e8f0"),true);
}
void NativeAntennaButton::setAntenna(QString r,QString n,QString h,bool receive,bool selected) {
    role=r; name=n; heading=h;
    if(this->receive!=receive) { this->receive=receive; setProperty("rxAntenna",receive); style()->unpolish(this); style()->polish(this); }
    setCheckable(true); setChecked(selected); setAccessibleName(role+": "+name); setToolTip(role+": "+name+"\n"+heading); update();
}
void NativeAntennaButton::paintEvent(QPaintEvent *event) {
    // Text is painted separately, preserving the existing themed button/shadow.
    Q_UNUSED(event);
    const QString original=QPushButton::text();
    QStyleOptionButton option; initStyleOption(&option); option.text.clear();
    QStylePainter p(this); p.drawControl(QStyle::CE_PushButton,option);
    const QColor normal=isEnabled() ? QColor("#f0f5fb") : QColor("#8d9bac");
    const QString nameText=name.isEmpty() ? tr("Not configured") : name;
    paintText(p,{3,8,width()-6,18},role.isEmpty()?original:role,11,isChecked()?QColor(receive?"#9bf1ce":"#b0def8"):normal,true,Qt::AlignCenter);
    paintText(p,{3,height()/2-14,width()-6,25},nameText,nameText.size()>8?14:16,normal,true,Qt::AlignCenter);
    paintText(p,{3,height()-28,width()-6,18},heading,12,normal,false,Qt::AlignCenter);
}
