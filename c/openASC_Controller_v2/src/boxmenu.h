// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QtWidgets>
#include "boxclient.h"
class BoxMenu : public QDialog {
    Q_OBJECT
public:
    explicit BoxMenu(BoxClient *box,TCPClass *transport,QWidget *parent=nullptr);
    void openPage(int page=0);
    int currentPage() const { return pages->currentIndex(); }
private:
    BoxClient *box; TCPClass *transport;
    QStackedWidget *pages;
    QLabel *contextLabel,*notice,*ampState,*networkState,*errorState;
    QPushButton *apply,*reload;
    QMap<int,QWidget*> editors;
    QMap<int,int> baseline;
    std::array<QCheckBox*,4> available{};
    QComboBox *subAntenna;
    QWidget *subChoices;
    QGridLayout *subGrid;
    QList<QPushButton*> ampButtons;
    bool dirty=false,loading=false;
    int outstanding=0;
    QTimer refreshTimer;
    void refresh();
    void updateState();
    void updateValue(int item,int value);
    int editorValue(int item) const;
    void applyEdits();
    void rebuildSubmenu();
    void action(int task);
};
