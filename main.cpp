#include "DriverLoaderPro.h"
#include <QtWidgets/QApplication>

#ifdef NDEBUG
#include <QtPlugin>
Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
#endif // DEBUG


int main(int argc, char *argv[])
{
	QApplication a(argc, argv);
	DriverLoaderPro w;
	w.show();
	return a.exec();
}
