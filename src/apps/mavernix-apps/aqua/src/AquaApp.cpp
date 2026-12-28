#include "AquaApp.h"
#ifdef HAVE_WAYLAND_APPMENU
#include "WaylandToplevels.h"
#endif
#include "AquaTheme.h"
#include "AquaWidgets.h"
#include "AquaWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QFile>
#include <QProcess>
#include <QDataStream>
#include <QLabel>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QScrollArea>
#include <QVBoxLayout>

namespace Aqua {
bool SingleInstance::claim(const QString &id, const QStringList &args)
{
    const QString name = QStringLiteral("mavernix-%1-%2").arg(id, qEnvironmentVariable("USER"));
    QLocalSocket probe;
    probe.connectToServer(name);
    if (probe.waitForConnected(300)) {
        QByteArray data;
        QDataStream out(&data, QIODevice::WriteOnly);
        out << args;
        probe.write(data);
        probe.waitForBytesWritten(1000);
        probe.disconnectFromServer();
        return false;
    }
    QLocalServer::removeServer(name);
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    m_server->listen(name);
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *s = m_server->nextPendingConnection()) {
            connect(s, &QLocalSocket::disconnected, s, [this, s] {
                QDataStream in(s->readAll());
                QStringList a;
                in >> a;
                s->deleteLater();
                emit received(a);
            });
        }
    });
    return true;
}

QMenu *addAppMenu(QMenuBar *bar, QWidget *window, const AppInfo &info)
{
    AppInfo resolved = info;
    resolved.name = Theme::appDisplayName(QGuiApplication::desktopFileName(), info.name);
    QMenu *m = bar->addMenu(resolved.name);
    m->addAction(QApplication::translate("Aqua", "About %1").arg(resolved.name), window,
                 [resolved] { showAbout(resolved.name, resolved.version, resolved.icon, resolved.copyright); });
    if (info.preferences) {
        m->addSeparator();
        m->addAction(QApplication::translate("Aqua", "Preferences…"), QKeySequence(QStringLiteral("Ctrl+,")), window,
                     info.preferences);
    }
    QMenu *look = m->addMenu(QApplication::translate("Aqua", "Design"));
    {
        auto *group = new QActionGroup(look);
        const struct { int d; const char *label; } items[] = {
            {int(Design::SnowLeopard), "Snow Leopard (10.6)"},
            {int(Design::Mavericks), "Mavericks (10.9)"},
            {int(Design::Mojave), "Mojave (10.14)"},
            {-1, "Same as Mavernix Settings"},
        };
        for (const auto &it : items) {
            if (it.d < 0)
                look->addSeparator();
            const char *label = it.d == int(Design::SnowLeopard) && !Theme::s_snowLeopard ? "Mountain Lion (10.8)" : it.label;
            QAction *a = look->addAction(QApplication::translate("Aqua", label));
            a->setCheckable(true);
            a->setData(it.d);
            group->addAction(a);
            QObject::connect(a, &QAction::triggered, qApp, [d = it.d] { Theme::setAppEntry(d); });
        }
        look->addSeparator();
        look->addAction(QApplication::translate("Aqua", "All Apps…"), qApp, [] {
            for (const QString &dir : {QStringLiteral("/usr/lib/mavernix/bin"), QStringLiteral("/usr/lib64/mavernix/bin"),
                                       QStringLiteral("/usr/local/lib/mavernix/bin"),
                                       QStringLiteral("/usr/lib/x86_64-linux-gnu/mavernix/bin")})
                if (QFile::exists(dir + QStringLiteral("/mavernix-settings"))
                    && QFile::exists(QStringLiteral("/usr/share/mavernix-classic-desktop/Classic.qml"))
                    && QProcess::startDetached(dir + QStringLiteral("/mavernix-settings"), {QStringLiteral("toolkits")}))
                    return;
            QProcess::startDetached(QStringLiteral("mavernix-app-styles"), {});
        });
        QObject::connect(look, &QMenu::aboutToShow, look, [look] {
            const int own = Theme::appEntry();
            for (QAction *a : look->actions())
                if (a->isCheckable())
                    a->setChecked(a->data().toInt() == own);
        });
    }
    m->addSeparator();
    QMenu *services = m->addMenu(QApplication::translate("Aqua", "Services"));
    services->addAction(QApplication::translate("Aqua", "No Services Apply"))->setEnabled(false);
    m->addSeparator();
    m->addAction(QApplication::translate("Aqua", "Hide %1").arg(resolved.name), QKeySequence(QStringLiteral("Ctrl+H")), window, [] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->isVisible() && w->isWindow() && qobject_cast<Window *>(w))
                w->showMinimized();
    });
#ifdef HAVE_WAYLAND_APPMENU
    QAction *others = m->addAction(QApplication::translate("Aqua", "Hide Others"), QKeySequence(QStringLiteral("Ctrl+Alt+H")), window,
                                   [] { WaylandToplevels::hideOthers(); });
    QAction *all = m->addAction(QApplication::translate("Aqua", "Show All"), window, [] {
        WaylandToplevels::showAll();
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->isWindow() && w->isMinimized() && qobject_cast<Window *>(w))
                w->showNormal();
    });
    QObject::connect(m, &QMenu::aboutToShow, m, [others, all] {
        const bool ok = WaylandToplevels::available();
        others->setEnabled(ok);
        all->setEnabled(ok);
    });
#else
    m->addAction(QApplication::translate("Aqua", "Hide Others"))->setEnabled(false);
    m->addAction(QApplication::translate("Aqua", "Show All"))->setEnabled(false);
#endif
    m->addSeparator();
    m->addAction(QApplication::translate("Aqua", "Quit %1").arg(resolved.name), QKeySequence(QStringLiteral("Ctrl+Q")), qApp,
                 [] { QApplication::closeAllWindows(); });
    return m;
}

QMenu *addWindowMenu(QMenuBar *bar, QWidget *window)
{
    QMenu *m = bar->addMenu(QApplication::translate("Aqua", "Window"));
    QPointer<QWidget> win(window);
    m->addAction(QApplication::translate("Aqua", "Minimize"), QKeySequence(QStringLiteral("Ctrl+M")), window,
                 [win] { if (win) win->showMinimized(); });
    m->addAction(QApplication::translate("Aqua", "Zoom"), window, [win] {
        if (auto *w = qobject_cast<Window *>(win.data()))
            w->zoom();
    });
    m->addSeparator();
    m->addAction(QApplication::translate("Aqua", "Bring All to Front"), window, [] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->isVisible() && qobject_cast<Window *>(w))
                w->raise();
    });
    m->addSeparator();
    QAction *listStart = m->addSeparator();
    listStart->setVisible(false);
    QObject::connect(m, &QMenu::aboutToShow, m, [m, listStart, win] {
        const QList<QAction *> acts = m->actions();
        const int from = acts.indexOf(listStart) + 1;
        for (int i = acts.size() - 1; i >= from; --i)
            delete acts[i];
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *aw = qobject_cast<Window *>(w);
            if (!aw || !aw->isVisible() || aw->windowTitle().isEmpty() || qobject_cast<Panel *>(aw))
                continue;
            QAction *a = m->addAction(aw->windowTitle());
            a->setCheckable(true);
            a->setChecked(aw == win);
            QPointer<QWidget> target(aw);
            QObject::connect(a, &QAction::triggered, a, [target] {
                if (target) {
                    target->showNormal();
                    target->raise();
                    target->activateWindow();
                }
            });
        }
    });
    return m;
}

QMenu *addHelpMenu(QMenuBar *bar, const QString &appName, const QString &helpHtml)
{
    const QString resolvedName = Theme::appDisplayName(QGuiApplication::desktopFileName(), appName);
    QMenu *m = bar->addMenu(QApplication::translate("Aqua", "Help"));
    m->addAction(QApplication::translate("Aqua", "%1 Help").arg(resolvedName), QKeySequence(QStringLiteral("Ctrl+?")), bar, [resolvedName, helpHtml] {
        static QPointer<Panel> panel;
        if (!panel) {
            panel = new Panel;
            panel->setAttribute(Qt::WA_DeleteOnClose);
            panel->setTitle(QApplication::translate("Aqua", "%1 Help").arg(resolvedName));
            auto *scroll = new QScrollArea;
            scroll->setFrameShape(QFrame::NoFrame);
            auto *label = new QLabel(helpHtml);
            label->setWordWrap(true);
            label->setTextFormat(Qt::RichText);
            label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
            label->setContentsMargins(18, 14, 18, 14);
            label->setAutoFillBackground(true);
            QPalette pal = label->palette();
            pal.setColor(QPalette::Window, Theme::c().listBase);
            label->setPalette(pal);
            scroll->setWidget(label);
            scroll->setWidgetResizable(true);
            panel->setCentralWidget(scroll);
            panel->resize(560, 520);
        }
        panel->show();
        panel->raise();
        panel->activateWindow();
    });
    return m;
}
}
