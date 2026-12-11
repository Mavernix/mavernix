#include "launcher-badges.hpp"

#include <algorithm>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QUrl>

LauncherBadges::LauncherBadges(QObject* parent)
    : QObject(parent), leaving(QString(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    QDBusConnection::sessionBus().connect(QString(), QString(), QStringLiteral("com.canonical.Unity.LauncherEntry"),
        QStringLiteral("Update"), QStringLiteral("sa{sv}"), this, SLOT(update(QString, QVariantMap, QDBusMessage)));
    connect(&leaving, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString& name) {
        leaving.removeWatchedService(name);
        if (badges.removeIf([&](auto it) { return it.value().sender == name; }) > 0)
        {
            emit countsChanged();
        }
    });
}

QVariantMap LauncherBadges::counts() const
{
    QVariantMap visible;
    for (auto it = badges.cbegin(); it != badges.cend(); ++it)
    {
        if (it->visible && it->count > 0)
        {
            visible.insert(it.key(), it->count);
        }
    }
    return visible;
}

void LauncherBadges::update(const QString& uri, const QVariantMap& properties, const QDBusMessage& message)
{
    const QString prefix = QStringLiteral("application://");
    const QString count_key = QStringLiteral("count");
    const QString visible_key = QStringLiteral("count-visible");
    if (!uri.startsWith(prefix) || (!properties.contains(count_key) && !properties.contains(visible_key)))
    {
        return;
    }

    QString id = QUrl::fromPercentEncoding(uri.mid(prefix.size()).toUtf8());
    if (!id.endsWith(QLatin1String(".desktop"), Qt::CaseInsensitive) || id.contains(QLatin1Char('/')) ||
        id.size() > 256)
    {
        return;
    }
    id.chop(8);
    if (id.isEmpty())
    {
        return;
    }

    auto& badge = badges[id.toLower()];
    const QString sender = message.service();
    if (badge.sender != sender)
    {
        badge = Badge{sender};
        if (!leaving.watchedServices().contains(sender))
        {
            leaving.addWatchedService(sender);
        }
    }

    if (properties.contains(count_key))
    {
        badge.count = int(std::clamp(properties.value(count_key).toLongLong(), 0LL, 100LL));
    }
    if (properties.contains(visible_key))
    {
        badge.visible = properties.value(visible_key).toBool();
    }
    emit countsChanged();
}
