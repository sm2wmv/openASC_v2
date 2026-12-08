// SPDX-License-Identifier: GPL-3.0-or-later
#include "windowcontrols.h"
#include <QtWidgets>
namespace {
QPoint globalPoint(QMouseEvent *e) {
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
    return e->globalPosition().toPoint();
#else
    return e->globalPos();
#endif
}
}
WindowControls::WindowControls(QWidget *widget,QAction *quitAction,bool isMain):QObject(widget),window(widget),quit(quitAction),mainWindow(isMain) {
    window->setWindowFlag(Qt::FramelessWindowHint,true);
    qApp->installEventFilter(this);
}
QToolButton *WindowControls::closeButton(QWidget *window) {
    auto *b=new QToolButton(window); b->setObjectName("closeWindowButton"); b->setText(QString::fromUtf8("×"));
    b->setAccessibleName(tr("Close window")); b->setToolTip(tr("Close this window"));
    b->setFixedSize(32,32); b->setProperty("windowDragBlocked",true); b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet("QToolButton{color:#c5deef;background:transparent;border:0;border-radius:4px;font-size:18pt;font-weight:400;}"
        "QToolButton:hover{background:#68414d;color:#ffffff;}QToolButton:pressed{background:#884a58;color:#ffffff;}");
    connect(b,&QToolButton::clicked,window,&QWidget::close); return b;
}
bool WindowControls::ownsInput(QWidget *widget) const {
    for(auto *w=widget;w && w!=window;w=w->parentWidget()) {
        if(w->property("windowDragBlocked").toBool() || qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSpinBox*>(w) ||
           qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractSlider*>(w) || qobject_cast<QAbstractScrollArea*>(w) ||
           qobject_cast<QMenuBar*>(w) || qobject_cast<QTabBar*>(w) || qobject_cast<QSizeGrip*>(w)) return true;
    }
    return false;
}
void WindowControls::cancel() {
    if(button) button->setDown(false);
    button.clear(); pressedWidget.clear(); candidate=dragging=deferred=false;
    if(QWidget::mouseGrabber()==window) window->releaseMouse();
}
void WindowControls::menu(const QPoint &global) {
    cancel(); emit menuOpening();
    auto *m=new QMenu(window); m->setObjectName("windowContextMenu");
    if(!mainWindow) { m->addAction(tr("Close window"),window,&QWidget::close); m->addSeparator(); }
    m->addAction(quit);
    connect(m,&QMenu::aboutToHide,m,&QObject::deleteLater); m->popup(global);
}
bool WindowControls::eventFilter(QObject *watched,QEvent *event) {
    auto *widget=qobject_cast<QWidget*>(watched);
    if(replaying || !widget || widget->window()!=window) return false;
    if(widget==window && (event->type()==QEvent::Hide || event->type()==QEvent::WindowDeactivate || event->type()==QEvent::UngrabMouse)) {
        cancel(); return false;
    }
    if(event->type()==QEvent::ContextMenu) {
        // Keep text editing/copy menus and the main menu's own interaction.
        if(ownsInput(widget) && !widget->property("windowDragBlocked").toBool()) return false;
        auto *e=static_cast<QContextMenuEvent*>(event);
        menu(e->reason()==QContextMenuEvent::Keyboard ? window->mapToGlobal(window->rect().center()) : e->globalPos()); return true;
    }
    if(event->type()==QEvent::MouseButtonPress) {
        auto *e=static_cast<QMouseEvent*>(event);
        if(e->button()!=Qt::LeftButton || ownsInput(widget) || QApplication::activePopupWidget() ||
           (QApplication::activeModalWidget() && QApplication::activeModalWidget()!=window)) return false;
        // A propagated press from a label belongs to the same gesture.
        if(candidate) return deferred;
        suppressRelease=false; candidate=true; press=globalPoint(e); origin=window->pos(); pressedWidget=widget;
        button=qobject_cast<QAbstractButton*>(widget); deferred=!button;
        // Map actions happen on press, so defer surfaces until a tap is confirmed.
        // Ordinary buttons retain feedback and only click on release.
        return deferred;
    }
    if(event->type()==QEvent::MouseMove && candidate) {
        auto *e=static_cast<QMouseEvent*>(event);
        if(!(e->buttons()&Qt::LeftButton)) { cancel(); return false; }
        const auto delta=globalPoint(e)-press;
        if(!dragging) {
            if(delta.manhattanLength()<QApplication::startDragDistance()) return deferred;
            if(button) button->setDown(false);
            dragging=true;
            if(QGuiApplication::platformName().startsWith("wayland") && window->windowHandle() && window->windowHandle()->startSystemMove()) {
                candidate=dragging=false; suppressRelease=true; button.clear(); pressedWidget.clear(); return true;
            }
            window->grabMouse(Qt::ClosedHandCursor);
        }
        window->move(origin+delta); return true;
    }
    if(event->type()==QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton) {
        if(dragging || suppressRelease) { suppressRelease=false; cancel(); return true; }
        if(candidate && deferred && pressedWidget) {
            auto target=pressedWidget; const auto global=press;
            cancel(); replaying=true;
            QMouseEvent down(QEvent::MouseButtonPress,target->mapFromGlobal(global),window->mapFromGlobal(global),global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(target,&down);
            if(target) {
                QMouseEvent up(QEvent::MouseButtonRelease,target->mapFromGlobal(global),window->mapFromGlobal(global),global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(target,&up);
            }
            replaying=false; return true;
        }
        candidate=false; button.clear(); pressedWidget.clear(); deferred=false;
    }
    return false;
}
