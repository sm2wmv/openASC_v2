// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QFrame>
#include <QPushButton>
#include "boxclient.h"
class NativeDisplay : public QFrame {
public:
    explicit NativeDisplay(QWidget *parent=nullptr):QFrame(parent) {}
    void setStatus(QString title,QString frequency,QString tx,QString rx,QString warning={});
    void clear();
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString title,frequency,tx,rx,warning;
};
class NativeAntennaButton : public QPushButton {
public:
    explicit NativeAntennaButton(QWidget *parent=nullptr):QPushButton(parent) {}
    void setAntenna(QString role,QString name,QString heading,bool receive,bool selected);
protected:
    void paintEvent(QPaintEvent *) override;
    void nextCheckState() override {} // Selection is confirmed by the box.
private:
    QString role,name,heading;
    bool receive=false;
};
