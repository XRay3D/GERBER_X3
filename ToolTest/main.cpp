#include "app.h"
#include "tool_database.h"

#include <QApplication>
#include <QStandardCurves>
#include <QtWidgets>

int main(int argc, char* argv[]) {
    QApplication a(argc, argv);

    QApplication::setApplicationName("GGEasy");
    //    QApplication::setOrganizationName(VER_COMPANYNAME_STR);
    //    QApplication::setApplicationVersion(VER_PRODUCTVERSION_STR);

    [[maybe_unused]] App appSingleton;
    App::settingsCurve() = QStandardCurves::standardLocations(QStandardCurves::AppDataLocation).front();

    ToolDatabase w;
    w.show();

    emit w.findChild<QPushButton*>("pbNew")->clicked();

    return a.exec();
}
