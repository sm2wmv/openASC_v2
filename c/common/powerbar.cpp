// SPDX-License-Identifier: GPL-3.0-or-later
#include "powerbar.h"
#include <QPainter>
#include <QLocale>
#include <cmath>
namespace PowerMeter {
void paintBar(QPainter &p,const QSize &size,int scale,double average,double held,bool valid) {
    if(size.width()<80 || scale<=0) return;
    const double w=size.width()-2.;
    QFont font=p.font(); font.setPointSize(8); font.setBold(false); p.setFont(font); p.setPen(QColor("#a6c2dd"));
    for(int i=0;i<=4;++i) {
        const auto text=QLocale(QLocale::English).toString(scale*i/4)+(i==4 ? " W" : "");
        int x=int(w*i/4); const int tw=p.fontMetrics().horizontalAdvance(text);
        p.drawText(qBound(0,x-tw/2,qMax(0,size.width()-tw)),12,text);
        p.setPen(QColor("#546772")); p.drawLine(x,17,x,22); p.setPen(QColor("#a6c2dd"));
    }
    const int lit=valid ? qBound(0,int(std::ceil(average*80/scale)),80) : 0;
    const int peak=valid && held>0 ? qBound(0,int(std::ceil(held*80/scale))-1,79) : -1;
    for(int i=0;i<80;++i) {
        QColor color(i>=72 ? "#ef6459" : i>=60 ? "#eeb64d" : "#8ab66e");
        if(i>=lit) color=QColor(i>=72 ? "#342724" : i>=60 ? "#343023" : "#29352a");
        p.fillRect(QRectF(1+i*w/80.,27,qMax(1.,w/80.-1),15),color);
        if(i==peak) p.fillRect(QRectF(1+i*w/80.,26,qMax(1.,w/80.-1),17),QColor("#e9eed2"));
    }
}
Bar::Bar(QWidget *parent):QWidget(parent) { setFixedHeight(49); setMinimumWidth(280); }
void Bar::setValues(int range,double value,double held,bool available) {
    if(scale==range && average==value && peak==held && valid==available) return;
    scale=range; average=value; peak=held; valid=available; update();
}
void Bar::paintEvent(QPaintEvent *) { QPainter painter(this); paintBar(painter,size(),scale,average,peak,valid); }
}
