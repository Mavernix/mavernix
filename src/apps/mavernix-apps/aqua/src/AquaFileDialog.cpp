#include "AquaFileDialog.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QWidget>

#ifdef HAVE_DBUS
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QEventLoop>
#include <QPointer>

struct AquaFilterRule {
    uint type;
    QString pattern;
};
struct AquaFilterSpec {
    QString name;
    QList<AquaFilterRule> rules;
};
Q_DECLARE_METATYPE(AquaFilterRule)
Q_DECLARE_METATYPE(AquaFilterSpec)

QDBusArgument &operator<<(QDBusArgument &a, const AquaFilterRule &r)
{
    a.beginStructure();
    a << r.type << r.pattern;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, AquaFilterRule &r)
{
    a.beginStructure();
    a >> r.type >> r.pattern;
    a.endStructure();
    return a;
}
QDBusArgument &operator<<(QDBusArgument &a, const AquaFilterSpec &f)
{
    a.beginStructure();
    a << f.name << f.rules;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, AquaFilterSpec &f)
{
    a.beginStructure();
    a >> f.name >> f.rules;
    a.endStructure();
    return a;
}
#endif

namespace Aqua {
namespace {
enum Kind { OpenOne, OpenMany, Save, Folder };

#ifdef HAVE_DBUS
const char kService[] = "org.freedesktop.impl.portal.desktop.mavernix";
const char kPath[] = "/org/freedesktop/portal/desktop";
const char kIface[] = "org.freedesktop.impl.portal.FileChooser";

QList<AquaFilterSpec> parseFilters(const QString &filter)
{
    QList<AquaFilterSpec> out;
    static const QRegularExpression re(QStringLiteral("^(.*)\\(([^()]*)\\)\\s*$"));
    for (const QString &entry : filter.split(QStringLiteral(";;"), Qt::SkipEmptyParts)) {
        AquaFilterSpec f;
        QString globs;
        const auto m = re.match(entry.trimmed());
        if (m.hasMatch()) {
            f.name = m.captured(1).trimmed();
            globs = m.captured(2);
        } else {
            f.name = entry.trimmed();
            globs = entry;
        }
        for (const QString &g : globs.split(QLatin1Char(' '), Qt::SkipEmptyParts))
            f.rules.append({0, g});
        if (f.name.isEmpty())
            f.name = globs.trimmed();
        if (!f.rules.isEmpty())
            out << f;
    }
    return out;
}

QByteArray bytePath(const QString &p)
{
    QByteArray b = QFile::encodeName(p);
    b.append('\0');
    return b;
}

bool finderPanelAvailable()
{
    if (qEnvironmentVariableIsSet("MAVERNIX_QT_DIALOGS"))
        return false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    const QString name = QString::fromLatin1(kService);
    if (bus.interface()->isServiceRegistered(name).value())
        return true;
    const QDBusReply<QStringList> act = bus.interface()->call(QStringLiteral("ListActivatableNames"));
    return act.isValid() && act.value().contains(name);
}

bool finderPanel(Kind kind, QWidget *parent, const QString &caption, const QString &dir, const QString &filter,
                 QString *selectedFilter, QStringList &out)
{
    static bool registered = false;
    if (!registered) {
        qDBusRegisterMetaType<AquaFilterRule>();
        qDBusRegisterMetaType<QList<AquaFilterRule>>();
        qDBusRegisterMetaType<AquaFilterSpec>();
        qDBusRegisterMetaType<QList<AquaFilterSpec>>();
        registered = true;
    }
    if (!finderPanelAvailable())
        return false;

    QVariantMap options;
    options.insert(QStringLiteral("modal"), true);
    const QList<AquaFilterSpec> filters = parseFilters(filter);
    if (!filters.isEmpty() && kind != Folder) {
        options.insert(QStringLiteral("filters"), QVariant::fromValue(filters));
        int cur = 0;
        if (selectedFilter && !selectedFilter->isEmpty()) {
            const QList<AquaFilterSpec> want = parseFilters(*selectedFilter);
            for (int i = 0; i < filters.size() && !want.isEmpty(); ++i)
                if (filters[i].name == want.first().name)
                    cur = i;
        }
        options.insert(QStringLiteral("current_filter"), QVariant::fromValue(filters[cur]));
    }
    QString folder = dir, name;
    if (!dir.isEmpty() && !QFileInfo(dir).isDir()) {
        const QFileInfo fi(dir);
        folder = fi.absolutePath();
        name = fi.fileName();
    }
    if (!folder.isEmpty() && QFileInfo(folder).isDir())
        options.insert(QStringLiteral("current_folder"), bytePath(QFileInfo(folder).absoluteFilePath()));
    if (kind == Save) {
        options.insert(QStringLiteral("current_name"), name.isEmpty() ? QObject::tr("Untitled") : name);
    } else {
        options.insert(QStringLiteral("multiple"), kind == OpenMany);
        options.insert(QStringLiteral("directory"), kind == Folder);
        if (kind == Folder)
            options.insert(QStringLiteral("accept_label"), QObject::tr("Choose"));
    }

    QWidget *win = parent ? parent->window() : QApplication::activeWindow();
    QString parentId;
    if (win && QGuiApplication::platformName() == QLatin1String("xcb"))
        parentId = QStringLiteral("x11:%1").arg(quint64(win->winId()), 0, 16);

    static int serial = 0;
    const QString handle = QStringLiteral("/org/freedesktop/portal/desktop/request/mavernix_%1/aqua%2")
                               .arg(QCoreApplication::applicationPid())
                               .arg(++serial);
    const QString method = kind == Save ? QStringLiteral("SaveFile") : QStringLiteral("OpenFile");
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QString::fromLatin1(kIface), method);
    msg << QVariant::fromValue(QDBusObjectPath(handle)) << QCoreApplication::applicationName() << parentId << caption
        << options;

    QPointer<QWidget> guard = win;
    const bool wasEnabled = win && win->isEnabled();
    if (win)
        win->setEnabled(false);
    QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(msg, 24 * 60 * 60 * 1000);
    QDBusPendingCallWatcher watcher(pending);
    QEventLoop loop;
    QObject::connect(&watcher, &QDBusPendingCallWatcher::finished, &loop, &QEventLoop::quit);
    loop.exec(QEventLoop::DialogExec);
    if (guard && wasEnabled) {
        guard->setEnabled(true);
        guard->activateWindow();
    }

    const QDBusMessage reply = pending.reply();
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2)
        return false;
    out.clear();
    if (reply.arguments().at(0).toUInt() != 0)
        return true;
    const QVariantMap results = qdbus_cast<QVariantMap>(reply.arguments().at(1));
    for (const QString &uri : results.value(QStringLiteral("uris")).toStringList()) {
        const QUrl u(uri);
        out << (u.isLocalFile() ? u.toLocalFile() : uri);
    }
    if (selectedFilter && results.contains(QStringLiteral("current_filter"))) {
        const QVariant v = results.value(QStringLiteral("current_filter"));
        if (v.canConvert<QDBusArgument>()) {
            AquaFilterSpec spec;
            v.value<QDBusArgument>() >> spec;
            for (const QString &entry : filter.split(QStringLiteral(";;"), Qt::SkipEmptyParts))
                if (entry.trimmed().startsWith(spec.name))
                    *selectedFilter = entry;
        }
    }
    return true;
}
#endif
}

QString getOpenFileName(QWidget *parent, const QString &caption, const QString &dir, const QString &filter,
                        QString *selectedFilter, QFileDialog::Options options)
{
#ifdef HAVE_DBUS
    QStringList out;
    if (finderPanel(OpenOne, parent, caption, dir, filter, selectedFilter, out))
        return out.value(0);
#endif
    return QFileDialog::getOpenFileName(parent, caption, dir, filter, selectedFilter, options);
}

QStringList getOpenFileNames(QWidget *parent, const QString &caption, const QString &dir, const QString &filter,
                             QString *selectedFilter, QFileDialog::Options options)
{
#ifdef HAVE_DBUS
    QStringList out;
    if (finderPanel(OpenMany, parent, caption, dir, filter, selectedFilter, out))
        return out;
#endif
    return QFileDialog::getOpenFileNames(parent, caption, dir, filter, selectedFilter, options);
}

QString getSaveFileName(QWidget *parent, const QString &caption, const QString &dir, const QString &filter,
                        QString *selectedFilter, QFileDialog::Options options)
{
#ifdef HAVE_DBUS
    QStringList out;
    if (finderPanel(Save, parent, caption, dir, filter, selectedFilter, out))
        return out.value(0);
#endif
    return QFileDialog::getSaveFileName(parent, caption, dir, filter, selectedFilter, options);
}

QString getExistingDirectory(QWidget *parent, const QString &caption, const QString &dir, QFileDialog::Options options)
{
#ifdef HAVE_DBUS
    QStringList out;
    if (finderPanel(Folder, parent, caption, dir, QString(), nullptr, out))
        return out.value(0);
#endif
    return QFileDialog::getExistingDirectory(parent, caption, dir, options);
}
}
