#include <QUrl>
#include <QDropEvent>
#include <QMimeData>
#include "Profiles.h"
#include "TermView.h"
#include "TermWindow.h"

#include "AquaApp.h"
#include "AquaTheme.h"
#include "AquaStyle.h"
#include "AquaWidgets.h"
#include "Prefs.h"

#include <QRegularExpression>
#include <QTimer>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>

#include <csignal>

int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Terminal"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-terminal"));
    Aqua::Theme::setClassicLayoutInMountainLion(true);
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-terminal"), QStringLiteral("utilities-terminal"), QStringLiteral("terminal")}));

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("Terminal"));
    cli.addHelpOption();
    QCommandLineOption dirOpt({QStringLiteral("d"), QStringLiteral("working-directory")}, QStringLiteral("Start in <dir>."), QStringLiteral("dir"));
    QCommandLineOption profOpt({QStringLiteral("p"), QStringLiteral("settings")}, QStringLiteral("Use the settings <name>."), QStringLiteral("name"));
    QCommandLineOption execOpt({QStringLiteral("e"), QStringLiteral("execute")}, QStringLiteral("Run <command>."), QStringLiteral("command"));
    QCommandLineOption tabOpt(QStringLiteral("tab"), QStringLiteral("Open a tab in the front window instead of a window."));
    cli.addOptions({dirOpt, profOpt, execOpt, tabOpt});
    cli.addPositionalArgument(QStringLiteral("dir"), QStringLiteral("Folder to open a shell in."));
    cli.process(app);

    QString dir = cli.value(dirOpt);
    QString exec = cli.value(execOpt);
    if (cli.isSet(execOpt)) {
        QStringList words{exec};
        for (const QString &a : cli.positionalArguments())
            words << (a.contains(QRegularExpression(QStringLiteral("[^A-Za-z0-9_@%+=:,./-]")))
                          ? QLatin1Char('\'') + QString(a).replace(QLatin1String("'"), QLatin1String("'\\''")) + QLatin1Char('\'')
                          : a);
        exec = words.join(QLatin1Char(' '));
    } else if (dir.isEmpty() && !cli.positionalArguments().isEmpty()) {
        dir = cli.positionalArguments().first();
    }
    if (!dir.isEmpty()) {
        QFileInfo fi(dir);
        dir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    }
    QStringList forward{dir, cli.value(profOpt), exec, cli.isSet(tabOpt) ? QStringLiteral("tab") : QString()};

    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("terminal"), forward))
        return 0;
    auto open = [](const QStringList &a) {
        const QString d = a.value(0), prof = a.value(1), cmd = a.value(2);
        if (a.value(3) == QLatin1String("tab") && TermWindow::active()) {
            TermWindow *w = TermWindow::active();
            w->addTab(prof, d, cmd);
            w->show();
            w->raise();
            w->activateWindow();
            return;
        }
        auto *w = new TermWindow(prof.isEmpty() ? Profiles::instance().startupName() : prof, d, cmd);
        w->show();
        w->activateWindow();
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(forward);

    const QString typed = qEnvironmentVariable("MAVERNIX_TYPE");
    if (!typed.isEmpty() && TermWindow::active())
        QTimer::singleShot(300, [typed] {
            if (TermWindow *w = TermWindow::active())
                w->current()->sendText(QString(typed).replace(QStringLiteral("\\n"), QStringLiteral("\r")));
        });
    const QString dropped = qEnvironmentVariable("MAVERNIX_DROP");
    if (!dropped.isEmpty() && TermWindow::active())
        QTimer::singleShot(600, [dropped] {
            TermWindow *w = TermWindow::active();
            if (!w)
                return;
            auto *md = new QMimeData;
            QList<QUrl> urls;
            for (const QString &f : dropped.split(QLatin1Char(','), Qt::SkipEmptyParts))
                urls << QUrl::fromLocalFile(f);
            md->setUrls(urls);
            QWidget *v = w->current();
            QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, md, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(v, &enter);
            QDropEvent drop(QPointF(20, 20), Qt::CopyAction, md, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(v, &drop);
            delete md;
        });
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (show.contains(QLatin1String("prefs")))
        PrefsWindow::showPrefs();
    if (show.contains(QLatin1String("inspector"))) {
        Inspector::instance()->follow(TermWindow::active());
        Inspector::instance()->show();
    }
    if (show.contains(QLatin1String("tabs")) && TermWindow::active())
        TermWindow::active()->addTab(QStringLiteral("Pro"));
    return app.exec();
}
