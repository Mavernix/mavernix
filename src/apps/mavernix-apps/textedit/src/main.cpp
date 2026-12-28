#include "Formats.h"
#include "Panels.h"
#include "TextEdit.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QGuiApplication>
#include <QDir>
#include <QFileInfo>
#include <QTimer>

#include <cstdio>

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--convert") == 0) {
            if (i + 2 >= argc) {
                std::fprintf(stderr, "usage: mavernix-textedit --convert <in> <out>\n");
                return 2;
            }
            if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY"))
                qputenv("QT_QPA_PLATFORM", "offscreen");
            QGuiApplication gui(argc, argv);
            return Formats::convert(QString::fromLocal8Bit(argv[i + 1]), QString::fromLocal8Bit(argv[i + 2]));
        }
    }

    if (qEnvironmentVariableIsEmpty("QT_FONT_DPI"))
        qputenv("QT_FONT_DPI", "72");
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("TextEdit"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-textedit"));
    QApplication::setApplicationDisplayName(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-textedit"), QStringLiteral("Text Editor")));
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-textedit"), QStringLiteral("accessories-text-editor"), QStringLiteral("text-editor")}));
    QApplication::setQuitOnLastWindowClosed(true);

    QStringList files;
    for (const QString &a : QApplication::arguments().mid(1))
        if (!a.startsWith(QLatin1Char('-')))
            files << QFileInfo(a).absoluteFilePath();

    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("textedit"), files))
        return 0;
    auto open = [](const QStringList &list) {
        if (list.isEmpty()) {
            if (DocWindow *w = DocWindow::active()) {
                w->show();
                w->raise();
                w->activateWindow();
            } else {
                DocWindow::newDocument();
            }
            return;
        }
        for (const QString &f : list)
            DocWindow::openFile(f);
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    if (files.isEmpty())
        DocWindow::newDocument();
    else
        open(files);
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (show.contains(QLatin1String("fonts"))) {
        FontPanel::instance()->syncFrom(DocWindow::active() ? DocWindow::active()->view() : nullptr);
        FontPanel::instance()->show();
    }
    if (show.contains(QLatin1String("find")))
        FindPanel::instance()->showPanel();
    if (show.contains(QLatin1String("prefs")))
        PrefsWindow::showPrefs();
    if (DocWindow::all().isEmpty())
        return 1;
    return app.exec();
}
