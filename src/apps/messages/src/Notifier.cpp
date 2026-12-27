#include "Notifier.h"

#include <QApplication>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#ifdef HAVE_DBUS
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#endif

Notifier::Notifier(QObject *parent)
    : QObject(parent)
{
#ifdef HAVE_DBUS
    QDBusConnection::sessionBus().connect(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                                          QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("ActionInvoked"), this,
                                          SLOT(actionInvoked(uint, QString)));
#endif
}

void Notifier::notify(const QString &title, const QString &body, const QString &channelId)
{
#ifdef HAVE_DBUS
    QDBusInterface iface(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                         QStringLiteral("org.freedesktop.Notifications"), QDBusConnection::sessionBus());
    if (iface.isValid()) {
        QVariantMap hints;
        hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("mavernix-messages"));
        hints.insert(QStringLiteral("category"), QStringLiteral("im.received"));
        QDBusReply<uint> r = iface.call(QStringLiteral("Notify"), QStringLiteral("Messages"), uint(0), QStringLiteral("mavernix-messages"), title,
                                        body.left(300), QStringList{QStringLiteral("default"), tr("Show")}, hints, int(-1));
        if (r.isValid()) {
            m_ids.insert(r.value(), channelId);
            return;
        }
    }
#endif
    static QSystemTrayIcon *tray = nullptr;
    if (!tray && QSystemTrayIcon::isSystemTrayAvailable()) {
        tray = new QSystemTrayIcon(QApplication::windowIcon(), qApp);
        tray->show();
        connect(tray, &QSystemTrayIcon::messageClicked, this, [this] { emit activated(QString()); });
    }
    if (tray)
        tray->showMessage(title, body.left(300));
}

void Notifier::actionInvoked(uint id, const QString &)
{
    if (m_ids.contains(id))
        emit activated(m_ids.take(id));
}

void Notifier::playSound(bool incoming)
{
    static const QString player = QStandardPaths::findExecutable(QStringLiteral("canberra-gtk-play"));
    if (player.isEmpty())
        return;
    QProcess::startDetached(player, {QStringLiteral("-i"), incoming ? QStringLiteral("message-new-instant") : QStringLiteral("message-sent-instant")});
}
