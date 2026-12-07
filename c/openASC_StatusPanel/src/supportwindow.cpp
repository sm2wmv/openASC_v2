// SPDX-License-Identifier: GPL-3.0-or-later
#include "supportwindow.h"
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QWindow>
#include <QSettings>
#include <QScreen>
#include <QGuiApplication>
#include <QCloseEvent>
static QLabel *textLabel(const QString &text,QWidget *parent,const QString &name={}) {
    auto *label=new QLabel(text,parent); label->setTextFormat(Qt::PlainText); label->setObjectName(name); return label;
}
static QString combo(int mask) {
    QStringList names; for(int i=0;i<4;++i) if(mask&(1<<i)) names<<QString("A%1").arg(i+1);
    return names.isEmpty() ? QStringLiteral("None") : names.join(" + ");
}
static QString boxLabel(const PanelClient &client) {
    return client.settings.label.isEmpty() ? QString("Box %1").arg(client.station.address ? QString::number(client.station.address) : "—") : client.settings.label;
}
SupportWindow::SupportWindow(PanelClient *client,QWidget *parent):QWidget(parent),main(client),support(this) {
    setWindowFlags(Qt::Window|Qt::FramelessWindowHint); setWindowTitle("openASC Support Operator"); resize(380,346); setMinimumWidth(370);
    setStyleSheet("QWidget{background:#171f24;color:#e3effb;font:10pt 'Segoe UI';}"
        "QToolButton{border:0;padding:4px;color:#b8d3e9;background:transparent;}QToolButton:hover{background:#2b3842;border-radius:4px;}"
        "QLabel#muted{color:#a6c2dd;font-size:9pt;}QLabel#feedCombo{font-size:15pt;font-weight:600;}");
    auto *outer=new QVBoxLayout(this); outer->setContentsMargins(0,0,0,0); outer->setSpacing(0);
    header=new QWidget(this); header->setFixedHeight(45); header->setStyleSheet("background:#222c32;"); header->installEventFilter(this);
    auto *title=new QHBoxLayout(header); title->setContentsMargins(13,0,8,0);
    auto *brand=textLabel("openASC",header); brand->setStyleSheet("font-weight:600;"); brand->setAttribute(Qt::WA_TransparentForMouseEvents); title->addWidget(brand);
    auto *role=textLabel("Support",header,"muted"); role->setAttribute(Qt::WA_TransparentForMouseEvents); title->addWidget(role); title->addStretch();
    pin=new QToolButton(header); pin->setCheckable(true); pin->setCursor(Qt::PointingHandCursor); title->addWidget(pin);
    pin->setToolTip("Keep the support panel above other applications");
    connect(pin,&QToolButton::clicked,this,[this](bool on){pinned(on);remember();});
    auto *close=new QToolButton(header); close->setText("×"); close->setAccessibleName("Close support panel"); close->setCursor(Qt::PointingHandCursor); title->addWidget(close);
    connect(close,&QToolButton::clicked,this,&SupportWindow::close); outer->addWidget(header);
    auto *body=new QWidget(this); auto *content=new QVBoxLayout(body); content->setContentsMargins(15,10,15,12); content->setSpacing(10);
    auto *stationRow=new QHBoxLayout;
    stationLine=textLabel("Support box",body,"supportStation"); stationLine->setStyleSheet("font-weight:600;"); stationLine->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); stationRow->addWidget(stationLine,1);
    connection=textLabel("Offline",body); connection->setStyleSheet("color:#a6c2dd;font-size:8pt;"); stationRow->addWidget(connection); content->addLayout(stationRow);
    auto *mainRow=new QHBoxLayout;
    mainLine=textLabel("Main source",body,"mainSource"); mainLine->setWordWrap(true); mainLine->setStyleSheet("color:#a6c2dd;font-size:9pt;"); mainRow->addWidget(mainLine,1);
    mainTx=textLabel("TX",body,"mainTxIndicator"); mainTx->setAccessibleName("Main station transmitting");
    mainTx->setToolTip("Main station transmitting; the receive feed is shown below");
    mainTx->setStyleSheet("background:#6d352e;color:#ffdbd3;padding:2px 7px;border-radius:3px;font-size:8pt;font-weight:600;");
    QSizePolicy txPolicy(QSizePolicy::Fixed,QSizePolicy::Fixed); txPolicy.setRetainSizeWhenHidden(true); mainTx->setSizePolicy(txPolicy);
    mainRow->addWidget(mainTx); content->addLayout(mainRow);
    warning=textLabel("",body,"supportWarning"); warning->setWordWrap(true); warning->setStyleSheet("background:#30291c;color:#ffc64e;padding:6px;border-radius:3px;font-size:9pt;"); content->addWidget(warning);
    auto *feedHeading=new QHBoxLayout; feedTitle=textLabel("Main-antenna feed",body,"feedTitle"); feedTitle->setStyleSheet("color:#83dfbd;font-size:9pt;"); feedHeading->addWidget(feedTitle);
    feedState=textLabel("",body,"feedState"); feedState->setStyleSheet("color:#a6c2dd;font-size:8pt;"); feedHeading->addStretch(); feedHeading->addWidget(feedState); content->addLayout(feedHeading);
    feedCombo=textLabel("—",body,"feedCombo"); content->addWidget(feedCombo);
    for(int i=0;i<4;++i) {
        rows[i]=new QWidget(body); auto *line=new QHBoxLayout(rows[i]); line->setContentsMargins(0,0,0,0); line->setSpacing(5);
        names[i]=textLabel("",rows[i],QString("supportAntenna%1").arg(i+1)); names[i]->setStyleSheet("color:#a6c2dd;font-size:9pt;"); names[i]->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); line->addWidget(names[i],1);
        bearings[i]=textLabel("",rows[i],QString("supportBearing%1").arg(i+1)); bearings[i]->setAlignment(Qt::AlignRight); bearings[i]->setMinimumWidth(85); line->addWidget(bearings[i]);
        motion[i]=textLabel("",rows[i]); motion[i]->setFixedWidth(30); motion[i]->setAlignment(Qt::AlignRight); motion[i]->setStyleSheet("color:#ffc64e;font-size:9pt;"); line->addWidget(motion[i]); content->addWidget(rows[i]);
    }
    auto *rule=new QWidget(body); rule->setFixedHeight(1); rule->setStyleSheet("background:#34424b;"); content->addWidget(rule);
    auto *rxRow=new QHBoxLayout; auto *badge=textLabel("RX ANT",body); badge->setStyleSheet("color:#a6c2dd;font-size:9pt;"); rxRow->addWidget(badge);
    rxName=textLabel("—",body,"supportRxName"); rxName->setStyleSheet("font-weight:600;"); rxName->setWordWrap(true); rxRow->addWidget(rxName,1);
    rxState=textLabel("—",body,"supportRxState"); rxRow->addWidget(rxState); content->addLayout(rxRow);
    auto *note=textLabel("Beverages are selected on the support box.",body,"muted"); note->setWordWrap(true); content->addStretch(); content->addWidget(note); outer->addWidget(body);
    connect(main,&PanelClient::changed,this,&SupportWindow::refresh); connect(&support,&PanelClient::changed,this,&SupportWindow::refresh);
    pinned(main->settings.supportPinned); refresh();
}
void SupportWindow::start() {
    const auto &s=main->settings;
    if(main->demo) {
        support.setDemo(); support.settings.label="B2"; support.station.address=4; support.station.mask=0x11;
        support.station.flags=4; support.rxNames[6]="Bev 310 deg"; // Start on the complementary main feed.
    } else {
        PanelSettings own; own.host=s.supportHost; own.port=s.supportPort; own.label=s.supportLabel; own.rotatorIni=s.supportRotatorIni;
        const bool duplicate=!own.host.isEmpty() && own.host.compare(s.host,Qt::CaseInsensitive)==0 && own.port==s.port;
        if(duplicate) own.host.clear(); // Never displace the main panel on its socket.
        support.start(own); // No analyzer connection or power polling for the support box.
        if(duplicate) support.connection="Main and support connections use the same endpoint";
        QSettings ini; const QPoint point=ini.value("supportPosition",QPoint(500,100)).toPoint();
        for(auto *screen:QGuiApplication::screens()) if(screen->availableGeometry().contains(QRect(point,QSize(100,45)))) { move(point); break; }
    }
    pinned(s.supportPinned); refresh();
}
void SupportWindow::stop() { support.stop(); refresh(); }
void SupportWindow::pinned(bool value) {
    const bool visible=isVisible(); main->settings.supportPinned=value; pin->setChecked(value); pin->setText(value ? "Pinned" : "Pin");
    setWindowFlag(Qt::WindowStaysOnTopHint,value); if(visible) show();
}
void SupportWindow::remember() {
    if(main->demo) return;
    QSettings ini; ini.setValue("supportPinned",main->settings.supportPinned); if(isVisible()) ini.setValue("supportPosition",pos());
}
bool SupportWindow::eventFilter(QObject *watched,QEvent *event) {
    if(watched==header && event->type()==QEvent::MouseButtonPress && static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
    return QWidget::eventFilter(watched,event);
}
void SupportWindow::closeEvent(QCloseEvent *event) { remember(); stop(); emit dismissed(); QWidget::closeEvent(event); }
void SupportWindow::refresh() {
    const auto &m=main->station; const auto &s=support.station;
    const bool mainFresh=main->demo || m.fresh(main->now()),supportFresh=support.demo || s.fresh(support.now());
    const bool routing=mainFresh && !(m.flags&16);
    const int mask=routing ? main->layout.supportMask(m,main->settings.supportAliases[m.band]) : -1;
    stationLine->setText(boxLabel(support)+(supportFresh ? " · "+bandName(s.band) : "")); stationLine->setToolTip(stationLine->text());
    connection->setText(support.demo ? "● Demo" : supportFresh ? "● Connected" : "○ Offline"); connection->setToolTip(support.connection);
    connection->setStyleSheet(supportFresh ? "color:#82d8b8;font-size:8pt;" : "color:#a6c2dd;font-size:8pt;");
    mainLine->setText("Main source: "+boxLabel(*main)+(mainFresh ? " · "+bandName(m.band)+" · RX "+combo(m.rxMask()) : " · unavailable"));
    mainTx->setVisible(mainFresh && m.ptt);
    const bool sameBand=mainFresh && supportFresh && m.band && m.band==s.band;
    QStringList notices;
    if(!mainFresh) notices<<"Main-box status unavailable";
    else if(m.flags&16) notices<<"Main box is in setup / restart";
    else if(mask<0) notices<<"Check the main antenna layout for this band";
    else if(!m.band) notices<<"No band selected on the main box";
    if(!supportFresh) notices<<(main->settings.supportHost.isEmpty() && !main->demo ? "Set the support box connection in Settings" : support.connection.contains("same endpoint") ? support.connection : "Support-box status unavailable");
    else if(s.flags&16) notices<<"Support box is in setup / restart";
    else if(mainFresh && s.band!=m.band) notices<<"Main and support boxes are on different bands";
    warning->setText(notices.join("\n")); warning->setVisible(!notices.isEmpty());
    feedCombo->setText(mask>=0 ? combo(mask) : "—");
    feedState->setText(!supportFresh ? "Available feed" : s.flags&1 ? "RX ANT selected" : sameBand ? "RX ANT off" : "Available feed");
    feedTitle->setToolTip("Configured main antennas minus the main box's RX combination. Main RX ANT on/off does not alter this feed.");
    for(int i=0;i<4;++i) {
        const bool selected=mask>=0 && (mask&(1<<i)); rows[i]->setVisible(selected); if(!selected) continue;
        const auto &a=main->layout.antennas[m.band][i]; const auto &b=m.bearings[i];
        names[i]->setText(QString("A%1 · %2").arg(i+1).arg(a.name.isEmpty() ? "Antenna" : a.name)); names[i]->setToolTip(names[i]->text()+(a.tower.isEmpty() ? "" : " · "+a.tower));
        QString heading="—",direction;
        if(main->demo || m.directionFresh(i,main->now())) {
            if(b.kind==1) { heading=QString::number(b.value)+QChar(0xb0); if(b.flags&8) direction="CW"; else if(b.flags&16) direction="CCW"; }
            else if(b.kind==2) heading=b.value<a.directionNames.size() ? a.directionNames[b.value]+" "+QString::number(a.directionAngles[b.value])+QChar(0xb0) : QString("Dir %1").arg(b.value+1);
        } else if(b.kind==1) heading="Unknown";
        if(b.kind==0 && a.fixed) heading=QString::number(a.fixedHeading)+QChar(0xb0);
        bearings[i]->setText(heading); motion[i]->setText(direction); bearings[i]->setStyleSheet(direction.isEmpty() ? "color:#a6c2dd;font-size:9pt;" : "color:#ffc64e;font-size:9pt;");
    }
    const int rx=s.rx-1;
    QString name=supportFresh && rx>=0 && rx<12 ? support.rxNames[rx] : QString();
    if(name.isEmpty() && supportFresh && rx>=0 && rx<12) name=support.layout.rxNames[rx];
    if(name.isEmpty()) name=!supportFresh ? "—" : s.rx ? QString("RX %1").arg(s.rx) : "None";
    rxName->setText(name);
    rxState->setText(!supportFresh ? "—" : s.flags&1 ? "ON" : "OFF");
    rxState->setStyleSheet(supportFresh && (s.flags&1) ? "background:#253e33;color:#9ce3bf;padding:4px;border-radius:4px;" : "color:#a6c2dd;padding:4px;");
}
