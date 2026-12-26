// SPDX-License-Identifier: GPL-3.0-or-later
#include "busscan.h"
#include "firmwareupdate.h"
#include "../../../uC/wmv_bus/compatibility.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

bool BusUnit::isFinnPA() const {
    return wmv_compat_index(family,profile)==WMV_FINNPA;
}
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
    case 10: return isFinnPA() ? QObject::tr("FinnPA") : QObject::tr("Amplifier controller");
    default: return QObject::tr("Unknown unit (%1)").arg(family);
    }
}
bool BusUnit::selectable(quint8 address) const {
    constexpr int needed=UNIT_INFO|UNIT_FRESH|UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
    // Only the driver at 1 can maintain SYNC in its loader. The gateway
    // must still confirm that capability during the live preflight.
    const bool driverMaster=profile==FW_DRIVER_V2 && address==1;
    return (flags&needed)==needed && !(flags&(UNIT_LOCAL|UNIT_CONFLICT)) &&
        bool(flags&UNIT_MASTER)==driverMaster && gw_target_valid(profile,address) && wmv_compat_index(family,profile)!=WMV_COMPAT_COUNT;
}
int BusInventory::append(const QByteArray &payload,bool check) {
    const auto *p=reinterpret_cast<const quint8 *>(payload.constData());
    if(payload.size()!=SCAN_REPLY || p[0]!=FW_BUS_VERSION || !nonce || fw_get(p+2)!=nonce ||
       p[8]!=units.size() || fw_get(p+35)!=fw_crc(p,35)) return SCAN_INVALID;
    if(p[1]==SCAN_HELD || p[1]==SCAN_OFFLINE) {
        local=p[6]; limit=p[7];
        return p[1];
    }
    if(p[1]==SCAN_LISTENING) return units.isEmpty() ? SCAN_LISTENING : SCAN_INVALID;
    if(p[1]!=SCAN_READY || !p[6] || p[6]>=p[7] || p[9]<=units.size() || p[9]>SCAN_CAPACITY ||
       (total && (p[6]!=local || p[7]!=limit || p[9]!=total))) return SCAN_INVALID;
    local=p[6]; limit=p[7]; total=p[9]; warnings|=p[10];
    crcErrors=gw_index(p+27); uartErrors=gw_index(p+29);
    rxFull=gw_index(p+31);
    if(!check) syncLosses=gw_index(p+33);
    for(int i=0;i<2 && units.size()<total;i++) {
        const auto *row=p+SCAN_OFFSET+i*SCAN_RECORD;
        if(!row[0] || row[0]==255 || units.contains(row[0]) ||
           bool(row[3]&UNIT_LOCAL)!=(row[0]==local)) return SCAN_INVALID;
        const quint8 revision=check ? p[SCAN_REVISION_OFFSET+i] : 0;
        units.insert(row[0],BusUnit{row[1],row[2],row[3],fw_get(row+4),revision});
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
        if(!(flags&UNIT_HOLD) && it->isFinnPA())
            return QObject::tr("FinnPA %1 cannot confirm a hold. Switch amplifier mains off, keep the controller powered, "
                               "release PTT and all buttons, then rescan. Older firmware needs an ISP update. "
                               "If this persists, check the reserved EEPROM.").arg(it.key());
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
    summary->setObjectName("scanSummary");
    summary->setStyleSheet("color:#8ed4f3;");
    table=new QTableWidget(0,5);
    table->setObjectName("busUnits");
    table->setHorizontalHeaderLabels({tr("Address"),tr("Board"),tr("Role"),tr("Firmware CRC-32"),tr("Update")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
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
    status->setObjectName("scanStatus");
    status->setWordWrap(true);
    status->setMinimumHeight(36);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    rescan=buttons->addButton(tr("Rescan"),QDialogButtonBox::ActionRole);
    rescan->setObjectName("scanBus");
    recover=buttons->addButton(tr("Recover interrupted update…"),QDialogButtonBox::ActionRole);
    recover->setObjectName("recoverUpdate");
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
static QString crcString(quint32 value) {
    return QString("%1").arg(value,8,16,QChar('0')).toUpper();
}
void BusScanDialog::checkBoxFirmware(const QString &path,const QByteArray &image) {
    if(image.size()<FW_HEADER || reviewed) return;
    const auto target=quint8(image[5]);
    if((target!=FW_FRONT && target!=FW_MOTHERBOARD) || !FirmwareUpdate::validate(image,target).isEmpty()) return;
    kitDirectory=QFileInfo(path).absolutePath();
    if(target==FW_FRONT) frontCrc=crcString(fw_get(reinterpret_cast<const quint8 *>(image.constData())+12));
    // Always use the selected USB application, even with a newer Configurator.
    const QByteArray marker=WMV_COMPAT_MARKER;
    const auto pos=image.indexOf(marker,FW_HEADER);
    const auto format=pos+marker.size();
    if(pos>=0 && pos==image.lastIndexOf(marker) && format+1+WMV_COMPAT_COUNT<=image.size() &&
       quint8(image[format])==WMV_COMPAT_FORMAT)
        requirements=image.mid(format+1,WMV_COMPAT_COUNT);
    setWindowTitle(tr("Check bus firmware before updating the box"));
    table->setColumnCount(6);
    table->setHorizontalHeaderLabels({tr("Address"),tr("Board"),tr("Bus rev."),tr("Required"),tr("CRC-32"),tr("Action")});
    table->setSelectionMode(QAbstractItemView::NoSelection);
    resize(900,528);
    counters->setWordWrap(true);
    summary->setWordWrap(true);
    reviewed=new QCheckBox(tr("I checked the station list and will resolve any flagged boards before operation."));
    reviewed->setObjectName("reviewedBus");
    reviewed->hide();
    static_cast<QVBoxLayout *>(layout())->insertWidget(layout()->count()-1,reviewed);
    choose->setText(tr("Continue…"));
    connect(reviewed,&QCheckBox::toggled,choose,&QPushButton::setEnabled);
    scan();
}
// Older WMV2 panels know installed image CRCs only. Comparing with a
// companion file is useful evidence, but cannot prove revision compatibility.
static QString companionCrc(const QDir &directory,quint8 profile) {
    const auto file=profile==FW_FRONT ? QStringLiteral("front_panel.ascfw") : BusUpdate::firmwareName(profile);
    if(file.isEmpty()) return {};
    QFile f(directory.filePath(file));
    if(profile!=FW_FRONT && !f.exists() && directory.dirName()=="updates")
        f.setFileName(directory.filePath("../bus-updates/"+file));
    if(!f.open(QIODevice::ReadOnly)) return {};
    const auto data=f.read(FW_FRONT_BOOT+1);
    if(data.size()<FW_HEADER || quint8(data[5])!=profile ||
       !(profile==FW_FRONT ? FirmwareUpdate::validate(data,profile) : BusUpdate::validate(data)).isEmpty()) return {};
    return crcString(fw_get(reinterpret_cast<const quint8 *>(data.constData())+12));
}
void BusScanDialog::showBoxCheck() {
    QMap<quint8,QString> images;
    if(!frontCrc.isEmpty()) images.insert(FW_FRONT,frontCrc);
    int masters=0,unverified=0;
    const auto busBlocker=resultSet.blocker();
    bool needsBusUpdate=false;
    QStringList updates;
    for(auto it=resultSet.units.cbegin();it!=resultSet.units.cend();++it) {
        const auto address=it.key();
        const auto flags=it->flags;
        if(flags&UNIT_MASTER) ++masters;
        const bool local=address==resultSet.local;
        if(local && !frontCrc.isEmpty()) continue; // This is the panel being replaced.
        const auto index=wmv_compat_index(it->family,it->profile);
        const quint8 required=index<requirements.size() ? quint8(requirements[index]) : 0;
        const QString installed=(flags&UNIT_IMAGE) ? crcString(it->crc) : tr("—");
        QString action;
        if((flags&UNIT_CONFLICT) || address>=resultSet.limit) action=tr("Address conflict");
        else if(!(flags&UNIT_FRESH)) action=tr("Cached only");
        else if(!(flags&UNIT_INFO)) action=tr("PING only");
        else if(index==WMV_COMPAT_COUNT) action=tr("Unknown profile");
        else if(!required || !it->revision) {
            action=tr("Check manually");
            if(flags&UNIT_IMAGE) {
                if(!images.contains(it->profile)) images.insert(it->profile,companionCrc(kitDirectory,it->profile));
                const auto expected=images.value(it->profile);
                if(!expected.isEmpty()) action=expected==installed ? tr("Check · same image") : tr("Check · image differs");
            }
        }
        const bool unknown=!action.isEmpty();
        const bool update=!unknown && required!=it->revision;
        // Put actionable rows first, preserving address order in each group.
        const int row=update ? updates.size() : unknown ? updates.size()+unverified : table->rowCount();
        if(update) {
            updates.append(QString::number(address));
            if(it->selectable(address)) {
                needsBusUpdate=true;
                action=busBlocker.isEmpty() ? tr("Update · bus") : tr("Update · bus blocked");
            } else if(it->profile==FW_FRONT && (flags&UNIT_LOADER)) action=tr("Update · USB");
            else action=tr("Update · ISP");
        } else if(unknown) ++unverified;
        else action=tr("Compatible");
        table->insertRow(row);
        const QStringList values{QString::number(address),local ? tr("Local front panel") : it->name(),
            it->revision ? QString::number(it->revision) : tr("—"),
            required ? QString::number(required) : tr("—"),installed,action};
        for(int col=0;col<values.size();++col) {
            auto *item=new QTableWidgetItem(values[col]);
            item->setToolTip(values[col]);
            if(col==5) item->setForeground(QColor(update ? "#ff998c" : unknown ? "#ffcc82" : "#7edbc2"));
            table->setItem(row,col,item);
        }
    }
    QStringList issues;
    if(resultSet.units.size()<=1) issues<<tr("No other boards detected. The bus is unverified.");
    if(resultSet.warnings || resultSet.units.size()!=resultSet.total || masters!=1 ||
       resultSet.units.value(resultSet.local).profile!=FW_FRONT)
        issues<<tr("Incomplete scan or invalid station topology. Check addresses and SYNC, then rescan.");
    if(requirements.isEmpty()) issues<<tr("The selected file has no supported bus requirements.");
    if(legacyScan) issues<<tr("This panel reports only image checksums.");
    if(unverified) issues<<(unverified==1 ? tr("One board needs manual verification.") :
                                          tr("%1 boards need manual verification.").arg(unverified));
    if(needsBusUpdate && !busBlocker.isEmpty()) issues<<busBlocker;
    summary->setText(!updates.isEmpty() ? tr("You need to update these boards (addresses %1).").arg(updates.join(", ")) :
        !issues.isEmpty() ? tr("Bus compatibility could not be fully verified.") :
        tr("The responding boards match the required bus revisions."));
    counters->setText(issues.join(" "));
    status->setText(tr("Main box %1 · Check every address against the station. Silent or powered-off units may be missing. "
                       "Only the selected local board will be programmed.").arg(resultSet.local));
    reviewed->setChecked(false);
    reviewed->show();
    choose->setEnabled(false);
}
void BusScanDialog::scan() {
    if(running || !port.isOpen() || port.isBusy()) return;
    resultSet={}; requests=0; recovery=false;
    do resultSet.nonce=QRandomGenerator::global()->generate(); while(!resultSet.nonce);
    running=true;
    if(reviewed) {
        reviewed->setChecked(false);
        reviewed->hide();
        legacyScan=false;
    }
    table->setRowCount(0); counters->clear(); choose->setEnabled(false);
    rescan->setEnabled(false); recover->hide();
    summary->setText(tr("Listening for WMV2 units…"));
    status->setText(tr("Scanning takes about four seconds. The scan does not start a station hold."));
    send();
}
void BusScanDialog::send() {
    if(!running) return;
    if(++requests>55 || port.isBusy()) { stop(tr("Scan timed out. Check the connection and rescan.")); return; }
    const quint8 op=reviewed && !legacyScan ? (requests==1 ? SCAN_START_CHECK : SCAN_READ_CHECK)
                                          : (requests==1 ? SCAN_START : SCAN_READ);
    quint8 p[SCAN_REQUEST]={FW_BUS_VERSION,op};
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
    // First generation WMV2 panels return SCAN_INVALID with no nonce for an
    // unknown operation. Only that intact initial reply permits a legacy scan.
    const auto *p=reinterpret_cast<const quint8 *>(payload.constData());
    if(reviewed && !legacyScan && requests==1 && payload.size()==SCAN_REPLY && p[0]==FW_BUS_VERSION &&
       p[1]==SCAN_INVALID && payload.mid(2,25)==QByteArray(25,0) && fw_crc(p,35)==fw_get(p+35)) {
        legacyScan=true; requests=0;
        poll.start(0);
        return;
    }
    switch(resultSet.append(payload,reviewed && !legacyScan)) {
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
        stop(tr("Station held. To resume, use the original gateway, firmware file, targets and station addresses."));
        if(!reviewed) recover->show();
        return;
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
    if(reviewed) { showBoxCheck(); return; }
    for(auto it=resultSet.units.cbegin();it!=resultSet.units.cend();++it) {
        const int row=table->rowCount(); table->insertRow(row);
        const auto f=it->flags;
        const QString role=(f&UNIT_LOCAL) ? ((f&UNIT_MASTER) ? tr("Main box · Master") : tr("Main box")) :
            (f&UNIT_MASTER) ? tr("Master") : tr("Peer");
        const auto crc=(f&UNIT_IMAGE) ? crcString(it->crc) : tr("—");
        const bool available=it->selectable(it.key());
        const auto update=(f&UNIT_CONFLICT) ? tr("Conflict") : !(f&UNIT_FRESH) ? tr("Cached only") :
            !(f&UNIT_INFO) ? tr("PING only") : !(f&UNIT_HOLD) ? tr("No hold") :
            it->isFinnPA() ? tr("Hold only") :
            it->profile==FW_FRONT ? tr("USB only") : available ? tr("Bus update") :
            (f&UNIT_MASTER) && !(it->profile==FW_DRIVER_V2 && it.key()==1) ? tr("Master only") : tr("Check loader");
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
QByteArray BusScanDialog::targets() const {
    QByteArray selected;
    for(const auto &row:table->selectionModel()->selectedRows())
        selected.append(char(row.data(Qt::UserRole).toUInt()));
    std::sort(selected.begin(),selected.end(),[](quint8 a,quint8 b){ return a<b; });
    return selected;
}
quint8 BusScanDialog::address() const {
    const auto selected=targets();
    return selected.size()==1 ? quint8(selected[0]) : 0;
}
quint8 BusScanDialog::profile() const {
    quint8 common=0;
    for(quint8 id:targets()) {
        const auto unit=resultSet.units.value(id);
        if(!unit.selectable(id) || (common && unit.profile!=common)) return 0;
        common=unit.profile;
    }
    return common;
}
QString BusScanDialog::serialRotators() const {
    QStringList addresses;
    for(auto it=resultSet.units.cbegin();it!=resultSet.units.cend();++it)
        if(FW_IS_SERIAL(it->profile)) addresses.append(QString::number(it.key()));
    return addresses.join(", ");
}
void BusScanDialog::selectionChanged() {
    if(running || reviewed) return;
    const auto blocked=resultSet.blocker();
    const auto selected=targets();
    const auto common=profile();
    choose->setEnabled(blocked.isEmpty() && common);
    if(!blocked.isEmpty()) { status->setText(blocked); return; }
    if(!common && !selected.isEmpty()) {
        for(quint8 id:selected) {
            const auto unit=resultSet.units.value(id);
            if(unit.isFinnPA()) {
                status->setText(tr("FinnPA %1 participates in the hold. Leave it unselected. Its own firmware requires ISP.").arg(id));
                return;
            }
            if(!unit.selectable(id)) {
                status->setText(tr("Address %1 cannot be programmed over the bus. Select only units marked “Bus update”.").arg(id));
                return;
            }
        }
        status->setText(tr("These targets use different hardware profiles or pickup calibrations. Select boards that use one identical firmware file."));
        return;
    }
    auto message=selected.isEmpty() ?
        tr("Select a row marked “Bus update”. Ctrl-click or Shift-click to select multiple boards of the same profile.") :
        tr("Use %1 for addresses %2. Check all %3 station addresses before programming.")
            .arg(BusUpdate::firmwareName(common),BusUpdate::addressText(selected)).arg(resultSet.units.size());
    if(common==FW_DRIVER_V2 && selected.contains(char(1)))
        message+=tr(" The gateway must verify that driver 1 can maintain SYNC during programming.");
    status->setText(message);
}

bool BusConfirmation::isolationConfirmed() const {
    return isolation && isolation->isEnabled() && isolation->isChecked();
}

BusConfirmation::BusConfirmation(const BusScanDialog &scan,const QString &filename,const QByteArray &image,QWidget *parent)
    : QDialog(parent) {
    setWindowTitle(tr("Confirm bus firmware update"));
    auto *form=new QFormLayout(this);
    auto label=[](const QString &text) {
        auto *l=new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setWordWrap(true);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return l;
    };
    const bool recovery=scan.recovering();
    auto *instructions=label(recovery ?
        tr("Enter the original target addresses and complete station list, including this panel and any silent units. Separate addresses with commas or spaces.") :
        tr("Only the targets below will be programmed. Check the station list for missing or powered-off units. If it is incomplete, cancel and rescan."));
    instructions->setMinimumWidth(505);
    form->addRow(instructions);
    const auto profile=quint8(image[5]);
    form->addRow(tr("Board"),label(BusUpdate::boardName(profile)));
    form->addRow(tr("File"),label(filename));
    form->addRow(tr("File CRC-32"),label(crcString(fw_get(reinterpret_cast<const quint8 *>(image.constData())+12))));
    QLineEdit *targetList=nullptr,*stationList=nullptr;
    if(recovery) {
        targetList=new QLineEdit;
        targetList->setObjectName("recoveryTargets");
        stationList=new QLineEdit;
        stationList->setObjectName("recoveryStation");
        form->addRow(tr("Target addresses"),targetList);
        form->addRow(tr("Station addresses"),stationList);
    } else {
        targets=scan.targets();
        roster=BusUpdate::addresses(scan.addresses());
        form->addRow(tr("Target addresses"),label(BusUpdate::addressText(targets)));
        form->addRow(tr("Station addresses"),label(scan.addresses()));
    }
    auto *group=label({});
    group->setObjectName("holdRequirements");
    form->addRow(group);
    form->addRow(label(tr("Isolate RF and release all PTT inputs and buttons. Stop motion and switch amplifier mains off. "
                          "Keep the controllers powered. "
                          "Controls will be held across the station. A failed transfer can leave the station inhibited until recovery.")));
    // Every peer enters the hold, even when updating a different board.
    // A recovering gateway may have no inventory of the original peers.
    const auto adapters=scan.serialRotators();
    if(recovery || !adapters.isEmpty()) {
        auto *warning=label((recovery ? tr("Check for RS-232 adapters in the original station.") :
            tr("The station has RS-232 adapters at %1.").arg(adapters))+
            tr(" Keep the controllers powered for feedback and physically isolate motor power. "
               "AlfaSpid and Green Heron report only heading. A steady heading cannot prove a motor has stopped."));
        form->addRow(warning);
        isolation=new QCheckBox(tr("I isolated RF and disconnected power to all rotator motors, if fitted."));
        isolation->setObjectName("motorIsolation");
        form->addRow(isolation);
    }
    auto *error=label({});
    error->setObjectName("selectionError");
    error->setStyleSheet("color:#ffcc82;");
    form->addRow(error);
    auto *acknowledge=new QCheckBox(recovery ? tr("The station is off air. I used the original file and both original lists.") :
                                               tr("The station is off air and both address lists are correct."));
    acknowledge->setObjectName("stationConfirmed");
    form->addRow(acknowledge);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto *start=buttons->button(QDialogButtonBox::Ok);
    start->setText(tr("Start update"));
    form->addRow(buttons);
    const auto local=scan.localAddress(),limit=scan.slotLimit(),expected=scan.profile();
    auto check=[=] {
        if(recovery) {
            targets=BusUpdate::addresses(targetList->text(),1);
            roster=BusUpdate::addresses(stationList->text());
        }
        auto issue=BusUpdate::selectionError(image,targets,roster);
        if(issue.isEmpty() && !recovery && (!expected || profile!=expected))
            issue=tr("The file must match the selected board and pickup calibration.");
        if(issue.isEmpty() && local && (!roster.contains(char(local)) || targets.contains(char(local))))
            issue=tr("Panel %1 must appear in the station list and cannot be a target.").arg(local);
        if(issue.isEmpty() && limit && quint8(roster.back())>=limit)
            issue=tr("Every station address must be below the configured slot count (%1).").arg(limit);
        // Older peers reject holds for addresses above 25, even for one pickup.
        const bool highAddress=targets.size()==1 && quint8(targets.front())>25;
        const bool master=profile==FW_DRIVER_V2 && targets.contains(char(1));
        group->setText(master ? (recovery ?
            tr("Driver 1 may be supplying SYNC from its loader alone. Keep it powered and in both lists. Do not start a second master.") :
            tr("Driver 1 supplies SYNC. Install its master-capable B3 loader and updated application once by ISP. Every peer must support extended holds and each selected driver needs B3. The gateway verifies support before the hold.")) :
            highAddress ?
            tr("Updating one pickup above address 25 requires extended hold support on every station unit and the matching B3 bootloader on the pickup.") :
            profile>FW_GENIO_SK3W ?
            tr("Every station unit must support group holds for the new rotator and pickup profiles. Each target needs its matching B3 bootloader.") :
            tr("Every station unit must support a group hold. Each target needs a group-capable application and B3 bootloader. Update B2 targets one at a time."));
        group->setVisible(targets.size()>1 || highAddress || master);
        error->setText(issue);
        error->setVisible(!issue.isEmpty());
        acknowledge->setChecked(false);
        acknowledge->setEnabled(issue.isEmpty());
        if(isolation) {
            isolation->setChecked(false);
            isolation->setEnabled(issue.isEmpty());
        }
    };
    if(recovery) {
        connect(targetList,&QLineEdit::textChanged,this,check);
        connect(stationList,&QLineEdit::textChanged,this,check);
    }
    start->setEnabled(false);
    auto authorize=[=] {
        start->setEnabled(acknowledge->isEnabled() && acknowledge->isChecked() &&
                          (!isolation || isolationConfirmed()));
    };
    connect(acknowledge,&QCheckBox::toggled,this,authorize);
    if(isolation) connect(isolation,&QCheckBox::toggled,this,authorize);
    connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    check();
}
