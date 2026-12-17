// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QComboBox>
struct SerialPortChoice { QString name,location,description; };
QString selectedSerialPort(const QComboBox *combo);
void populateSerialPorts(QComboBox *combo,QList<SerialPortChoice> choices);
void refreshSerialPorts(QComboBox *combo);
