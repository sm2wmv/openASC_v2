// SPDX-License-Identifier: GPL-3.0-or-later
#include "traffic.h"
#include "bridge.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHeaderView>
#include <QHideEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QShowEvent>
#include <QTableView>
#include <QVBoxLayout>
#include <algorithm>

int TrafficLog::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(rows.size()); }
int TrafficLog::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : 4; }
QString TrafficLog::direction(int from) {
    return from==0 ? "openASC -> Radio/Router" : from==1 ? "Radio/Router -> openASC" : "Bridge";
}
QString TrafficLog::ascii(const QByteArray &bytes) {
    QString text; text.reserve(bytes.size()*4);
    for(unsigned char byte:bytes) {
        if(byte=='\r') text+="\\r";
        else if(byte=='\n') text+="\\n";
        else if(byte=='\t') text+="\\t";
        else if(byte=='\\') text+="\\\\";
        else if(byte>=32 && byte<=126) text+=QChar(byte);
        else text+="\\x"+QString::number(byte,16).rightJustified(2,'0').toUpper();
    }
    return text;
}
QVariant TrafficLog::data(const QModelIndex &index,int role) const {
    if(!index.isValid() || index.row()<0 || index.row()>=rowCount() || index.column()<0 || index.column()>=4) return {};
    const auto &row=rows[size_t(index.row())];
    if(role==Qt::ToolTipRole) {
        const auto text=row.when.toString(Qt::ISODateWithMs)+"  "+direction(row.from)+"\n"+
            (row.from<0 ? row.note : ascii(row.bytes)+"\nHEX: "+QString::fromLatin1(row.bytes.toHex(' ').toUpper()));
        return "<pre>"+text.toHtmlEscaped()+"</pre>";
    }
    if(role==Qt::ForegroundRole && index.column()==1)
        return QColor(row.from==0 ? "#7dd3fc" : row.from==1 ? "#fbbf24" : "#d8dee8");
    if(role!=Qt::DisplayRole) return {};
    switch(index.column()) {
    case 0: return row.when.toString("HH:mm:ss.zzz");
    case 1: return direction(row.from);
    case 2: return row.from<0 ? row.note : ascii(row.bytes);
    case 3: return QString::fromLatin1(row.bytes.toHex(' ').toUpper());
    default: return {};
    }
}
QVariant TrafficLog::headerData(int section,Qt::Orientation orientation,int role) const {
    if(orientation!=Qt::Horizontal || role!=Qt::DisplayRole || section<0 || section>=4) return {};
    static const char *headers[]={"Time","Direction","CAT text / event","Hex bytes"};
    return QString::fromLatin1(headers[section]);
}
void TrafficLog::makeRoom(int count) {
    const int remove=std::max(0,rowCount()+count-MaxRows);
    if(!remove) return;
    beginRemoveRows({},0,remove-1);
    for(int i=0;i<remove;++i) rows.pop_front();
    discarded+=remove; endRemoveRows();
}
void TrafficLog::appendTraffic(int from,const QByteArray &bytes) {
    if(from<0 || from>1 || bytes.isEmpty()) return;
    const auto now=QDateTime::currentDateTime(); totals[from]+=bytes.size(); last[from]=now;
    const qsizetype chunks=(bytes.size()+BytesPerRow-1)/BytesPerRow;
    const int count=int(std::min<qsizetype>(chunks,MaxRows));
    const qsizetype skip=chunks-count; discarded+=skip;
    makeRoom(count); beginInsertRows({},rowCount(),rowCount()+count-1);
    for(qsizetype i=skip;i<chunks;++i) rows.push_back({now,from,bytes.mid(i*BytesPerRow,BytesPerRow),{}});
    endInsertRows(); emit activityChanged();
}
void TrafficLog::appendStatus(const QString &text) {
    makeRoom(1); beginInsertRows({},rowCount(),rowCount());
    rows.push_back({QDateTime::currentDateTime(),-1,{},text.left(1024)});
    endInsertRows(); emit activityChanged();
}
void TrafficLog::clear() {
    beginResetModel(); rows.clear(); totals={}; last={}; discarded=0; endResetModel(); emit activityChanged();
}
QString TrafficLog::exportText() const {
    QString text=QString("openASC CAT Bridge traffic\nReceived from openASC: %1 bytes; from radio/Router: %2 bytes\nOld rows discarded: %3\n"
        "Serial read chunks may split commands. Received bytes do not prove radio acceptance.\n\n").arg(totals[0]).arg(totals[1]).arg(discarded);
    for(const auto &row:rows) {
        text+=row.when.toString(Qt::ISODateWithMs)+"  "+direction(row.from)+"  ";
        text+=row.from<0 ? row.note : ascii(row.bytes);
        if(row.from>=0) text+="\n    HEX: "+QString::fromLatin1(row.bytes.toHex(' ').toUpper());
        text+='\n';
    }
    return text;
}
TrafficWindow::TrafficWindow(SerialBridge *engine,QWidget *parent):QDialog(parent),bridge(engine),log(new TrafficLog(this)) {
    setWindowTitle("openASC CAT Bridge — CAT traffic"); setObjectName("catTrafficWindow"); resize(1080,540); setMinimumSize(720,360);
    auto *layout=new QVBoxLayout(this);
    connection=new QLabel(bridge->status(),this); connection->setWordWrap(true); layout->addWidget(connection);
    auto *help=new QLabel("Received bytes from each side. Radio data arrives through microHAM Router. Serial reads can split CAT commands across rows. Capturing does not send commands or pause forwarding.",this);
    help->setWordWrap(true); layout->addWidget(help);
    auto *options=new QHBoxLayout;
    capture=new QCheckBox("Capture traffic",this); capture->setObjectName("captureTraffic"); capture->setChecked(true);
    auto *hex=new QCheckBox("Show hex bytes",this); hex->setObjectName("showHex");
    follow=new QCheckBox("Follow latest",this); follow->setObjectName("followTraffic"); follow->setChecked(true);
    options->addWidget(capture); options->addWidget(hex); options->addWidget(follow); options->addStretch(); layout->addLayout(options);
    counters=new QLabel(this); counters->setObjectName("trafficCounters"); counters->setWordWrap(true); layout->addWidget(counters);
    table=new QTableView(this); table->setObjectName("trafficTable"); table->setModel(log);
    table->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont)); table->setWordWrap(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows); table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true); table->verticalHeader()->hide(); table->verticalHeader()->setDefaultSectionSize(24);
    table->setStyleSheet("QTableView { background:#151c24; alternate-background-color:#202a35; color:#f1f5f9; gridline-color:#3a4654; selection-background-color:#335e86; selection-color:white; } QHeaderView::section { background:#303c4b; color:#f1f5f9; padding:5px; }");
    table->horizontalHeader()->setStretchLastSection(false);
    table->setColumnWidth(0,115); table->setColumnWidth(1,220); table->setColumnWidth(3,410);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch); table->setColumnHidden(3,true); layout->addWidget(table,1);
    auto *buttons=new QHBoxLayout;
    auto *clear=new QPushButton("Clear",this),*copy=new QPushButton("Copy log",this),*save=new QPushButton("Save log…",this),*close=new QPushButton("Close",this);
    clear->setObjectName("clearTraffic"); copy->setObjectName("copyTraffic"); save->setObjectName("saveTraffic");
    buttons->addWidget(clear); buttons->addWidget(copy); buttons->addWidget(save); buttons->addStretch(); buttons->addWidget(close); layout->addLayout(buttons);
    connect(capture,&QCheckBox::toggled,this,&TrafficWindow::updateCapture);
    connect(hex,&QCheckBox::toggled,this,[this](bool show) { table->setColumnHidden(3,!show); });
    connect(clear,&QPushButton::clicked,log,&TrafficLog::clear);
    connect(copy,&QPushButton::clicked,this,[this] { QApplication::clipboard()->setText(log->exportText()); });
    connect(save,&QPushButton::clicked,this,&TrafficWindow::saveLog);
    connect(close,&QPushButton::clicked,this,&QDialog::close);
    connect(bridge,&SerialBridge::trafficReceived,this,[this](int from,const QByteArray &bytes) {
        if(isVisible() && capture->isChecked()) log->appendTraffic(from,bytes);
    });
    connect(bridge,&SerialBridge::statusChanged,this,[this](const QString &text) {
        connection->setText(text);
        if(isVisible() && capture->isChecked()) log->appendStatus(text);
    });
    connect(log,&TrafficLog::activityChanged,this,[this] { updateCounters(); if(follow->isChecked()) table->scrollToBottom(); });
    updateCounters();
}
TrafficWindow::~TrafficWindow() { bridge->setTrafficCaptureEnabled(false); }
void TrafficWindow::showEvent(QShowEvent *event) { QDialog::showEvent(event); updateCapture(); }
void TrafficWindow::hideEvent(QHideEvent *event) { QDialog::hideEvent(event); updateCapture(); }
void TrafficWindow::updateCapture() {
    const bool enabled=isVisible() && capture->isChecked();
    if(enabled!=bridge->trafficCaptureEnabled()) {
        bridge->setTrafficCaptureEnabled(enabled);
        log->appendStatus(enabled ? "Capture started — "+bridge->status() : "Capture stopped; bridge forwarding is unchanged");
    }
}
void TrafficWindow::updateCounters() {
    auto last=[this](int from) { return log->lastSeen(from).isValid() ? log->lastSeen(from).toString("HH:mm:ss.zzz") : "never"; };
    counters->setText(QString("Captured from openASC: %1 bytes (last: %2)    |    From radio/Router: %3 bytes (last: %4)\nKeeps the latest %5 rows; older rows discarded: %6")
        .arg(log->byteCount(0)).arg(last(0)).arg(log->byteCount(1)).arg(last(1)).arg(TrafficLog::MaxRows).arg(log->discardedRows()));
}
void TrafficWindow::saveLog() {
    const auto path=QFileDialog::getSaveFileName(this,"Save CAT traffic","openASC-cat-traffic.txt","Text files (*.txt);;All files (*)");
    if(path.isEmpty()) return;
    QSaveFile file(path); const auto bytes=log->exportText().toUtf8();
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        QMessageBox::warning(this,"Save CAT traffic","Could not save the log: "+file.errorString());
}
