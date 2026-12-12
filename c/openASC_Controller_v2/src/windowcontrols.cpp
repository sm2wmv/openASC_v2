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
WindowControls::WindowControls(QWidget *widget,QAction *quitAction,bool isMain,bool frameVisible):QObject(widget),window(widget),quit(quitAction),mainWindow(isMain) {
    holdTimer.setSingleShot(true); holdTimer.setInterval(2000); holdTimer.setTimerType(Qt::PreciseTimer);
    connect(&holdTimer,&QTimer::timeout,this,[this] {
        if(!candidate || !pressedWidget || !window->isVisible() || QApplication::activePopupWidget()) return;
        for(auto *w=pressedWidget.data();w;w=w->parentWidget()) {
            if(w->property("windowNoMove").toBool()) { suppressRelease=true; cancel(); return; }
            if(w==window) break;
        }
        armed=true;
        if(button) button->setDown(false);
        // Do not grab a stationary touch: Windows may still generate a context menu.
    });
    setFrameVisible(frameVisible);
    qApp->installEventFilter(this);
}
void WindowControls::setFrameVisible(bool visible) {
    // Keep the content in place; the native title bar extends outside this rect.
    const bool shown=window->isVisible(); const auto geometry=window->geometry();
    const auto state=window->windowState();
    const bool changed=window->windowFlags().testFlag(Qt::FramelessWindowHint)==visible;
    if(changed) { cancel(); window->setWindowFlag(Qt::FramelessWindowHint,!visible); }
    if(changed) {
        window->setGeometry(geometry);
        if(shown) { window->setWindowState(state); window->show(); window->setGeometry(geometry); }
    }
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
    holdTimer.stop();
    if(button) button->setDown(false);
    button.clear(); pressedWidget.clear(); candidate=armed=dragging=deferred=false;
    if(QWidget::mouseGrabber()==window) window->releaseMouse();
}
void WindowControls::menu(const QPoint &global) {
    cancel(); emit menuOpening();
    auto *m=new QMenu(window); m->setObjectName("windowContextMenu");
    if(!mainWindow) { m->addAction(tr("Close"),window,&QWidget::close); m->addSeparator(); }
    auto *frame=m->addAction(tr("Show window border")); frame->setObjectName("toggleWindowFrame"); frame->setCheckable(true);
    frame->setChecked(!window->windowFlags().testFlag(Qt::FramelessWindowHint));
    connect(frame,&QAction::toggled,this,[this](bool visible) { setFrameVisible(visible); emit frameChanged(visible); });
    m->addSeparator();
    m->addAction(quit);
    connect(m,&QMenu::aboutToHide,m,&QObject::deleteLater); m->popup(global);
}
bool WindowControls::eventFilter(QObject *watched,QEvent *event) {
    auto *widget=qobject_cast<QWidget*>(watched);
    if(replaying || !widget) return false;
    const auto type=event->type();
    const bool leftRelease=type==QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton;
    if(widget->window()!=window) {
        if(candidate && leftRelease) cancel();
        return false;
    }
    if((widget==window && (type==QEvent::WindowDeactivate || type==QEvent::Hide || type==QEvent::UngrabMouse)) ||
       (candidate && (type==QEvent::TouchCancel ||
        (!dragging && widget==pressedWidget && (type==QEvent::Hide || type==QEvent::UngrabMouse))))) {
        cancel(); return false;
    }
    if(event->type()==QEvent::ContextMenu) {
        // Keep text editing/copy menus and the main menu's own interaction.
        if(ownsInput(widget) && !widget->property("windowDragBlocked").toBool()) return false;
        auto *e=static_cast<QContextMenuEvent*>(event);
        menu(e->reason()==QContextMenuEvent::Keyboard ? window->mapToGlobal(window->rect().center()) : e->globalPos()); return true;
    }
    if(type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick) {
        auto *e=static_cast<QMouseEvent*>(event);
        if(e->button()==Qt::RightButton) { cancel(); return false; }
        if(e->button()!=Qt::LeftButton) return false;
        // A button can ignore a press and let Qt deliver it to an ancestor.
        // A deferred surface press was consumed here and cannot propagate.
        if(candidate && !deferred && pressedWidget && widget->isAncestorOf(pressedWidget) && globalPoint(e)==press)
            return false;
        if(candidate) cancel();
        suppressRelease=false;
        if(ownsInput(widget) || QApplication::activePopupWidget() ||
           (QApplication::activeModalWidget() && QApplication::activeModalWidget()!=window)) return false;
        candidate=true; press=globalPoint(e); origin=window->pos(); pressedWidget=widget;
        button=qobject_cast<QAbstractButton*>(widget); deferred=!button;
        holdTimer.start();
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
            // An early drag, or any map drag, cancels the gesture without clicking.
            if(!armed) { suppressRelease=true; cancel(); return true; }
            if(button) button->setDown(false);
            dragging=true;
            if(QGuiApplication::platformName().startsWith("wayland") && window->windowHandle() && window->windowHandle()->startSystemMove()) {
                candidate=dragging=false; suppressRelease=true; button.clear(); pressedWidget.clear(); return true;
            }
            window->grabMouse(Qt::ClosedHandCursor);
        }
        window->move(origin+delta); return true;
    }
    if(leftRelease) {
        holdTimer.stop();
        if(armed || dragging || suppressRelease) { suppressRelease=false; cancel(); return true; }
        if(candidate && deferred && pressedWidget) {
            if((globalPoint(static_cast<QMouseEvent*>(event))-press).manhattanLength()>=QApplication::startDragDistance()) {
                cancel(); return true;
            }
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
