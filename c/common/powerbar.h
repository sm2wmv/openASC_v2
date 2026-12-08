// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QWidget>
class QPainter;
namespace PowerMeter {
void paintBar(QPainter &p,const QSize &size,int scale,double average,double peak,bool valid);
class Bar : public QWidget {
public:
    explicit Bar(QWidget *parent=nullptr);
    void setValues(int scale,double average,double peak,bool valid);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    int scale=2000;
    double average=0,peak=0;
    bool valid=false;
};
}
