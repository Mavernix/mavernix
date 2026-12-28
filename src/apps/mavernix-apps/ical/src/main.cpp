#include "ICal.h"
#include "Icon.h"
#include "Store.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QTimer>

#include <cstdio>

static void names()
{
    QCoreApplication::setApplicationName(QStringLiteral("iCal"));
    QCoreApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
}

int main(int argc, char **argv)
{
    bool helper = false;
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--update-icon") == 0) {
            if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY"))
                qputenv("QT_QPA_PLATFORM", "offscreen");
            QGuiApplication gui(argc, argv);
            names();
            QString path;
            if (!DateIcon::updateLauncher(&path))
                return 1;
            std::printf("%s\n", qPrintable(path));
            return 0;
        }
        if (qstrcmp(argv[i], "--helper") == 0)
            helper = true;
    }

    QApplication app(argc, argv);
    names();
    QApplication::setDesktopFileName(QStringLiteral("mavernix-ical"));
    QApplication::setApplicationDisplayName(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-ical"), QStringLiteral("Calendar")));
    Aqua::install();
    QApplication::setWindowIcon(DateIcon::icon(QDate::currentDate()));

    if (helper) {
        Aqua::SingleInstance single;
        if (!single.claim(QStringLiteral("ical-helper"), {}))
            return 0;
        QApplication::setQuitOnLastWindowClosed(false);
        Helper h;
        return app.exec();
    }

    QStringList files;
    for (const QString &a : QApplication::arguments().mid(1))
        if (!a.startsWith(QLatin1Char('-')))
            files << QFileInfo(a).absoluteFilePath();
    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("ical"), files))
        return 0;
    if (qEnvironmentVariableIsEmpty("MAVERNIX_NO_HELPER"))
        QProcess::startDetached(QApplication::applicationFilePath(), {QStringLiteral("--helper")});
    auto open = [](const QStringList &list) {
        ICalWindow *w = ICalWindow::instance();
        w->show();
        w->raise();
        w->activateWindow();
        for (const QString &f : list) {
            QFile file(f);
            QString name;
            QColor color;
            if (file.open(QIODevice::ReadOnly))
                Ics::parse(file.readAll(), &name, &color);
            if (name.isEmpty())
                name = QFileInfo(f).completeBaseName();
            const QString id = Store::instance().addCalendar(
                name, color.isValid() ? color : Store::palette().value(int(Store::instance().calendars().size()) % Store::palette().size()));
            QString err;
            if (Store::instance().import(f, id, &err) < 0)
                Aqua::alert(w, QObject::tr("The file couldn't be imported."), err, {QObject::tr("OK")});
        }
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(files);
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &s : show)
        QTimer::singleShot(50, [s] { QMetaObject::invokeMethod(ICalWindow::instance(), "devShow", Q_ARG(QString, s)); });
    return app.exec();
}
