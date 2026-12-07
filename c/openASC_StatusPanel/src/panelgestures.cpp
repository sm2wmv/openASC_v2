// SPDX-License-Identifier: GPL-3.0-or-later
#include "panelgestures.h"
#include <QApplication>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QWindow>
PanelGestures::PanelGestures(QWidget *window):QObject(window),panel(window) { qApp->installEventFilter(this); }
void PanelGestures::cancel() {
    if(button) button->setDown(false);
    button.clear(); candidate=dragging=false;
    if(QWidget::mouseGrabber()==panel) panel->releaseMouse();
}
bool PanelGestures::eventFilter(QObject *watched,QEvent *event) {
    auto *widget=qobject_cast<QWidget*>(watched);
    if(!widget || widget->window()!=panel) return false;
    if(watched==panel && (event->type()==QEvent::Hide || event->type()==QEvent::WindowDeactivate)) { cancel(); return false; }
    if(event->type()==QEvent::ContextMenu) {
        cancel(); auto *context=static_cast<QContextMenuEvent*>(event);
        const auto point=context->reason()==QContextMenuEvent::Keyboard ? panel->mapToGlobal(panel->rect().center()) : context->globalPos();
        emit menuRequested(point); return true;
    }
    if(event->type()==QEvent::MouseButtonPress) {
        auto *mouse=static_cast<QMouseEvent*>(event);
        if(mouse->button()!=Qt::LeftButton || QApplication::activePopupWidget() || QApplication::activeModalWidget()) return false;
        suppressRelease=false; candidate=true; dragging=false; press=mouse->globalPosition().toPoint(); origin=panel->pos();
        button=qobject_cast<QAbstractButton*>(widget);
        return false; // Preserve ordinary button clicks until a drag is recognized.
    }
    if(event->type()==QEvent::MouseMove && candidate) {
        auto *mouse=static_cast<QMouseEvent*>(event);
        if(!(mouse->buttons()&Qt::LeftButton)) { cancel(); return false; }
        const auto delta=mouse->globalPosition().toPoint()-press;
        if(!dragging) {
            if(delta.manhattanLength()<QApplication::startDragDistance()) return false;
            if(button) button->setDown(false); // Dragging a control must never activate it.
            dragging=true;
            // Wayland owns window placement. Windows/X11 can use the global
            // cursor delta directly, including negative monitor coordinates.
            if(QGuiApplication::platformName().startsWith("wayland") && panel->windowHandle() && panel->windowHandle()->startSystemMove()) {
                candidate=dragging=false; suppressRelease=true; button.clear(); return true;
            }
            panel->grabMouse(Qt::ClosedHandCursor);
        }
        panel->move(origin+delta); return true;
    }
    if(event->type()==QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton) {
        const bool consumed=dragging || suppressRelease;
        candidate=false; suppressRelease=false;
        if(consumed) { cancel(); emit moved(); return true; }
        button.clear(); return false;
    }
    return false;
}
