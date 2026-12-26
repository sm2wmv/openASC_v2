// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "busupdate.h"
#include "../../../uC/bootloader/scan_protocol.h"
#include <QDialog>
#include <QMap>

class QTableWidget;
class QLabel;
class QPushButton;
class QCheckBox;
struct BusUnit {
    quint8 family=0, profile=0, flags=0;
    quint32 crc=0;
    quint8 revision=0;
    QString name() const;
    bool isFinnPA() const;
    bool selectable(quint8 address) const;
};

// Each scan has its own nonce. A page is used only after the complete packet
// and its position in that scan have been checked.
struct BusInventory {
    quint32 nonce=0;
    quint8 local=0, limit=0, total=0, warnings=0;
    quint16 crcErrors=0, uartErrors=0, rxFull=0, syncLosses=0;
    QMap<quint8,BusUnit> units;
    int append(const QByteArray &payload,bool check=false);
    QString blocker() const;
    QString addresses() const;
};

class BusScanDialog final : public QDialog {
public:
    explicit BusScanDialog(CommClass &connection,QWidget *parent=nullptr);
    void checkBoxFirmware(const QString &path,const QByteArray &image);
    void scan();
    void showInventory(const BusInventory &inventory);
    QByteArray targets() const;
    quint8 address() const;
    quint8 profile() const;
    QString serialRotators() const;
    quint8 localAddress() const { return resultSet.local; }
    quint8 slotLimit() const { return resultSet.limit; }
    QString addresses() const { return resultSet.addresses(); }
    bool recovering() const { return recovery; }
private:
    CommClass &port;
    QTimer poll;
    BusInventory resultSet;
    QLabel *summary,*status,*counters;
    QTableWidget *table;
    QPushButton *choose,*rescan,*recover;
    QCheckBox *reviewed=nullptr;
    QString kitDirectory;
    QByteArray requirements;
    QString frontCrc;
    bool legacyScan=false;
    bool running=false,recovery=false;
    int requests=0;
    void send();
    void receive(quint8 command,const QByteArray &payload);
    void stop(const QString &reason);
    void selectionChanged();
    void showBoxCheck();
};

// Scanned addresses are fixed. During recovery the original station can
// include silent targets, so both lists must be supplied by the operator.
class BusConfirmation final : public QDialog {
public:
    BusConfirmation(const BusScanDialog &scan,const QString &filename,const QByteArray &image,QWidget *parent=nullptr);
    QByteArray targets,roster;
    bool isolationConfirmed() const;
private:
    QCheckBox *isolation=nullptr;
};
