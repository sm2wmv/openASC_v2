// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QAbstractTableModel>
#include <QDateTime>
#include <QDialog>
#include <array>
#include <deque>

class SerialBridge;
class QCheckBox;
class QLabel;
class QTableView;
class QShowEvent;
class QHideEvent;

// Diagnostic storage only; never buffers data for serial transmission.
class TrafficLog : public QAbstractTableModel {
    Q_OBJECT
public:
    static constexpr int MaxRows=1000, BytesPerRow=128;
    explicit TrafficLog(QObject *parent=nullptr):QAbstractTableModel(parent) {}
    int rowCount(const QModelIndex &parent={}) const override;
    int columnCount(const QModelIndex &parent={}) const override;
    QVariant data(const QModelIndex &index,int role=Qt::DisplayRole) const override;
    QVariant headerData(int section,Qt::Orientation orientation,int role=Qt::DisplayRole) const override;
    void appendTraffic(int from,const QByteArray &bytes);
    void appendStatus(const QString &text);
    void clear();
    quint64 byteCount(int from) const { return from>=0 && from<2 ? totals[from] : 0; }
    QDateTime lastSeen(int from) const { return from>=0 && from<2 ? last[from] : QDateTime{}; }
    quint64 discardedRows() const { return discarded; }
    QString exportText() const;
    static QString ascii(const QByteArray &bytes);
signals:
    void activityChanged();
private:
    struct Row { QDateTime when; int from; QByteArray bytes; QString note; };
    void makeRoom(int count);
    static QString direction(int from);
    std::deque<Row> rows;
    std::array<quint64,2> totals{};
    std::array<QDateTime,2> last;
    quint64 discarded=0;
};

class TrafficWindow : public QDialog {
    Q_OBJECT
public:
    explicit TrafficWindow(SerialBridge *bridge,QWidget *parent=nullptr);
    ~TrafficWindow() override;
protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
private:
    void updateCapture();
    void updateCounters();
    void saveLog();
    SerialBridge *bridge;
    TrafficLog *log;
    QCheckBox *capture,*follow;
    QLabel *counters,*connection;
    QTableView *table;
};
