#pragma once

#include <QDBusServiceWatcher>
#include <QHash>
#include <QObject>
#include <QVariantMap>

class QDBusMessage;

// Application-supplied Dock badges on the session's LauncherEntry interface.
class LauncherBadges : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY countsChanged)

  public:
    explicit LauncherBadges(QObject* parent = nullptr);
    QVariantMap counts() const;

  signals:
    void countsChanged();

  private slots:
    void update(const QString& uri, const QVariantMap& properties, const QDBusMessage& message);

  private:
    struct Badge
    {
        QString sender;
        int count = 0;
        bool visible = false;
    };

    QHash<QString, Badge> badges;
    QDBusServiceWatcher leaving;
};
