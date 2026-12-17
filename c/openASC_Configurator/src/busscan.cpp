// SPDX-License-Identifier: GPL-3.0-or-later
#include "busscan.h"
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTableWidget>
#include <QVBoxLayout>

QString BusUnit::name() const {
    if(profile==FW_FRONT) return QObject::tr("Control box");
    const auto model=BusUpdate::boardName(profile);
    if(!model.isEmpty() && profile!=FW_DRIVER_V2) return model;
    switch(family) {
    case 1: return QObject::tr("Control box");
    case 2: return QObject::tr("Driver V2 · positive");
    case 3: return QObject::tr("Driver V2 · negative");
    case 4: return QObject::tr("Rotator");
    case 5: return QObject::tr("Computer");
    case 6: return QObject::tr("Power meter pickup");
    case 7: return QObject::tr("General I/O");
    case 8: return QObject::tr("General I/O support");
    case 9: return QObject::tr("Station controller");
    case 10: return QObject::tr("Amplifier controller");
    default: return QObject::tr("Unknown unit (%1)").arg(family);
    }
}
bool BusUnit::selectable(quint8 address) const {
    constexpr int needed=UNIT_INFO|UNIT_FRESH|UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
    return (flags&needed)==needed && !(flags&(UNIT_LOCAL|UNIT_MASTER|UNIT_CONFLICT)) &&
        gw_target_valid(profile,address) &&
        ((profile==FW_DRIVER_V2 && (family==2 || family==3)) ||
         (profile==FW_GENIO_PA && family==7) ||
         ((profile==FW_GENIO_SJ2W || profile==FW_GENIO_SK3W) && family==4));
}
int BusInventory::append(const QByteArray &payload) {
    const auto *p=reinterpret_cast<const quint8 *>(payload.constData());
    if(payload.size()!=SCAN_REPLY || p[0]!=FW_BUS_VERSION || !nonce || fw_get(p+2)!=nonce ||
       p[8]!=units.size() || fw_get(p+35)!=fw_crc(p,35)) return SCAN_INVALID;
    if(p[1]==SCAN_HELD || p[1]==SCAN_OFFLINE) return p[1];
    if(p[1]==SCAN_LISTENING) return units.isEmpty() ? SCAN_LISTENING : SCAN_INVALID;
    if(p[1]!=SCAN_READY || !p[6] || p[6]>=p[7] || p[9]<=units.size() || p[9]>SCAN_CAPACITY ||
       (total && (p[6]!=local || p[7]!=limit || p[9]!=total))) return SCAN_INVALID;
    local=p[6]; limit=p[7]; total=p[9]; warnings|=p[10];
    crcErrors=gw_index(p+27); uartErrors=gw_index(p+29);
    rxFull=gw_index(p+31); syncLosses=gw_index(p+33);
    for(int i=0;i<2 && units.size()<total;i++) {
        const auto *row=p+SCAN_OFFSET+i*SCAN_RECORD;
        if(!row[0] || row[0]==255 || units.contains(row[0]) ||
           bool(row[3]&UNIT_LOCAL)!=(row[0]==local)) return SCAN_INVALID;
        units.insert(row[0],BusUnit{row[1],row[2],row[3],fw_get(row+4)});
    }
    return SCAN_READY;
}
QString BusInventory::blocker() const {
    if(warnings&SCAN_OVERFLOW || total>GW_ROSTER)
        return QObject::tr("Station exceeds the update limit of %1 units or the panel’s device table is full.").arg(GW_ROSTER);
    if(warnings || units.size()!=total || !units.contains(local) || units.value(local).profile!=FW_FRONT)
        return QObject::tr("Incomplete scan or changed bus settings. Check the station and rescan.");
    int masters=0;
    for(auto it=units.cbegin();it!=units.cend();++it) {
        const auto flags=it->flags;
        if(it.key()>=limit || (flags&UNIT_CONFLICT))
            return QObject::tr("Check the address and slot settings for unit %1.").arg(it.key());
        if(!(flags&UNIT_INFO) || !(flags&UNIT_FRESH))
            return QObject::tr("Unit %1 did not confirm its identity. Check the unit and rescan.").arg(it.key());
        if(!(flags&UNIT_HOLD))
            return QObject::tr("Unit %1 cannot confirm a station hold. Bus programming is disabled.").arg(it.key());
        if(flags&UNIT_MASTER) masters++;
    }
    if(masters!=1) return QObject::tr("Exactly one SYNC master must respond. Check the master settings and rescan.");
    return {};
}
QString BusInventory::addresses() const {
    QStringList list;
    for(auto it=units.cbegin();it!=units.cend();++it) list.append(QString::number(it.key()));
    return list.join(", ");
}

BusScanDialog::BusScanDialog(CommClass &connection,QWidget *parent) : QDialog(parent),port(connection) {
    setWindowTitle(tr("Scan openASC bus"));
    setMinimumWidth(740);
    resize(862,474);
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(22,20,22,18);
    layout->setSpacing(12);
    auto *title=new QLabel(tr("openASC bus"));
    title->setStyleSheet("font-size:21px;font-weight:600;color:#eef6ff;");
    layout->addWidget(title);
    layout->addWidget(summary=new QLabel);
    summary->setStyleSheet("color:#8ed4f3;");
    table=new QTableWidget(0,5);
    table->setObjectName("busUnits");
    table->setHorizontalHeaderLabels({tr("Address"),tr("Board"),tr("Role"),tr("Firmware CRC-32"),tr("Update")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(35);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    table->horizontalHeader()->setMinimumSectionSize(80);
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    table->setStyleSheet("QTableWidget::item{padding:5px;} QTableWidget::item:selected{background:#245c7b;color:white;}");
    layout->addWidget(table,1);
    layout->addWidget(counters=new QLabel);
    counters->setStyleSheet("color:#a5bace;");
    layout->addWidget(status=new QLabel);
    status->setWordWrap(true);
    status->setMinimumHeight(36);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    rescan=buttons->addButton(tr("Rescan"),QDialogButtonBox::ActionRole);
    recover=buttons->addButton(tr("Recover interrupted update…"),QDialogButtonBox::ActionRole);
    choose=buttons->addButton(tr("Choose firmware…"),QDialogButtonBox::AcceptRole);
    choose->setObjectName("chooseBusFirmware");
    choose->setStyleSheet("QPushButton:enabled{background:#176780;border:1px solid #3997ae;color:white;padding:5px 13px;}"
                         "QPushButton:enabled:hover{background:#207f98;}");
    choose->setDefault(true);
    choose->setEnabled(false);
    recover->hide();
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(choose,&QPushButton::clicked,this,&QDialog::accept);
    connect(recover,&QPushButton::clicked,this,[this]{ recovery=true; accept(); });
    connect(rescan,&QPushButton::clicked,this,&BusScanDialog::scan);
    connect(table,&QTableWidget::itemSelectionChanged,this,&BusScanDialog::selectionChanged);
    poll.setSingleShot(true);
    connect(&poll,&QTimer::timeout,this,&BusScanDialog::send);
    connect(&port,&CommClass::responseReceived,this,&BusScanDialog::receive);
    connect(&port,&CommClass::stateChanged,this,[this] {
        if(!port.isOpen() && isVisible()) reject();
    });
    connect(this,&QDialog::finished,this,[this]{ poll.stop(); running=false; });
}
void BusScanDialog::scan() {
    if(running || !port.isOpen() || port.isBusy()) return;
    resultSet={}; requests=0; recovery=false;
    do resultSet.nonce=QRandomGenerator::global()->generate(); while(!resultSet.nonce);
    running=true;
    table->setRowCount(0); counters->clear(); choose->setEnabled(false);
    rescan->setEnabled(false); recover->hide();
    summary->setText(tr("Listening for WMV2 units…"));
    status->setText(tr("Scanning takes about four seconds. The scan does not start a station hold."));
    send();
}
void BusScanDialog::send() {
    if(!running) return;
    if(++requests>55 || port.isBusy()) { stop(tr("Scan timed out. Check the connection and rescan.")); return; }
    quint8 p[SCAN_REQUEST]={FW_BUS_VERSION,quint8(requests==1 ? SCAN_START : SCAN_READ)};
    fw_put(p+2,resultSet.nonce); p[6]=quint8(resultSet.units.size());
    fw_put(p+7,fw_crc(p,7));
    port.addTXMessage(SCAN_COMMAND,sizeof p,p);
}
void BusScanDialog::stop(const QString &reason) {
    running=false; poll.stop(); rescan->setEnabled(true);
    summary->setText(tr("Scan unavailable"));
    status->setText(reason);
}
void BusScanDialog::receive(quint8 command,const QByteArray &payload) {
    if(!running || command!=SCAN_COMMAND) return;
    switch(resultSet.append(payload)) {
    case SCAN_LISTENING:
        summary->setText(tr("Listening for WMV2 units…   %1 addresses seen").arg(quint8(payload[9])));
        poll.start(180); return;
    case SCAN_READY:
        if(resultSet.units.size()<resultSet.total) { poll.start(0); return; }
        showInventory(resultSet);
        return;
    case SCAN_OFFLINE:
        stop(tr("No live bus. Enter setup from a running box and check the SYNC master and address range."));
        return;
    case SCAN_HELD:
        stop(tr("Station held. To resume, use the original gateway, firmware file, target and station addresses."));
        recover->show(); return;
    default:
        stop(tr("Invalid scan reply. Check the panel firmware and rescan."));
    }
}
void BusScanDialog::showInventory(const BusInventory &inventory) {
    running=false; poll.stop(); resultSet=inventory;
    rescan->setEnabled(true); recover->hide();
    summary->setText(tr("%1 units   ·   Main box %2   ·   WMV2   ·   SYNC range 1–%3")
        .arg(resultSet.units.size()).arg(resultSet.local).arg(int(resultSet.limit)-1));
    table->setRowCount(0);
    for(auto it=resultSet.units.cbegin();it!=resultSet.units.cend();++it) {
        const int row=table->rowCount(); table->insertRow(row);
        const auto f=it->flags;
        const QString role=(f&UNIT_LOCAL) ? ((f&UNIT_MASTER) ? tr("Main box · Master") : tr("Main box")) :
            (f&UNIT_MASTER) ? tr("Master") : tr("Peer");
        const auto crc=(f&UNIT_IMAGE) ? QString("%1").arg(it->crc,8,16,QChar('0')).toUpper() : tr("—");
        const bool available=it->selectable(it.key());
        const auto update=(f&UNIT_CONFLICT) ? tr("Conflict") : !(f&UNIT_FRESH) ? tr("Cached only") :
            !(f&UNIT_INFO) ? tr("PING only") : !(f&UNIT_HOLD) ? tr("No hold") :
            it->profile==FW_FRONT ? tr("USB only") : (f&UNIT_MASTER) ? tr("Master only") :
            available ? tr("Bus update") : tr("Check loader");
        const QStringList values{QString::number(it.key()),it->name(),role,crc,update};
        for(int col=0;col<values.size();col++) {
            auto *item=new QTableWidgetItem(values[col]);
            item->setToolTip(values[col]);
            if(col==0) {
                item->setTextAlignment(Qt::AlignCenter);
                item->setData(Qt::UserRole,it.key());
            }
            if(col==4) item->setForeground(QColor(available ? "#7edbc2" :
                (f&UNIT_CONFLICT) || !(f&UNIT_HOLD) ? "#ffcc82" : "#b5cadc"));
            table->setItem(row,col,item);
        }
    }
    counters->setText(tr("Panel since startup   ·   CRC errors %1   ·   UART errors %2   ·   RX queue full %3   ·   SYNC losses %4")
        .arg(resultSet.crcErrors).arg(resultSet.uartErrors).arg(resultSet.rxFull).arg(resultSet.syncLosses));
    selectionChanged();
}
quint8 BusScanDialog::address() const {
    const auto selected=table->selectionModel()->selectedRows();
    return selected.size()==1 ? quint8(selected.first().data(Qt::UserRole).toUInt()) : 0;
}
void BusScanDialog::selectionChanged() {
    if(running) return;
    const auto blocked=resultSet.blocker();
    const auto selected=address();
    const bool ready=blocked.isEmpty() && resultSet.units.value(selected).selectable(selected);
    choose->setEnabled(ready);
    status->setText(!blocked.isEmpty() ? blocked :
        ready ? tr("Unit %1 selected. All %2 station addresses will be filled in. Check that every unit is listed before programming.")
            .arg(selected).arg(resultSet.units.size()) :
        tr("Select a unit marked “Bus update”. Powered-off or silent units may be missing."));
}
