// SPDX-License-Identifier: GPL-2.0-or-later
#include "serialports.h"
#include <QSerialPortInfo>
#include <QSignalBlocker>
#include <QLineEdit>
#include <algorithm>

QString selectedSerialPort(const QComboBox *combo) {
    const int index=combo->currentIndex();
    if(index>=0 && combo->currentText()==combo->itemText(index)) return combo->itemData(index).toString();
    return combo->currentText().trimmed();
}
void populateSerialPorts(QComboBox *combo,QList<SerialPortChoice> choices) {
    const QString selected=selectedSerialPort(combo);
    const QSignalBlocker blocker(combo);
    std::sort(choices.begin(),choices.end(),[](const auto &a,const auto &b) { return a.name.localeAwareCompare(b.name)<0; });
    combo->clear(); combo->setEditable(true); combo->setInsertPolicy(QComboBox::NoInsert);
    combo->lineEdit()->setPlaceholderText(QObject::tr("Select a port or enter its path"));
    for(const auto &port:choices) {
        combo->addItem(port.name,port.location);
        const QString description=port.description.trimmed();
        const QString tooltip=description.isEmpty() ? port.location : description+"\n"+port.location;
        combo->setItemData(combo->count()-1,tooltip,Qt::ToolTipRole);
    }
    int index=combo->findData(selected);
    if(index<0) for(int i=0;i<choices.size();++i) if(choices[i].name.compare(selected,Qt::CaseInsensitive)==0) { index=i; break; }
    if(index>=0) combo->setCurrentIndex(index);
    else if(!selected.isEmpty()) { combo->setCurrentIndex(-1); combo->setEditText(selected); }
    else combo->setCurrentIndex(choices.isEmpty() ? -1 : 0);
}
void refreshSerialPorts(QComboBox *combo) {
    QList<SerialPortChoice> choices;
    for(const auto &port:QSerialPortInfo::availablePorts()) choices.append({port.portName(),port.systemLocation(),port.description()});
    populateSerialPorts(combo,choices);
}
