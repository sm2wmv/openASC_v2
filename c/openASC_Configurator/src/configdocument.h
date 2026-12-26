// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "bandclass.h"
#include "rxantennaclass.h"
#include "sequencerclass.h"
#include "radiointerfaceclass.h"
#include "external_input.h"
#include "settings.h"
#include "rotatorclass.h"
#include "../../../uC/config_readback.h"
#include <QMap>

using ConfigRecords=QMap<int,QByteArray>;
class ConfigDocument {
public:
    ConfigDocument();
    BandClass bandData[BAND_MAX];
    RXAntennaClass rxAntennas;
    SequencerClass sequencerFootswitch,sequencerComputer,sequencerRadioSense;
    ExternalInputClass extInput;
    RadioInterfaceClass radioInterface;
    SettingsClass settingsClass;
    RotatorClass rotators;
    bool inhibitActiveHigh=false;
    QString preferredPort; // Configurator preference; never sent to the box.
    bool load(QSettings &settings,QString &error);
    void save(QSettings &settings);
    bool validate(QString &error);
    void send(CommClass &port);
    static bool decode(const ConfigRecords &records,ConfigDocument &result,QString &error,int version=CONFIG_READ_VERSION);
private:
    quint8 requiredLayout() const;
};
