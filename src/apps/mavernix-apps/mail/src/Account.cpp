#include "Account.h"
#include "Smtp.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace Keychain {
static QString secretTool()
{
    static const QString path = QStandardPaths::findExecutable(QStringLiteral("secret-tool"));
    return path;
}

static QString fallbackFile()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Mavernix");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/Mail Passwords.ini");
}

bool secure()
{
    if (secretTool().isEmpty())
        return false;
    QProcess p;
    p.start(secretTool(), {QStringLiteral("search"), QStringLiteral("service"), QStringLiteral("mavernix-mail-probe")});
    return p.waitForFinished(3000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() <= 1;
}

QString password(const QString &account, const QString &kind)
{
    if (!secretTool().isEmpty()) {
        QProcess p;
        p.start(secretTool(), {QStringLiteral("lookup"), QStringLiteral("service"), QStringLiteral("mavernix-mail"), QStringLiteral("account"),
                               account, QStringLiteral("kind"), kind});
        if (p.waitForFinished(5000) && p.exitCode() == 0) {
            const QString pw = QString::fromUtf8(p.readAllStandardOutput());
            if (!pw.isEmpty())
                return pw;
        }
    }
    QSettings s(fallbackFile(), QSettings::IniFormat);
    return QString::fromUtf8(QByteArray::fromBase64(s.value(account + QLatin1Char('/') + kind).toByteArray()));
}

void setPassword(const QString &account, const QString &kind, const QString &pw)
{
    if (secure()) {
        QProcess p;
        p.start(secretTool(), {QStringLiteral("store"), QStringLiteral("--label"), QStringLiteral("Mavernix Mail (%1)").arg(kind),
                               QStringLiteral("service"), QStringLiteral("mavernix-mail"), QStringLiteral("account"), account,
                               QStringLiteral("kind"), kind});
        p.write(pw.toUtf8());
        p.closeWriteChannel();
        if (p.waitForFinished(5000) && p.exitCode() == 0) {
            QSettings s(fallbackFile(), QSettings::IniFormat);
            s.remove(account + QLatin1Char('/') + kind);
            return;
        }
    }
    {
        QSettings s(fallbackFile(), QSettings::IniFormat);
        s.setValue(account + QLatin1Char('/') + kind, pw.toUtf8().toBase64());
    }
    QFile::setPermissions(fallbackFile(), QFile::ReadOwner | QFile::WriteOwner);
}

void remove(const QString &account)
{
    if (!secretTool().isEmpty())
        for (const QString &kind : {QStringLiteral("imap"), QStringLiteral("smtp")})
            QProcess::execute(secretTool(), {QStringLiteral("clear"), QStringLiteral("service"), QStringLiteral("mavernix-mail"),
                                             QStringLiteral("account"), account, QStringLiteral("kind"), kind});
    QSettings s(fallbackFile(), QSettings::IniFormat);
    s.remove(account);
}
}

int Mailbox::unread() const
{
    int n = 0;
    for (const MessageInfo &m : messages)
        if (!m.seen() && !m.has("\\Deleted"))
            ++n;
    return n;
}

QString Mailbox::leafName() const
{
    if (role == QLatin1String("inbox"))
        return QObject::tr("INBOX");
    return delimiter.isNull() ? name : name.section(delimiter, -1);
}

static QString roleFor(const ImapFolder &f)
{
    if (f.name.compare(QLatin1String("INBOX"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("inbox");
    const QStringList fl = f.flags;
    auto has = [&](const char *x) { return fl.contains(QLatin1String(x), Qt::CaseInsensitive); };
    if (has("\\Sent"))
        return QStringLiteral("sent");
    if (has("\\Drafts"))
        return QStringLiteral("drafts");
    if (has("\\Trash"))
        return QStringLiteral("trash");
    if (has("\\Junk") || has("\\Spam"))
        return QStringLiteral("junk");
    if (has("\\Archive"))
        return QStringLiteral("archive");
    if (has("\\All"))
        return QStringLiteral("all");
    const QString leaf = (f.delimiter.isNull() ? f.name : f.name.section(f.delimiter, -1)).toLower();
    static const QHash<QString, QString> names = {
        {QStringLiteral("sent"), QStringLiteral("sent")},           {QStringLiteral("sent messages"), QStringLiteral("sent")},
        {QStringLiteral("sent items"), QStringLiteral("sent")},     {QStringLiteral("sent mail"), QStringLiteral("sent")},
        {QStringLiteral("drafts"), QStringLiteral("drafts")},       {QStringLiteral("draft"), QStringLiteral("drafts")},
        {QStringLiteral("trash"), QStringLiteral("trash")},         {QStringLiteral("deleted messages"), QStringLiteral("trash")},
        {QStringLiteral("deleted items"), QStringLiteral("trash")}, {QStringLiteral("bin"), QStringLiteral("trash")},
        {QStringLiteral("junk"), QStringLiteral("junk")},           {QStringLiteral("spam"), QStringLiteral("junk")},
        {QStringLiteral("junk e-mail"), QStringLiteral("junk")},    {QStringLiteral("bulk mail"), QStringLiteral("junk")},
        {QStringLiteral("archive"), QStringLiteral("archive")},     {QStringLiteral("archives"), QStringLiteral("archive")}};
    return names.value(leaf);
}

Account::Account(const AccountInfo &info, QObject *parent)
    : QObject(parent)
    , m_info(info)
{
    QString base = qEnvironmentVariable("MAVERNIX_MAIL_DIR");
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/Mail");
    m_dir = base + QLatin1Char('/') + info.id;
    QDir().mkpath(m_dir);
    loadMailboxes();
}

Account::~Account()
{
    qDeleteAll(m_boxes);
}

void Account::setInfo(const AccountInfo &info)
{
    const bool server = info.imap.host != m_info.imap.host || info.imap.user != m_info.imap.user || info.imap.port != m_info.imap.port ||
                        info.imap.security != m_info.imap.security || info.imap.password != m_info.imap.password ||
                        info.imap.oauth != m_info.imap.oauth;
    m_info = info;
    if (server && m_imap && !m_running) {
        m_imap->deleteLater();
        m_imap = nullptr;
    }
}

QList<Mailbox *> Account::mailboxes() const
{
    return m_boxes;
}

Mailbox *Account::mailbox(const QByteArray &raw) const
{
    for (Mailbox *m : m_boxes)
        if (m->raw == raw)
            return m;
    return nullptr;
}

Mailbox *Account::byRole(const QString &role) const
{
    for (Mailbox *m : m_boxes)
        if (m->role == role)
            return m;
    return nullptr;
}

QString Account::dirFor(const QByteArray &raw) const
{
    return m_dir + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(raw, QCryptographicHash::Sha1).toHex().left(16));
}

QString Account::cachePath(const QByteArray &raw, quint32 uid) const
{
    return dirFor(raw) + QStringLiteral("/%1.eml").arg(uid);
}

void Account::setError(const QString &e)
{
    m_error = e;
    if (!e.isEmpty())
        emit failed(e);
}

void Account::saveMailboxes() const
{
    QJsonArray arr;
    for (const Mailbox *m : m_boxes) {
        QJsonObject o;
        o[QStringLiteral("raw")] = QString::fromUtf8(m->raw);
        o[QStringLiteral("name")] = m->name;
        o[QStringLiteral("delim")] = m->delimiter.isNull() ? QString() : QString(m->delimiter);
        o[QStringLiteral("flags")] = QJsonArray::fromStringList(m->flags);
        o[QStringLiteral("role")] = m->role;
        arr << o;
    }
    QSaveFile f(m_dir + QStringLiteral("/mailboxes.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void Account::loadMailboxes()
{
    QFile f(m_dir + QStringLiteral("/mailboxes.json"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        auto *m = new Mailbox;
        m->raw = o[QStringLiteral("raw")].toString().toUtf8();
        m->name = o[QStringLiteral("name")].toString();
        m->delimiter = [&] { const QString d = o[QStringLiteral("delim")].toString(); return d.isEmpty() ? QChar() : d.at(0); }();
        for (const QJsonValue fl : o[QStringLiteral("flags")].toArray())
            m->flags << fl.toString();
        m->role = o[QStringLiteral("role")].toString();
        loadIndex(*m);
        m_boxes << m;
    }
}

static QJsonArray addrJson(const QList<Mime::Address> &list)
{
    QJsonArray a;
    for (const Mime::Address &x : list)
        a << QJsonArray{x.name, x.email};
    return a;
}

static QList<Mime::Address> addrFrom(const QJsonValue &v)
{
    QList<Mime::Address> out;
    for (const QJsonValue x : v.toArray())
        out << Mime::Address{x.toArray().at(0).toString(), x.toArray().at(1).toString()};
    return out;
}

static QString snippetOf(const QByteArray &header, const QByteArray &text)
{
    if (text.isEmpty())
        return QString();
    QByteArray body = text;
    const int nl = body.lastIndexOf('\n');
    if (nl > 0 && body.size() >= 1536)
        body.truncate(nl + 1);
    QByteArray head = header.trimmed();
    head += "\r\n\r\n";
    QString t = Mime::parse(head + body).text;
    QStringList keep;
    for (const QString &line : t.split(QLatin1Char('\n'))) {
        const QString l = line.trimmed();
        if (l.startsWith(QLatin1Char('>')) || l.startsWith(QLatin1String("--")))
            continue;
        if (!l.isEmpty())
            keep << l;
    }
    t = keep.join(QLatin1Char(' ')).simplified();
    return t.left(240);
}

void Account::saveIndex(const Mailbox &m) const
{
    QJsonArray arr;
    for (const MessageInfo &i : m.messages) {
        QJsonObject o;
        o[QStringLiteral("u")] = qint64(i.uid);
        o[QStringLiteral("f")] = QJsonArray::fromStringList(i.flags);
        o[QStringLiteral("d")] = i.date.toUTC().toString(Qt::ISODate);
        o[QStringLiteral("from")] = QJsonArray{i.from.name, i.from.email};
        o[QStringLiteral("to")] = addrJson(i.to);
        o[QStringLiteral("cc")] = addrJson(i.cc);
        o[QStringLiteral("s")] = i.subject;
        o[QStringLiteral("z")] = i.size;
        o[QStringLiteral("a")] = i.attachment;
        o[QStringLiteral("m")] = QString::fromUtf8(i.messageId);
        if (!i.snippet.isEmpty())
            o[QStringLiteral("p")] = i.snippet;
        arr << o;
    }
    QJsonObject root;
    root[QStringLiteral("uidvalidity")] = qint64(m.uidValidity);
    root[QStringLiteral("messages")] = arr;
    QDir().mkpath(dirFor(m.raw));
    QSaveFile f(dirFor(m.raw) + QStringLiteral("/index.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void Account::loadIndex(Mailbox &m) const
{
    m.loaded = true;
    QFile f(dirFor(m.raw) + QStringLiteral("/index.json"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    m.uidValidity = quint32(root[QStringLiteral("uidvalidity")].toInteger());
    for (const QJsonValue v : root[QStringLiteral("messages")].toArray()) {
        const QJsonObject o = v.toObject();
        MessageInfo i;
        i.uid = quint32(o[QStringLiteral("u")].toInteger());
        for (const QJsonValue fl : o[QStringLiteral("f")].toArray())
            i.flags << fl.toString();
        i.date = QDateTime::fromString(o[QStringLiteral("d")].toString(), Qt::ISODate).toLocalTime();
        const QJsonArray from = o[QStringLiteral("from")].toArray();
        i.from = Mime::Address{from.at(0).toString(), from.at(1).toString()};
        i.to = addrFrom(o[QStringLiteral("to")]);
        i.cc = addrFrom(o[QStringLiteral("cc")]);
        i.subject = o[QStringLiteral("s")].toString();
        i.size = o[QStringLiteral("z")].toInteger();
        i.attachment = o[QStringLiteral("a")].toBool();
        i.messageId = o[QStringLiteral("m")].toString().toUtf8();
        i.snippet = o[QStringLiteral("p")].toString();
        m.messages.insert(i.uid, i);
    }
}

void Account::ensureConnected(const std::function<void(Imap *)> &then)
{
    if (m_imap && m_imap->isReady()) {
        then(m_imap);
        return;
    }
    if (m_imap)
        m_imap->deleteLater();
    if (m_info.imap.host.isEmpty()) {
        setError(tr("The account “%1” has no incoming mail server.").arg(m_info.description));
        then(nullptr);
        return;
    }
    m_imap = new Imap(m_info.imap, this);
    m_selected.clear();
    QPointer<Imap> imap = m_imap;
    connect(m_imap, &Imap::closed, this, [this, imap] {
        if (m_imap == imap)
            m_selected.clear();
    });
    m_imap->open([this, imap, then](bool ok, const QString &error) {
        if (!ok) {
            setError(error);
            then(nullptr);
            return;
        }
        m_error.clear();
        then(imap);
    });
}

void Account::enqueue(const Job &job)
{
    m_jobs.enqueue(job);
    if (!m_running)
        runNext();
}

void Account::runNext()
{
    if (m_running)
        return;
    if (m_jobs.isEmpty()) {
        emit activity(false);
        return;
    }
    m_running = true;
    emit activity(true);
    const Job job = m_jobs.dequeue();
    ensureConnected([this, job](Imap *imap) {
        auto next = [this] {
            m_running = false;
            QMetaObject::invokeMethod(this, &Account::runNext, Qt::QueuedConnection);
        };
        if (!imap) {
            m_jobs.clear();
            next();
            return;
        }
        job(imap, next);
    });
}

void Account::listMailboxes(Imap *imap, const std::function<void()> &next)
{
    imap->list([this, next](bool ok, const QList<ImapFolder> &folders, const QString &text) {
        if (!ok) {
            setError(tr("Couldn't list the mailboxes: %1").arg(text));
            next();
            return;
        }
        QList<Mailbox *> boxes;
        QSet<QString> taken;
        for (const ImapFolder &f : folders) {
            Mailbox *m = mailbox(f.raw);
            if (!m) {
                m = new Mailbox;
                m->raw = f.raw;
                loadIndex(*m);
            }
            m->name = f.name;
            m->delimiter = f.delimiter;
            m->flags = f.flags;
            m->role = roleFor(f);
            if (!m->role.isEmpty() && m->role != QLatin1String("inbox")) {
                if (taken.contains(m->role))
                    m->role.clear();
                else
                    taken.insert(m->role);
            }
            boxes << m;
        }
        for (Mailbox *old : m_boxes)
            if (!boxes.contains(old)) {
                QDir(dirFor(old->raw)).removeRecursively();
                delete old;
            }
        std::sort(boxes.begin(), boxes.end(), [](const Mailbox *a, const Mailbox *b) {
            if ((a->role == QLatin1String("inbox")) != (b->role == QLatin1String("inbox")))
                return a->role == QLatin1String("inbox");
            return a->name.localeAwareCompare(b->name) < 0;
        });
        m_boxes = boxes;
        saveMailboxes();
        emit mailboxesChanged();
        next();
    });
}

void Account::syncJob(Imap *imap, const QByteArray &raw, const std::function<void()> &next)
{
    Mailbox *box = mailbox(raw);
    if (!box || box->flags.contains(QStringLiteral("\\Noselect"), Qt::CaseInsensitive)) {
        next();
        return;
    }
    imap->select(raw, [this, imap, raw, next](bool ok, const ImapStatus &st, const QString &text) {
        Mailbox *m = mailbox(raw);
        if (!ok || !m) {
            if (!ok)
                setError(tr("Couldn't open the mailbox “%1”: %2").arg(QString::fromUtf8(raw), text));
            next();
            return;
        }
        m_selected = raw;
        if (m->uidValidity && st.uidValidity && m->uidValidity != st.uidValidity) {
            m->messages.clear();
            QDir(dirFor(raw)).removeRecursively();
        }
        m->uidValidity = st.uidValidity;
        imap->searchAll([this, imap, raw, next](bool ok, const QList<quint32> &uids) {
            Mailbox *m = mailbox(raw);
            if (!ok || !m) {
                next();
                return;
            }
            const QSet<quint32> server(uids.begin(), uids.end());
            for (auto it = m->messages.begin(); it != m->messages.end();) {
                if (!server.contains(it.key())) {
                    QFile::remove(cachePath(raw, it.key()));
                    it = m->messages.erase(it);
                } else {
                    ++it;
                }
            }
            QList<quint32> sorted = uids;
            std::sort(sorted.begin(), sorted.end(), std::greater<quint32>());
            QList<quint32> missing;
            int count = 0;
            for (quint32 u : sorted) {
                if (++count > 2000)
                    break;
                if (!m->messages.contains(u))
                    missing << u;
            }
            const bool hadAny = !m->messages.isEmpty();
            imap->fetchFlags([this, imap, raw, next, missing, hadAny](bool, const QHash<quint32, QStringList> &flags) {
                Mailbox *m = mailbox(raw);
                if (!m) {
                    next();
                    return;
                }
                for (auto it = flags.begin(); it != flags.end(); ++it)
                    if (m->messages.contains(it.key()))
                        m->messages[it.key()].flags = it.value();
                auto batches = std::make_shared<QList<QList<quint32>>>();
                for (int i = 0; i < missing.size(); i += 200)
                    batches->append(missing.mid(i, 200));
                auto newUnread = std::make_shared<int>(0);
                auto step = std::make_shared<std::function<void()>>();
                *step = [this, imap, raw, next, batches, step, hadAny, newUnread] {
                    Mailbox *m = mailbox(raw);
                    if (!m || batches->isEmpty()) {
                        if (m) {
                            saveIndex(*m);
                            emit messagesChanged(raw);
                            if (m->role == QLatin1String("inbox") && hadAny && *newUnread)
                                emit newMail(*newUnread);
                        }
                        const std::function<void()> finish = next;
                        *step = nullptr;
                        finish();
                        return;
                    }
                    const QList<quint32> batch = batches->takeFirst();
                    imap->fetchSummaries(batch, [this, raw, step, newUnread](bool, const QList<ImapSummary> &sums) {
                        Mailbox *m = mailbox(raw);
                        if (m) {
                            for (const ImapSummary &s : sums) {
                                const Mime::Message h = Mime::parseHeaders(s.header);
                                MessageInfo i;
                                i.uid = s.uid;
                                i.flags = s.flags;
                                i.date = h.date.isValid() ? h.date : s.internalDate;
                                i.from = h.from;
                                i.to = h.to;
                                i.cc = h.cc;
                                i.subject = h.subject;
                                i.size = s.size;
                                i.messageId = h.messageId;
                                i.attachment = h.header("Content-Type").toLower().startsWith("multipart/mixed");
                                i.snippet = snippetOf(s.header, s.text);
                                if (!i.seen())
                                    ++*newUnread;
                                m->messages.insert(i.uid, i);
                            }
                            emit messagesChanged(raw);
                        }
                        if (*step)
                            (*step)();
                    });
                };
                (*step)();
            });
        });
    });
}

void Account::getMail(const QByteArray &also)
{
    enqueue([this](Imap *imap, std::function<void()> next) { listMailboxes(imap, next); });
    enqueue([this](Imap *imap, std::function<void()> next) {
        Mailbox *inbox = byRole(QStringLiteral("inbox"));
        if (!inbox) {
            next();
            return;
        }
        syncJob(imap, inbox->raw, next);
    });
    if (!also.isEmpty())
        syncMailbox(also);
}

void Account::syncMailbox(const QByteArray &raw)
{
    if (Mailbox *m = mailbox(raw); m && m->role == QLatin1String("inbox") && busy())
        return;
    enqueue([this, raw](Imap *imap, std::function<void()> next) { syncJob(imap, raw, next); });
}

void Account::fetchBody(const QByteArray &raw, quint32 uid, const std::function<void(const QByteArray &)> &done)
{
    QFile f(cachePath(raw, uid));
    if (f.open(QIODevice::ReadOnly)) {
        done(f.readAll());
        return;
    }
    enqueue([this, raw, uid, done](Imap *imap, std::function<void()> next) {
        auto fetch = [this, imap, raw, uid, done, next] {
            imap->fetchMessage(uid, [this, raw, uid, done, next](bool ok, const QByteArray &data) {
                if (ok) {
                    QDir().mkpath(dirFor(raw));
                    QSaveFile out(cachePath(raw, uid));
                    if (out.open(QIODevice::WriteOnly)) {
                        out.write(data);
                        out.commit();
                    }
                }
                done(ok ? data : QByteArray());
                next();
            });
        };
        if (m_selected == raw) {
            fetch();
            return;
        }
        imap->select(raw, [this, raw, fetch, done, next](bool ok, const ImapStatus &, const QString &) {
            if (!ok) {
                done(QByteArray());
                next();
                return;
            }
            m_selected = raw;
            fetch();
        });
    });
}

static void inMailbox(Imap *imap, QByteArray &selected, const QByteArray &raw, const std::function<void(bool)> &work)
{
    if (selected == raw) {
        work(true);
        return;
    }
    QByteArray *sel = &selected;
    imap->select(raw, [sel, raw, work](bool ok, const ImapStatus &, const QString &) {
        if (ok)
            *sel = raw;
        work(ok);
    });
}

void Account::setFlag(const QByteArray &raw, const QList<quint32> &uids, const QByteArray &flag, bool on)
{
    Mailbox *m = mailbox(raw);
    if (!m || uids.isEmpty())
        return;
    const QString f = QString::fromLatin1(flag);
    for (quint32 u : uids) {
        if (!m->messages.contains(u))
            continue;
        QStringList &fl = m->messages[u].flags;
        fl.removeAll(f);
        if (on)
            fl << f;
    }
    saveIndex(*m);
    emit messagesChanged(raw);
    enqueue([this, raw, uids, flag, on](Imap *imap, std::function<void()> next) {
        inMailbox(imap, m_selected, raw, [imap, uids, flag, on, next](bool ok) {
            if (!ok) {
                next();
                return;
            }
            imap->store(uids, QByteArray(on ? "+" : "-") + "FLAGS.SILENT (" + flag + ")", [next](bool, const QString &) { next(); });
        });
    });
}

void Account::moveMessages(const QByteArray &raw, const QList<quint32> &uids, const QByteArray &target)
{
    Mailbox *m = mailbox(raw);
    if (!m || uids.isEmpty() || raw == target)
        return;
    for (quint32 u : uids) {
        m->messages.remove(u);
        QFile::remove(cachePath(raw, u));
    }
    saveIndex(*m);
    emit messagesChanged(raw);
    enqueue([this, raw, uids, target](Imap *imap, std::function<void()> next) {
        inMailbox(imap, m_selected, raw, [this, imap, uids, target, next](bool ok) {
            if (!ok) {
                next();
                return;
            }
            imap->move(uids, target, [this, imap, target, next](bool ok2, const QString &text) {
                if (!ok2)
                    setError(tr("Couldn't move the messages: %1").arg(text));
                syncJob(imap, target, next);
            });
        });
    });
}

void Account::deleteMessages(const QByteArray &raw, const QList<quint32> &uids)
{
    Mailbox *trash = byRole(QStringLiteral("trash"));
    if (trash && trash->raw != raw) {
        moveMessages(raw, uids, trash->raw);
        return;
    }
    setFlag(raw, uids, "\\Deleted", true);
    eraseDeleted(raw);
}

void Account::eraseDeleted(const QByteArray &raw)
{
    Mailbox *m = mailbox(raw);
    if (!m)
        return;
    for (auto it = m->messages.begin(); it != m->messages.end();) {
        if (it->has("\\Deleted")) {
            QFile::remove(cachePath(raw, it.key()));
            it = m->messages.erase(it);
        } else {
            ++it;
        }
    }
    saveIndex(*m);
    emit messagesChanged(raw);
    enqueue([this, raw](Imap *imap, std::function<void()> next) {
        inMailbox(imap, m_selected, raw, [imap, next](bool ok) {
            if (!ok) {
                next();
                return;
            }
            imap->expunge([next](bool, const QString &) { next(); });
        });
    });
}

void Account::appendMessage(const QByteArray &raw, const QByteArray &flags, const QByteArray &message,
                            const std::function<void(bool, const QString &)> &done)
{
    enqueue([this, raw, flags, message, done](Imap *imap, std::function<void()> next) {
        imap->append(raw, flags, message, [this, imap, raw, done, next](bool ok, const QString &text) {
            if (done)
                done(ok, text);
            if (ok)
                syncJob(imap, raw, next);
            else
                next();
        });
    });
}

void Account::createMailbox(const QString &name)
{
    enqueue([this, name](Imap *imap, std::function<void()> next) {
        imap->create(Imap::encodeName(name), [this, imap, next](bool ok, const QString &text) {
            if (!ok)
                setError(tr("Couldn't make the mailbox: %1").arg(text));
            listMailboxes(imap, next);
        });
    });
}

void Account::removeMailbox(const QByteArray &raw)
{
    enqueue([this, raw](Imap *imap, std::function<void()> next) {
        auto doIt = [this, imap, raw, next] {
            imap->remove(raw, [this, imap, next](bool ok, const QString &text) {
                if (!ok)
                    setError(tr("Couldn't delete the mailbox: %1").arg(text));
                listMailboxes(imap, next);
            });
        };
        if (m_selected == raw) {
            m_selected.clear();
            Mailbox *inbox = byRole(QStringLiteral("inbox"));
            if (inbox) {
                imap->select(inbox->raw, [this, inbox, doIt](bool ok, const ImapStatus &, const QString &) {
                    if (ok)
                        m_selected = inbox->raw;
                    doIt();
                });
                return;
            }
        }
        doIt();
    });
}

ServerConfig Account::smtpFor(const AccountInfo &info)
{
    ServerConfig c = info.smtp;
    if (c.user.isEmpty() && c.password.isEmpty()) {
        c.user = info.imap.user;
        c.password = info.imap.password;
    }
    if (c.oauth.isEmpty())
        c.oauth = info.imap.oauth;
    return c;
}

void Account::send(Mime::Outgoing m, const std::function<void(bool, const QString &)> &done)
{
    if (m.from.email.isEmpty())
        m.from = Mime::Address{m_info.fullName, m_info.email};
    const QByteArray data = Mime::build(m);
    QList<QByteArray> rcpt;
    for (const auto *list : {&m.to, &m.cc, &m.bcc})
        for (const Mime::Address &a : *list)
            if (!a.email.isEmpty())
                rcpt << a.email.toUtf8();
    if (rcpt.isEmpty()) {
        done(false, tr("The message has no recipients."));
        return;
    }
    if (m_info.smtp.host.isEmpty()) {
        done(false, tr("The account “%1” has no outgoing mail server.").arg(m_info.description));
        return;
    }
    QPointer<Account> self = this;
    Smtp::send(smtpFor(m_info), m.from.email.toUtf8(), rcpt, data, [self, data, done](bool ok, const QString &error) {
        if (ok && self) {
            Mailbox *sent = self->byRole(QStringLiteral("sent"));
            if (sent && !self->m_info.smtp.host.endsWith(QLatin1String("gmail.com")))
                self->appendMessage(sent->raw, "\\Seen", data, nullptr);
        }
        done(ok, error);
    });
}

void Account::test(const AccountInfo &info, const std::function<void(bool, const QString &)> &done)
{
    auto *imap = new Imap(info.imap);
    imap->open([imap, done](bool ok, const QString &error) {
        if (ok)
            imap->logout();
        QTimer::singleShot(2000, imap, &QObject::deleteLater);
        done(ok, error);
    });
}

Accounts &Accounts::instance()
{
    static Accounts *a = new Accounts;
    return *a;
}

static QString secName(Security s)
{
    return s == Security::Ssl ? QStringLiteral("ssl") : s == Security::StartTls ? QStringLiteral("starttls") : QStringLiteral("none");
}

static Security secFrom(const QString &s)
{
    return s == QLatin1String("starttls") ? Security::StartTls : s == QLatin1String("none") ? Security::None : Security::Ssl;
}

Accounts::Accounts()
{
    QSettings s;
    const int n = s.beginReadArray(QStringLiteral("Accounts"));
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        AccountInfo a;
        a.id = s.value(QStringLiteral("id")).toString();
        a.description = s.value(QStringLiteral("description")).toString();
        a.fullName = s.value(QStringLiteral("fullName")).toString();
        a.email = s.value(QStringLiteral("email")).toString();
        a.enabled = s.value(QStringLiteral("enabled"), true).toBool();
        a.imap.host = s.value(QStringLiteral("imapHost")).toString();
        a.imap.port = s.value(QStringLiteral("imapPort")).toInt();
        a.imap.security = secFrom(s.value(QStringLiteral("imapSecurity")).toString());
        a.imap.user = s.value(QStringLiteral("imapUser")).toString();
        a.imap.oauth = s.value(QStringLiteral("onlineAccount")).toString();
        a.smtp.host = s.value(QStringLiteral("smtpHost")).toString();
        a.smtp.port = s.value(QStringLiteral("smtpPort")).toInt();
        a.smtp.security = secFrom(s.value(QStringLiteral("smtpSecurity")).toString());
        a.smtp.user = s.value(QStringLiteral("smtpUser")).toString();
        if (a.id.isEmpty())
            continue;
        if (a.imap.oauth.isEmpty())
            a.imap.password = Keychain::password(a.id, QStringLiteral("imap"));
        if (!a.smtp.user.isEmpty())
            a.smtp.password = Keychain::password(a.id, QStringLiteral("smtp"));
        auto *acc = new Account(a, this);
        hook(acc);
        m_accounts << acc;
    }
    s.endArray();
}

void Accounts::hook(Account *a)
{
    connect(a, &Account::activity, this, [this] {
        bool any = false;
        for (Account *x : m_accounts)
            any |= x->busy();
        emit activity(any);
    });
}

void Accounts::save() const
{
    QSettings s;
    s.remove(QStringLiteral("Accounts"));
    s.beginWriteArray(QStringLiteral("Accounts"), int(m_accounts.size()));
    for (int i = 0; i < m_accounts.size(); ++i) {
        const AccountInfo &a = m_accounts[i]->info();
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("id"), a.id);
        s.setValue(QStringLiteral("description"), a.description);
        s.setValue(QStringLiteral("fullName"), a.fullName);
        s.setValue(QStringLiteral("email"), a.email);
        s.setValue(QStringLiteral("enabled"), a.enabled);
        s.setValue(QStringLiteral("imapHost"), a.imap.host);
        s.setValue(QStringLiteral("imapPort"), a.imap.port);
        s.setValue(QStringLiteral("imapSecurity"), secName(a.imap.security));
        s.setValue(QStringLiteral("imapUser"), a.imap.user);
        if (!a.imap.oauth.isEmpty())
            s.setValue(QStringLiteral("onlineAccount"), a.imap.oauth);
        s.setValue(QStringLiteral("smtpHost"), a.smtp.host);
        s.setValue(QStringLiteral("smtpPort"), a.smtp.port);
        s.setValue(QStringLiteral("smtpSecurity"), secName(a.smtp.security));
        s.setValue(QStringLiteral("smtpUser"), a.smtp.user);
    }
    s.endArray();
}

Account *Accounts::find(const QString &id) const
{
    for (Account *a : m_accounts)
        if (a->id() == id)
            return a;
    return nullptr;
}

Account *Accounts::add(AccountInfo info)
{
    if (info.id.isEmpty())
        info.id = QUuid::createUuid().toString(QUuid::Id128).left(12);
    if (info.imap.oauth.isEmpty())
        Keychain::setPassword(info.id, QStringLiteral("imap"), info.imap.password);
    if (!info.smtp.user.isEmpty() && info.imap.oauth.isEmpty())
        Keychain::setPassword(info.id, QStringLiteral("smtp"), info.smtp.password);
    auto *a = new Account(info, this);
    hook(a);
    m_accounts << a;
    save();
    emit changed();
    a->getMail();
    return a;
}

void Accounts::update(const AccountInfo &info)
{
    Account *a = find(info.id);
    if (!a)
        return;
    if (info.imap.password != a->info().imap.password)
        Keychain::setPassword(info.id, QStringLiteral("imap"), info.imap.password);
    if (!info.smtp.user.isEmpty() && info.smtp.password != a->info().smtp.password)
        Keychain::setPassword(info.id, QStringLiteral("smtp"), info.smtp.password);
    a->setInfo(info);
    save();
    emit changed();
}

void Accounts::remove(const QString &id)
{
    Account *a = find(id);
    if (!a)
        return;
    m_accounts.removeAll(a);
    Keychain::remove(id);
    QString base = qEnvironmentVariable("MAVERNIX_MAIL_DIR");
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/Mail");
    QDir(base + QLatin1Char('/') + id).removeRecursively();
    a->deleteLater();
    save();
    emit changed();
}

void Accounts::getAllMail()
{
    for (Account *a : m_accounts)
        if (a->info().enabled)
            a->getMail();
}

AccountInfo Accounts::guess(const QString &fullName, const QString &email)
{
    AccountInfo a;
    a.fullName = fullName;
    a.email = email.trimmed();
    const QString domain = a.email.section(QLatin1Char('@'), 1).toLower();
    a.description = domain.isEmpty() ? a.email : domain.section(QLatin1Char('.'), 0, 0);
    if (!a.description.isEmpty())
        a.description[0] = a.description[0].toUpper();
    a.imap.user = a.email;
    a.imap.security = Security::Ssl;
    a.imap.port = 993;
    a.smtp.security = Security::StartTls;
    a.smtp.port = 587;
    struct P {
        QStringList domains;
        const char *imap;
        const char *smtp;
        Security smtpSec;
        int smtpPort;
        const char *name;
    };
    static const QList<P> known = {
        {{QStringLiteral("gmail.com"), QStringLiteral("googlemail.com")}, "imap.gmail.com", "smtp.gmail.com", Security::Ssl, 465, "Google"},
        {{QStringLiteral("icloud.com"), QStringLiteral("me.com"), QStringLiteral("mac.com")}, "imap.mail.me.com", "smtp.mail.me.com",
         Security::StartTls, 587, "iCloud"},
        {{QStringLiteral("outlook.com"), QStringLiteral("hotmail.com"), QStringLiteral("live.com"), QStringLiteral("msn.com")},
         "outlook.office365.com", "smtp-mail.outlook.com", Security::StartTls, 587, "Outlook"},
        {{QStringLiteral("yahoo.com"), QStringLiteral("ymail.com")}, "imap.mail.yahoo.com", "smtp.mail.yahoo.com", Security::Ssl, 465, "Yahoo!"},
        {{QStringLiteral("aol.com")}, "imap.aol.com", "smtp.aol.com", Security::Ssl, 465, "AOL"},
        {{QStringLiteral("fastmail.com"), QStringLiteral("fastmail.fm")}, "imap.fastmail.com", "smtp.fastmail.com", Security::Ssl, 465, "Fastmail"},
        {{QStringLiteral("gmx.com"), QStringLiteral("gmx.net"), QStringLiteral("gmx.de")}, "imap.gmx.net", "mail.gmx.net", Security::StartTls, 587, "GMX"},
        {{QStringLiteral("zoho.com")}, "imap.zoho.com", "smtp.zoho.com", Security::Ssl, 465, "Zoho"},
    };
    for (const P &p : known)
        if (p.domains.contains(domain)) {
            a.imap.host = QString::fromLatin1(p.imap);
            a.smtp.host = QString::fromLatin1(p.smtp);
            a.smtp.security = p.smtpSec;
            a.smtp.port = p.smtpPort;
            a.description = QString::fromLatin1(p.name);
            return a;
        }
    if (!domain.isEmpty()) {
        a.imap.host = QStringLiteral("imap.") + domain;
        a.smtp.host = QStringLiteral("smtp.") + domain;
    }
    return a;
}
