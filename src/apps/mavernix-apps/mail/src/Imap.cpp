#include "Imap.h"
#include "OAuth.h"

#include <QPointer>

#include <cstdio>

#include <QRegularExpression>
#include <QTimeZone>
#include <algorithm>

namespace {
struct Reader {
    const QByteArray &s;
    int pos = 0;

    void skipSpace()
    {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\r' || s[pos] == '\n'))
            ++pos;
    }
    QList<ImapItem> items(bool nested)
    {
        QList<ImapItem> out;
        while (true) {
            skipSpace();
            if (pos >= s.size())
                break;
            const char c = s[pos];
            if (c == ')') {
                ++pos;
                if (nested)
                    break;
                continue;
            }
            out << item();
        }
        return out;
    }
    ImapItem item()
    {
        ImapItem it;
        const char c = s[pos];
        if (c == '(') {
            ++pos;
            it.kind = ImapItem::List;
            it.list = items(true);
            return it;
        }
        if (c == '"') {
            ++pos;
            it.kind = ImapItem::String;
            while (pos < s.size() && s[pos] != '"') {
                if (s[pos] == '\\' && pos + 1 < s.size())
                    ++pos;
                it.text += s[pos++];
            }
            ++pos;
            return it;
        }
        if (c == '{') {
            const int close = s.indexOf('}', pos);
            if (close > pos) {
                QByteArray n = s.mid(pos + 1, close - pos - 1);
                if (n.endsWith('+'))
                    n.chop(1);
                bool ok = false;
                const int len = n.toInt(&ok);
                if (ok) {
                    int start = close + 1;
                    if (s.mid(start, 2) == "\r\n")
                        start += 2;
                    else if (start < s.size() && s[start] == '\n')
                        ++start;
                    it.kind = ImapItem::String;
                    it.text = s.mid(start, len);
                    pos = start + len;
                    return it;
                }
            }
        }
        int depth = 0;
        while (pos < s.size()) {
            const char ch = s[pos];
            if (ch == '[')
                ++depth;
            else if (ch == ']')
                depth = qMax(0, depth - 1);
            else if (!depth && (ch == ' ' || ch == '(' || ch == ')' || ch == '\r' || ch == '\n'))
                break;
            it.text += ch;
            ++pos;
        }
        if (it.text.isEmpty()) {
            ++pos;
            return it;
        }
        if (it.text.compare("NIL", Qt::CaseInsensitive) == 0)
            it.kind = ImapItem::Nil;
        return it;
    }
};

QDateTime parseInternalDate(const QByteArray &v)
{
    static const QStringList months = {QStringLiteral("Jan"), QStringLiteral("Feb"), QStringLiteral("Mar"), QStringLiteral("Apr"),
                                       QStringLiteral("May"), QStringLiteral("Jun"), QStringLiteral("Jul"), QStringLiteral("Aug"),
                                       QStringLiteral("Sep"), QStringLiteral("Oct"), QStringLiteral("Nov"), QStringLiteral("Dec")};
    const QStringList f = QString::fromLatin1(v).simplified().split(QLatin1Char(' '));
    if (f.size() < 3)
        return QDateTime();
    const QStringList d = f[0].split(QLatin1Char('-'));
    if (d.size() != 3)
        return QDateTime();
    const QDate date(d[2].toInt(), months.indexOf(d[1]) + 1, d[0].toInt());
    const QTime time = QTime::fromString(f[1], QStringLiteral("HH:mm:ss"));
    const QString z = f[2];
    const int off = (z.mid(1, 2).toInt() * 3600 + z.mid(3, 2).toInt() * 60) * (z.startsWith(QLatin1Char('-')) ? -1 : 1);
    return QDateTime(date, time, QTimeZone(off)).toLocalTime();
}

QStringList flagList(const ImapItem &it)
{
    QStringList out;
    for (const ImapItem &f : it.list)
        out << QString::fromUtf8(f.text);
    return out;
}

QList<QPair<QByteArray, ImapItem>> fetchPairs(const QList<ImapItem> &resp)
{
    QList<QPair<QByteArray, ImapItem>> out;
    if (resp.size() < 3 || !resp[1].is("FETCH") || resp[2].kind != ImapItem::List)
        return out;
    const QList<ImapItem> &l = resp[2].list;
    for (int i = 0; i + 1 < l.size(); i += 2)
        out.append({l[i].text.toUpper(), l[i + 1]});
    return out;
}
}

QList<ImapItem> parseImap(const QByteArray &response)
{
    Reader r{response};
    return r.items(false);
}

QString Imap::decodeName(const QByteArray &s)
{
    QString out;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] != '&') {
            out += QLatin1Char(s[i]);
            continue;
        }
        const int end = s.indexOf('-', i);
        if (end < 0) {
            out += QString::fromLatin1(s.mid(i));
            break;
        }
        if (end == i + 1) {
            out += QLatin1Char('&');
        } else {
            QByteArray b64 = s.mid(i + 1, end - i - 1).replace(',', '/');
            while (b64.size() % 4)
                b64 += '=';
            const QByteArray utf16 = QByteArray::fromBase64(b64);
            for (int k = 0; k + 1 < utf16.size(); k += 2)
                out += QChar(ushort((uchar(utf16[k]) << 8) | uchar(utf16[k + 1])));
        }
        i = end;
    }
    return out;
}

QByteArray Imap::encodeName(const QString &name)
{
    QByteArray out;
    QString run;
    auto flush = [&] {
        if (run.isEmpty())
            return;
        QByteArray utf16;
        for (QChar c : run) {
            utf16 += char(c.unicode() >> 8);
            utf16 += char(c.unicode() & 0xff);
        }
        QByteArray b = utf16.toBase64(QByteArray::OmitTrailingEquals);
        b.replace('/', ',');
        out += '&' + b + '-';
        run.clear();
    };
    for (QChar c : name) {
        const ushort u = c.unicode();
        if (u >= 0x20 && u <= 0x7e) {
            flush();
            out += u == '&' ? QByteArray("&-") : QByteArray(1, char(u));
        } else {
            run += c;
        }
    }
    flush();
    return out;
}

QByteArray Imap::quote(const QByteArray &s)
{
    QByteArray q = s;
    q.replace('\\', "\\\\").replace('"', "\\\"");
    return '"' + q + '"';
}

QByteArray Imap::uidSet(QList<quint32> uids)
{
    std::sort(uids.begin(), uids.end());
    uids.erase(std::unique(uids.begin(), uids.end()), uids.end());
    QList<QByteArray> parts;
    for (int i = 0; i < uids.size();) {
        int j = i;
        while (j + 1 < uids.size() && uids[j + 1] == uids[j] + 1)
            ++j;
        parts << (j > i ? QByteArray::number(uids[i]) + ':' + QByteArray::number(uids[j]) : QByteArray::number(uids[i]));
        i = j + 1;
    }
    return parts.join(',');
}

Imap::Imap(const ServerConfig &cfg, QObject *parent)
    : QObject(parent)
    , m_cfg(cfg)
    , m_sock(new QSslSocket(this))
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(90000);
    connect(&m_timeout, &QTimer::timeout, this, [this] { fail(tr("The server “%1” didn't respond.").arg(m_cfg.host)); });
    connect(m_sock, &QSslSocket::readyRead, this, &Imap::onReadyRead);
    connect(m_sock, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
        if (e == QAbstractSocket::RemoteHostClosedError && m_state == Ready && !m_busy) {
            m_state = Disconnected;
            emit closed(QString());
            return;
        }
        if (e != QAbstractSocket::SslHandshakeFailedError)
            fail(m_sock->errorString());
    });
    connect(m_sock, &QSslSocket::sslErrors, this, [this](const QList<QSslError> &errors) {
        QStringList msgs;
        for (const QSslError &e : errors)
            msgs << e.errorString();
        fail(tr("The identity of “%1” can't be verified: %2").arg(m_cfg.host, msgs.join(QStringLiteral("; "))));
    });
    connect(m_sock, &QSslSocket::encrypted, this, [this] {
        if (m_state == Tls) {
            m_state = Authenticating;
            run({"CAPABILITY\r\n"}, [this](const QList<QList<ImapItem>> &, bool, const QString &) { login(m_openDone); });
        }
    });
}

Imap::~Imap()
{
    m_sock->abort();
}

void Imap::open(const Done &done)
{
    m_openDone = done;
    m_state = Connecting;
    m_timeout.start();
    if (m_cfg.security == Security::Ssl)
        m_sock->connectToHostEncrypted(m_cfg.host, quint16(m_cfg.port ? m_cfg.port : 993));
    else
        m_sock->connectToHost(m_cfg.host, quint16(m_cfg.port ? m_cfg.port : 143));
    m_state = Greeting;
}

void Imap::login(const Done &done)
{
    if (m_caps.contains("LOGINDISABLED") && !m_sock->isEncrypted()) {
        fail(tr("The server only accepts passwords over a secure connection. Turn on SSL in the account's settings."));
        return;
    }
    auto finish = [this, done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
        if (!ok) {
            const QString msg = tr("The user name or password for “%1” is incorrect.").arg(m_cfg.host) +
                                (text.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(text));
            m_openDone = nullptr;
            fail(msg);
            if (done)
                done(false, msg);
            return;
        }
        run({"CAPABILITY\r\n"}, [this, done](const QList<QList<ImapItem>> &, bool, const QString &) {
            m_state = Ready;
            m_timeout.stop();
            m_openDone = nullptr;
            if (done)
                done(true, QString());
        });
    };
    m_state = Authenticating;
    if (!m_cfg.oauth.isEmpty()) {
        QPointer<Imap> self = this;
        OAuth::token(m_cfg.oauth, [self, finish, done](const QString &tok, const QString &error) {
            if (!self)
                return;
            if (tok.isEmpty()) {
                self->m_openDone = nullptr;
                self->fail(error);
                if (done)
                    done(false, error);
                return;
            }
            self->run({"AUTHENTICATE XOAUTH2\r\n", OAuth::xoauth2(self->m_cfg.user, tok) + "\r\n"}, finish);
        });
        return;
    }
    const QByteArray user = m_cfg.user.toUtf8(), pass = m_cfg.password.toUtf8();
    if (m_caps.contains("AUTH=PLAIN")) {
        const QByteArray token = (QByteArray(1, '\0') + user + '\0' + pass).toBase64();
        run({"AUTHENTICATE PLAIN\r\n", token + "\r\n"}, finish);
    } else {
        auto arg = [](const QByteArray &s, QList<QByteArray> &parts) {
            bool plain = true;
            for (char c : s)
                if (uchar(c) > 126 || uchar(c) < 32)
                    plain = false;
            if (plain) {
                parts.last() += quote(s);
            } else {
                parts.last() += '{' + QByteArray::number(s.size()) + "}\r\n";
                parts << s;
            }
        };
        QList<QByteArray> parts{"LOGIN "};
        arg(user, parts);
        parts.last() += ' ';
        arg(pass, parts);
        parts.last() += "\r\n";
        run(parts, finish);
    }
}

void Imap::fail(const QString &error)
{
    if (m_state == Disconnected && !m_busy && m_queue.isEmpty())
        return;
    m_timeout.stop();
    m_state = Disconnected;
    m_sock->abort();
    QList<Command> pending;
    if (m_busy)
        pending << m_current;
    while (!m_queue.isEmpty())
        pending << m_queue.dequeue();
    m_busy = false;
    m_untagged.clear();
    if (m_openDone) {
        Done d = m_openDone;
        m_openDone = nullptr;
        d(false, error);
    }
    for (const Command &c : pending)
        if (c.done)
            c.done({}, false, error);
    emit closed(error);
}

static bool imapDebug()
{
    static const bool on = qEnvironmentVariableIsSet("MAVERNIX_IMAP_DEBUG");
    return on;
}

void Imap::run(QList<QByteArray> parts, std::function<void(const QList<QList<ImapItem>> &, bool, const QString &)> done)
{
    if (m_state == Disconnected) {
        if (done)
            done({}, false, tr("Not connected"));
        return;
    }
    Command c;
    c.tag = 'M' + QByteArray::number(++m_tagNo);
    parts[0] = c.tag + ' ' + parts[0];
    c.parts = parts;
    c.done = std::move(done);
    m_queue.enqueue(c);
    sendNext();
}

void Imap::sendNext()
{
    if (m_busy || m_queue.isEmpty() || m_state == Greeting || m_state == Connecting)
        return;
    m_current = m_queue.dequeue();
    m_busy = true;
    m_partSent = 0;
    m_untagged.clear();
    m_timeout.start();
    if (imapDebug())
        fprintf(stderr, "IMAP C: %s", m_current.parts[0].left(200).constData());
    m_sock->write(m_current.parts[0]);
}

bool Imap::takeResponse(QByteArray &out)
{
    int scan = 0;
    while (true) {
        const int nl = m_buf.indexOf("\r\n", scan);
        if (nl < 0)
            return false;
        static const QRegularExpression lit(QStringLiteral("\\{(\\d+)\\+?\\}$"));
        const QByteArray line = m_buf.mid(scan, nl - scan);
        const auto m = lit.match(QString::fromLatin1(line.right(24)));
        if (m.hasMatch()) {
            const qint64 n = m.captured(1).toLongLong();
            if (m_buf.size() < nl + 2 + n)
                return false;
            scan = int(nl + 2 + n);
            continue;
        }
        out = m_buf.left(nl + 2);
        m_buf.remove(0, nl + 2);
        return true;
    }
}

void Imap::onReadyRead()
{
    m_buf += m_sock->readAll();
    m_timeout.start();
    QByteArray resp;
    while (takeResponse(resp))
        handle(resp);
}

void Imap::handle(const QByteArray &resp)
{
    if (imapDebug())
        fprintf(stderr, "IMAP S: %s", resp.left(200).constData());
    if (resp.startsWith("* ")) {
        const QList<ImapItem> items = parseImap(resp.mid(2));
        if (m_state == Greeting) {
            if (items.value(0).is("BYE")) {
                fail(tr("The server closed the connection."));
                return;
            }
            const bool preauth = items.value(0).is("PREAUTH");
            const QByteArray line = resp.toUpper();
            const int cap = line.indexOf("[CAPABILITY ");
            if (cap >= 0)
                for (const QByteArray &c : line.mid(cap + 12, line.indexOf(']', cap) - cap - 12).split(' '))
                    m_caps.insert(c);
            m_state = Authenticating;
            if (preauth) {
                m_state = Ready;
                run({"CAPABILITY\r\n"}, [this](const QList<QList<ImapItem>> &, bool, const QString &) {
                    m_timeout.stop();
                    if (m_openDone) {
                        Done d = m_openDone;
                        m_openDone = nullptr;
                        d(true, QString());
                    }
                });
                return;
            }
            if (m_cfg.security == Security::StartTls) {
                m_state = Tls;
                run({"STARTTLS\r\n"}, [this](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
                    if (!ok) {
                        fail(tr("The server doesn't support a secure connection (STARTTLS): %1").arg(text));
                        return;
                    }
                    m_caps.clear();
                    m_sock->startClientEncryption();
                });
                return;
            }
            run({"CAPABILITY\r\n"}, [this](const QList<QList<ImapItem>> &, bool, const QString &) { login(m_openDone); });
            return;
        }
        if (items.value(0).is("CAPABILITY")) {
            m_caps.clear();
            for (int i = 1; i < items.size(); ++i)
                m_caps.insert(items[i].text.toUpper());
        }
        if (items.value(0).is("BYE") && !(m_busy && m_current.parts.value(0).contains("LOGOUT"))) {
            fail(tr("The server closed the connection."));
            return;
        }
        m_untagged << items;
        return;
    }
    if (resp.startsWith("+")) {
        if (m_busy && m_partSent + 1 < m_current.parts.size()) {
            ++m_partSent;
            m_sock->write(m_current.parts[m_partSent]);
        } else if (m_busy) {
            m_sock->write("*\r\n");
        }
        return;
    }
    if (!m_busy)
        return;
    const int sp = resp.indexOf(' ');
    if (resp.left(sp) != m_current.tag)
        return;
    const QByteArray rest = resp.mid(sp + 1).trimmed();
    const int sp2 = rest.indexOf(' ');
    const QByteArray status = rest.left(sp2 < 0 ? rest.size() : sp2).toUpper();
    QString text = QString::fromUtf8(sp2 < 0 ? QByteArray() : rest.mid(sp2 + 1));
    text.remove(QRegularExpression(QStringLiteral("^\\[[^\\]]*\\]\\s*")));
    Command c = m_current;
    const QList<QList<ImapItem>> untagged = m_untagged;
    m_busy = false;
    m_untagged.clear();
    m_timeout.stop();
    if (c.done)
        c.done(untagged, status == "OK", text);
    sendNext();
}

void Imap::list(const std::function<void(bool, const QList<ImapFolder> &, const QString &)> &done)
{
    run({"LIST \"\" \"*\"\r\n"}, [done](const QList<QList<ImapItem>> &untagged, bool ok, const QString &text) {
        QList<ImapFolder> out;
        for (const QList<ImapItem> &u : untagged) {
            if (u.size() < 4 || !u[0].is("LIST"))
                continue;
            ImapFolder f;
            f.flags = flagList(u[1]);
            f.delimiter = u[2].kind == ImapItem::Nil ? QChar() : QChar(QLatin1Char((u[2].text.isEmpty() ? char(0) : u[2].text.at(0))));
            f.raw = u[3].text;
            f.name = decodeName(f.raw);
            out << f;
        }
        done(ok, out, text);
    });
}

void Imap::select(const QByteArray &mailbox, const std::function<void(bool, const ImapStatus &, const QString &)> &done)
{
    run({"SELECT " + quote(mailbox) + "\r\n"}, [done](const QList<QList<ImapItem>> &untagged, bool ok, const QString &text) {
        ImapStatus st;
        for (const QList<ImapItem> &u : untagged) {
            if (u.size() >= 2 && u[1].is("EXISTS"))
                st.exists = u[0].text.toInt();
            if (u.size() >= 2 && u[0].is("OK")) {
                QByteArray code = u[1].text.toUpper();
                if (code.startsWith('[') && !code.endsWith(']'))
                    code += ' ' + u.value(2).text;
                code = code.mid(1).replace(']', "").simplified();
                const QList<QByteArray> f = code.split(' ');
                if (f.value(0) == "UIDVALIDITY")
                    st.uidValidity = f.value(1).toUInt();
                else if (f.value(0) == "UIDNEXT")
                    st.uidNext = f.value(1).toUInt();
            }
        }
        done(ok, st, text);
    });
}

void Imap::searchAll(const std::function<void(bool, const QList<quint32> &)> &done)
{
    run({"UID SEARCH ALL\r\n"}, [done](const QList<QList<ImapItem>> &untagged, bool ok, const QString &) {
        QList<quint32> uids;
        for (const QList<ImapItem> &u : untagged)
            if (!u.isEmpty() && u[0].is("SEARCH"))
                for (int i = 1; i < u.size(); ++i)
                    uids << u[i].text.toUInt();
        done(ok, uids);
    });
}

void Imap::fetchSummaries(const QList<quint32> &uids, const std::function<void(bool, const QList<ImapSummary> &)> &done)
{
    if (uids.isEmpty()) {
        done(true, {});
        return;
    }
    run({"UID FETCH " + uidSet(uids) +
         " (UID FLAGS RFC822.SIZE INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM TO CC SUBJECT DATE MESSAGE-ID REPLY-TO IN-REPLY-TO "
         "REFERENCES CONTENT-TYPE CONTENT-TRANSFER-ENCODING)] BODY.PEEK[TEXT]<0.1536>)\r\n"},
        [done](const QList<QList<ImapItem>> &untagged, bool ok, const QString &) {
            QList<ImapSummary> out;
            for (const QList<ImapItem> &u : untagged) {
                ImapSummary s;
                for (const auto &[k, v] : fetchPairs(u)) {
                    if (k == "UID")
                        s.uid = v.text.toUInt();
                    else if (k == "FLAGS")
                        s.flags = flagList(v);
                    else if (k == "RFC822.SIZE")
                        s.size = v.text.toLongLong();
                    else if (k == "INTERNALDATE")
                        s.internalDate = parseInternalDate(v.text);
                    else if (k.startsWith("BODY[TEXT]"))
                        s.text = v.text;
                    else if (k.startsWith("BODY["))
                        s.header = v.text;
                }
                if (s.uid)
                    out << s;
            }
            done(ok, out);
        });
}

void Imap::fetchFlags(const std::function<void(bool, const QHash<quint32, QStringList> &)> &done)
{
    run({"UID FETCH 1:* (UID FLAGS)\r\n"}, [done](const QList<QList<ImapItem>> &untagged, bool ok, const QString &) {
        QHash<quint32, QStringList> out;
        for (const QList<ImapItem> &u : untagged) {
            quint32 uid = 0;
            QStringList flags;
            for (const auto &[k, v] : fetchPairs(u)) {
                if (k == "UID")
                    uid = v.text.toUInt();
                else if (k == "FLAGS")
                    flags = flagList(v);
            }
            if (uid)
                out.insert(uid, flags);
        }
        done(ok || out.isEmpty(), out);
    });
}

void Imap::fetchMessage(quint32 uid, const std::function<void(bool, const QByteArray &)> &done)
{
    run({"UID FETCH " + QByteArray::number(uid) + " (UID BODY.PEEK[])\r\n"},
        [done, uid](const QList<QList<ImapItem>> &untagged, bool ok, const QString &) {
            for (const QList<ImapItem> &u : untagged) {
                quint32 got = 0;
                QByteArray body;
                bool has = false;
                for (const auto &[k, v] : fetchPairs(u)) {
                    if (k == "UID")
                        got = v.text.toUInt();
                    else if (k.startsWith("BODY[")) {
                        body = v.text;
                        has = true;
                    }
                }
                if (has && (got == uid || got == 0)) {
                    done(true, body);
                    return;
                }
            }
            done(false, QByteArray());
            Q_UNUSED(ok);
        });
}

void Imap::store(const QList<quint32> &uids, const QByteArray &change, const Done &done)
{
    if (uids.isEmpty()) {
        if (done)
            done(true, QString());
        return;
    }
    run({"UID STORE " + uidSet(uids) + ' ' + change + "\r\n"}, [done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
        if (done)
            done(ok, text);
    });
}

void Imap::move(const QList<quint32> &uids, const QByteArray &target, const Done &done)
{
    if (uids.isEmpty()) {
        if (done)
            done(true, QString());
        return;
    }
    const QByteArray set = uidSet(uids);
    if (m_caps.contains("MOVE")) {
        run({"UID MOVE " + set + ' ' + quote(target) + "\r\n"}, [done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
            if (done)
                done(ok, text);
        });
        return;
    }
    run({"UID COPY " + set + ' ' + quote(target) + "\r\n"}, [this, set, done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
        if (!ok) {
            if (done)
                done(false, text);
            return;
        }
        run({"UID STORE " + set + " +FLAGS.SILENT (\\Deleted)\r\n"}, [this, set, done](const QList<QList<ImapItem>> &, bool, const QString &) {
            const QByteArray cmd = m_caps.contains("UIDPLUS") ? "UID EXPUNGE " + set + "\r\n" : QByteArray("EXPUNGE\r\n");
            run({cmd}, [done](const QList<QList<ImapItem>> &, bool ok2, const QString &t2) {
                if (done)
                    done(ok2, t2);
            });
        });
    });
}

void Imap::expunge(const Done &done)
{
    run({"EXPUNGE\r\n"}, [done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
        if (done)
            done(ok, text);
    });
}

void Imap::append(const QByteArray &mailbox, const QByteArray &flags, const QByteArray &message, const Done &done)
{
    QByteArray msg = message;
    if (!msg.contains("\r\n"))
        msg.replace("\n", "\r\n");
    run({"APPEND " + quote(mailbox) + " (" + flags + ") {" + QByteArray::number(msg.size()) + "}\r\n", msg + "\r\n"},
        [done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
            if (done)
                done(ok, text);
        });
}

void Imap::create(const QByteArray &mailbox, const Done &done)
{
    run({"CREATE " + quote(mailbox) + "\r\n"}, [done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
        if (done)
            done(ok, text);
    });
}

void Imap::remove(const QByteArray &mailbox, const Done &done)
{
    run({"DELETE " + quote(mailbox) + "\r\n"}, [done](const QList<QList<ImapItem>> &, bool ok, const QString &text) {
        if (done)
            done(ok, text);
    });
}

void Imap::logout()
{
    if (m_state != Ready)
        return;
    run({"LOGOUT\r\n"}, [this](const QList<QList<ImapItem>> &, bool, const QString &) {
        m_state = Disconnected;
        m_sock->disconnectFromHost();
    });
}
