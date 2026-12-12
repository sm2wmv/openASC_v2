// SPDX-License-Identifier: GPL-3.0-or-later
#include "supportwindow.h"
#include "panelgestures.h"
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QWindow>
#include <QSettings>
#include <QScreen>
#include <QGuiApplication>
#include <QCloseEvent>
#include <QMenu>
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
    setWindowFlags(Qt::Window|Qt::FramelessWindowHint); setWindowTitle("openASC Support Operator"); setFixedWidth(350);
    setStyleSheet("QWidget{background:#171f24;color:#e3effb;font:10pt 'Segoe UI';}"
        "QToolButton{border:0;padding:4px;color:#b8d3e9;background:transparent;}QToolButton:hover{background:#2b3842;border-radius:4px;}"
        "QMenu{background:#232e35;border:1px solid #46535e;}QMenu::item{padding:7px 20px;}QMenu::item:selected{background:#3a515f;}"
        "QLabel#muted{color:#a6c2dd;font-size:9pt;}QLabel#feedCombo{font-size:15pt;font-weight:600;}");
    auto *outer=new QVBoxLayout(this); outer->setContentsMargins(0,0,0,0); outer->setSpacing(0);
    auto *body=new QWidget(this); auto *content=new QVBoxLayout(body); content->setContentsMargins(12,10,12,12); content->setSpacing(6);
    auto *stationRow=new QHBoxLayout;
    stationLine=textLabel("Support box",body,"supportStation"); stationLine->setStyleSheet("font-weight:600;"); stationLine->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); stationRow->addWidget(stationLine,1);
    connection=textLabel("Offline",body); connection->setStyleSheet("color:#a6c2dd;font-size:8pt;"); stationRow->addWidget(connection); content->addLayout(stationRow);
    mainTx=textLabel("TX",body,"mainTxIndicator"); mainTx->setAccessibleName("Main station transmitting");
    mainTx->setToolTip("Main station transmitting; the receive feed is shown below");
    mainTx->setStyleSheet("background:#6d352e;color:#ffdbd3;padding:2px 7px;border-radius:3px;font-size:8pt;font-weight:600;");
    QSizePolicy txPolicy(QSizePolicy::Fixed,QSizePolicy::Fixed); txPolicy.setRetainSizeWhenHidden(true); mainTx->setSizePolicy(txPolicy);
    stationRow->insertWidget(1,mainTx);
    warning=textLabel("",body,"supportWarning"); warning->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    warning->setStyleSheet("background:#30291c;color:#ffc64e;padding:6px;border-radius:3px;font-size:9pt;");
    warning->ensurePolished(); warning->setFixedHeight(warning->fontMetrics().height()+12); content->addWidget(warning);
    feedCombo=textLabel("—",body,"feedCombo"); feedCombo->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); content->addWidget(feedCombo);
    feedCombo->setToolTip("Main-antenna feed: configured main antennas minus the main box's RX combination. Main RX ANT on/off does not alter this feed.");
    auto *feedRows=new QVBoxLayout; feedRows->setSpacing(3); content->addLayout(feedRows);
    for(int i=0;i<4;++i) {
        rows[i]=new QWidget(body); auto *line=new QHBoxLayout(rows[i]); line->setContentsMargins(0,0,0,0); line->setSpacing(5);
        rows[i]->setFixedHeight(qMax(20,QFontMetrics(QFont("Segoe UI",9)).height()+2));
        QSizePolicy rowPolicy(QSizePolicy::Preferred,QSizePolicy::Fixed); rowPolicy.setRetainSizeWhenHidden(true); rows[i]->setSizePolicy(rowPolicy);
        names[i]=textLabel("",rows[i],QString("supportAntenna%1").arg(i+1)); names[i]->setStyleSheet("color:#a6c2dd;font-size:9pt;"); names[i]->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); line->addWidget(names[i],1);
        bearings[i]=textLabel("",rows[i],QString("supportBearing%1").arg(i+1)); bearings[i]->setAlignment(Qt::AlignRight); bearings[i]->setFixedWidth(85); line->addWidget(bearings[i]);
        motion[i]=textLabel("",rows[i]); motion[i]->setFixedWidth(30); motion[i]->setAlignment(Qt::AlignRight); motion[i]->setStyleSheet("color:#ffc64e;font-size:9pt;"); line->addWidget(motion[i]); feedRows->addWidget(rows[i]);
    }
    auto *rule=new QWidget(body); rule->setFixedHeight(1); rule->setStyleSheet("background:#34424b;"); content->addWidget(rule);
    auto *rxRow=new QHBoxLayout; auto *badge=textLabel("RX ANT",body); badge->setStyleSheet("color:#a6c2dd;font-size:9pt;"); rxRow->addWidget(badge);
    rxName=textLabel("—",body,"supportRxName"); rxName->setStyleSheet("font-weight:600;"); rxName->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); rxRow->addWidget(rxName,1);
    rxState=textLabel("—",body,"supportRxState"); rxState->setFixedWidth(40); rxState->setAlignment(Qt::AlignRight); rxRow->addWidget(rxState); content->addLayout(rxRow);
    outer->addWidget(body);
    auto *gestures=new PanelGestures(this);
    connect(gestures,&PanelGestures::menuRequested,this,&SupportWindow::panelMenu);
    connect(gestures,&PanelGestures::moved,this,&SupportWindow::remember);
    connect(main,&PanelClient::changed,this,&SupportWindow::refresh); connect(&support,&PanelClient::changed,this,&SupportWindow::refresh);
    pinned(main->settings.supportPinned); refresh(); ensurePolished(); setFixedHeight(sizeHint().height());
}
void SupportWindow::panelMenu(const QPoint &position) {
    QMenu menu(this); auto *settings=menu.addAction("Connection and display settings…");
    auto *pin=menu.addAction("Keep on top"); pin->setCheckable(true); pin->setChecked(main->settings.supportPinned);
    menu.addSeparator(); auto *quit=menu.addAction("Close support panel"); const auto *selected=menu.exec(position);
    if(selected==settings) emit settingsRequested();
    else if(selected==pin) { pinned(pin->isChecked()); remember(); }
    else if(selected==quit) close();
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
    const bool visible=isVisible(); main->settings.supportPinned=value;
    setWindowFlag(Qt::WindowStaysOnTopHint,value); if(visible) show();
}
void SupportWindow::remember() {
    if(main->demo) return;
    QSettings ini; ini.setValue("supportPinned",main->settings.supportPinned); if(isVisible()) ini.setValue("supportPosition",pos());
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
    mainTx->setVisible(mainFresh && m.ptt);
    QStringList notices;
    if(!mainFresh) notices<<"Main-box status unavailable";
    else if(m.flags&16) notices<<"Main box is in setup / restart";
    else if(mask<0) notices<<"Check the main antenna layout for this band";
    else if(!m.band) notices<<"No band selected on the main box";
    if(!supportFresh) notices<<(main->settings.supportHost.isEmpty() && !main->demo ? "Set the support box connection in Settings" : support.connection.contains("same endpoint") ? support.connection : "Support-box status unavailable");
    else if(s.flags&16) notices<<"Support box is in setup / restart";
    else if(mainFresh && s.band!=m.band) notices<<"Main and support boxes are on different bands";
    warning->setToolTip(notices.join("\n")); warning->setText(warning->fontMetrics().elidedText(notices.join(" · "),Qt::ElideRight,width()-36));
    warning->setStyleSheet(QString("background:%1;color:#ffc64e;padding:6px;border-radius:3px;font-size:9pt;").arg(notices.isEmpty() ? "#1c272e" : "#30291c"));
    feedCombo->setText(mask>=0 ? combo(mask) : "—");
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
