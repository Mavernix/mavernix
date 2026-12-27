#include "FileUtil.h"
#include <QFileInfo>

#include "AlbumArt.h"
#include "Theme.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QIcon>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMimeDatabase>
#include <QMutex>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStyle>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThreadPool>
#include <QUrl>

#include <unistd.h>

#include <sys/types.h>
#include <sys/xattr.h>

namespace FileUtil {
static QMimeDatabase &mimeDb()
{
    static QMimeDatabase db;
    return db;
}

bool isDesktopFile(const QString &path)
{
    return path.endsWith(QLatin1String(".desktop"));
}

static DesktopEntry parseDesktop(const QString &path)
{
    DesktopEntry e;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return e;
    const QString loc = QLocale::system().name();
    const QString lang = loc.section(QLatin1Char('_'), 0, 0);
    QString nameLoc, nameLang;
    bool inEntry = false;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            inEntry = line == QLatin1String("[Desktop Entry]");
            continue;
        }
        if (!inEntry || line.startsWith(QLatin1Char('#')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("Name"))
            e.name = value;
        else if (key == QLatin1String("Name[") + loc + QLatin1Char(']'))
            nameLoc = value;
        else if (key == QLatin1String("Name[") + lang + QLatin1Char(']'))
            nameLang = value;
        else if (key == QLatin1String("Icon"))
            e.icon = value;
        else if (key == QLatin1String("Exec"))
            e.exec = value;
        else if (key == QLatin1String("Type"))
            e.type = value;
        else if (key == QLatin1String("URL"))
            e.url = value;
        else if (key == QLatin1String("StartupWMClass"))
            e.wmClass = value;
        else if (key == QLatin1String("Path"))
            e.workDir = value;
        else if (key == QLatin1String("Terminal"))
            e.terminal = value == QLatin1String("true");
        else if (key == QLatin1String("NoDisplay") || key == QLatin1String("Hidden"))
            e.noDisplay = e.noDisplay || value == QLatin1String("true");
    }
    if (!nameLoc.isEmpty())
        e.name = nameLoc;
    else if (!nameLang.isEmpty())
        e.name = nameLang;
    e.valid = !e.name.isEmpty();
    return e;
}

DesktopEntry desktopEntry(const QString &path)
{
    struct Cached {
        QDateTime mtime;
        DesktopEntry entry;
    };
    static QHash<QString, Cached> cache;
    static QMutex lock;
    const QDateTime mtime = QFileInfo(path).lastModified();
    QMutexLocker locker(&lock);
    auto it = cache.find(path);
    if (it != cache.end() && it->mtime == mtime)
        return it->entry;
    Cached c{mtime, parseDesktop(path)};
    cache.insert(path, c);
    return c.entry;
}

QString rootDiskName()
{
    return QSettings().value(QStringLiteral("Sidebar/RootDiskName"), QStringLiteral("Macintosh HD")).toString();
}

static QString mavernixAppIconChoice(const QString &id)
{
    static QElapsedTimer age;
    static QString cachedId, cached;
    if (age.isValid() && age.elapsed() < 2000 && cachedId == id)
        return cached;
    age.start();
    cachedId = id;
    cached.clear();
    const QStringList roots = {
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mavernix"),
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/mavernix"),
        QDir::homePath() + QStringLiteral("/.local/state/mavernix")};
    QDateTime newest;
    for (const QString &root : roots) {
        QDirIterator it(root, {QStringLiteral("*.json")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            const QFileInfo fi(path);
            if (fi.size() > 4 * 1024 * 1024 || (newest.isValid() && fi.lastModified() <= newest))
                continue;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const QJsonValue table = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("app_icons"));
            if (!table.isObject())
                continue;
            newest = fi.lastModified();
            cached = table.toObject().value(id).toString();
        }
    }
    return cached;
}

static bool iconUsable(const QString &icon)
{
    if (icon.isEmpty())
        return false;
    return icon.startsWith(QLatin1Char('/')) ? QFileInfo(icon).isFile() : QIcon::hasThemeIcon(icon);
}

QString hardDiskIconChoice()
{
    const QString chosen = mavernixAppIconChoice(QStringLiteral("mavernix-startup-disk"));
    return iconUsable(chosen) ? chosen : QString();
}

QString hardDiskIcon()
{
    const QString system = hardDiskIconChoice();
    if (!system.isEmpty())
        return system;
    const QString own = QSettings().value(QStringLiteral("General/HardDiskIcon")).toString();
    if (iconUsable(own))
        return own;
    if (iconUsable(QStringLiteral("mavernix-startup-disk")))
        return QStringLiteral("mavernix-startup-disk");
    return QStringLiteral("drive-harddisk");
}

QSet<QString> hiddenNames(const QString &dir)
{
    struct Entry {
        QDateTime stamp;
        QSet<QString> names;
    };
    static QHash<QString, Entry> cache;
    const QFileInfo fi(dir + QStringLiteral("/.hidden"));
    if (!fi.exists())
        return {};
    Entry &e = cache[dir];
    if (e.stamp != fi.lastModified()) {
        e.stamp = fi.lastModified();
        e.names.clear();
        QFile f(fi.filePath());
        if (f.open(QIODevice::ReadOnly))
            for (const QByteArray &l : f.readAll().split('\n'))
                if (!l.trimmed().isEmpty())
                    e.names.insert(QString::fromUtf8(l.trimmed()));
    }
    return e.names;
}

bool isListedHidden(const QString &path)
{
    const QFileInfo fi(path);
    return hiddenNames(fi.absolutePath()).contains(fi.fileName());
}

void setListedHidden(const QStringList &paths, bool hidden)
{
    QHash<QString, QStringList> byDir;
    for (const QString &p : paths)
        byDir[QFileInfo(p).absolutePath()] << QFileInfo(p).fileName();
    for (auto it = byDir.begin(); it != byDir.end(); ++it) {
        QStringList names = QStringList(hiddenNames(it.key()).values());
        for (const QString &n : it.value()) {
            names.removeAll(n);
            if (hidden)
                names << n;
        }
        names.sort();
        const QString file = it.key() + QStringLiteral("/.hidden");
        if (names.isEmpty()) {
            QFile::remove(file);
            continue;
        }
        QFile f(file);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write((names.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    }
}

QString applicationsPath()
{
    return QSettings()
        .value(QStringLiteral("Sidebar/ApplicationsPath"), QStringLiteral("/usr/share/applications"))
        .toString();
}

QString trashFilesPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/files");
}

QString trashInfoPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/info");
}

QString pathForLocation(const QString &location)
{
    const QUrl url(location);
    const QString scheme = url.scheme().toLower();
    if (url.isLocalFile())
        return url.toLocalFile();
    if (scheme == QLatin1String("trash")) {
        QDir().mkpath(trashFilesPath());
        const QString inside = url.path().section(QLatin1Char('/'), 1, -1, QString::SectionSkipEmpty);
        return inside.isEmpty() ? trashFilesPath() : QDir(trashFilesPath()).filePath(inside);
    }
    if (scheme == QLatin1String("computer") || scheme == QLatin1String("root"))
        return QStringLiteral("/");
    if (scheme == QLatin1String("network"))
        return QStringLiteral("/run/user/%1/gvfs").arg(getuid());
    if (!scheme.isEmpty() && scheme.size() > 1)
        return QString();
    return location;
}

bool isInTrash(const QString &path)
{
    const QString t = trashFilesPath();
    return path == t || path.startsWith(t + QLatin1Char('/'));
}

QString displayName(const QFileInfo &fi)
{
    const QString path = fi.absoluteFilePath();
    if (path == QLatin1String("/"))
        return rootDiskName();
    if (path == trashFilesPath())
        return QApplication::translate("Finder", "Trash");
    if (isDesktopFile(path) && fi.isFile()) {
        const DesktopEntry e = desktopEntry(path);
        if (e.valid)
            return e.name;
    }
    if (!prefs().showExtensions && fi.isFile()) {
        const QString n = fi.fileName();
        const int dot = n.lastIndexOf(QLatin1Char('.'));
        if (dot > 0)
            return n.left(dot);
    }
    return fi.fileName();
}

static QMimeType mimeFor(const QFileInfo &fi)
{
    static QHash<QString, QMimeType> bySuffix;
    const QString suffix = fi.suffix().toLower();
    if (!suffix.isEmpty()) {
        auto it = bySuffix.constFind(suffix);
        if (it != bySuffix.constEnd())
            return *it;
        const QMimeType t = mimeDb().mimeTypeForFile(fi, QMimeDatabase::MatchExtension);
        bySuffix.insert(suffix, t);
        return t;
    }
    return mimeDb().mimeTypeForFile(fi, QMimeDatabase::MatchExtension);
}

QString mimeName(const QFileInfo &fi)
{
    if (fi.isDir())
        return QStringLiteral("inode/directory");
    return mimeFor(fi).name();
}

QString kind(const QFileInfo &fi)
{
    if (fi.isSymLink() && !fi.exists())
        return QApplication::translate("Finder", "Alias");
    if (fi.isDir())
        return fi.absoluteFilePath() == QLatin1String("/") ? QApplication::translate("Finder", "Volume")
                                                           : QApplication::translate("Finder", "Folder");
    if (isDesktopFile(fi.fileName()))
        return QApplication::translate("Finder", "Application");
    const QMimeType t = mimeFor(fi);
    if (t.isDefault())
        return fi.isExecutable() ? QApplication::translate("Finder", "Unix executable File")
                                 : QApplication::translate("Finder", "Document");
    QString k = t.comment();
    if (!k.isEmpty())
        k[0] = k[0].toUpper();
    return k;
}

static QHash<QString, QIcon> &iconCache()
{
    static QHash<QString, QIcon> cache;
    return cache;
}

QIcon themeIcon(const QString &name, const QString &fallback)
{
    QHash<QString, QIcon> &cache = iconCache();
    const QString key = name + QLatin1Char('|') + fallback;
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return *it;
    QIcon icon;
    if (name.startsWith(QLatin1Char('/')))
        icon = QIcon(name);
    else if (!name.isEmpty() && QIcon::hasThemeIcon(name))
        icon = QIcon::fromTheme(name);
    if (icon.isNull() && !fallback.isEmpty() && QIcon::hasThemeIcon(fallback))
        icon = QIcon::fromTheme(fallback);
    if (icon.isNull())
        icon = QApplication::style()->standardIcon(fallback.startsWith(QLatin1String("folder")) ? QStyle::SP_DirIcon
                                                                                               : QStyle::SP_FileIcon);
    cache.insert(key, icon);
    return icon;
}

QIcon appIcon(const QString &desktopPath)
{
    const DesktopEntry e = desktopEntry(desktopPath);
    if (!e.icon.isEmpty() && !e.icon.startsWith(QLatin1Char('/')) && QIcon::hasThemeIcon(e.icon))
        return themeIcon(e.icon, QStringLiteral("application-x-executable"));
    QStringList names;
    const QString id = QFileInfo(desktopPath).completeBaseName();
    names << id << id.toLower() << id.section(QLatin1Char('.'), -1).toLower();
    if (!e.wmClass.isEmpty())
        names << e.wmClass << e.wmClass.toLower();
    names << e.name.toLower().replace(QLatin1Char(' '), QLatin1Char('-'));
    const QStringList cmd = QProcess::splitCommand(e.exec);
    static const QStringList wrappers = {QStringLiteral("env"), QStringLiteral("sh"), QStringLiteral("bash"),
                                         QStringLiteral("flatpak"), QStringLiteral("snap"), QStringLiteral("python3")};
    if (!cmd.isEmpty() && !wrappers.contains(QFileInfo(cmd.first()).fileName()))
        names << QFileInfo(cmd.first()).fileName().toLower();
    for (const QString &n : names)
        if (!n.isEmpty() && QIcon::hasThemeIcon(n))
            return themeIcon(n, QStringLiteral("application-x-executable"));
    return themeIcon(e.icon, QStringLiteral("application-x-executable"));
}

static QString specialFolderIcon(const QString &path)
{
    static QHash<QString, QString> map;
    if (map.isEmpty()) {
        auto add = [](QStandardPaths::StandardLocation l, const char *icon) {
            const QString p = QStandardPaths::writableLocation(l);
            if (!p.isEmpty() && p != QDir::homePath())
                map.insert(p, QString::fromLatin1(icon));
        };
        add(QStandardPaths::DesktopLocation, "user-desktop");
        add(QStandardPaths::DocumentsLocation, "folder-documents");
        add(QStandardPaths::DownloadLocation, "folder-download");
        add(QStandardPaths::MusicLocation, "folder-music");
        add(QStandardPaths::PicturesLocation, "folder-pictures");
        add(QStandardPaths::MoviesLocation, "folder-videos");
        map.insert(QDir::homePath(), QStringLiteral("user-home"));
        map.insert(trashFilesPath(), QStringLiteral("user-trash"));
    }
    if (path == QLatin1String("/"))
        return hardDiskIcon();
    return map.value(path);
}

static QHash<QString, QIcon> &artFolderCache()
{
    static QHash<QString, QIcon> cache;
    return cache;
}

static QIcon artFolderIcon(const QString &path)
{
    static QHash<QString, QString> names;
    if (names.isEmpty()) {
        const QString home = QDir::homePath();
        auto add = [](QStandardPaths::StandardLocation l, const char *name) {
            const QString p = QStandardPaths::writableLocation(l);
            if (!p.isEmpty() && p != QDir::homePath())
                names.insert(p, QString::fromLatin1(name));
        };
        add(QStandardPaths::DesktopLocation, "desktop");
        add(QStandardPaths::DocumentsLocation, "documents");
        add(QStandardPaths::DownloadLocation, "downloads");
        add(QStandardPaths::MusicLocation, "music");
        add(QStandardPaths::PicturesLocation, "pictures");
        add(QStandardPaths::MoviesLocation, "movies");
        names.insert(home, QStringLiteral("home"));
        for (const char *n : {"Public", "Sites", "Library", "Applications"})
            names.insert(home + QLatin1Char('/') + QLatin1String(n), QString::fromLatin1(n).toLower());
        names.insert(QStringLiteral("/Applications"), QStringLiteral("applications"));
    }
    static const char *const designs[] = {"sl", "mav", "moj"};
    const QString design = QString::fromLatin1(designs[qBound(0, Theme::design(), 2)]);
    const QString name = names.value(path, QStringLiteral("generic"));
    QHash<QString, QIcon> &cache = artFolderCache();
    const bool dull = Theme::mojave() && Theme::dark();
    const QString key = design + QLatin1Char('-') + name + (dull ? QStringLiteral("-dark") : QString());
    auto it = cache.find(key);
    if (it == cache.end()) {
        QIcon icon;
        const QString base = QStringLiteral("finder/art/%1-folder-%2").arg(design, name);
        for (const QString &rel : {base + QStringLiteral(".png"), base + QStringLiteral("@2x.png")}) {
            const QString file = Theme::assetPath(rel);
            if (file.isEmpty())
                continue;
            QImage im(file);
            if (im.isNull())
                continue;
            if (dull) {
                im = im.convertToFormat(QImage::Format_ARGB32);
                for (int y = 0; y < im.height(); ++y) {
                    auto *line = reinterpret_cast<QRgb *>(im.scanLine(y));
                    for (int x = 0; x < im.width(); ++x) {
                        const QRgb c = line[x];
                        auto mix = [](int v) { return (v * 7 + 100 * 3) / 10; };
                        line[x] = qRgba(mix(qRed(c)), mix(qGreen(c)), mix(qBlue(c)), qAlpha(c));
                    }
                }
            }
            QPixmap pm = QPixmap::fromImage(im);
            pm.setDevicePixelRatio(file.endsWith(QLatin1String("@2x.png")) ? 2 : 1);
            icon.addPixmap(pm);
        }
        it = cache.insert(key, icon);
    }
    return *it;
}

QIcon icon(const QFileInfo &fi)
{
    if (fi.isDir() && fi.absoluteFilePath() != QLatin1String("/") && fi.absoluteFilePath() != trashFilesPath()) {
        const QIcon art = artFolderIcon(fi.absoluteFilePath());
        if (!art.isNull())
            return art;
    }
    if (fi.isDir()) {
        const QString special = specialFolderIcon(fi.absoluteFilePath());
        return themeIcon(special.isEmpty() ? QStringLiteral("folder") : special, QStringLiteral("folder"));
    }
    if (isDesktopFile(fi.fileName()) && desktopEntry(fi.absoluteFilePath()).valid)
        return appIcon(fi.absoluteFilePath());
    const QMimeType t = mimeFor(fi);
    if (t.isDefault() && fi.isExecutable())
        return themeIcon(QStringLiteral("application-x-executable"), QStringLiteral("text-x-generic"));
    QString fallback = t.genericIconName();
    if (fallback.isEmpty() || !QIcon::hasThemeIcon(fallback))
        fallback = QStringLiteral("text-x-generic");
    return themeIcon(t.iconName(), fallback);
}

QString sizeString(qint64 bytes)
{
    const QLocale loc = QLocale::system();
    if (bytes < 0)
        return QStringLiteral("--");
    if (bytes == 0)
        return QApplication::translate("Finder", "Zero bytes");
    if (bytes < 1000)
        return QApplication::translate("Finder", "%1 bytes").arg(bytes);
    const double kb = bytes / 1000.0;
    if (kb < 999.5)
        return QStringLiteral("%1 KB").arg(qRound(kb));
    const double mb = kb / 1000.0;
    if (mb < 999.95)
        return QStringLiteral("%1 MB").arg(loc.toString(mb, 'f', 1));
    const double gb = mb / 1000.0;
    if (gb < 999.995)
        return QStringLiteral("%1 GB").arg(loc.toString(gb, 'f', 2));
    return QStringLiteral("%1 TB").arg(loc.toString(gb / 1000.0, 'f', 2));
}

QString dateString(const QDateTime &dt, int style)
{
    if (!dt.isValid())
        return QStringLiteral("--");
    const QLocale loc = QLocale::system();
    const QDate d = dt.date();
    const QDate today = QDate::currentDate();
    static const QString timeFormat =
        QLocale::system().timeFormat(QLocale::ShortFormat).remove(QRegularExpression(QStringLiteral("[:.]ss?"))).trimmed();
    const QString time = loc.toString(dt.time(), timeFormat);
    const QString when = style >= 3 ? QString() : QLatin1Char(' ') + time;
    if (d == today && prefs().relativeDates)
        return QApplication::translate("Finder", "Today") + when;
    if (d == today.addDays(-1) && prefs().relativeDates)
        return QApplication::translate("Finder", "Yesterday") + when;
    const bool monthFirst = loc.dateFormat(QLocale::ShortFormat).startsWith(QLatin1Char('M'));
    QString fmt;
    if (style == 0)
        fmt = monthFirst ? QStringLiteral("MMMM d, yyyy") : QStringLiteral("d MMMM yyyy");
    else if (style == 1)
        fmt = monthFirst ? QStringLiteral("MMM d, yyyy") : QStringLiteral("d MMM yyyy");
    else
        fmt = monthFirst ? QStringLiteral("MM/dd/yyyy") : QStringLiteral("dd/MM/yyyy");
    return loc.toString(d, fmt) + when;
}

QString freeSpaceString(const QString &path)
{
    QStorageInfo si(path);
    if (!si.isValid())
        return QString();
    return QApplication::translate("Finder", "%1 available").arg(sizeString(si.bytesAvailable()));
}

namespace {
struct TermSpec {
    const char *exe;
    const char *dirFlag;
    const char *execFlag;
    const char *subcommand;
};
const TermSpec kTerminals[] = {
    {"mavernix-terminal", "--working-directory=", "-e", nullptr},
    {"kitty", "--directory", "", nullptr},
    {"ghostty", "--working-directory=", "-e", nullptr},
    {"alacritty", "--working-directory", "-e", nullptr},
    {"foot", "--working-directory=", "", nullptr},
    {"wezterm", "--cwd", "--", "start"},
    {"konsole", "--workdir", "-e", nullptr},
    {"gnome-terminal", "--working-directory=", "--", nullptr},
    {"kgx", "--working-directory=", "-e", nullptr},
    {"ptyxis", "--working-directory=", "--", nullptr},
    {"xfce4-terminal", "--working-directory=", "-x", nullptr},
    {"mate-terminal", "--working-directory=", "-x", nullptr},
    {"lxterminal", "--working-directory=", "-e", nullptr},
    {"tilix", "--working-directory=", "-e", nullptr},
    {"terminator", "--working-directory=", "-x", nullptr},
    {"st", "-d", "-e", nullptr},
    {"urxvt", "-cd", "-e", nullptr},
    {"x-terminal-emulator", nullptr, "-e", nullptr},
    {"xterm", nullptr, "-e", nullptr},
};

const TermSpec *specFor(const QString &name)
{
    for (const TermSpec &t : kTerminals)
        if (name == QLatin1String(t.exe))
            return &t;
    return nullptr;
}

QString terminalName()
{
    QStringList wanted;
    const QString chosen = QSettings().value(QStringLiteral("Advanced/Terminal")).toString();
    if (!chosen.isEmpty())
        wanted << chosen;
    const QString env = qEnvironmentVariable("TERMINAL");
    if (!env.isEmpty())
        wanted << QFileInfo(QProcess::splitCommand(env).value(0)).fileName();
    QStringList lists;
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation)) {
        for (const QString &desk : qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower().split(QLatin1Char(':'), Qt::SkipEmptyParts))
            lists << dir + QLatin1Char('/') + desk + QStringLiteral("-xdg-terminals.list");
        lists << dir + QStringLiteral("/xdg-terminals.list");
    }
    for (const QString &l : lists) {
        QFile f(l);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        for (QString line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
            line = line.trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char('-')))
                continue;
            line.remove(QStringLiteral(".desktop"));
            wanted << line.section(QLatin1Char('.'), -1).section(QLatin1Char(':'), 0, 0).toLower();
        }
    }
    QProcess gs;
    gs.start(QStringLiteral("gsettings"), {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.default-applications.terminal"), QStringLiteral("exec")});
    if (gs.waitForFinished(800)) {
        const QString exec = QString::fromUtf8(gs.readAllStandardOutput()).trimmed().remove(QLatin1Char('\''));
        if (!exec.isEmpty() && exec != QLatin1String("gnome-terminal"))
            wanted << exec;
    }
    for (const QString &w : wanted)
        if (!w.isEmpty() && !QStandardPaths::findExecutable(w).isEmpty())
            return w;
    for (const TermSpec &t : kTerminals)
        if (!QStandardPaths::findExecutable(QString::fromLatin1(t.exe)).isEmpty())
            return QString::fromLatin1(t.exe);
    return QString();
}

QStringList terminalArgs(const QString &name, const QString &dir, const QStringList &command)
{
    QStringList args;
    const TermSpec *t = specFor(name);
    if (t && t->subcommand)
        args << QString::fromLatin1(t->subcommand);
    if (t && t->dirFlag && !dir.isEmpty()) {
        const QString flag = QString::fromLatin1(t->dirFlag);
        if (flag.endsWith(QLatin1Char('=')))
            args << flag + dir;
        else
            args << flag << dir;
    }
    if (!command.isEmpty()) {
        const QString exec = t ? QString::fromLatin1(t->execFlag) : QStringLiteral("-e");
        if (!exec.isEmpty())
            args << exec;
        args << command;
    }
    return args;
}
}

QStringList installedTerminals()
{
    QStringList out;
    for (const TermSpec &t : kTerminals)
        if (!QStandardPaths::findExecutable(QString::fromLatin1(t.exe)).isEmpty())
            out << QString::fromLatin1(t.exe);
    return out;
}

bool openTerminalTab(const QString &dir)
{
    if (terminalName() != QLatin1String("mavernix-terminal"))
        return openTerminal(dir);
    return QProcess::startDetached(QStandardPaths::findExecutable(QStringLiteral("mavernix-terminal")),
                                   {QStringLiteral("--tab"), QStringLiteral("--working-directory=") + dir}, dir);
}

bool openTerminal(const QString &dir, const QStringList &command)
{
    const QString name = terminalName();
    if (name.isEmpty())
        return false;
    return QProcess::startDetached(QStandardPaths::findExecutable(name), terminalArgs(name, dir, command), dir);
}

bool launch(const QString &desktopPath, const QStringList &files)
{
    const DesktopEntry e = desktopEntry(desktopPath);
    if (!e.valid)
        return false;
    if (e.type == QLatin1String("Link") && !e.url.isEmpty())
        return QDesktopServices::openUrl(QUrl::fromUserInput(e.url));
    if (e.exec.isEmpty())
        return false;

    QStringList args;
    for (const QString &raw : QProcess::splitCommand(e.exec)) {
        if (raw == QLatin1String("%f") || raw == QLatin1String("%u")) {
            if (!files.isEmpty())
                args << (raw == QLatin1String("%u") ? QUrl::fromLocalFile(files.first()).toString() : files.first());
        } else if (raw == QLatin1String("%F") || raw == QLatin1String("%U")) {
            for (const QString &f : files)
                args << (raw == QLatin1String("%U") ? QUrl::fromLocalFile(f).toString() : f);
        } else if (raw == QLatin1String("%i")) {
            if (!e.icon.isEmpty())
                args << QStringLiteral("--icon") << e.icon;
        } else {
            QString a;
            for (int i = 0; i < raw.size(); ++i) {
                if (raw[i] == QLatin1Char('%') && i + 1 < raw.size()) {
                    const QChar code = raw[++i];
                    if (code == QLatin1Char('%'))
                        a += QLatin1Char('%');
                    else if (code == QLatin1Char('c'))
                        a += e.name;
                    else if (code == QLatin1Char('k'))
                        a += desktopPath;
                    continue;
                }
                a += raw[i];
            }
            if (!a.isEmpty())
                args << a;
        }
    }
    if (args.isEmpty())
        return false;
    QString program = args.takeFirst();
    const QString wd = e.workDir.isEmpty() ? QDir::homePath() : e.workDir;
    if (e.terminal)
        return openTerminal(wd, QStringList{program} + args);
    return QProcess::startDetached(program, args, wd);
}

Prefs &prefs()
{
    static Prefs p;
    return p;
}

void loadPrefs()
{
    QSettings s;
    Prefs &p = prefs();
    p.showExtensions = s.value(QStringLiteral("Advanced/ShowExtensions"), true).toBool();
    p.relativeDates = s.value(QStringLiteral("View/RelativeDates"), true).toBool();
    p.foldersFirst = s.value(QStringLiteral("View/FoldersFirst"), false).toBool();
    p.iconPreview = s.value(QStringLiteral("View/IconPreview"), true).toBool();
    p.calculateSizes = s.value(QStringLiteral("View/CalculateSizes"), false).toBool();
    p.springLoading = s.value(QStringLiteral("General/SpringLoading"), true).toBool();
    p.springDelay = qBound(150, s.value(QStringLiteral("General/SpringDelay"), 650).toInt(), 2000);
}

bool isScript(const QFileInfo &fi)
{
    if (!fi.isFile())
        return false;
    const QMimeType t = mimeDb().mimeTypeForFile(fi);
    return t.inherits(QStringLiteral("text/plain")) || t.name().startsWith(QLatin1String("text/")) ||
           t.name() == QLatin1String("application/x-shellscript");
}

bool isProgram(const QFileInfo &fi)
{
    if (!fi.isFile() || !fi.isExecutable() || isDesktopFile(fi.fileName()))
        return false;
    QFile f(fi.absoluteFilePath());
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray head = f.read(4);
        if (head.startsWith("\x7f" "ELF") || head.startsWith("#!"))
            return true;
    }
    return mimeFor(fi).isDefault();
}

bool runProgram(const QString &path, bool inTerminal)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (inTerminal)
        return openTerminal(dir, {path});
    return QProcess::startDetached(path, {}, dir);
}

bool isImage(const QString &path)
{
    return mimeFor(QFileInfo(path)).name().startsWith(QLatin1String("image/"));
}

static QString mavernixUserChoicesPath()
{
    const QString settingsPath = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    if (!settingsPath.isEmpty()) {
        QFile f(settingsPath);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
            const QString p = obj.value(QStringLiteral("user_choices_file")).toString();
            if (!p.isEmpty())
                return p;
        }
    }
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/mavernix/plain.json");
}

bool setDesktopPicture(const QString &path)
{
    bool ok = false;

    const QString choicesPath = mavernixUserChoicesPath();
    if (!choicesPath.isEmpty()) {
        QJsonObject held;
        QFile existing(choicesPath);
        if (existing.open(QIODevice::ReadOnly))
            held = QJsonDocument::fromJson(existing.readAll()).object();
        QJsonObject desktop = held.value(QStringLiteral("desktop")).toObject();
        desktop.insert(QStringLiteral("picture"), path);
        held.insert(QStringLiteral("desktop"), desktop);

        QDir().mkpath(QFileInfo(choicesPath).absolutePath());
        QSaveFile out(choicesPath);
        if (out.open(QIODevice::WriteOnly)
            && out.write(QJsonDocument(held).toJson()) >= 0
            && out.commit()) {
            ok = true;
        }
    }

    const QString gs = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (!gs.isEmpty()) {
        const QString uri = QUrl::fromLocalFile(path).toString();
        const bool gsOk = QProcess::execute(gs, {QStringLiteral("set"), QStringLiteral("org.gnome.desktop.background"),
                                                 QStringLiteral("picture-uri"), uri}) == 0;
        QProcess::execute(gs, {QStringLiteral("set"), QStringLiteral("org.gnome.desktop.background"),
                               QStringLiteral("picture-uri-dark"), uri});
        ok = ok || gsOk;
    }
    return ok;
}

void setDefaultApp(const QString &desktopPath, const QString &forFile)
{
    const QString mime = mimeName(QFileInfo(forFile));
    QProcess::execute(QStringLiteral("xdg-mime"), {QStringLiteral("default"), QFileInfo(desktopPath).fileName(), mime});
}

void open(const QString &path)
{
    if (isDesktopFile(path) && launch(path))
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

static QStringList desktopIdsFor(const QStringList &mimeNames)
{
    QStringList ids;
    auto addFrom = [&](const QString &file, const QStringList &groups) {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return;
        QString group;
        QTextStream in(&f);
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                group = line;
                continue;
            }
            if (!groups.contains(group))
                continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0 || !mimeNames.contains(line.left(eq)))
                continue;
            for (const QString &id : line.mid(eq + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts))
                if (!ids.contains(id))
                    ids << id;
        }
    };
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    addFrom(cfg + QStringLiteral("/mimeapps.list"),
            {QStringLiteral("[Default Applications]"), QStringLiteral("[Added Associations]")});
    for (const QString &cache :
         QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("applications/mimeinfo.cache")))
        addFrom(cache, {QStringLiteral("[MIME Cache]")});
    return ids;
}

QVector<App> appsFor(const QString &path)
{
    const QFileInfo fi(path);
    QStringList mimes;
    if (fi.isDir()) {
        mimes << QStringLiteral("inode/directory");
    } else {
        const QMimeType t = mimeDb().mimeTypeForFile(fi);
        mimes << t.name() << t.allAncestors();
    }
    QVector<App> apps;
    for (const QString &id : desktopIdsFor(mimes)) {
        const QString dp =
            QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("applications/") + id);
        if (dp.isEmpty())
            continue;
        const DesktopEntry e = desktopEntry(dp);
        if (!e.valid || e.exec.isEmpty())
            continue;
        apps.append({dp, e.name, appIcon(dp)});
        if (apps.size() >= 14)
            break;
    }
    return apps;
}

const QVector<TagDef> &tagDefs()
{
    static const QVector<TagDef> defs = {
        {QStringLiteral("Red"), QColor(252, 75, 70)},       {QStringLiteral("Orange"), QColor(253, 156, 48)},
        {QStringLiteral("Yellow"), QColor(253, 214, 56)},   {QStringLiteral("Green"), QColor(84, 200, 76)},
        {QStringLiteral("Blue"), QColor(56, 146, 250)},     {QStringLiteral("Purple"), QColor(196, 110, 226)},
        {QStringLiteral("Gray"), QColor(160, 160, 164)},
    };
    return defs;
}

QColor tagColor(const QString &name)
{
    for (const TagDef &d : tagDefs())
        if (d.name.compare(name, Qt::CaseInsensitive) == 0)
            return d.color;
    return QColor(160, 160, 164);
}

static const char kTagAttr[] = "user.xdg.tags";

QStringList tags(const QString &path)
{
    char buf[1024];
    const QByteArray p = QFile::encodeName(path);
    const ssize_t n = getxattr(p.constData(), kTagAttr, buf, sizeof(buf) - 1);
    if (n <= 0)
        return {};
    return QString::fromUtf8(buf, int(n)).split(QLatin1Char(','), Qt::SkipEmptyParts);
}

bool setTags(const QString &path, const QStringList &t)
{
    const QByteArray p = QFile::encodeName(path);
    if (t.isEmpty())
        return removexattr(p.constData(), kTagAttr) == 0;
    const QByteArray v = t.join(QLatin1Char(',')).toUtf8();
    return setxattr(p.constData(), kTagAttr, v.constData(), size_t(v.size()), 0) == 0;
}

QString uniqueName(const QString &dir, const QString &fileName, bool asCopy)
{
    const QDir d(dir);
    QString base = fileName, ext;
    const bool isDir = QFileInfo(d.filePath(fileName)).isDir();
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    if (!isDir && dot > 0) {
        base = fileName.left(dot);
        ext = fileName.mid(dot);
    }
    const QString stem = asCopy ? base + QApplication::translate("Finder", " copy") : base;
    QString candidate = asCopy ? stem + ext : fileName;
    for (int i = 2; d.exists(candidate) || QFileInfo(d.filePath(candidate)).isSymLink(); ++i)
        candidate = QStringLiteral("%1 %2%3").arg(stem).arg(i).arg(ext);
    return candidate;
}

void clearCaches()
{
    iconCache().clear();
    artFolderCache().clear();
    Thumbnails::instance().clear();
}
}

Thumbnails &Thumbnails::instance()
{
    static Thumbnails *t = new Thumbnails;
    return *t;
}

void Thumbnails::clear()
{
    m_cache.clear();
    m_failed.clear();
}

static QString thumbPath(const QString &uri, const char *flavour)
{
    const QByteArray md5 = QCryptographicHash::hash(uri.toUtf8(), QCryptographicHash::Md5).toHex();
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/thumbnails/") +
           QLatin1String(flavour) + QLatin1Char('/') + QString::fromLatin1(md5) + QStringLiteral(".png");
}

static QImage readPicture(const QString &path);

static bool runThumbProcess(const QString &program, const QStringList &args, int timeoutMs = 8000)
{
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(program, args);
    if (!proc.waitForStarted(3000))
        return false;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

static QImage scaleThumb(QImage img)
{
    if (img.isNull())
        return {};
    if (img.width() > 256 || img.height() > 256)
        img = img.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

static QImage readVideoThumbnail(const QString &path)
{
    QTemporaryDir dir;
    if (!dir.isValid())
        return {};
    const QString out = dir.filePath(QStringLiteral("thumb.png"));

    static const QString thumbBin = QStandardPaths::findExecutable(QStringLiteral("ffmpegthumbnailer"));
    if (!thumbBin.isEmpty()) {
        for (const QString &pct : {QStringLiteral("10"), QStringLiteral("0")}) {
            QFile::remove(out);
            if (runThumbProcess(thumbBin, {QStringLiteral("-i"), path, QStringLiteral("-o"), out,
                                           QStringLiteral("-s"), QStringLiteral("256"),
                                           QStringLiteral("-t"), pct})) {
                const QImage img(out);
                if (!img.isNull())
                    return scaleThumb(img);
            }
        }
    }

    static const QString ffmpegBin = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!ffmpegBin.isEmpty()) {
        const QString vf = QStringLiteral("scale='min(256,iw)':'min(256,ih)':force_original_aspect_ratio=decrease");
        for (const bool seek : {true, false}) {
            QFile::remove(out);
            QStringList args{QStringLiteral("-y"), QStringLiteral("-loglevel"), QStringLiteral("error")};
            if (seek)
                args << QStringLiteral("-ss") << QStringLiteral("1");
            args << QStringLiteral("-i") << path
                 << QStringLiteral("-frames:v") << QStringLiteral("1")
                 << QStringLiteral("-vf") << vf
                 << out;
            if (runThumbProcess(ffmpegBin, args)) {
                const QImage img(out);
                if (!img.isNull())
                    return scaleThumb(img);
            }
        }
    }
    return {};
}

static QImage readPdfThumbnail(const QString &path)
{
    QTemporaryDir dir;
    if (!dir.isValid())
        return {};

    static const QString pdftoppmBin = QStandardPaths::findExecutable(QStringLiteral("pdftoppm"));
    if (!pdftoppmBin.isEmpty()) {
        const QString prefix = dir.filePath(QStringLiteral("page"));
        const QString out = prefix + QStringLiteral(".png");
        if (runThumbProcess(pdftoppmBin, {QStringLiteral("-png"), QStringLiteral("-singlefile"),
                                          QStringLiteral("-f"), QStringLiteral("1"),
                                          QStringLiteral("-l"), QStringLiteral("1"),
                                          QStringLiteral("-scale-to"), QStringLiteral("256"),
                                          path, prefix})) {
            const QImage img(out);
            if (!img.isNull())
                return scaleThumb(img);
        }
    }

    static const QString gsBin = QStandardPaths::findExecutable(QStringLiteral("gs"));
    if (!gsBin.isEmpty()) {
        const QString out = dir.filePath(QStringLiteral("page.png"));
        if (runThumbProcess(gsBin, {QStringLiteral("-dSAFER"), QStringLiteral("-dBATCH"),
                                    QStringLiteral("-dNOPAUSE"), QStringLiteral("-q"),
                                    QStringLiteral("-sDEVICE=png16m"),
                                    QStringLiteral("-dFirstPage=1"), QStringLiteral("-dLastPage=1"),
                                    QStringLiteral("-r72"),
                                    QStringLiteral("-dTextAlphaBits=4"),
                                    QStringLiteral("-dGraphicsAlphaBits=4"),
                                    QStringLiteral("-sOutputFile=") + out, path})) {
            const QImage img(out);
            if (!img.isNull())
                return scaleThumb(img);
        }
    }

    return readPicture(path);
}

static QImage loadThumbnail(const QString &path)
{
    const QFileInfo fi(path);
    const QString uri = QUrl::fromLocalFile(fi.absoluteFilePath()).toString(QUrl::FullyEncoded);
    const QString mtime = QString::number(fi.lastModified().toSecsSinceEpoch());
    for (const char *flavour : {"large", "x-large", "normal"}) {
        QImage img(thumbPath(uri, flavour));
        if (!img.isNull() && img.text(QStringLiteral("Thumb::MTime")) == mtime)
            return img;
    }

    QMimeDatabase db;
    const QString mime = db.mimeTypeForFile(fi, QMimeDatabase::MatchExtension).name();

    QImage img;
    if (AlbumArt::isMusic(path)) {
        img = scaleThumb(AlbumArt::cover(path));
    } else if (mime.startsWith(QLatin1String("video/"))) {
        img = readVideoThumbnail(path);
    } else if (mime == QLatin1String("application/pdf")) {
        if (fi.size() <= 250LL * 1024 * 1024)
            img = readPdfThumbnail(path);
    } else {
        if (fi.size() <= 150LL * 1024 * 1024)
            img = readPicture(path);
    }
    if (img.isNull())
        return {};

    img.setText(QStringLiteral("Thumb::URI"), uri);
    img.setText(QStringLiteral("Thumb::MTime"), mtime);
    const QString out = thumbPath(uri, "large");
    QDir().mkpath(QFileInfo(out).absolutePath());
    QSaveFile save(out);
    if (save.open(QIODevice::WriteOnly)) {
        if (img.save(&save, "PNG"))
            save.commit();
        else
            save.cancelWriting();
    }
    return img;
}

static QImage readPicture(const QString &path)
{
    auto tryRead = [&](bool decideFromContent, bool useScaledSize) -> QImage {
        QImageReader reader(path);
        reader.setDecideFormatFromContent(decideFromContent);
        reader.setAutoTransform(true);
        if (!reader.canRead())
            return {};
        if (useScaledSize) {
            const QSize s = reader.size();
            if (s.isValid() && (s.width() > 256 || s.height() > 256))
                reader.setScaledSize(s.scaled(256, 256, Qt::KeepAspectRatio));
        }
        return reader.read();
    };

    // Prefer content sniffing so misnamed files (e.g. WebP/AVIF saved as .png)
    // still decode; fall back to unscaled read if a plugin rejects setScaledSize.
    QImage img = tryRead(true, true);
    if (img.isNull())
        img = tryRead(true, false);
    if (img.isNull())
        img = tryRead(false, true);
    if (img.isNull())
        img = tryRead(false, false);
    return scaleThumb(img);
}

static QThreadPool *thumbnailPool()
{
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(4);
        return p;
    }();
    return pool;
}

QImage Thumbnails::get(const QString &path)
{
    auto it = m_cache.constFind(path);
    if (it != m_cache.constEnd())
        return *it;
    if (m_pending.contains(path) || m_failed.contains(path))
        return {};
    if (FileUtil::isInTrash(path))
        return {};
    m_pending.insert(path);
    QPointer<Thumbnails> self(this);
    thumbnailPool()->start([self, path] {
        const QImage img = loadThumbnail(path);
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, path, img] {
            if (!self)
                return;
            self->m_pending.remove(path);
            if (img.isNull()) {
                self->m_failed.insert(path);
                return;
            }
            if (self->m_cache.size() > 600)
                self->m_cache.clear();
            self->m_cache.insert(path, img);
            emit self->ready(path);
        }, Qt::QueuedConnection);
    });
    return {};
}
