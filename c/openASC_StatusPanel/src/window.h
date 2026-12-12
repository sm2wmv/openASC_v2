// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "client.h"
#include "supportwindow.h"
#include <QWidget>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
class PowerBar : public QWidget {
    Q_OBJECT
public:
    explicit PowerBar(PanelClient *client,QWidget *parent=nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    PanelClient *client;
};
class PanelWindow : public QWidget {
    Q_OBJECT
public:
    explicit PanelWindow(PanelClient *client,QWidget *parent=nullptr);
    void refresh();
    void configure(bool showSupportSettings=false);
    void restore();
    void showSupport(bool visible);
protected:
    void closeEvent(QCloseEvent *) override;
private:
    PanelClient *client;
    QLabel *stationLine,*connection,*warning,*txCombo,*rxCombo,*rxName,*mode,*powerTitle,*watts;
    QToolButton *tx,*rx,*rxAnt,*rxOn,*band;
    QVBoxLayout *txRows,*rxRows;
    PowerBar *bar;
    SupportWindow *support;
    QString renderKey;
    void paths(QVBoxLayout *rows,int mask);
    QAction *chooseStationAction(QMenu &menu);
    void antennaMenu(bool receive);
    void directionMenu(int index);
    void bandMenu();
    void rxMenu();
    void pinned(bool value);
    void panelMenu(const QPoint &globalPosition);
    void save();
};
