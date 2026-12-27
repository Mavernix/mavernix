#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QSslSocket>
#include <QStringList>
#include <QTimer>
#include <functional>

enum class Security { None, StartTls, Ssl };

struct ServerConfig {
    QString host;
    int port = 0;
    Security security = Security::Ssl;
    QString user;
    QString password;
    QString oauth;
};

struct ImapItem {
    enum Kind { Atom, String, Nil, List } kind = Atom;
    QByteArray text;
    QList<ImapItem> list;
    bool is(const char *atom) const { return kind == Atom && text.compare(atom, Qt::CaseInsensitive) == 0; }
};

struct ImapFolder {
    QString name;
    QByteArray raw;
    QChar delimiter;
    QStringList flags;
    bool selectable() const { return !flags.contains(QStringLiteral("\\Noselect"), Qt::CaseInsensitive) && !flags.contains(QStringLiteral("\\NonExistent"), Qt::CaseInsensitive); }
};

struct ImapSummary {
    quint32 uid = 0;
    QStringList flags;
    qint64 size = 0;
    QDateTime internalDate;
    QByteArray header;
    QByteArray text;
};

struct ImapStatus {
    quint32 uidValidity = 0;
    quint32 uidNext = 0;
    int exists = 0;
};

class Imap : public QObject {
    Q_OBJECT
public:
    using Done = std::function<void(bool ok, const QString &error)>;
    explicit Imap(const ServerConfig &cfg, QObject *parent = nullptr);
    ~Imap() override;

    bool isReady() const { return m_state == Ready; }
    QSet<QByteArray> capabilities() const { return m_caps; }

    void open(const Done &done);
    void list(const std::function<void(bool, const QList<ImapFolder> &, const QString &)> &done);
    void select(const QByteArray &mailbox, const std::function<void(bool, const ImapStatus &, const QString &)> &done);
    void searchAll(const std::function<void(bool, const QList<quint32> &)> &done);
    void fetchSummaries(const QList<quint32> &uids, const std::function<void(bool, const QList<ImapSummary> &)> &done);
    void fetchFlags(const std::function<void(bool, const QHash<quint32, QStringList> &)> &done);
    void fetchMessage(quint32 uid, const std::function<void(bool, const QByteArray &)> &done);
    void store(const QList<quint32> &uids, const QByteArray &change, const Done &done);
    void move(const QList<quint32> &uids, const QByteArray &target, const Done &done);
    void expunge(const Done &done);
    void append(const QByteArray &mailbox, const QByteArray &flags, const QByteArray &message, const Done &done);
    void create(const QByteArray &mailbox, const Done &done);
    void remove(const QByteArray &mailbox, const Done &done);
    void logout();

    static QString decodeName(const QByteArray &modifiedUtf7);
    static QByteArray encodeName(const QString &name);
    static QByteArray quote(const QByteArray &s);
    static QByteArray uidSet(QList<quint32> uids);

signals:
    void closed(const QString &error);

private:
    enum State { Disconnected, Connecting, Greeting, Tls, Authenticating, Ready };
    struct Command {
        QByteArray tag;
        QList<QByteArray> parts;
        std::function<void(const QList<QList<ImapItem>> &untagged, bool ok, const QString &text)> done;
    };
    void run(QList<QByteArray> parts, std::function<void(const QList<QList<ImapItem>> &, bool, const QString &)> done);
    void sendNext();
    void onReadyRead();
    void handle(const QByteArray &response);
    void fail(const QString &error);
    void login(const Done &done);
    bool takeResponse(QByteArray &out);

    ServerConfig m_cfg;
    QSslSocket *m_sock;
    State m_state = Disconnected;
    QByteArray m_buf;
    QQueue<Command> m_queue;
    bool m_busy = false;
    Command m_current;
    int m_partSent = 0;
    QList<QList<ImapItem>> m_untagged;
    int m_tagNo = 0;
    QSet<QByteArray> m_caps;
    Done m_openDone;
    QTimer m_timeout;
};

QList<ImapItem> parseImap(const QByteArray &response);
