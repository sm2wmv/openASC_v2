// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CONTROLLER_APPEARANCE_H
#define CONTROLLER_APPEARANCE_H
#include <QImage>
#include <QPixmap>
class QDialog;
namespace ControllerAppearance {
enum class IndicatorColor { Green, Red, Yellow, Neutral };
void applyTheme();
void arrangeSettings(QDialog &dialog);
const QPixmap &indicator(IndicatorColor color, bool active);
QImage mapSurface(const QImage &image, const QColor &background);
}
#endif
