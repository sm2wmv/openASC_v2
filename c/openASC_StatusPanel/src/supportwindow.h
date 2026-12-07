// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "client.h"
#include <QWidget>
#include <QLabel>
#include <QToolButton>
// Shares the main-box snapshot, with a second client only for the support box.
// This window has no station controls and never sends operator commands.
class SupportWindow : public QWidget {
    Q_OBJECT
public:
    explicit SupportWindow(PanelClient *main,QWidget *parent=nullptr);
    void start();
    void stop();
    void refresh();
    void remember();
    PanelClient *supportClient() { return &support; }
signals:
    void dismissed();
protected:
    bool eventFilter(QObject *,QEvent *) override;
    void closeEvent(QCloseEvent *) override;
private:
    PanelClient *main;
    PanelClient support;
    QWidget *header;
    QToolButton *pin;
    QLabel *stationLine,*connection,*mainLine,*mainTx,*warning,*feedTitle,*feedCombo,*feedState,*rxName,*rxState;
    std::array<QWidget*,4> rows{};
    std::array<QLabel*,4> names{},bearings{},motion{};
    void pinned(bool value);
};
