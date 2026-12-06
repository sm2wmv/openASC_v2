// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include <QApplication>
#include <QSettings>
int main(int argc,char **argv) {
    QApplication app(argc,argv); app.setOrganizationName("openASC"); app.setApplicationName("Status Panel");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    PanelClient client; PanelWindow window(&client);
    if(app.arguments().contains("--demo")) client.setDemo(app.arguments().contains("--tx")); else window.restore();
    window.show(); return app.exec();
}
