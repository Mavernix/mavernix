#include "Converter.h"
#include "PageView.h"
#include "PreviewWindow.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTimer>

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--convert") == 0 || qstrcmp(argv[i], "--formats") == 0) {
            if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY"))
                qputenv("QT_QPA_PLATFORM", "offscreen");
            QGuiApplication gui(argc, argv);
            return Converter::runCli(QGuiApplication::arguments().mid(1));
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Preview"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-preview"));
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-preview"), QStringLiteral("org.gnome.Evince"), QStringLiteral("evince"), QStringLiteral("image-viewer"),
                                               QStringLiteral("eog"), QStringLiteral("graphics-viewer-document")}));

    QStringList files;
    for (const QString &a : QApplication::arguments().mid(1))
        if (!a.startsWith(QLatin1Char('-')))
            files << QFileInfo(a).absoluteFilePath();

    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("preview"), files))
        return 0;
    auto open = [](const QStringList &list) {
        if (list.isEmpty()) {
            if (PreviewWindow *w = PreviewWindow::active()) {
                w->show();
                w->raise();
                w->activateWindow();
            } else {
                PreviewWindow::showOpenPanel(nullptr);
            }
            return;
        }
        PreviewWindow::open(list);
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(files);
    if (PreviewWindow::all().isEmpty())
        return files.isEmpty() ? 0 : 1;
    QObject::connect(&Aqua::Theme::instance(), &Aqua::Theme::designChanged, &app, [] {
        struct Open {
            QStringList paths;
            QRect frame;
            int page;
        };
        QList<Open> reopen;
        const bool quit = QApplication::quitOnLastWindowClosed();
        QApplication::setQuitOnLastWindowClosed(false);
        for (PreviewWindow *w : PreviewWindow::all()) {
            const Open o{w->document()->paths(), w->geometry(), w->view()->currentPage()};
            if (w->close())
                reopen << o;
        }
        QTimer::singleShot(0, qApp, [reopen, quit] {
            for (const Open &o : reopen)
                if (PreviewWindow *w = PreviewWindow::open(o.paths)) {
                    w->setGeometry(o.frame);
                    w->view()->goToPage(o.page);
                }
            QApplication::setQuitOnLastWindowClosed(quit);
        });
    });
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (show.contains(QLatin1String("inspector")))
        InspectorPanel::instance()->follow(PreviewWindow::active()), InspectorPanel::instance()->show();
    for (const char *name : {"saveas", "adjust", "size", "search"})
        if (show.contains(QLatin1String(name)))
            QTimer::singleShot(100, [name] {
                if (PreviewWindow *w = PreviewWindow::active())
                    QMetaObject::invokeMethod(w, "devShow", Q_ARG(QString, QString::fromLatin1(name)));
            });
    return app.exec();
}
