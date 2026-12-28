#include "Convert.h"
#include "FinderWindow.h"
#include "Chrome.h"
#include "FileUtil.h"
#include "Theme.h"
#include "DesktopMenu.h"
#include "FilePanel.h"
#ifdef HAVE_DBUS
#include "DBusMenuExporter.h"
#include "DBusService.h"
#include "FileChooserPortal.h"
#endif

#include <QApplication>
#include <cstdio>
#include <QCommandLineParser>
#include <QFileInfo>
#include <cstdio>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QSettings>
#include <QProcess>
#include <QTimer>
#include <QUrl>

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationName(QStringLiteral("Finder"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_FINDER_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("mavernix-finder"));
    QApplication::setApplicationDisplayName(Theme::appDisplayName(QStringLiteral("mavernix-finder"), QStringLiteral("Files")));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("mavernix-finder"), QIcon::fromTheme(QStringLiteral("system-file-manager"))));

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("A Mavericks Finder for Mavernix."));
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addPositionalArgument(QStringLiteral("location"), QStringLiteral("Folder or file to show."), QStringLiteral("[location...]"));
    QCommandLineOption light(QStringLiteral("light"), QStringLiteral("Use the light appearance for this run."));
    QCommandLineOption dark(QStringLiteral("dark"), QStringLiteral("Use the dark appearance for this run."));
    QCommandLineOption noShadow(QStringLiteral("no-shadow"), QStringLiteral("Square window without a drop shadow (no compositor)."));
    QCommandLineOption systemTitle(QStringLiteral("system-titlebar"), QStringLiteral("Let the window manager draw the title bar."));
    QCommandLineOption service(QStringLiteral("dbus"), QStringLiteral("Run in the background as the session's file manager service."));
    QCommandLineOption shot(QStringLiteral("screenshot"), QStringLiteral("Render the window to <file> and exit."), QStringLiteral("file"));
    QCommandLineOption pick(QStringLiteral("pick"),
                            QStringLiteral("Show an Open (open), Save (save) or Choose Folder (folder) panel and print the chosen path."),
                            QStringLiteral("kind"));
    QCommandLineOption tagWhenSaved(QStringLiteral("tag-when-saved"),
                                    QStringLiteral("Wait for <location> to be saved, then give it these comma-separated tags."),
                                    QStringLiteral("tags"));
    tagWhenSaved.setFlags(QCommandLineOption::HiddenFromHelp);
    QCommandLineOption convert(QStringLiteral("convert"),
                               QStringLiteral("Convert the files given to <format> (an extension: png, jpg, pdf, mp3, docx …) next to them, then exit."),
                               QStringLiteral("format"));
    cli.addOptions({light, dark, noShadow, systemTitle, service, shot, pick, tagWhenSaved, convert});
    cli.process(app);

    if (cli.isSet(convert)) {
        QStringList files;
        for (const QString &a : cli.positionalArguments())
            files << QFileInfo(a).absoluteFilePath();
        QString ext = cli.value(convert).toLower();
        if (ext == QLatin1String("jpeg"))
            ext = QStringLiteral("jpg");
        Convert::Target target;
        for (const Convert::Target &t : Convert::targetsFor(files))
            if (t.ext == ext && t.missing.isEmpty() && target.id.isEmpty())
                target = t;
        if (files.isEmpty() || target.id.isEmpty()) {
            fprintf(stderr, "mavernix-finder: can't convert those files to %s\n", qPrintable(ext));
            return 1;
        }
        QObject::connect(&FileOps::Notifier::instance(), &FileOps::Notifier::finished, &app, [](const QStringList &made) {
            for (const QString &m : made)
                printf("%s\n", qPrintable(m));
            QApplication::exit(made.isEmpty() ? 1 : 0);
        });
        Convert::run(nullptr, files, target);
        return app.exec();
    }
    if (cli.isSet(tagWhenSaved)) {
        const QString file = cli.positionalArguments().value(0);
        const QStringList tags = cli.value(tagWhenSaved).split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (file.isEmpty() || tags.isEmpty())
            return 1;
        const int forMs = 10 * 60 * 1000;
        FilePanel::tagWhenSaved(QFileInfo(file).absoluteFilePath(), tags, forMs);
        QTimer::singleShot(forMs + 1000, &app, &QCoreApplication::quit);
        return app.exec();
    }

    if (cli.isSet(pick)) {
        if (cli.isSet(dark))
            Theme::instance().setMode(Theme::Dark, false);
        else if (cli.isSet(light))
            Theme::instance().setMode(Theme::Light, false);
        Theme::setTranslucentMenus(!cli.isSet(noShadow));
        FileUtil::loadPrefs();
        const QString kind = cli.value(pick);
        FilePanel panel(kind == QLatin1String("save") ? FilePanel::Save : FilePanel::Open);
        if (kind == QLatin1String("folder"))
            panel.setDirectoryMode(true);
        const QString start = cli.positionalArguments().value(0);
        if (QFileInfo(start).isDir())
            panel.setFolder(start);
        else if (!start.isEmpty() && kind == QLatin1String("save"))
            panel.selectFile(QFileInfo(start).absoluteFilePath());
        if (cli.isSet(shot)) {
            panel.show();
            const QString file = cli.value(shot);
            QTimer::singleShot(1500, &panel, [&panel, file] {
                panel.grab().save(file);
                QApplication::quit();
            });
            return app.exec();
        }
        if (panel.exec() != QDialog::Accepted)
            return 1;
        for (const QString &p : panel.selectedPaths())
            printf("%s\n", qPrintable(p));
        if (kind == QLatin1String("save") && !panel.tags().isEmpty() && !panel.selectedPaths().isEmpty())
            QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                    {QStringLiteral("--tag-when-saved"), panel.tags().join(QLatin1Char(',')),
                                     panel.selectedPaths().first()});
        return 0;
    }

    QStringList locations;
    for (const QString &arg : cli.positionalArguments()) {
        const QString loc = FileUtil::pathForLocation(arg);
        if (!loc.isEmpty())
            locations << QDir::cleanPath(QDir::current().absoluteFilePath(loc));
    }
    const bool background = cli.isSet(service);
    if (locations.isEmpty() && !background) {
        const QString start = QSettings().value(QStringLiteral("General/NewWindowPath"), QDir::homePath()).toString();
        locations << (QFileInfo(start).isDir() ? start : QDir::homePath());
    }

#ifdef HAVE_DBUS
    if (!cli.isSet(shot) && !background && FileManagerService::forwardToRunning(locations))
        return 0;
#endif

    if (!QImageReader::supportedImageFormats().contains("svg"))
        qWarning("Finder: Qt's SVG support is missing, so your icon theme can't be drawn. "
                 "Install libqt6svg6 (Qt 6) or libqt5svg5 (Qt 5).");

    Theme &theme = Theme::instance();
    if (cli.isSet(dark))
        theme.setMode(Theme::Dark, false);
    else if (cli.isSet(light))
        theme.setMode(Theme::Light, false);

    QSettings settings;
    WindowOptions opts;
    opts.shadow = Frame::ownShadow() && !cli.isSet(noShadow);
    opts.systemTitleBar = settings.value(QStringLiteral("Window/SystemTitleBar"), false).toBool() || cli.isSet(systemTitle);
    Theme::setTranslucentMenus(opts.shadow);
    FileUtil::loadPrefs();

    auto open = [opts](const QStringList &paths, bool reveal) {
        const QList<FinderWindow *> existing = FinderWindow::windows();
        if (!existing.isEmpty() && QSettings().value(QStringLiteral("General/OpenInTabs"), true).toBool()) {
            FinderWindow *w = existing.last();
            w->addTab(reveal ? QFileInfo(paths.first()).absolutePath() : paths.first());
            if (reveal)
                w->reveal(paths);
            w->showNormal();
            w->raise();
            w->activateWindow();
            return w;
        }
        auto *w = new FinderWindow(reveal ? QFileInfo(paths.first()).absolutePath() : paths.first(), opts);
        w->show();
        w->raise();
        w->activateWindow();
        if (reveal)
            w->reveal(paths);
        return w;
    };

    auto newWindow = [opts](const QString &path) -> FinderWindow * {
        auto *w = new FinderWindow(path, opts);
        w->show();
        w->raise();
        w->activateWindow();
        return w;
    };

#ifdef HAVE_DBUS
    FileManagerService fm([open](const QStringList &paths, bool reveal) { open(paths, reveal); });
    if (!cli.isSet(shot)) {
        if (!fm.registerOnBus()) {
            if (background)
                return 0;
        } else {
            app.setQuitOnLastWindowClosed(false);
            auto *desktopMenu = new DesktopMenu(newWindow, &app);
            auto *exporter = new DBusMenuExporter(desktopMenu->menus(), desktopMenu);
            exporter->publish(QStringLiteral("/org/mavernix/Finder/DesktopMenu"));
            auto *portal = new FileChooserPortal(&app);
            portal->registerOnBus();
        }
    }
#else
    Q_UNUSED(newWindow);
#endif
    if (!cli.isSet(shot))
        DesktopMenu::syncHardDiskIcon();
    if (background)
        app.setQuitOnLastWindowClosed(false);

    for (const QString &loc : locations) {
        FinderWindow *w = open({loc}, false);
        if (cli.isSet(shot)) {
            const QString file = cli.value(shot);
            QTimer::singleShot(600, w, [w] { w->activateWindow(); });
            QTimer::singleShot(1800, w, [w, file] {
                w->grab().save(file);
                QApplication::quit();
            });
            break;
        }
    }
    const QString shots = qEnvironmentVariable("MAVERNIX_SCREENSHOT");
    if (!shots.isEmpty())
        QTimer::singleShot(qMax(500, qEnvironmentVariableIntValue("MAVERNIX_SCREENSHOT_DELAY")), &app, [shots] {
            QDir().mkpath(shots);
            int n = 0;
            for (QWidget *w : QApplication::topLevelWidgets())
                if (w->isVisible())
                    w->grab().save(QStringLiteral("%1/%2.png").arg(shots).arg(n++));
            QApplication::quit();
        });
    return app.exec();
}
