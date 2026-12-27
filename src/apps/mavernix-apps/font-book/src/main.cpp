#include "FontBook.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QFileInfo>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Font Book"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-font-book"));
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-font-book"), QStringLiteral("org.gnome.font-viewer"), QStringLiteral("preferences-desktop-font"),
                                               QStringLiteral("font-x-generic")}));

    QStringList files;
    for (const QString &a : QApplication::arguments().mid(1))
        if (!a.startsWith(QLatin1Char('-')))
            files << QFileInfo(a).absoluteFilePath();

    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("font-book"), files))
        return 0;
    auto open = [](const QStringList &list) {
        if (list.isEmpty()) {
            FontBook::instance()->show();
            FontBook::instance()->raise();
            FontBook::instance()->activateWindow();
            return;
        }
        for (const QString &f : list)
            (new InstallWindow(f))->show();
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    QObject::connect(&Aqua::Theme::instance(), &Aqua::Theme::designChanged, &app, [] {
        FontBook *old = FontBook::instance();
        const bool shown = old->isVisible();
        const QRect frame = old->geometry();
        const bool quit = QApplication::quitOnLastWindowClosed();
        QApplication::setQuitOnLastWindowClosed(false);
        old->hide();
        QTimer::singleShot(0, qApp, [old, shown, frame, quit] {
            delete old;
            FontBook *w = FontBook::instance();
            w->setGeometry(frame);
            if (shown)
                w->show();
            QApplication::setQuitOnLastWindowClosed(quit);
        });
    });
    open(files);
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &s : show)
        QTimer::singleShot(50, [s] { QMetaObject::invokeMethod(FontBook::instance(), "devShow", Q_ARG(QString, s)); });
    return app.exec();
}
