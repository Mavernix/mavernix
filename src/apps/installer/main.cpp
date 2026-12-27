#include <QApplication>

#include "installer-window.hpp"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setDesktopFileName(QStringLiteral("mavernix-installer"));
    const QStringList args = app.arguments();
    InstallerWindow w(args.size() > 1 ? args[1] : QString());
    w.show();
    return app.exec();
}
