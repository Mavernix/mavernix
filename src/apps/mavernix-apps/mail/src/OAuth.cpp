#include "OAuth.h"

#include <QProcess>
#include <QStandardPaths>

#ifdef HAVE_DBUS
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>

typedef QMap<QString, QVariantMap> GoaInterfaces;
typedef QMap<QDBusObjectPath, GoaInterfaces> GoaObjects;
Q_DECLARE_METATYPE(GoaInterfaces)
Q_DECLARE_METATYPE(GoaObjects)
#endif

namespace OAuth {
#ifdef HAVE_DBUS
static const QString kService = QStringLiteral("org.gnome.OnlineAccounts");
static const QString kRoot = QStringLiteral("/org/gnome/OnlineAccounts");
static const QString kAccount = QStringLiteral("org.gnome.OnlineAccounts.Account");
static const QString kMail = QStringLiteral("org.gnome.OnlineAccounts.Mail");
static const QString kOAuth2 = QStringLiteral("org.gnome.OnlineAccounts.OAuth2Based");

static void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qDBusRegisterMetaType<GoaInterfaces>();
    qDBusRegisterMetaType<GoaObjects>();
}

static GoaObjects managedObjects()
{
    registerTypes();
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kRoot, QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                                       QStringLiteral("GetManagedObjects"));
    QDBusReply<GoaObjects> reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 8000);
    return reply.isValid() ? reply.value() : GoaObjects();
}

static QString pathFor(const QString &id)
{
    const GoaObjects objs = managedObjects();
    for (auto it = objs.cbegin(); it != objs.cend(); ++it)
        if (it.value().value(kAccount).value(QStringLiteral("Id")).toString() == id)
            return it.key().path();
    return QString();
}
#endif

bool available()
{
#ifdef HAVE_DBUS
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return false;
    if (bus->isServiceRegistered(kService))
        return true;
    const QDBusReply<QStringList> act = bus->activatableServiceNames();
    return act.isValid() && act.value().contains(kService);
#else
    return false;
#endif
}

static QStringList addCommand(const QString &provider)
{
    if (!QStandardPaths::findExecutable(QStringLiteral("gnome-online-accounts-gtk")).isEmpty())
        return {QStringLiteral("gnome-online-accounts-gtk")};
    if (!QStandardPaths::findExecutable(QStringLiteral("gnome-control-center")).isEmpty())
        return {QStringLiteral("gnome-control-center"), QStringLiteral("online-accounts"), QStringLiteral("add"), provider};
    return {};
}

bool canAddAccounts()
{
    return !addCommand(QStringLiteral("google")).isEmpty();
}

bool addAccount(const QString &provider)
{
    QStringList cmd = addCommand(provider);
    if (cmd.isEmpty())
        return false;
    const QString prog = cmd.takeFirst();
    return QProcess::startDetached(prog, cmd);
}

QList<OnlineAccount> accounts(const QStringList &providers)
{
    QList<OnlineAccount> out;
#ifdef HAVE_DBUS
    if (!available())
        return out;
    const GoaObjects objs = managedObjects();
    for (auto it = objs.cbegin(); it != objs.cend(); ++it) {
        const QVariantMap acc = it.value().value(kAccount);
        const QVariantMap mail = it.value().value(kMail);
        if (acc.isEmpty() || mail.isEmpty() || !it.value().contains(kOAuth2))
            continue;
        if (acc.value(QStringLiteral("MailDisabled")).toBool())
            continue;
        OnlineAccount a;
        a.id = acc.value(QStringLiteral("Id")).toString();
        a.provider = acc.value(QStringLiteral("ProviderType")).toString();
        if (!providers.isEmpty() && !providers.contains(a.provider))
            continue;
        a.email = mail.value(QStringLiteral("EmailAddress")).toString();
        if (a.email.isEmpty())
            a.email = acc.value(QStringLiteral("PresentationIdentity")).toString();
        a.name = mail.value(QStringLiteral("Name")).toString();
        a.imapHost = mail.value(QStringLiteral("ImapHost")).toString();
        a.imapUser = mail.value(QStringLiteral("ImapUserName")).toString();
        a.imapSsl = mail.value(QStringLiteral("ImapUseSsl"), true).toBool();
        a.smtpHost = mail.value(QStringLiteral("SmtpHost")).toString();
        a.smtpSsl = mail.value(QStringLiteral("SmtpUseSsl")).toBool();
        if (a.imapUser.isEmpty())
            a.imapUser = a.email;
        out << a;
    }
#else
    Q_UNUSED(providers)
#endif
    return out;
}

void token(const QString &id, const std::function<void(const QString &, const QString &)> &done)
{
#ifdef HAVE_DBUS
    const QString path = pathFor(id);
    if (path.isEmpty()) {
        done(QString(), QObject::tr("The online account for this mailbox was removed. Add it again in Mail’s preferences."));
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kService, path, kOAuth2, QStringLiteral("GetAccessToken"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 30000));
    QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [w, done] {
        QDBusPendingReply<QString, int> r = *w;
        w->deleteLater();
        if (r.isError())
            done(QString(), QObject::tr("Signing in failed: %1. Open Online Accounts and sign in again.").arg(r.error().message()));
        else
            done(r.argumentAt<0>(), QString());
    });
#else
    Q_UNUSED(id)
    done(QString(), QObject::tr("Mail was built without D-Bus, so it can't use online accounts."));
#endif
}

QByteArray xoauth2(const QString &user, const QString &token)
{
    return ("user=" + user.toUtf8() + "\x01" "auth=Bearer " + token.toUtf8() + "\x01\x01").toBase64();
}

Watcher::Watcher(QObject *parent)
    : QObject(parent)
{
#ifdef HAVE_DBUS
    registerTypes();
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString om = QStringLiteral("org.freedesktop.DBus.ObjectManager");
    bus.connect(kService, kRoot, om, QStringLiteral("InterfacesAdded"), this, SLOT(onChanged()));
    bus.connect(kService, kRoot, om, QStringLiteral("InterfacesRemoved"), this, SLOT(onChanged()));
#endif
}

void Watcher::onChanged()
{
    emit accountsChanged();
}
}
