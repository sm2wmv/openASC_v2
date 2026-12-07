// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QPointer>
#include <QPoint>
#include <QWidget>
#include <QAbstractButton>
// Applies only to this panel and its content, never its menus or dialogs.
class PanelGestures : public QObject {
    Q_OBJECT
public:
    explicit PanelGestures(QWidget *panel);
signals:
    void menuRequested(const QPoint &globalPosition);
    void moved();
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    QWidget *panel;
    QPointer<QAbstractButton> button;
    QPoint press,origin;
    bool candidate=false,dragging=false,suppressRelease=false;
    void cancel();
};
