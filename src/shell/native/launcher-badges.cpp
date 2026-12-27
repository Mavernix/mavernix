#include "launcher-badges.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace
{
// "application://org.example.Mail.desktop", as sent, and "org.example.Mail",
// as the shell names it, are the same program.
QString key_of(const QString& name)
{
    QString key = name.trimmed().toLower();
    const QString scheme = QStringLiteral("application://");
    if (key.startsWith(scheme))
    {
        key = key.mid(scheme.size());
    }
    const QString suffix = QStringLiteral(".desktop");
    if (key.endsWith(suffix))
    {
        key.chop(suffix.size());
    }
    return key;
}

QString kept_path()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    return folder.isEmpty() ? QString() : folder + QStringLiteral("/mavernix-badges.json");
}

// Bus names count from one again on another bus, so what is kept names its bus.
QString bus_id()
{
    const QDBusMessage question = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetId"));
    const QDBusReply<QString> answer = QDBusConnection::sessionBus().call(question, QDBus::Block, 1000);
    return answer.isValid() ? answer.value() : QString();
}
} // namespace

LauncherBadges::LauncherBadges(QObject* parent) : QObject(parent)
{
    QDBusConnection session = QDBusConnection::sessionBus();
    session.connect(QString(), QString(), QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"),
        this, SLOT(onUpdate(QDBusMessage)));
    // Before asking who is still there, so that nobody leaves unnoticed.
    session.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameOwnerChanged"), this,
        SLOT(onOwnerChanged(QString, QString, QString)));
    bus = bus_id();
    takeUp();
}

void LauncherBadges::takeUp()
{
    QFile file(kept_path());
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly))
    {
        return;
    }
    const QJsonObject kept = QJsonDocument::fromJson(file.readAll()).object();
    if (bus.isEmpty() || kept.value(QStringLiteral("bus")).toString() != bus)
    {
        return;
    }
    const QStringList present = QDBusConnection::sessionBus().interface()->registeredServiceNames();
    const QJsonObject held = kept.value(QStringLiteral("badges")).toObject();
    for (auto one = held.begin(); one != held.end(); ++one)
    {
        const QJsonObject badge = one.value().toObject();
        const QString sender = badge.value(QStringLiteral("sender")).toString();
        if (present.contains(sender))
        {
            badges.insert(one.key(), {badge.value(QStringLiteral("count")).toInteger(),
                                         badge.value(QStringLiteral("visible")).toBool(), sender});
        }
    }
}

void LauncherBadges::keep() const
{
    QJsonObject held;
    for (auto one = badges.begin(); one != badges.end(); ++one)
    {
        held.insert(one.key(), QJsonObject{{QStringLiteral("count"), one->count},
                                   {QStringLiteral("visible"), one->visible}, {QStringLiteral("sender"), one->sender}});
    }
    QSaveFile file(kept_path());
    if (!file.fileName().isEmpty() && file.open(QIODevice::WriteOnly))
    {
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("bus"), bus}, {QStringLiteral("badges"), held}}).toJson());
        file.commit();
    }
}

void LauncherBadges::noteChange()
{
    keep();
    current_revision++;
    emit changed();
}

int LauncherBadges::countFor(const QString& entry_id) const
{
    const Badge badge = badges.value(key_of(entry_id));
    return badge.visible ? int(std::clamp<qint64>(badge.count, 0, 100000)) : 0;
}

void LauncherBadges::onUpdate(const QDBusMessage& message)
{
    // Its arguments: the program, and the properties that changed (a{sv}).
    const QList<QVariant> arguments = message.arguments();
    if (arguments.size() < 2 || !arguments.at(1).canConvert<QDBusArgument>())
    {
        return;
    }
    const QString key = key_of(arguments.at(0).toString());
    const QDBusArgument sent = arguments.at(1).value<QDBusArgument>();
    if (key.isEmpty() || sent.currentSignature() != QLatin1String("a{sv}"))
    {
        return;
    }
    QVariantMap properties;
    sent >> properties;

    Badge& badge = badges[key];
    badge.sender = message.service();
    badge.count = properties.value(QStringLiteral("count"), badge.count).toLongLong();
    badge.visible = properties.value(QStringLiteral("count-visible"), badge.visible).toBool();
    noteChange();
}

void LauncherBadges::onOwnerChanged(const QString& name, const QString& old_owner, const QString& new_owner)
{
    Q_UNUSED(old_owner)
    if (!new_owner.isEmpty())
    {
        return;
    }
    const auto gone = badges.removeIf([&name](auto badge) { return badge->sender == name; });
    if (gone > 0)
    {
        noteChange();
    }
}
