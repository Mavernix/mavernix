// The Setups window: whole desktops to switch between, and what each one
// does, feature by feature (docs/features.md). Its look comes from the
// theme's [controls] and [dialog] tables and its words from the config's
// [setups.words], through the JSON file named by DESKTOP_SHELL_SETTINGS.
//
//   mavernix-setups [icons|style]    opens the setup in use at its icons, or
//                                    at what programs look like

#include <QFile>
#include <QFont>
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

#include <cstdio>

#include "programs.hpp"
#include "setups.hpp"

// What the session says of its desktop; empty if the file cannot be read.
static QVariantMap readSettings(const QString& path)
{
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

int main(int argc, char** argv)
{
    // Not QGuiApplication: without a portal, file dialogs are Qt Widgets'.
    QApplication application(argc, argv);
    if (qEnvironmentVariableIntValue("QML_DISABLE_DISTANCEFIELD") != 0)
    {
        QFont font = QApplication::font();
        font.setHintingPreference(QFont::PreferNoHinting);
        QApplication::setFont(font);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        QQuickWindow::setTextRenderType(QQuickWindow::CurveTextRendering);
#else
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
#endif
    }
    // The dock and the panel recognise the window by its desktop entry.
    QApplication::setDesktopFileName(QStringLiteral("mavernix-setups"));

    const QString path = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    QVariantMap settings = readSettings(path);
    if (settings.isEmpty())
    {
        std::fprintf(stderr,
            "mavernix-setups: cannot read the session's settings (DESKTOP_SHELL_SETTINGS is \"%s\"). "
            "The program is meant to be started inside the desktop session.\n",
            qPrintable(path));
        return 1;
    }

    Setups setups;
    setups.run({QStringLiteral("list")});

    Programs programs;
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new IconPictures);
    engine.rootContext()->setContextProperty(QStringLiteral("programs"), &programs);
    engine.rootContext()->setContextProperty(QStringLiteral("startPlace"), QApplication::arguments().value(1));
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), settings);
    engine.rootContext()->setContextProperty(QStringLiteral("setups"), &setups);
    // A switch to another desktop gives this window its looks too.
    QObject::connect(&setups, &Setups::changed, &engine, [&] {
        const QVariantMap fresh = readSettings(path);
        if (!fresh.isEmpty() && fresh != settings)
        {
            settings = fresh;
            engine.rootContext()->setContextProperty(QStringLiteral("settings"), settings);
        }
    });
    engine.load(QUrl::fromLocalFile(QStringLiteral(QML_DIRECTORY "/Main.qml")));
    if (engine.rootObjects().isEmpty())
    {
        return 1;
    }
    return application.exec();
}
