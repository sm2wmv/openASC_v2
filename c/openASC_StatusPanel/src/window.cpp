// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include "../../../uC/remote_commands.h"
#include "../../../uC/ext_events.h"
#include <QPainter>
#include <QMouseEvent>
#include <QWindow>
#include <QMenu>
#include <QInputDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QSettings>
#include <QScreen>
#include <QGuiApplication>
#include <QMessageBox>
#include <QCloseEvent>
#include <QPushButton>
#include <QGroupBox>
#include <QComboBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QTabWidget>
#include <cmath>
static QToolButton *button(const QString &text,QWidget *parent) {
    auto *b=new QToolButton(parent); b->setText(text); b->setCursor(Qt::PointingHandCursor); return b;
}
static QString combination(int mask) {
    QStringList names; for(int i=0;i<4;++i) if(mask&(1<<i)) names<<QString("A%1").arg(i+1);
    return names.isEmpty() ? QStringLiteral("None") : names.join(" + ");
}
static QLabel *label(const QString &text,QWidget *parent,const QString &name={}) {
    auto *l=new QLabel(text,parent); l->setTextFormat(Qt::PlainText); if(!name.isEmpty()) l->setObjectName(name); return l;
}
PowerBar::PowerBar(PanelClient *c,QWidget *parent):QWidget(parent),client(c) { setFixedHeight(49); }
void PowerBar::paintEvent(QPaintEvent *) {
    QPainter p(this); const auto &m=client->power; const bool valid=client->demo || m.fresh(client->now());
    const int scale=m.scale>0 ? m.scale : 2000; const double w=width()-2.;
    p.setFont(QFont("Segoe UI",8)); p.setPen(QColor("#a6c2dd"));
    for(int i=0;i<=4;++i) {
        const auto text=QLocale(QLocale::English).toString(scale*i/4)+(i==4 ? " W" : "");
        int x=int(w*i/4); const int tw=p.fontMetrics().horizontalAdvance(text);
        p.drawText(qBound(0,x-tw/2,width()-tw),12,text); p.setPen(QColor("#546772")); p.drawLine(x,17,x,22); p.setPen(QColor("#a6c2dd"));
    }
    const int lit=valid ? qBound(0,int(std::ceil(m.average*80/scale)),80) : 0;
    const double held=client->demo && client->station.ptt ? 1300 : m.held(client->now());
    const int peak=valid && held>0 ? qBound(0,int(std::ceil(held*80/scale))-1,79) : -1;
    for(int i=0;i<80;++i) {
        QColor color(i>=72 ? "#ef6459" : i>=60 ? "#eeb64d" : "#8ab66e");
        if(i>=lit) color=QColor(i>=72 ? "#342724" : i>=60 ? "#343023" : "#29352a");
        p.fillRect(QRectF(1+i*w/80.,27,qMax(1.,w/80.-1),15),color);
        if(i==peak) p.fillRect(QRectF(1+i*w/80.,26,qMax(1.,w/80.-1),17),QColor("#e9eed2"));
    }
}
PanelWindow::PanelWindow(PanelClient *c,QWidget *parent):QWidget(parent),client(c) {
    setWindowFlags(Qt::Window|Qt::FramelessWindowHint); setWindowTitle("openASC Status Panel"); resize(380,454); setMinimumWidth(370);
    setStyleSheet("QWidget{background:#171f24;color:#e3effb;font:10pt 'Segoe UI';}"
        "QToolButton{border:0;padding:4px;color:#b8d3e9;background:transparent;}QToolButton:hover{background:#2b3842;border-radius:4px;}"
        "QLabel#combo{font-size:15pt;font-weight:600;}QLabel#muted{color:#a6c2dd;font-size:9pt;}"
        "QMenu{background:#232e35;border:1px solid #46535e;}QMenu::item{padding:7px 20px;}QMenu::item:selected{background:#3a515f;}"
        "QLineEdit,QSpinBox,QComboBox{background:#253039;padding:5px;border:1px solid #50616d;}QPushButton{padding:6px 12px;}"
        "QTabWidget::pane{background:#171f24;border:1px solid #46535e;}"
        "QTabBar::tab{background:#253039;color:#bed2e5;border:1px solid #46535e;border-bottom:3px solid #46535e;padding:7px 14px;margin-right:3px;}"
        "QTabBar::tab:selected{background:#344b58;color:#ffffff;border-bottom-color:#83dfbd;}"
        "QTabBar::tab:!selected:hover{background:#30414d;color:#ffffff;}"
        "QTabBar::tab:disabled{background:#202930;color:#84939e;}"
        "QToolButton#badge{min-width:42px;border-radius:5px;font-size:9pt;background:#253039;}");
    auto *outer=new QVBoxLayout(this); outer->setContentsMargins(0,0,0,0); outer->setSpacing(0);
    header=new QWidget(this); header->setStyleSheet("background:#222c32;"); header->setFixedHeight(45); header->installEventFilter(this);
    auto *title=new QHBoxLayout(header); title->setContentsMargins(13,0,8,0);
    auto *brand=label("openASC",header); brand->setStyleSheet("font-weight:600;"); brand->setAttribute(Qt::WA_TransparentForMouseEvents);
    title->addWidget(brand); auto *status=label("Status",header,"muted"); status->setAttribute(Qt::WA_TransparentForMouseEvents); title->addWidget(status); title->addStretch();
    pin=button("Pinned",header); pin->setCheckable(true); pin->setToolTip("Keep this window above other applications"); title->addWidget(pin);
    connect(pin,&QToolButton::clicked,this,[this](bool on){pinned(on);save();});
    auto *menu=button("...",header); menu->setAccessibleName("Panel menu"); title->addWidget(menu);
    connect(menu,&QToolButton::clicked,this,[this,menu] {
        QMenu m; auto *settings=m.addAction("Connection and display settings…");
        auto *supportAction=m.addAction("Support operator panel"); supportAction->setCheckable(true); supportAction->setChecked(client->settings.supportEnabled);
        auto *demoAction=m.addAction("Preview receiving"); auto *demoTx=m.addAction("Preview transmitting");
        m.addSeparator(); auto *quit=m.addAction("Close"); const auto *selected=m.exec(menu->mapToGlobal(QPoint(0,menu->height())));
        if(selected==settings) configure();
        else if(selected==supportAction) showSupport(supportAction->isChecked());
        else if(selected==demoAction || selected==demoTx) { client->setDemo(selected==demoTx); if(client->settings.supportEnabled) support->start(); }
        else if(selected==quit) close();
    });
    outer->addWidget(header);
    auto *body=new QWidget(this); auto *content=new QVBoxLayout(body); content->setContentsMargins(15,10,15,12); content->setSpacing(10);
    auto *stationRow=new QHBoxLayout; stationLine=label("Box",body); stationLine->setStyleSheet("font-weight:600;"); stationRow->addWidget(stationLine);
    band=button("None",body); connect(band,&QToolButton::clicked,this,&PanelWindow::bandMenu); stationRow->addWidget(band);
    stationRow->addStretch(); connection=label("Disconnected",body,"muted"); connection->setStyleSheet("font-size:8pt;"); stationRow->addWidget(connection); content->addLayout(stationRow);
    warning=label("",body); warning->setWordWrap(true); warning->setStyleSheet("background:#30291c;color:#ffc64e;padding:6px;border-radius:3px;font-size:9pt;"); content->addWidget(warning);
    auto separator=[content,body] { auto *line=new QWidget(body); line->setFixedHeight(1); line->setStyleSheet("background:#34424b;"); content->addWidget(line); };
    auto path=[&](QToolButton *&badge,QLabel *&combo,QVBoxLayout *&rows,const QString &name) {
        auto *row=new QHBoxLayout; row->setSpacing(12); badge=button(name,body); badge->setObjectName("badge"); badge->setFixedWidth(52); row->addWidget(badge,0,Qt::AlignTop);
        auto *right=new QVBoxLayout; right->setSpacing(5); combo=label("None",body,"combo"); right->addWidget(combo); rows=new QVBoxLayout; rows->setSpacing(3); right->addLayout(rows); row->addLayout(right,1); content->addLayout(row);
    };
    path(tx,txCombo,txRows,"TX"); connect(tx,&QToolButton::clicked,this,[this]{antennaMenu(false);}); separator();
    path(rx,rxCombo,rxRows,"RX"); connect(rx,&QToolButton::clicked,this,[this]{antennaMenu(true);});
    mode=label("Shared TX/RX",body,"muted"); mode->setAlignment(Qt::AlignRight); content->addWidget(mode);
    auto *rxRow=new QHBoxLayout; rxRow->setSpacing(12); rxAnt=button("RX ANT",body); rxAnt->setObjectName("badge"); rxAnt->setFixedWidth(52); rxRow->addWidget(rxAnt);
    rxName=label("None",body); rxName->setStyleSheet("font-weight:600;"); rxRow->addWidget(rxName,1);
    rxOn=button("OFF",body); rxRow->addWidget(rxOn); content->addLayout(rxRow); content->addStretch(); separator();
    connect(rxAnt,&QToolButton::clicked,this,&PanelWindow::rxMenu);
    connect(rxOn,&QToolButton::clicked,this,[this]{client->sendCommand(REMOTE_COMMAND_BUTTON_EVENT,QByteArray(1,char(EXT_CTRL_TOGGLE_RX_ANT_MODE)));});
    auto *powerRow=new QHBoxLayout; powerTitle=label("Output power / Peak",body,"muted"); watts=label("— W",body); powerRow->addWidget(powerTitle); powerRow->addStretch(); powerRow->addWidget(watts); content->addLayout(powerRow);
    bar=new PowerBar(client,body); content->addWidget(bar); outer->addWidget(body);
    support=new SupportWindow(client,this);
    connect(support,&SupportWindow::dismissed,this,[this]{showSupport(false);});
    connect(client,&PanelClient::changed,this,&PanelWindow::refresh); pinned(client->settings.pinned); refresh();
}
void PanelWindow::showSupport(bool visible) {
    client->settings.supportEnabled=visible;
    if(visible) { support->start(); support->show(); }
    else { support->remember(); support->stop(); support->hide(); }
    save();
}
bool PanelWindow::eventFilter(QObject *watched,QEvent *event) {
    if(watched==header && event->type()==QEvent::MouseButtonPress && static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
    return QWidget::eventFilter(watched,event);
}
void PanelWindow::pinned(bool value) {
    const bool visible=isVisible(); client->settings.pinned=value; pin->setChecked(value); pin->setText(value ? "Pinned" : "Pin");
    setWindowFlag(Qt::WindowStaysOnTopHint,value); if(visible) show();
}
void PanelWindow::paths(QVBoxLayout *rows,int mask) {
    while(auto *item=rows->takeAt(0)) { delete item->widget(); delete item; }
    const auto &s=client->station; const qint64 now=client->now();
    for(int i=0;i<4;++i) if(mask&(1<<i)) {
        const auto &a=client->layout.antennas[s.band][i]; const auto &b=s.bearings[i];
        auto *row=new QWidget(this); auto *line=new QHBoxLayout(row); line->setContentsMargins(0,0,0,0); line->setSpacing(5);
        auto *name=new QPushButton(QString("A%1 · %2").arg(i+1).arg(a.name.isEmpty() ? "Antenna" : a.name),row);
        name->setFlat(true); name->setCursor(Qt::PointingHandCursor); name->setStyleSheet("text-align:left;padding:0;border:0;color:#a6c2dd;font-size:9pt;");
        name->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); name->setToolTip(name->text()+(a.tower.isEmpty() ? "" : " · "+a.tower)); line->addWidget(name,1);
        QString heading="—",motion;
        if(client->demo || s.directionFresh(i,now)) {
            if(b.kind==1) { heading=QString::number(b.value)+QChar(0xb0); if(b.flags&8) motion="CW"; else if(b.flags&16) motion="CCW"; }
            else if(b.kind==2) {
                heading=b.value<a.directionNames.size() ? a.directionNames[b.value]+" "+QString::number(a.directionAngles[b.value])+QChar(0xb0) : QString("Dir %1").arg(b.value+1);
            }
        } else if(b.kind==1) heading="Unknown";
        if(b.kind==0 && a.fixed) heading=QString::number(a.fixedHeading)+QChar(0xb0);
        auto *bearing=label(heading,row,"muted"); bearing->setAlignment(Qt::AlignRight); bearing->setMinimumWidth(74); line->addWidget(bearing);
        auto *direction=label(motion,row); direction->setFixedWidth(30); direction->setAlignment(Qt::AlignRight); direction->setStyleSheet("color:#ffc64e;font-size:9pt;"); line->addWidget(direction);
        if(!motion.isEmpty()) bearing->setStyleSheet("color:#ffc64e;font-size:9pt;");
        name->setEnabled(client->ready() && (b.kind==1 || b.kind==2)); connect(name,&QPushButton::clicked,this,[this,i]{directionMenu(i);}); rows->addWidget(row);
    }
}
void PanelWindow::refresh() {
    const auto &s=client->station; const auto now=client->now(); const bool fresh=client->demo || s.fresh(now);
    stationLine->setText(client->settings.label.isEmpty() ? QString("Box %1").arg(s.address ? QString::number(s.address) : "—") : client->settings.label);
    band->setText(fresh ? bandName(s.band)+(s.mode ? "  Auto" : "  Manual") : "—"); band->setEnabled(client->ready());
    connection->setText(client->demo ? "● Demo" : client->ready() ? "● Connected" : "○ Offline"); connection->setToolTip(client->connection);
    connection->setStyleSheet(client->ready() ? "color:#82d8b8;font-size:8pt;" : "color:#b4bdc5;font-size:8pt;");
    QStringList moving; bool unknown=false; const int selected=(s.mask&15)|s.rxMask();
    for(int i=0;fresh && i<4;++i) if(selected&(1<<i)) {
        const auto &b=s.bearings[i]; if(b.kind!=1) continue;
        if(!client->demo && !s.directionFresh(i,now)) { unknown=true; continue; }
        if(b.flags&24) {
            const auto &a=client->layout.antennas[s.band][i];
            const QString role=((s.mask&(1<<i)) && (s.rxMask()&(1<<i))) ? "TX/RX" : (s.mask&(1<<i)) ? "TX" : "RX";
            moving<<QString("A%1%2 · %3").arg(i+1).arg(a.tower.isEmpty() ? "" : " · "+a.tower).arg(role);
        }
    }
    QString message;
    if(!fresh) message=client->connection;
    else if(!moving.isEmpty()) message="ROTATING     "+moving.join("; ");
    else if(unknown) message="Heading information unavailable";
    else if(s.flags&16) message="Setup / restart in progress";
    else if(s.flags&8) message="PTT INHIBITED";
    else if(s.flags&32) message="Box reports an error";
    if(fresh && !moving.isEmpty() && (s.flags&8)) message+=" · PTT inhibited";
    warning->setText(message); warning->setVisible(!message.isEmpty());
    txCombo->setText(fresh ? combination(s.mask&15) : "—"); rxCombo->setText(fresh ? combination(s.rxMask()) : "—");
    mode->setText((s.flags&2) ? "Separate TX / RX" : "Shared TX / RX");
    tx->setStyleSheet(fresh && s.ptt ? "background:#c75647;color:white;border-radius:5px;" : "background:#382a27;color:#dbaea1;border-radius:5px;");
    rx->setStyleSheet(fresh && !s.ptt ? "background:#83dfbd;color:#14251e;border-radius:5px;" : "background:#273a33;color:#9ebbad;border-radius:5px;");
    // Rebuild only when rendered fields change, not on every power sample.
    QString key=QString::number(fresh)+":"+QString::number(s.band)+":"+QString::number(s.mask)+":"+QString::number(s.flags);
    for(int i=0;i<4;++i) key+=QString("/%1/%2/%3/%4").arg(s.bearings[i].kind).arg(s.bearings[i].value).arg(s.bearings[i].flags).arg(client->demo || s.directionFresh(i,now));
    if(key!=renderKey) { renderKey=key; paths(txRows,fresh ? s.mask&15 : 0); paths(rxRows,fresh ? s.rxMask() : 0); }
    const int rxIndex=s.rx-1;
    QString name=fresh && rxIndex>=0 && rxIndex<12 ? client->layout.rxNames[rxIndex] : QString();
    if(name.isEmpty() && fresh && rxIndex>=0 && rxIndex<12) name=client->rxNames[rxIndex];
    if(name.isEmpty()) name=fresh && s.rx ? QString("RX %1").arg(s.rx) : "None";
    rxName->setText(name);
    rxOn->setText(fresh && (s.flags&1) ? "ON" : "OFF"); rxOn->setStyleSheet((s.flags&1) ? "background:#253e33;color:#9ce3bf;" : "");
    for(auto *b:{tx,rx,rxAnt,rxOn}) b->setEnabled(client->ready());
    const bool meterFresh=client->demo || client->power.fresh(now);
    powerTitle->setText(meterFresh ? "Output power / Peak" : "Output power · unavailable");
    watts->setText(meterFresh ? QLocale(QLocale::English).toString(int(client->demo && s.ptt ? 1300 : client->power.held(now)))+" W" : QStringLiteral("— W"));
    powerTitle->setToolTip(client->meterStatus); watts->setToolTip(meterFresh ? "Held peak of received forward-power samples; not a calibrated PEP measurement" : client->meterStatus);
    bar->setToolTip(client->meterStatus); bar->update();
}
void PanelWindow::antennaMenu(bool receive) {
    if(!client->ready()) return;
    QMenu m; const auto snapshot=client->station; const int context=client->commandContext();
    for(int i=0;i<4;++i) {
        const auto &a=client->layout.antennas[snapshot.band][i]; if(!a.exists) continue;
        auto *act=m.addAction(QString("A%1 · %2").arg(i+1).arg(a.name)); act->setCheckable(true);
        act->setChecked((receive ? snapshot.rxMask() : snapshot.mask)&(1<<i));
        act->setEnabled(snapshot.band && !snapshot.ptt && (!receive || (snapshot.flags&2)));
        connect(act,&QAction::triggered,this,[this,i,receive,context]{if(client->commandContext()==context) client->sendCommand(REMOTE_COMMAND_BUTTON_EVENT,QByteArray(1,char((receive ? EXT_CTRL_TOGGLE_RX_ANT1 : EXT_CTRL_TOGGLE_TX_ANT1)+i)));});
    }
    if(receive) {
        m.addSeparator(); auto *separate=m.addAction("Separate TX / RX"); separate->setCheckable(true); separate->setChecked(snapshot.flags&2);
        separate->setEnabled(!snapshot.ptt && ((snapshot.flags&4)||(snapshot.flags&2)));
        connect(separate,&QAction::triggered,this,[this]{client->sendCommand(REMOTE_COMMAND_BUTTON_EVENT,QByteArray(1,char(EXT_CTRL_TOGGLE_TXRX_MODE)));});
    }
    m.exec(QCursor::pos());
}
void PanelWindow::rxMenu() {
    if(!client->ready()) return;
    QMenu m;
    for(int i=0;i<12;++i) {
        const auto name=client->rxNames[i].isEmpty() ? client->layout.rxNames[i] : client->rxNames[i]; if(name.isEmpty()) continue;
        auto *a=m.addAction(QString("%1 · %2").arg(i+1).arg(name)); a->setCheckable(true); a->setChecked(client->station.rx==i+1 && (client->station.flags&1));
        connect(a,&QAction::triggered,this,[this,i]{client->sendCommand(REMOTE_COMMAND_BUTTON_EVENT,QByteArray(1,char(EXT_CTRL_SEL_RX_ANT1+i)));});
    }
    auto *off=m.addAction("Disable RX ANT"); connect(off,&QAction::triggered,this,[this]{client->sendCommand(REMOTE_COMMAND_BUTTON_EVENT,QByteArray(1,char(EXT_CTRL_SEL_RX_NONE)));}); m.exec(QCursor::pos());
}
void PanelWindow::bandMenu() {
    if(!client->ready()) return;
    QMenu m;
    auto *automatic=m.addAction("Auto"); automatic->setCheckable(true); automatic->setChecked(client->station.mode); automatic->setEnabled(!client->station.ptt);
    connect(automatic,&QAction::triggered,this,[this]{client->sendCommand(REMOTE_COMMAND_SET_BAND_MODE,QByteArray(1,char(1)));}); m.addSeparator();
    for(int b:{0,1,2,10,3,4,5,6,7,8,9,11}) {
        auto *a=m.addAction(bandName(b)); a->setCheckable(true); a->setChecked(client->station.band==b); a->setEnabled(!client->station.ptt);
        connect(a,&QAction::triggered,this,[this,b]{client->sendCommand(REMOTE_COMMAND_SET_NEW_BAND,QByteArray(1,char(b)));});
    }
    m.exec(QCursor::pos());
}
void PanelWindow::directionMenu(int i) {
    if(!client->ready()) return;
    QMenu m; const auto snapshot=client->station; const int context=client->commandContext();
    if(snapshot.bearings[i].kind==2) {
        const auto &a=client->layout.antennas[snapshot.band][i];
        for(int j=0;j<a.directionNames.size();++j) {
            auto *action=m.addAction(a.directionNames[j]+QString(" %1°").arg(a.directionAngles[j])); action->setEnabled(!snapshot.ptt);
            connect(action,&QAction::triggered,this,[this,i,j,context]{if(client->commandContext()==context) client->sendCommand(REMOTE_COMMAND_SET_ARRAY_DIR,QByteArray(1,char(i))+char(j));});
        }
    } else {
        auto *bearing=m.addAction("Set bearing…"); auto *stop=m.addAction("Stop rotation");
        connect(stop,&QAction::triggered,this,[this,i,context]{if(client->commandContext()==context) client->sendCommand(REMOTE_COMMAND_ROTATOR_STOP,QByteArray(1,char(i)));});
        connect(bearing,&QAction::triggered,this,[this,i,context] {
            bool ok=false; int heading=QInputDialog::getInt(this,"Set bearing","Degrees",client->station.bearings[i].value%360,0,359,1,&ok);
            if(ok && client->commandContext()==context) client->sendCommand(REMOTE_COMMAND_ROTATOR_SET_HEADING,QByteArray(1,char(i))+char(heading>>8)+char(heading));
        });
    }
    m.exec(QCursor::pos());
}
void PanelWindow::configure() {
    QDialog d(this); d.setWindowTitle("Status Panel settings"); d.setMinimumWidth(540); auto *outer=new QVBoxLayout(&d);
    QTabWidget tabs(&d); QWidget mainPage,supportPage; tabs.addTab(&mainPage,"Main station"); tabs.addTab(&supportPage,"Support operator"); outer->addWidget(&tabs);
    auto *form=new QFormLayout(&mainPage); auto *supportPageLayout=new QVBoxLayout(&supportPage);
    QLineEdit host(client->settings.host),name(client->settings.label),url(client->settings.analyzer.toString()),rotator(client->settings.rotatorIni),box(client->settings.boxIni);
    QSpinBox port,hold,samples; port.setRange(1,65535); port.setValue(client->settings.port); hold.setRange(0,10000); hold.setSingleStep(100); hold.setSuffix(" ms"); hold.setValue(client->settings.hold); samples.setRange(1,16); samples.setValue(client->settings.samples);
    host.setPlaceholderText("Box hostname or IP"); url.setPlaceholderText("http://raspberrypi:8765");
    form->addRow("Box",&host); form->addRow("Second socket port",&port); form->addRow("Box label",&name); form->addRow("Bus analyzer URL",&url);
    auto fileRow=[&](const QString &title,QLineEdit &edit) { auto *row=new QHBoxLayout; row->addWidget(&edit); auto *pick=button("Browse…",&d); row->addWidget(pick); form->addRow(title,row); connect(pick,&QToolButton::clicked,&d,[&d,&edit]{const auto path=QFileDialog::getOpenFileName(&d,"Open settings",edit.text(),"INI files (*.ini)"); if(!path.isEmpty()) edit.setText(path);}); };
    fileRow("Rotator names / directions INI",rotator); fileRow("Configurator INI (custom scales)",box);
    form->addRow("Peak hold",&hold); form->addRow("Bar averaging (samples)",&samples);
    QGroupBox supportGroup("Enable support operator panel",&supportPage); supportGroup.setCheckable(true); supportGroup.setChecked(client->settings.supportEnabled); supportPageLayout->addWidget(&supportGroup); supportPageLayout->addStretch();
    auto *supportForm=new QFormLayout(&supportGroup);
    QLineEdit supportHost(client->settings.supportHost),supportLabel(client->settings.supportLabel),supportIni(client->settings.supportRotatorIni);
    QSpinBox supportPort; supportPort.setRange(1,65535); supportPort.setValue(client->settings.supportPort);
    supportHost.setPlaceholderText("Support box hostname or IP"); supportLabel.setPlaceholderText("For example B2");
    supportForm->addRow("Support box",&supportHost); supportForm->addRow("Second socket port",&supportPort); supportForm->addRow("Box label",&supportLabel);
    auto *supportFile=new QHBoxLayout; supportFile->addWidget(&supportIni); auto *supportBrowse=button("Browse…",&supportGroup); supportFile->addWidget(supportBrowse); supportForm->addRow("RX names INI",supportFile);
    connect(supportBrowse,&QToolButton::clicked,&d,[&]{const auto path=QFileDialog::getOpenFileName(&d,"Support antenna layout",supportIni.text(),"INI files (*.ini)"); if(!path.isEmpty()) supportIni.setText(path);});
    auto *supportHint=new QLabel("The main box supplies the complementary antenna feed. The support box supplies its own RX ANT selection. Both use their second socket. Load a main layout that defines the antennas for each band.",&supportGroup); supportHint->setWordWrap(true); supportHint->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum); supportForm->addRow(supportHint);
    auto aliases=client->settings.supportAliases;
    auto *mapping=new QPushButton("Main antenna feed mapping…",&supportGroup); mapping->setObjectName("feedMapping"); supportForm->addRow(mapping);
    connect(mapping,&QPushButton::clicked,&d,[&] {
        QDialog mapDialog(&d); mapDialog.setWindowTitle("Main antenna feed mapping"); auto *layout=new QVBoxLayout(&mapDialog);
        auto *help=new QLabel("Antennas using the same physical feed must share a selection below. For example, set A4 to A1 when A4 is the BOP setting of A1.",&mapDialog); help->setWordWrap(true); layout->addWidget(help);
        QTableWidget table(11,4,&mapDialog); table.setHorizontalHeaderLabels({"Main A1","Main A2","Main A3","Main A4"});
        table.horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch); table.verticalHeader()->setDefaultSectionSize(34); table.setMinimumSize(420,404);
        const std::array<int,11> bands{1,2,10,3,4,5,6,7,8,9,11};
        for(int r=0;r<11;++r) {
            table.setVerticalHeaderItem(r,new QTableWidgetItem(bandName(bands[r])));
            for(int i=0;i<4;++i) { auto *select=new QComboBox(&table); select->addItems({"A1","A2","A3","A4"}); select->setCurrentIndex((aliases[bands[r]]>>(2*i))&3); table.setCellWidget(r,i,select); }
        }
        layout->addWidget(&table); QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&mapDialog); layout->addWidget(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&mapDialog,&QDialog::accept); connect(&buttons,&QDialogButtonBox::rejected,&mapDialog,&QDialog::reject);
        if(mapDialog.exec()==QDialog::Accepted) for(int r=0;r<11;++r) { aliases[bands[r]]=0; for(int i=0;i<4;++i) aliases[bands[r]]|=qobject_cast<QComboBox*>(table.cellWidget(r,i))->currentIndex()<<(2*i); }
    });
    auto *hint=new QLabel("Power comes from the Raspberry Pi analyzer, using the pickup selected by the box. Scale follows the pickup unless a custom band scale is loaded from the Configurator INI.",&d); hint->setWordWrap(true); form->addRow(hint);
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel); outer->addWidget(&buttons);
    connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    connect(&buttons,&QDialogButtonBox::accepted,&d,[&] {
        const QUrl endpoint(url.text().trimmed());
        if(host.text().trimmed().isEmpty() || (!url.text().trimmed().isEmpty() && (!endpoint.isValid() || endpoint.host().isEmpty() || (endpoint.scheme()!="http" && endpoint.scheme()!="https")))) {
            QMessageBox::warning(&d,"Connection settings","Enter a box host and an HTTP or HTTPS analyzer URL, or leave the analyzer blank."); return;
        }
        if(supportGroup.isChecked() && (supportHost.text().trimmed().isEmpty() || (supportHost.text().trimmed().compare(host.text().trimmed(),Qt::CaseInsensitive)==0 && supportPort.value()==port.value()))) {
            QMessageBox::warning(&d,"Support connection","Enter the support box's own host and second port. The two panels cannot share the same socket endpoint."); return;
        }
        d.accept();
    });
    if(d.exec()!=QDialog::Accepted) return;
    PanelSettings s=client->settings; s.host=host.text().trimmed(); s.port=port.value(); s.label=name.text(); s.analyzer=QUrl(url.text().trimmed()); s.rotatorIni=rotator.text(); s.boxIni=box.text(); s.hold=hold.value(); s.samples=samples.value();
    s.supportEnabled=supportGroup.isChecked(); s.supportHost=supportHost.text().trimmed(); s.supportPort=supportPort.value(); s.supportLabel=supportLabel.text(); s.supportRotatorIni=supportIni.text();
    s.supportAliases=aliases;
    support->stop(); renderKey.clear(); client->start(s); showSupport(s.supportEnabled);
}
void PanelWindow::save() {
    if(client->demo) return;
    QSettings ini; const auto &s=client->settings;
    ini.setValue("host",s.host); ini.setValue("port",s.port); ini.setValue("label",s.label); ini.setValue("analyzer",s.analyzer);
    ini.setValue("rotatorIni",s.rotatorIni); ini.setValue("boxIni",s.boxIni); ini.setValue("hold",s.hold); ini.setValue("samples",s.samples); ini.setValue("pinned",s.pinned); ini.setValue("position",pos());
    ini.setValue("supportEnabled",s.supportEnabled); ini.setValue("supportHost",s.supportHost); ini.setValue("supportPort",s.supportPort); ini.setValue("supportLabel",s.supportLabel); ini.setValue("supportRotatorIni",s.supportRotatorIni); ini.setValue("supportPinned",s.supportPinned);
    for(int b=1;b<12;++b) ini.setValue(QString("supportAliases/%1").arg(b),s.supportAliases[b]);
}
void PanelWindow::restore() {
    QSettings ini; PanelSettings s;
    s.host=ini.value("host").toString(); s.port=ini.value("port",64336).toInt(); s.label=ini.value("label").toString(); s.analyzer=ini.value("analyzer").toUrl();
    s.rotatorIni=ini.value("rotatorIni").toString(); s.boxIni=ini.value("boxIni").toString(); s.hold=ini.value("hold",500).toInt(); s.samples=ini.value("samples",1).toInt(); s.pinned=ini.value("pinned",true).toBool();
    s.supportEnabled=ini.value("supportEnabled",false).toBool(); s.supportHost=ini.value("supportHost").toString(); s.supportPort=ini.value("supportPort",64336).toInt(); s.supportLabel=ini.value("supportLabel").toString(); s.supportRotatorIni=ini.value("supportRotatorIni").toString(); s.supportPinned=ini.value("supportPinned",true).toBool();
    for(int b=1;b<12;++b) s.supportAliases[b]=qBound(0,ini.value(QString("supportAliases/%1").arg(b),0xe4).toInt(),255);
    client->start(s); pinned(s.pinned);
    if(s.supportEnabled) { support->start(); support->show(); }
    const QPoint point=ini.value("position",QPoint(100,100)).toPoint();
    for(auto *screen:QGuiApplication::screens()) if(screen->availableGeometry().contains(QRect(point,QSize(100,45)))) { move(point); break; }
}
void PanelWindow::closeEvent(QCloseEvent *event) { support->remember(); save(); support->stop(); support->hide(); client->stop(); QWidget::closeEvent(event); }
