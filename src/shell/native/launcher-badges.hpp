#pragma once

#include <QDBusMessage>
#include <QHash>
#include <QObject>

// The numbers programs want on their Dock icon, such as unread messages. They
// send them as com.canonical.Unity.LauncherEntry signals, the way most mail
// and chat programs for Linux do; each is named by its desktop entry.
class LauncherBadges : public QObject
{
    Q_OBJECT
    // Goes up with every change; naming it in a binding re-reads countFor().
    Q_PROPERTY(int revision READ revision NOTIFY changed)

  public:
    explicit LauncherBadges(QObject* parent = nullptr);

    int revision() const { return current_revision; }

    // The number to show for a program, 0 for none.
    Q_INVOKABLE int countFor(const QString& entry_id) const;

  signals:
    void changed();

  private slots:
    void onUpdate(const QDBusMessage& message);
    void onOwnerChanged(const QString& name, const QString& old_owner, const QString& new_owner);

  private:
    struct Badge
    {
        qint64 count = 0;
        bool visible = false;
        // The bus name that sent it: gone with the program, however it ended.
        QString sender;
    };

    // Programs send a number once, but the shell starts anew with every switch
    // of setups: the numbers are kept in a file for as long as the login.
    void keep() const;
    void takeUp();
    void noteChange();

    QHash<QString, Badge> badges;
    QString bus;
    int current_revision = 0;
};
