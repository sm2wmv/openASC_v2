// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QPointer>
#include <QPoint>
#include <QWidget>
class QAction;
class QAbstractButton;
class QToolButton;
// One controller per top-level window. Menus and separate dialogs are excluded.
class WindowControls : public QObject {
    Q_OBJECT
public:
    WindowControls(QWidget *window,QAction *quit,bool mainWindow=false);
    static QToolButton *closeButton(QWidget *window);
signals:
    void menuOpening();
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    QWidget *window;
    QAction *quit;
    bool mainWindow;
    QPointer<QWidget> pressedWidget;
    QPointer<QAbstractButton> button;
    QPoint press,origin;
    bool candidate=false,dragging=false,deferred=false,replaying=false,suppressRelease=false;
    void cancel();
    void menu(const QPoint &global);
    bool ownsInput(QWidget *widget) const;
};
