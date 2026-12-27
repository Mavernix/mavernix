#pragma once

#include "Imap.h"
#include "Mime.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QStringList>
#include <QTimer>
#include <functional>

struct MessageInfo {
    quint32 uid = 0;
    QStringList flags;
    QDateTime date;
    Mime::Address from;
    QList<Mime::Address> to, cc;
    QString subject;
    qint64 size = 0;
    bool attachment = false;
    QByteArray messageId;
    QString snippet;
    bool has(const char *flag) const { return flags.contains(QLatin1String(flag), Qt::CaseInsensitive); }
    bool seen() const { return has("\\Seen"); }
};

struct Mailbox {
    QByteArray raw;
    QString name;
    QChar delimiter;
    QStringList flags;
    QString role;
    quint32 uidValidity = 0;
    QHash<quint32, MessageInfo> messages;
    bool loaded = false;
    int unread() const;
    QString leafName() const;
};

struct AccountInfo {
    QString id;
    QString description;
    QString fullName;
    QString email;
    ServerConfig imap;
    ServerConfig smtp;
    bool enabled = true;
};

namespace Keychain {
QString password(const QString &account, const QString &kind);
void setPassword(const QString &account, const QString &kind, const QString &password);
void remove(const QString &account);
bool secure();
}

class Account : public QObject {
    Q_OBJECT
public:
    explicit Account(const AccountInfo &info, QObject *parent = nullptr);
    ~Account() override;

    const AccountInfo &info() const { return m_info; }
    void setInfo(const AccountInfo &info);
    QString id() const { return m_info.id; }
    QList<Mailbox *> mailboxes() const;
    Mailbox *mailbox(const QByteArray &raw) const;
    Mailbox *byRole(const QString &role) const;
    bool busy() const { return m_running || !m_jobs.isEmpty(); }
    QString lastError() const { return m_error; }
    QString cachePath(const QByteArray &raw, quint32 uid) const;

    void getMail(const QByteArray &also = QByteArray());
    void syncMailbox(const QByteArray &raw);
    void fetchBody(const QByteArray &raw, quint32 uid, const std::function<void(const QByteArray &)> &done);
    void setFlag(const QByteArray &raw, const QList<quint32> &uids, const QByteArray &flag, bool on);
    void moveMessages(const QByteArray &raw, const QList<quint32> &uids, const QByteArray &target);
    void deleteMessages(const QByteArray &raw, const QList<quint32> &uids);
    void eraseDeleted(const QByteArray &raw);
    void appendMessage(const QByteArray &raw, const QByteArray &flags, const QByteArray &message, const std::function<void(bool, const QString &)> &done);
    void createMailbox(const QString &name);
    void removeMailbox(const QByteArray &raw);
    void send(Mime::Outgoing m, const std::function<void(bool, const QString &)> &done);
    static void test(const AccountInfo &info, const std::function<void(bool, const QString &)> &done);

    static ServerConfig smtpFor(const AccountInfo &info);

signals:
    void mailboxesChanged();
    void messagesChanged(const QByteArray &raw);
    void activity(bool busy);
    void failed(const QString &error);
    void newMail(int count);

private:
    using Job = std::function<void(Imap *imap, std::function<void()> next)>;
    void enqueue(const Job &job);
    void runNext();
    void ensureConnected(const std::function<void(Imap *)> &then);
    void listMailboxes(Imap *imap, const std::function<void()> &next);
    void syncJob(Imap *imap, const QByteArray &raw, const std::function<void()> &next);
    void setError(const QString &e);
    void loadIndex(Mailbox &m) const;
    void saveIndex(const Mailbox &m) const;
    void saveMailboxes() const;
    void loadMailboxes();
    QString dirFor(const QByteArray &raw) const;

    AccountInfo m_info;
    QString m_dir;
    QList<Mailbox *> m_boxes;
    Imap *m_imap = nullptr;
    QQueue<Job> m_jobs;
    bool m_running = false;
    QString m_error;
    QByteArray m_selected;
};

class Accounts : public QObject {
    Q_OBJECT
public:
    static Accounts &instance();
    QList<Account *> all() const { return m_accounts; }
    Account *find(const QString &id) const;
    Account *add(AccountInfo info);
    void update(const AccountInfo &info);
    void remove(const QString &id);
    void getAllMail();

    static AccountInfo guess(const QString &fullName, const QString &email);

signals:
    void changed();
    void activity(bool busy);

private:
    Accounts();
    void save() const;
    void hook(Account *a);
    QList<Account *> m_accounts;
};
