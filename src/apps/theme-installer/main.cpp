// The Theme Installer: makes the Sea Lion themes from the user's own copy of
// installer, with a window that shows each step.
//
//   mavernix-theme-installer [INSTALLER]
//   mavernix-theme-installer --whats-new
//
// INSTALLER (a file dropped on the program's icon) starts the window at that
// step. --whats-new, used at login (src/session/at_login.py), shows instead
// a small window with what a new import would bring the looks the user
// imported, and ends at once if there is nothing. The work is done by
// backend/import_theme.py (ImportJob); the look
// and words come from the theme's and config's [theme_installer] tables,
// through the JSON file named by DESKTOP_SHELL_SETTINGS.

#include <QFile>
#include <QFont>
#include <QFileInfo>
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

#include <cstdio>

#include "import-job.hpp"

// Reads the settings file; ends the program with a message if it cannot.
static QVariantMap read_settings()
{
    const QString path = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    if (path.isEmpty())
    {
        std::fprintf(stderr, "mavernix-theme-installer: DESKTOP_SHELL_SETTINGS is not set. "
                             "The program is meant to be started inside the desktop session, "
                             "which sets it (start-desktop).\n");
        std::exit(1);
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        std::fprintf(stderr, "mavernix-theme-installer: cannot read the settings file %s\n", qPrintable(path));
        std::exit(1);
    }

    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

int main(int argc, char** argv)
{
    // Not QGuiApplication: without a portal, file dialogs are Qt Widgets'.
    QApplication application(argc, argv);
    if (qEnvironmentVariableIntValue("QML_DISABLE_DISTANCEFIELD") != 0)
    {
        QFont font = QGuiApplication::font();
        font.setHintingPreference(QFont::PreferNoHinting);
        QGuiApplication::setFont(font);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        QQuickWindow::setTextRenderType(QQuickWindow::CurveTextRendering);
#else
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
#endif
    }
    // The dock and the panel recognise the window by its desktop entry.
    QApplication::setDesktopFileName(QStringLiteral("mavernix-theme-installer"));

    const QVariantMap settings = read_settings();
    const QString first_argument = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    const bool whats_new = first_argument == QLatin1String("--whats-new");
    const QString given =
        first_argument.isEmpty() || whats_new ? QString() : QFileInfo(first_argument).absoluteFilePath();

    // The check runs beside the window; the first page says it is checking.
    ImportJob job;
    job.check();

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), settings);
    engine.rootContext()->setContextProperty(QStringLiteral("job"), &job);
    engine.rootContext()->setContextProperty(QStringLiteral("givenInstaller"), given);
    engine.load(QUrl::fromLocalFile(
        whats_new ? QStringLiteral(QML_DIRECTORY "/WhatsNew.qml") : QStringLiteral(QML_DIRECTORY "/Main.qml")));
    if (engine.rootObjects().isEmpty())
    {
        return 1;
    }
    return application.exec();
}
