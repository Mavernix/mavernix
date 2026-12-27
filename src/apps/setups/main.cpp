// The Setups window: whole desktops to switch between, and what each one
// does, feature by feature (docs/features.md). Its look comes from the
// theme's [app_store] table and its words from the config's [setups.words],
// through the JSON file named by DESKTOP_SHELL_SETTINGS.

#include <QFile>
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include <cstdio>

#include "setups.hpp"

int main(int argc, char** argv)
{
    // Not QGuiApplication: without a portal, file dialogs are Qt Widgets'.
    QApplication application(argc, argv);
    // The dock and the panel recognise the window by its desktop entry.
    QApplication::setDesktopFileName(QStringLiteral("mavernix-setups"));

    const QString path = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
    {
        std::fprintf(stderr,
            "mavernix-setups: cannot read the session's settings (DESKTOP_SHELL_SETTINGS is \"%s\"). "
            "The program is meant to be started inside the desktop session.\n",
            qPrintable(path));
        return 1;
    }

    const QVariantMap settings = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();

    Setups setups;
    setups.run({QStringLiteral("list")});

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), settings);
    engine.rootContext()->setContextProperty(QStringLiteral("setups"), &setups);
    engine.load(QUrl::fromLocalFile(QStringLiteral(QML_DIRECTORY "/Main.qml")));
    if (engine.rootObjects().isEmpty())
    {
        return 1;
    }
    return application.exec();
}
