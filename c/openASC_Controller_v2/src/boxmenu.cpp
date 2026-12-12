// SPDX-License-Identifier: GPL-3.0-or-later
#include "boxmenu.h"
#include "../../../uC/remote_commands.h"
#include "../../../uC/ext_events.h"
#include "../../../uC/band_plan.h"
static QString bandName(int band) {
    const QStringList bands{"None","160m","80m","40m","30m","20m","17m","15m","12m","10m","60m","6m"};
    return bands.value(band,"None");
}
static QString ip(const QByteArray &v,int offset) { return QString("%1.%2.%3.%4").arg(BoxClient::byte(v,offset)).arg(BoxClient::byte(v,offset+1)).arg(BoxClient::byte(v,offset+2)).arg(BoxClient::byte(v,offset+3)); }
BoxMenu::BoxMenu(BoxClient *client,TCPClass *comm,QWidget *parent):QDialog(parent),box(client),transport(comm) {
    setWindowTitle(tr("openASC — Box menu")); setObjectName("boxMenu"); resize(700,500); setMinimumSize(680,500);
    auto *outer=new QVBoxLayout(this); outer->setContentsMargins(20,14,20,16); outer->setSpacing(12);
    auto *title=new QLabel(tr("Box menu")); title->setStyleSheet("font-size:22px;"); outer->addWidget(title);
    contextLabel=new QLabel; contextLabel->setStyleSheet("color:#aab9ca; font-weight:normal;"); outer->addWidget(contextLabel);
    auto *body=new QHBoxLayout; body->setSpacing(22); outer->addLayout(body,1);
    auto *nav=new QVBoxLayout; nav->setSpacing(7); body->addLayout(nav);
    auto *group=new QButtonGroup(this); group->setExclusive(true); pages=new QStackedWidget; body->addWidget(pages,1);
    const QStringList names{tr("Radio"),tr("Antennas"),tr("Amplifier"),tr("Display && meter"),tr("Network"),tr("Errors && information")};
    std::array<QVBoxLayout*,6> layouts{};
    for(int i=0;i<6;i++) {
        auto *button=new QPushButton(names[i]); button->setFixedSize(166,39); button->setCheckable(true); button->setChecked(!i);
        button->setStyleSheet("text-align:left; padding-left:12px;"); nav->addWidget(button); group->addButton(button,i);
        auto *page=new QWidget; layouts[i]=new QVBoxLayout(page); layouts[i]->setContentsMargins(0,0,0,0); layouts[i]->setSpacing(12); pages->addWidget(page);
    }
    nav->addStretch(); connect(group,&QButtonGroup::idClicked,this,[this](int page) { pages->setCurrentIndex(page); refresh(); });
    connect(pages,&QStackedWidget::currentChanged,this,[group](int page) { group->button(page)->setChecked(true); });
    auto edited=[this] { if(!loading) { dirty=true; notice->clear(); apply->setEnabled(!box->busy() && !outstanding); } };
    auto row=[&](int page,int item,const QString &name,QWidget *editor) {
        auto *line=new QHBoxLayout; auto *label=new QLabel(name); label->setMinimumWidth(163); line->addWidget(label); line->addWidget(editor); line->addStretch();
        editor->setObjectName(QString("boxSetting%1").arg(item)); editor->setMinimumHeight(30); editor->setEnabled(false); layouts[page]->addLayout(line); editors[item]=editor;
        if(auto *combo=qobject_cast<QComboBox*>(editor)) connect(combo,QOverload<int>::of(&QComboBox::activated),this,[edited](int) { edited(); });
        if(auto *spin=qobject_cast<QSpinBox*>(editor)) connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[edited](int) { edited(); });
        if(auto *check=qobject_cast<QCheckBox*>(editor)) connect(check,&QCheckBox::clicked,this,[edited](bool) { edited(); });
    };
    auto choices=[](const QStringList &items,int width=175) { auto *w=new QComboBox; w->addItems(items); w->setFixedWidth(width); return w; };
    auto number=[](int maximum,const QString &suffix) { auto *w=new QSpinBox; w->setRange(0,maximum); w->setSuffix(suffix); w->setFixedWidth(116); return w; };
    row(0,CTRL_BAND_MODE,tr("Band change"),choices({tr("Manual"),tr("Auto")}));
    row(0,CTRL_RADIO_PTT,tr("Radio PTT output"),choices({tr("Disabled"),tr("Enabled")},116));
    row(0,CTRL_RADIO_POWER,tr("Set power on band change"),new QCheckBox(tr("Enabled")));
    auto *watts=number(200,tr(" W")); watts->setSpecialValueText(tr("Unchanged")); row(0,CTRL_BAND_POWER,tr("Power for current band"),watts);
    row(0,CTRL_RX_PREAMP,tr("Preamp with RX ANT"),choices({tr("Disabled"),tr("IPO / Preamp off"),tr("AMP 1"),tr("AMP 2")}));
    auto *hint=new QLabel(tr("Restores the previous preamp when RX ANT is off.")); hint->setWordWrap(true); hint->setStyleSheet("color:#aab9ca; font-weight:normal;"); layouts[0]->addWidget(hint); layouts[0]->addStretch();
    layouts[1]->addWidget(new QLabel(tr("Available antennas")));
    auto *antGrid=new QGridLayout;
    for(int i=0;i<4;i++) { available[i]=new QCheckBox(QString("A%1").arg(i+1)); antGrid->addWidget(available[i],i/2,i%2); connect(available[i],&QCheckBox::clicked,this,[edited](bool) { edited(); }); }
    layouts[1]->addLayout(antGrid);
    subAntenna=new QComboBox; subAntenna->setMinimumHeight(30); layouts[1]->addWidget(subAntenna);
    subChoices=new QWidget; subGrid=new QGridLayout(subChoices); subGrid->setContentsMargins(0,0,0,0); layouts[1]->addWidget(subChoices);
    connect(subAntenna,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this] { rebuildSubmenu(); });
    auto *segments=new QHBoxLayout; segments->addWidget(new QLabel(tr("Band segment")));
    for(int i=0;i<2;i++) { auto *b=new QPushButton(i?tr("Next"):tr("Previous")); b->setMinimumSize(100,33); segments->addWidget(b); connect(b,&QPushButton::clicked,this,[this,i] { action(i?EXT_CTRL_SEGMENT_NEXT:EXT_CTRL_SEGMENT_PREVIOUS); }); }
    layouts[1]->addLayout(segments); layouts[1]->addStretch();
    ampState=new QLabel; ampState->setWordWrap(true); layouts[2]->addWidget(ampState);
    row(2,CTRL_AMP_PTT,tr("Amplifier PTT output"),choices({tr("Disabled"),tr("Enabled")},116));
    auto *ampActions=new QHBoxLayout;
    for(const auto &pair:QList<QPair<QString,int>>{{tr("Power on/off"),EXT_CTRL_AMPLIFIER_TOGGLE_ON_OFF},{tr("Operate / Standby"),EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY},{tr("Reset"),EXT_CTRL_AMPLIFIER_RESET}}) {
        auto *b=new QPushButton(pair.first); b->setMinimumHeight(35); ampActions->addWidget(b); ampButtons.append(b); connect(b,&QPushButton::clicked,this,[this,pair] { action(pair.second); });
    }
    layouts[2]->addLayout(ampActions); layouts[2]->addWidget(new QLabel(tr("Recall amplifier segment preset")));
    auto *presets=new QGridLayout;
    for(int i=0;i<6;i++) { auto *b=new QPushButton(QString::number(i+1)); b->setMinimumHeight(38); presets->addWidget(b,i/3,i%3); ampButtons.append(b); connect(b,&QPushButton::clicked,this,[this,i] { action(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1+i); }); }
    layouts[2]->addLayout(presets); layouts[2]->addStretch();
    row(3,CTRL_BACKLIGHT,tr("Box backlight"),number(100,tr(" %")));
    auto *meter=number(254,{}); meter->setSpecialValueText(tr("Auto")); row(3,CTRL_METER,tr("Power meter address"),meter);
    auto *meterHint=new QLabel(tr("Auto uses the pickup configured for the current band.\n\nPC power meter appearance and analyzer connection are under Settings.")); meterHint->setWordWrap(true); meterHint->setStyleSheet("color:#aab9ca; font-weight:normal;"); layouts[3]->addWidget(meterHint); layouts[3]->addStretch();
    networkState=new QLabel; networkState->setTextInteractionFlags(Qt::TextSelectableByMouse); layouts[4]->addWidget(networkState); layouts[4]->addStretch();
    errorState=new QLabel; errorState->setWordWrap(true); errorState->setTextInteractionFlags(Qt::TextSelectableByMouse); layouts[5]->addWidget(errorState,1);
    auto *clear=new QPushButton(tr("Clear latched errors")); clear->setMinimumHeight(35); layouts[5]->addWidget(clear);
    connect(clear,&QPushButton::clicked,this,[this] { box->write(CTRL_CLEAR_ERRORS,0,0); });
    notice=new QLabel; notice->setWordWrap(true); notice->setStyleSheet("color:#ffbc74; font-weight:normal;"); outer->addWidget(notice);
    auto *footer=new QHBoxLayout; reload=new QPushButton(tr("Reload")); auto *close=new QPushButton(tr("Close")); apply=new QPushButton(tr("Apply"));
    for(auto *b:{reload,close,apply}) b->setFixedSize(99,32);
    footer->addWidget(reload); footer->addStretch(); footer->addWidget(close); footer->addWidget(apply); outer->addLayout(footer);
    connect(close,&QPushButton::clicked,this,&QDialog::hide);
    connect(reload,&QPushButton::clicked,this,[this] { dirty=false; baseline.clear(); notice->clear(); refresh(); });
    connect(apply,&QPushButton::clicked,this,&BoxMenu::applyEdits);
    connect(box,&BoxClient::changed,this,&BoxMenu::updateState);
    connect(box,&BoxClient::valueReceived,this,&BoxMenu::updateValue);
    connect(box,&BoxClient::contextChanged,this,[this] { dirty=false; outstanding=0; baseline.clear(); for(auto *w:editors) w->setEnabled(false); if(isVisible()) { notice->setText(tr("Band or connection changed; settings reloaded.")); refresh(); } });
    connect(box,&BoxClient::problem,notice,&QLabel::setText);
    connect(box,&BoxClient::writeFinished,this,[this](int item,int result) {
        // Immediate actions have their own confirmation. They must not count
        // as an Apply reply or discard unrelated edits on another menu page.
        if(item==CTRL_SUB_POSITION || item==CTRL_CLEAR_ERRORS) {
            if(result!=CTRL_OK) outstanding=0; // Later queued writes were cancelled.
            else notice->setText(tr("Applied to box."));
            updateState(); return;
        }
        if(result!=CTRL_OK) outstanding=0; else if(outstanding) --outstanding;
        if(!outstanding) { dirty=false; baseline.clear(); if(result==CTRL_OK) notice->setText(tr("Applied to box.")); refresh(); }
    });
    connect(&refreshTimer,&QTimer::timeout,this,[this] { if(isVisible() && !dirty && !outstanding) refresh(); }); refreshTimer.start(2000);
    updateState();
}
void BoxMenu::openPage(int page) { pages->setCurrentIndex(qBound(0,page,5)); show(); raise(); activateWindow(); refresh(); }
void BoxMenu::refresh() {
    if(!isVisible() || box->busy()) { updateState(); return; }
    // Only the visible page needs periodic reads. Names and live state already
    // arrive independently; don't keep all hidden editors polling the box.
    switch(pages->currentIndex()) {
    case 0:
        for(int item:{CTRL_BAND_MODE,CTRL_RADIO_PTT,CTRL_RADIO_POWER,CTRL_RX_PREAMP}) box->read(item);
        if(box->band()) box->read(CTRL_BAND_POWER);
        break;
    case 1: if(box->band()) box->read(CTRL_ANT_DISABLED); break;
    case 2: box->read(CTRL_INFO); box->read(CTRL_AMP_PTT); break;
    case 3: box->read(CTRL_BACKLIGHT); box->read(CTRL_METER); break;
    case 4: box->read(CTRL_NETWORK); break;
    case 5: box->read(CTRL_INFO); break;
    }
    updateState();
}
void BoxMenu::updateValue(int item,int value) {
    if(dirty || outstanding || (!editors.contains(item) && item!=CTRL_ANT_DISABLED)) return;
    loading=true; baseline[item]=value;
    if(item==CTRL_ANT_DISABLED) for(int i=0;i<4;i++) available[i]->setChecked(!(value&(1<<i)));
    if(auto *widget=editors.value(item)) {
        if(auto *c=qobject_cast<QComboBox*>(widget)) c->setCurrentIndex(value);
        if(auto *s=qobject_cast<QSpinBox*>(widget)) s->setValue(value);
        if(auto *c=qobject_cast<QCheckBox*>(widget)) c->setChecked(value);
    }
    loading=false; updateState();
}
int BoxMenu::editorValue(int item) const {
    if(item==CTRL_ANT_DISABLED) { int value=0; for(int i=0;i<4;i++) if(!available[i]->isChecked()) value|=1<<i; return value; }
    auto *w=editors.value(item);
    if(auto *c=qobject_cast<QComboBox*>(w)) return c->currentIndex();
    if(auto *s=qobject_cast<QSpinBox*>(w)) return s->value();
    if(auto *c=qobject_cast<QCheckBox*>(w)) return c->isChecked();
    return -1;
}
void BoxMenu::applyEdits() {
    if(box->busy() || outstanding) return;
    QList<BoxClient::Edit> edits;
    for(auto i=baseline.cbegin();i!=baseline.cend();++i) {
        const int value=editorValue(i.key());
        if(value!=i.value()) edits.append({i.key(),i.value(),value});
    }
    if(!box->write(edits)) return;
    outstanding=edits.size();
    if(!outstanding) dirty=false;
    apply->setEnabled(false);
}
void BoxMenu::action(int task) { if(!box->busy()) transport->addTXMessage(REMOTE_COMMAND_BUTTON_EVENT,quint8(task)); }
void BoxMenu::rebuildSubmenu() {
    const int ant=subAntenna->currentData().toInt();
    const QString key=subAntenna->currentIndex()<0 ? QString() : QString::number(ant)+":"+box->antennas[ant].options.join('|');
    if(subChoices->property("choices").toString()==key) {
        const auto buttons=subChoices->findChildren<QPushButton*>();
        for(int i=0;i<buttons.size();i++) {
            buttons[i]->setChecked(BoxClient::byte(box->details,24+ant)==i);
            buttons[i]->setEnabled(box->receiving() && !box->busy() && !box->antennas[ant].options.value(i).isEmpty());
        }
        return;
    }
    subChoices->setProperty("choices",key);
    while(auto *child=subGrid->takeAt(0)) { delete child->widget(); delete child; }
    if(subAntenna->currentIndex()<0) return;
    const auto &a=box->antennas[ant];
    for(int i=0;i<a.count;i++) {
        auto *b=new QPushButton(a.options.value(i,QString::number(i+1))); b->setMinimumSize(75,35); b->setCheckable(true);
        b->setChecked(BoxClient::byte(box->details,24+ant)==i); b->setEnabled(box->receiving() && !box->busy() && !a.options.value(i).isEmpty());
        subGrid->addWidget(b,i/4,i%4);
        connect(b,&QPushButton::clicked,this,[this,ant,i,b] {
            const int previous=BoxClient::byte(box->details,24+ant); b->setChecked(previous==i);
            box->write(CTRL_SUB_POSITION,previous,i,ant);
        });
    }
}
void BoxMenu::updateState() {
    const bool ready=box->ready(),busy=box->busy();
    contextLabel->setText(ready ? tr("Box %1 · %2 · %3").arg(box->address()).arg(bandName(box->band()),box->receiving()?tr("Receiving"):tr("Transmitting")) : box->statusText());
    apply->setEnabled(dirty && !busy && !outstanding); reload->setEnabled(!busy && !outstanding);
    for(auto i=editors.begin();i!=editors.end();++i) i.value()->setEnabled(!busy && !outstanding && baseline.contains(i.key()) &&
        ((i.key()!=CTRL_BAND_POWER && i.key()!=CTRL_ANT_DISABLED) || box->band()) &&
        (i.key()!=CTRL_RX_PREAMP || (BoxClient::byte(box->information,2)&2)));
    auto *power=qobject_cast<QSpinBox*>(editors.value(CTRL_BAND_POWER));
    { const QSignalBlocker blocker(power); power->setMaximum(BoxClient::byte(box->information,1)==6 ? 200 : 110); }
    QStringList items; QList<int> indices;
    for(int i=0;i<4;i++) {
        const auto &a=box->antennas[i]; available[i]->setText(QString("A%1  %2").arg(i+1).arg(a.name));
        available[i]->setEnabled(!busy && !outstanding && box->band() && baseline.contains(CTRL_ANT_DISABLED) && a.known && (a.flags&1));
        if(a.count) { items.append(QString("A%1 · %2").arg(i+1).arg(a.name)); indices.append(i); }
    }
    QStringList old; for(int i=0;i<subAntenna->count();i++) old.append(subAntenna->itemText(i));
    if(items!=old) { const QSignalBlocker blocker(subAntenna); int previous=subAntenna->currentData().toInt(); subAntenna->clear(); for(int i=0;i<items.size();i++) subAntenna->addItem(items[i],indices[i]); subAntenna->setCurrentIndex(qMax(0,subAntenna->findData(previous))); }
    subAntenna->setEnabled(!busy && !items.isEmpty()); rebuildSubmenu();
    ampState->setText(box->ampText()+tr("\nBand: %1 · S%2\nAntenna combination: %3").arg(bandName(BoxClient::byte(box->details,13))).arg(BoxClient::byte(box->details,14)+1).arg(BoxClient::byte(box->details,16)?QString::number(BoxClient::byte(box->details,15)):tr("N/A")));
    for(int i=0;i<ampButtons.size();i++) ampButtons[i]->setEnabled(!busy && box->receiving() && BoxClient::byte(box->information,3) &&
        (i>=3 || (BoxClient::byte(box->information,4)&(1<<(i==2?3:i)))) &&
        (i==0 || (BoxClient::byte(box->details,11)&1)) && (i<3 || (box->band()>0 && box->band()<=BAND_LEGACY_COUNT && i-3<BoxClient::byte(box->information,5))));
    networkState->setText(box->network.size()==16 ? tr("IP address: %1\n\nGateway: %2\n\nSubnet mask: %3\n\nTCP ports: %4 and %5").arg(ip(box->network,0),ip(box->network,4),ip(box->network,8)).arg(BoxClient::word(box->network,12)).arg(BoxClient::word(box->network,14)) : tr("Reading network settings…"));
    const QStringList errors{tr("Bus resend"),tr("No bus sync"),tr("Bus TX queue full"),tr("Bus receive full"),tr("Internal comm resend"),tr("Antenna driver timeout"),tr("Band driver timeout"),tr("High VSWR"),tr("Band in use"),tr("Internal comm TX full"),tr("Internal comm RX full"),tr("Event queue full"),tr("High reflected power"),tr("Amplifier error"),tr("Rotator error"),tr("Settings storage")};
    QStringList active;
    for(int i=0;i<16;i++) if(BoxClient::word(box->details,17)&(1<<i)) {
        QString text=errors[i]; if(i==8) text+=tr(" (%1), box %2").arg(bandName(BoxClient::byte(box->details,19))).arg(BoxClient::byte(box->details,20));
        if(i==0 && BoxClient::byte(box->details,28)) text+=tr(" — address %1, command 0x%2, attempts %3").arg(BoxClient::byte(box->details,29)).arg(BoxClient::byte(box->details,30),2,16,QChar('0')).arg(BoxClient::byte(box->details,31));
        active.append(text);
    }
    errorState->setText(tr("Firmware: %1\nBus address: %2\n\n%3").arg(QString::fromLatin1(box->information.mid(7))).arg(box->address()).arg(active.isEmpty()?tr("No errors"):active.join('\n')));
}
