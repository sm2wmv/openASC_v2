// SPDX-License-Identifier: GPL-3.0-or-later
#include "paneldisplay.h"
#include <QPainter>
#include <algorithm>

PanelDisplay::PanelDisplay(QWidget *parent) : QFrame(parent), pixels(128, 64, QImage::Format_Mono)
{
    pixels.setColorCount(2);
    clear();
}
void PanelDisplay::clear() { pixels.fill(0); update(); }
bool PanelDisplay::setFrame(const QByteArray &pages)
{
    if (pages.size() != 1024) return false;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            pixels.setPixel(x, y, (quint8(pages[(y / 8) * 128 + x]) >> (y % 8)) & 1);
    update();
    return true;
}
void PanelDisplay::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter painter(this);
    const QRect area = contentsRect();
    painter.setClipRect(area);
    painter.fillRect(area, palette().brush(QPalette::Window));
    pixels.setColor(0, palette().color(QPalette::Window).rgb());
    pixels.setColor(1, palette().color(QPalette::WindowText).rgb());
    // Preserve the original Controller's wide LCD presentation: its 384x192
    // drawing used a 512x256 viewport in a 566x600 window, about 347x82 pixels.
    // Keep that footprint independent of the window and neighbouring widgets.
    const QSize size(std::min(area.width(), 347), std::min(area.height(), 82));
    const QRect destination(area.x() + (area.width() - size.width()) / 2,
                            area.y() + (area.height() - size.height()) / 2,
                            size.width(), size.height());
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawImage(destination, pixels);
}
