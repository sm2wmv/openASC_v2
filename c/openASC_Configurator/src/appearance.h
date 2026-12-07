// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

class MainWindowImpl;
class QWidget;

namespace ConfiguratorAppearance {
void applyTheme();
void sizeFields(QWidget *root);
void arrange(MainWindowImpl &window);
}
