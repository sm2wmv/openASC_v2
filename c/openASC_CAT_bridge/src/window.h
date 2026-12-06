// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include <QWidget>
class QComboBox;
class QCheckBox;
class QLabel;
class QCloseEvent;
class TrafficWindow;

class BridgeWindow : public QWidget {
    Q_OBJECT
public:
    explicit BridgeWindow(SerialBridge *bridge,QWidget *parent=nullptr);
    BridgeSettings savedSettings() const;
    void showSettings();
    void showTraffic();
    bool hideOnClose=false;
signals:
    void settingsSaved();
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    void save();
    SerialBridge *bridge;
    QComboBox *boxPort,*routerPort,*baud,*stopBits;
    QCheckBox *autostart;
    QLabel *status;
    TrafficWindow *traffic=nullptr;
};
