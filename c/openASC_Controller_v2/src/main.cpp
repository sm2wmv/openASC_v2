#include <QApplication>
#include "appearance.h"
#include "mainwindowimpl.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    ControllerAppearance::applyTheme();
    MainWindowImpl win;
    win.show();
    return app.exec();
}
