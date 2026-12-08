// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QPointer>
#include <QPoint>
#include <QWidget>
#include <QTimer>
class QAction;
class QAbstractButton;
// One controller per top-level window. Menus and separate dialogs are excluded.
class WindowControls : public QObject {
    Q_OBJECT
public:
    WindowControls(QWidget *window,QAction *quit,bool mainWindow=false,bool frameVisible=true);
    void setFrameVisible(bool visible);
signals:
    void menuOpening();
    void frameChanged(bool visible);
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    QWidget *window;
    QAction *quit;
    bool mainWindow;
    QPointer<QWidget> pressedWidget;
    QPointer<QAbstractButton> button;
    QPoint press,origin;
    QTimer holdTimer;
    bool candidate=false,armed=false,dragging=false,deferred=false,replaying=false,suppressRelease=false;
    void cancel();
    void menu(const QPoint &global);
    bool ownsInput(QWidget *widget) const;
};
