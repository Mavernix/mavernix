#include "DesktopMenu.h"
#include "Alert.h"

#include "FileOps.h"
#include "FileUtil.h"
#include "FinderWindow.h"
#include "Panels.h"
#include "Theme.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>

#include <unistd.h>

static QString desktopDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
}

static QString newWindowPath()
{
    const QString p = QSettings().value(QStringLiteral("General/NewWindowPath"), QDir::homePath()).toString();
    return QFileInfo(p).isDir() ? p : QDir::homePath();
}

DesktopMenu::DesktopMenu(WindowOpener openWindow, QObject *parent)
    : QObject(parent)
    , m_open(std::move(openWindow))
{
    auto open = [this](const QString &path) { return [this, path] { m_open(path); }; };
    auto openLocation = [this](QStandardPaths::StandardLocation l) {
        return [this, l] { m_open(QStandardPaths::writableLocation(l)); };
    };
    auto add = [](QMenu *m, const QString &text, const QKeySequence &key, std::function<void()> fn) {
        QAction *a = m->addAction(text);
        a->setShortcut(key);
        QObject::connect(a, &QAction::triggered, a, fn);
        return a;
    };
    using K = QKeySequence;
    auto key = [](const char *k) { return QKeySequence(QString::fromLatin1(k)); };

    const QString appName = Theme::appDisplayName(QStringLiteral("mavernix-finder"), tr("Files"));
    QMenu *finder = menu(appName);
    add(finder, tr("About %1").arg(appName), K(), [] { Panels::showAbout(nullptr); });
    finder->addSeparator();
    add(finder, tr("Preferences…"), key("Ctrl+,"), [] { PreferencesDialog::showFor(nullptr); });
    finder->addSeparator();
    add(finder, tr("Empty Trash…"), key("Ctrl+Shift+Backspace"), [] { FileOps::emptyTrash(nullptr); });
    finder->addSeparator();
    add(finder, tr("Hide %1").arg(appName), K(), [] {
        for (FinderWindow *w : FinderWindow::windows())
            w->showMinimized();
    });

    QMenu *file = menu(tr("File"));
    add(file, tr("New %1 Window").arg(appName), key("Ctrl+N"), [this] { m_open(newWindowPath()); });
    add(file, tr("New Folder"), key("Ctrl+Shift+N"), [] { FileOps::newFolder(nullptr, desktopDir()); });
    add(file, tr("New Smart Folder"), key("Ctrl+Alt+N"), [this] {
        if (FinderWindow *w = m_open(QDir::homePath()))
            w->newSmartFolder();
    });
    m_newDocument = file->addMenu(tr("New Document"));
    file->addSeparator();
    add(file, tr("Find"), key("Ctrl+F"), [this] {
        if (FinderWindow *w = m_open(QDir::homePath()))
            w->focusSearch();
    });

    QMenu *edit = menu(tr("Edit"));
    add(edit, tr("Undo"), key("Ctrl+Z"), [] { FileOps::undo(nullptr); });
    edit->addSeparator();
    add(edit, tr("Paste Item"), key("Ctrl+V"), [] { FileOps::paste(nullptr, desktopDir()); });

    QMenu *view = menu(tr("View"));
    QMenu *look = view->addMenu(tr("Appearance"));
    auto *group = new QActionGroup(look);
    const QPair<Theme::Mode, QString> looks[] = {{Theme::Auto, tr("Automatic")}, {Theme::Light, tr("Light")},
                                                 {Theme::Dark, tr("Dark")}};
    for (const auto &l : looks) {
        const Theme::Mode mode = l.first;
        QAction *a = add(look, l.second, K(), [mode] { Theme::instance().setMode(mode); });
        a->setCheckable(true);
        a->setChecked(Theme::instance().mode() == mode);
        group->addAction(a);
        connect(&Theme::instance(), &Theme::changed, a, [a, mode] { a->setChecked(Theme::instance().mode() == mode); });
    }

    QMenu *go = menu(tr("Go"));
    add(go, (Theme::mojave() ? tr("Recents") : tr("All My Files")), key("Ctrl+Shift+F"), [this] {
        if (FinderWindow *w = m_open(QDir::homePath()))
            w->navigate({FinderWindow::Location::Recents, QString(), QString(), 1});
    });
    add(go, tr("Documents"), key("Ctrl+Shift+O"), openLocation(QStandardPaths::DocumentsLocation));
    add(go, tr("Desktop"), key("Ctrl+Shift+D"), openLocation(QStandardPaths::DesktopLocation));
    add(go, tr("Downloads"), key("Ctrl+Alt+L"), openLocation(QStandardPaths::DownloadLocation));
    add(go, tr("Home"), key("Ctrl+Shift+H"), open(QDir::homePath()));
    add(go, tr("Computer"), key("Ctrl+Shift+C"), open(QStringLiteral("/")));
    add(go, tr("Network"), key("Ctrl+Shift+K"), open(QStringLiteral("/run/user/%1/gvfs").arg(getuid())));
    add(go, tr("Applications"), key("Ctrl+Shift+A"), [this] { m_open(FileUtil::applicationsPath()); });
    add(go, tr("Trash"), K(), [this] {
        QDir().mkpath(FileUtil::trashFilesPath());
        m_open(FileUtil::trashFilesPath());
    });
    go->addSeparator();
    m_recent = go->addMenu(tr("Recent Folders"));
    go->addSeparator();
    add(go, tr("Go to Folder…"), key("Ctrl+Shift+G"), [this] {
        bool ok = false;
        QString target = Alerts::getText(nullptr, tr("Go to Folder"), tr("Go to the folder:"), QDir::homePath(), &ok).trimmed();
        if (!ok || target.isEmpty())
            return;
        if (target.startsWith(QLatin1Char('~')))
            target = QDir::homePath() + target.mid(1);
        if (QDir::isRelativePath(target))
            target = QDir::home().filePath(target);
        if (QFileInfo(target).exists())
            m_open(QFileInfo(target).isDir() ? target : QFileInfo(target).absoluteFilePath());
        else
            Alerts::warning(nullptr, tr("The folder can’t be found."));
    });
    add(go, tr("Connect to Server…"), key("Ctrl+K"), [this] {
        auto *dlg = new ConnectDialog(nullptr);
        connect(dlg, &ConnectDialog::connected, this, [this](const QString &mount) { m_open(mount); });
        dlg->show();
    });

    QMenu *window = menu(tr("Window"));
    add(window, tr("Bring All to Front"), K(), [] {
        for (FinderWindow *w : FinderWindow::windows()) {
            w->showNormal();
            w->raise();
        }
    });
    window->addSeparator();
    m_windows = window;

    QMenu *help = menu(tr("Help"));
    add(help, tr("%1 Help").arg(appName), key("F1"), [] { Panels::showHelp(nullptr); });

    refreshDynamic();
    m_poll.setInterval(1500);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        refreshDynamic();
        syncHardDiskIcon();
    });
    m_poll.start();
}

DesktopMenu::~DesktopMenu()
{
    qDeleteAll(m_menus);
}

QMenu *DesktopMenu::menu(const QString &title)
{
    auto *m = new QMenu(title);
    m_menus << m;
    return m;
}

void DesktopMenu::refreshDynamic()
{
    const QStringList recent = QSettings().value(QStringLiteral("Go/RecentFolders")).toStringList();
    const QString recentKey = recent.join(QLatin1Char('\n'));
    if (recentKey != m_recentKey) {
        m_recentKey = recentKey;
        m_recent->clear();
        for (const QString &p : recent) {
            if (!QFileInfo(p).isDir())
                continue;
            const QFileInfo fi(p);
            QAction *a = m_recent->addAction(FileUtil::displayName(fi));
            connect(a, &QAction::triggered, this, [this, p] { m_open(p); });
        }
        m_recent->addSeparator();
        QAction *clear = m_recent->addAction(tr("Clear Menu"));
        connect(clear, &QAction::triggered, this, [this] {
            QSettings().remove(QStringLiteral("Go/RecentFolders"));
            refreshDynamic();
        });
    }

    QStringList titles;
    const QList<FinderWindow *> wins = FinderWindow::windows();
    for (FinderWindow *w : wins)
        titles << w->windowTitle();
    const QString windowsKey = titles.join(QLatin1Char('\n'));
    if (windowsKey != m_windowsKey) {
        m_windowsKey = windowsKey;
        const QList<QAction *> all = m_windows->actions();
        bool after = false;
        for (QAction *a : all) {
            if (after)
                delete a;
            else if (a->isSeparator())
                after = true;
        }
        for (FinderWindow *w : wins) {
            QPointer<FinderWindow> target(w);
            QAction *a = m_windows->addAction(w->windowTitle());
            connect(a, &QAction::triggered, this, [target] {
                if (target) {
                    target->showNormal();
                    target->raise();
                    target->activateWindow();
                }
            });
        }
    }

    const auto templates = FileOps::documentTemplates();
    QStringList names;
    for (const auto &t : templates)
        names << t.title;
    const QString templatesKey = names.join(QLatin1Char('\n'));
    if (templatesKey != m_templatesKey) {
        m_templatesKey = templatesKey;
        m_newDocument->clear();
        for (int i = 0; i < templates.size(); ++i) {
            if (i == 2)
                m_newDocument->addSeparator();
            const FileOps::DocTemplate t = templates[i];
            QAction *a = m_newDocument->addAction(t.title);
            connect(a, &QAction::triggered, this, [t] { FileOps::newDocument(nullptr, desktopDir(), t); });
        }
    }
}

void DesktopMenu::syncHardDiskIcon()
{
    QSettings s;
    const bool show = s.value(QStringLiteral("General/ShowHardDisksOnDesktop"), true).toBool();
    const QString dir = desktopDir();
    if (dir.isEmpty() || dir == QDir::homePath())
        return;
    const QString path = QDir(dir).filePath(QStringLiteral("Macintosh HD.desktop"));
    const bool placed = s.value(QStringLiteral("General/HardDiskIconPlaced"), false).toBool();
    if (!show) {
        if (QFile::exists(path))
            QFile::remove(path);
        s.setValue(QStringLiteral("General/HardDiskIconPlaced"), false);
        return;
    }
    const QString name = FileUtil::rootDiskName();
    const QString icon = FileUtil::hardDiskIcon();
    if (placed && !QFile::exists(path))
        return;
    QFile f(path);
    if (f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString text = QString::fromUtf8(f.readAll());
        if (text.contains(QStringLiteral("\nName=") + name + QLatin1Char('\n'))
            && text.contains(QStringLiteral("\nIcon=") + icon + QLatin1Char('\n')))
            return;
        f.close();
    }
    QDir().mkpath(dir);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return;
    QTextStream out(&f);
    out << "[Desktop Entry]\n"
        << "Type=Application\n"
        << "Name=" << name << "\n"
        << "Comment=" << QApplication::translate("Finder", "The startup disk") << "\n"
        << "Icon=" << icon << "\n"
        << "Exec=mavernix-finder /\n"
        << "Terminal=false\n"
        << "NoDisplay=true\n";
    f.close();
    QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeUser);
    s.setValue(QStringLiteral("General/HardDiskIconPlaced"), true);
}
