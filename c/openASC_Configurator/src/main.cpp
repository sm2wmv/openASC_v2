#include <QApplication>
#include "mainwindowimpl.h"
#include "appearance.h"
//
int main(int argc, char ** argv)
{
	QApplication app( argc, argv );
    ConfiguratorAppearance::applyTheme();
	MainWindowImpl win;
	win.show(); 
	app.connect( &app, SIGNAL( lastWindowClosed() ), &app, SLOT( quit() ) );

	return app.exec();
}
