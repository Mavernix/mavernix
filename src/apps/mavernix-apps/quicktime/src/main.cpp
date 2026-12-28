#include "PlayerWindow.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <QUrl>

#include <clocale>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("QuickTime Player"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-quicktime"));
    QApplication::setApplicationDisplayName(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-quicktime"), QStringLiteral("Media Player")));
    std::setlocale(LC_NUMERIC, "C");
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-quicktime"), QStringLiteral("quicktime"),
                                               QStringLiteral("mpv"), QStringLiteral("vlc"), QStringLiteral("multimedia-video-player"),
                                               QStringLiteral("video-x-generic")}));

    QStringList args;
    for (const QString &a : QApplication::arguments().mid(1)) {
        if (a.startsWith(QLatin1Char('-')))
            continue;
        const QUrl u = QUrl::fromUserInput(a, QDir::currentPath(), QUrl::AssumeLocalFile);
        args << u.toString();
    }

    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("quicktime"), args))
        return 0;
    auto open = [](const QStringList &list) {
        if (list.isEmpty()) {
            if (PlayerWindow *w = PlayerWindow::active()) {
                w->show();
                w->raise();
                w->activateWindow();
            } else {
                PlayerWindow::showOpenPanel(nullptr);
            }
            return;
        }
        for (const QString &s : list)
            PlayerWindow::open(QUrl(s));
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(args);
    if (PlayerWindow::all().isEmpty())
        return 0;
    QObject::connect(&Aqua::Theme::instance(), &Aqua::Theme::designChanged, &app, [] {
        for (PlayerWindow *w : PlayerWindow::all())
            w->applyDesign();
    });
    return app.exec();
}
