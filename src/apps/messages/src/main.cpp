#include "Client.h"
#include "MainWindow.h"
#include "Store.h"
#include "Style.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QNetworkProxyFactory>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationName(QStringLiteral("Messages"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_MESSAGES_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("mavernix-messages"));
    QApplication::setApplicationDisplayName(Style::appDisplayName(QStringLiteral("mavernix-messages"), QStringLiteral("Messages")));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("internet-chat"), QIcon::fromTheme(QStringLiteral("mail-message-new"))));

    QNetworkProxyFactory::setUseSystemConfiguration(true);

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("A Mavericks Messages-style Discord client for Mavernix."));
    cli.addHelpOption();
    cli.addVersionOption();
    QCommandLineOption light(QStringLiteral("light"), QStringLiteral("Use the light appearance for this run."));
    QCommandLineOption dark(QStringLiteral("dark"), QStringLiteral("Use the dark appearance for this run."));
    QCommandLineOption noShadow(QStringLiteral("no-shadow"), QStringLiteral("Square window without a drop shadow (no compositor)."));
    QCommandLineOption systemTitle(QStringLiteral("system-titlebar"), QStringLiteral("Let the window manager draw the title bar."));
    QCommandLineOption demo(QStringLiteral("demo"), QStringLiteral("Show sample conversations instead of signing in."));
    QCommandLineOption shot(QStringLiteral("screenshot"), QStringLiteral("Render the window to <file> and exit."), QStringLiteral("file"));
    QCommandLineOption open(QStringLiteral("open"), QStringLiteral("Open the conversation with this channel id."), QStringLiteral("id"));
    QCommandLineOption servers(QStringLiteral("servers"), QStringLiteral("Start with the Servers list."));
    QCommandLineOption details(QStringLiteral("details"), QStringLiteral("Start with the People drawer open."));
    QCommandLineOption delay(QStringLiteral("screenshot-delay"), QStringLiteral("Milliseconds to wait before --screenshot."), QStringLiteral("ms"), QStringLiteral("1800"));
    cli.addOptions({light, dark, noShadow, systemTitle, demo, shot, open, servers, details, delay});
    cli.process(app);

    if (cli.isSet(dark))
        Style::instance().setMode(Style::Dark, false);
    else if (cli.isSet(light))
        Style::instance().setMode(Style::Light, false);

    MainWindow::Options opts;
    opts.shadow = !cli.isSet(noShadow);
    opts.systemFrame = cli.isSet(systemTitle);
    MainWindow w(opts);
    w.show();

    if (cli.isSet(demo)) {
        w.startDemo();
    } else {
        const QString token = Client::instance().savedToken();
        if (token.isEmpty())
            w.showSignIn(true);
        else
            Client::instance().signIn(token, false);
    }
    if (cli.isSet(open))
        w.openChannel(cli.value(open));
    if (cli.isSet(servers) || cli.isSet(details)) {
        for (QAction *a : w.actions()) {
            if (cli.isSet(servers) && a->text() == QObject::tr("Servers"))
                a->trigger();
            if (cli.isSet(details) && a->text() == QObject::tr("Show People"))
                a->trigger();
        }
    }
    if (cli.isSet(shot)) {
        const QString file = cli.value(shot);
        QTimer::singleShot(cli.value(delay).toInt(), &w, [&w, file] {
            w.grab().save(file);
            QApplication::quit();
        });
    }
    return app.exec();
}
