#include "Mime.h"

#include <QFileInfo>
#include <QMimeDatabase>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSysInfo>
#include <QTextDocument>
#include <QTimeZone>

#include <cerrno>
#include <iconv.h>

namespace Mime {
QString Address::display() const
{
    if (name.isEmpty())
        return email;
    return email.isEmpty() ? name : QStringLiteral("%1 <%2>").arg(name, email);
}

QString Address::shortName() const
{
    return name.isEmpty() ? email : name;
}

QList<Address> parseAddresses(const QString &list)
{
    QList<Address> out;
    QStringList items;
    QString cur;
    bool quote = false;
    int angle = 0;
    for (int i = 0; i < list.size(); ++i) {
        const QChar c = list[i];
        if (c == QLatin1Char('\\') && quote && i + 1 < list.size()) {
            cur += list[++i];
            continue;
        }
        if (c == QLatin1Char('"'))
            quote = !quote;
        else if (!quote && c == QLatin1Char('<'))
            ++angle;
        else if (!quote && c == QLatin1Char('>'))
            angle = qMax(0, angle - 1);
        if ((c == QLatin1Char(',') || c == QLatin1Char(';')) && !quote && !angle) {
            items << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    items << cur;
    for (QString s : items) {
        s = s.trimmed();
        if (s.isEmpty())
            continue;
        Address a;
        const int lt = s.lastIndexOf(QLatin1Char('<'));
        const int gt = s.lastIndexOf(QLatin1Char('>'));
        if (lt >= 0 && gt > lt) {
            a.email = s.mid(lt + 1, gt - lt - 1).trimmed();
            a.name = s.left(lt).trimmed();
        } else {
            a.email = s;
            const int p = s.indexOf(QLatin1Char('('));
            if (p > 0 && s.endsWith(QLatin1Char(')'))) {
                a.email = s.left(p).trimmed();
                a.name = s.mid(p + 1, s.size() - p - 2).trimmed();
            }
        }
        if (a.name.size() >= 2 && a.name.startsWith(QLatin1Char('"')) && a.name.endsWith(QLatin1Char('"')))
            a.name = a.name.mid(1, a.name.size() - 2);
        if (a.name == a.email)
            a.name.clear();
        out << a;
    }
    return out;
}

QString decodeText(const QByteArray &bytes, const QByteArray &charsetIn)
{
    QByteArray cs = charsetIn.trimmed().toLower();
    if (cs.isEmpty() || cs == "us-ascii" || cs == "ascii" || cs == "utf-8" || cs == "utf8" || cs == "unknown-8bit")
        return QString::fromUtf8(bytes);
    if (cs == "iso-8859-1" || cs == "latin1")
        cs = "windows-1252";
    iconv_t cd = iconv_open("UTF-8", cs.constData());
    if (cd == iconv_t(-1))
        return QString::fromUtf8(bytes);
    QByteArray out(bytes.size() * 4 + 16, Qt::Uninitialized);
    char *in = const_cast<char *>(bytes.constData());
    size_t inLeft = size_t(bytes.size());
    char *o = out.data();
    size_t outLeft = size_t(out.size());
    while (inLeft > 0) {
        if (iconv(cd, &in, &inLeft, &o, &outLeft) == size_t(-1)) {
            if (errno == EILSEQ || errno == EINVAL) {
                ++in;
                --inLeft;
                if (outLeft >= 3) {
                    memcpy(o, "\xEF\xBF\xBD", 3);
                    o += 3;
                    outLeft -= 3;
                }
                continue;
            }
            break;
        }
    }
    iconv_close(cd);
    out.truncate(int(o - out.data()));
    return QString::fromUtf8(out);
}

static QByteArray decodeQP(const QByteArray &in, bool header = false)
{
    QByteArray out;
    out.reserve(in.size());
    for (int i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (header && c == '_') {
            out += ' ';
        } else if (c == '=') {
            if (i + 1 < in.size() && (in[i + 1] == '\r' || in[i + 1] == '\n')) {
                ++i;
                if (in[i] == '\r' && i + 1 < in.size() && in[i + 1] == '\n')
                    ++i;
                continue;
            }
            bool ok = false;
            const int v = in.mid(i + 1, 2).toInt(&ok, 16);
            if (ok && i + 2 < in.size()) {
                out += char(v);
                i += 2;
            } else {
                out += c;
            }
        } else {
            out += c;
        }
    }
    return out;
}

static QByteArray encodeQP(const QByteArray &in)
{
    QByteArray out;
    int col = 0;
    auto put = [&](const QByteArray &s) {
        if (col + s.size() > 75) {
            out += "=\r\n";
            col = 0;
        }
        out += s;
        col += s.size();
    };
    const QByteArray lf = QByteArray(in).replace("\r\n", "\n");
    for (int i = 0; i < lf.size(); ++i) {
        const uchar c = uchar(lf[i]);
        if (c == '\n') {
            if (out.endsWith(' ') || out.endsWith('\t')) {
                const char last = out.back();
                out.chop(1);
                out += last == ' ' ? "=20" : "=09";
            }
            out += "\r\n";
            col = 0;
        } else if ((c >= 33 && c <= 126 && c != '=') || c == ' ' || c == '\t') {
            if (col == 0 && c == '.')
                put("=2E");
            else
                put(QByteArray(1, char(c)));
        } else {
            put("=" + QByteArray::number(c, 16).toUpper().rightJustified(2, '0'));
        }
    }
    return out;
}

static QByteArray wrap76(const QByteArray &b64)
{
    QByteArray out;
    for (int i = 0; i < b64.size(); i += 76)
        out += b64.mid(i, 76) + "\r\n";
    return out;
}

QString decodeHeader(const QByteArray &value)
{
    static const QRegularExpression word(QStringLiteral("=\\?([^?]+)\\?([bBqQ])\\?([^?]*)\\?="));
    const QString v = QString::fromUtf8(value);
    QString out;
    int pos = 0;
    bool lastWasWord = false;
    auto it = word.globalMatch(v);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString between = v.mid(pos, m.capturedStart() - pos);
        if (!(lastWasWord && between.trimmed().isEmpty()))
            out += between;
        QByteArray cs = m.captured(1).toLatin1();
        const int star = cs.indexOf('*');
        if (star >= 0)
            cs.truncate(star);
        const QByteArray data = m.captured(3).toLatin1();
        const QByteArray bytes = m.captured(2).toLower() == QLatin1String("b") ? QByteArray::fromBase64(data) : decodeQP(data, true);
        out += decodeText(bytes, cs);
        pos = int(m.capturedEnd());
        lastWasWord = true;
    }
    out += v.mid(pos);
    return out.simplified();
}

QByteArray encodeHeader(const QString &text)
{
    bool plain = true;
    for (QChar c : text)
        if (c.unicode() > 126 || (c.unicode() < 32 && c != QLatin1Char('\t')))
            plain = false;
    if (plain && !text.contains(QLatin1String("=?")))
        return text.toUtf8();
    QByteArray out;
    QString chunk;
    auto flush = [&] {
        if (chunk.isEmpty())
            return;
        if (!out.isEmpty())
            out += "\r\n ";
        out += "=?UTF-8?B?" + chunk.toUtf8().toBase64() + "?=";
        chunk.clear();
    };
    for (int i = 0; i < text.size(); ++i) {
        QString c = text[i];
        if (text[i].isHighSurrogate() && i + 1 < text.size())
            c += text[++i];
        if ((chunk + c).toUtf8().size() > 42)
            flush();
        chunk += c;
    }
    flush();
    return out;
}

QByteArray encodeAddresses(const QList<Address> &list)
{
    QList<QByteArray> parts;
    for (const Address &a : list) {
        if (a.name.isEmpty()) {
            parts << a.email.toUtf8();
            continue;
        }
        QByteArray n = encodeHeader(a.name);
        if (!n.startsWith("=?") && QRegularExpression(QStringLiteral("[()<>\\[\\]:;@\\\\,.\"]")).match(a.name).hasMatch())
            n = '"' + QByteArray(n).replace('\\', "\\\\").replace('"', "\\\"") + '"';
        parts << n + " <" + a.email.toUtf8() + ">";
    }
    return parts.join(", ");
}

static QList<QPair<QByteArray, QByteArray>> readHeaders(const QByteArray &block)
{
    QList<QPair<QByteArray, QByteArray>> out;
    const QList<QByteArray> lines = QByteArray(block).replace("\r\n", "\n").split('\n');
    for (const QByteArray &line : lines) {
        if (line.isEmpty())
            continue;
        if ((line[0] == ' ' || line[0] == '\t') && !out.isEmpty()) {
            out.last().second += ' ' + line.trimmed();
            continue;
        }
        const int colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        out.append({line.left(colon).trimmed(), line.mid(colon + 1).trimmed()});
    }
    return out;
}

static QByteArray headerOf(const QList<QPair<QByteArray, QByteArray>> &h, const QByteArray &name)
{
    for (const auto &p : h)
        if (p.first.compare(name, Qt::CaseInsensitive) == 0)
            return p.second;
    return QByteArray();
}

QByteArray Message::header(const QByteArray &name) const
{
    return headerOf(headers, name);
}

static QByteArray splitParams(const QByteArray &value, QMap<QByteArray, QString> &params)
{
    QList<QByteArray> parts;
    QByteArray cur;
    bool quote = false;
    for (char c : value) {
        if (c == '"')
            quote = !quote;
        if (c == ';' && !quote) {
            parts << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    parts << cur;
    const QByteArray type = parts.value(0).trimmed().toLower();
    QMap<QByteArray, QByteArray> raw;
    for (int i = 1; i < parts.size(); ++i) {
        const int eq = parts[i].indexOf('=');
        if (eq <= 0)
            continue;
        QByteArray k = parts[i].left(eq).trimmed().toLower();
        QByteArray v = parts[i].mid(eq + 1).trimmed();
        if (v.size() >= 2 && v.startsWith('"') && v.endsWith('"'))
            v = v.mid(1, v.size() - 2).replace("\\\"", "\"").replace("\\\\", "\\");
        raw.insert(k, v);
    }
    QMap<QByteArray, QByteArray> joined;
    QMap<QByteArray, bool> encoded;
    for (auto it = raw.begin(); it != raw.end(); ++it) {
        QByteArray k = it.key();
        bool enc = false;
        if (k.endsWith('*')) {
            enc = true;
            k.chop(1);
        }
        const int star = k.indexOf('*');
        if (star >= 0)
            k.truncate(star);
        if (enc)
            encoded[k] = true;
        joined[k] += it.value();
    }
    for (auto it = joined.begin(); it != joined.end(); ++it) {
        QByteArray v = it.value();
        if (encoded.value(it.key())) {
            const int q1 = v.indexOf('\'');
            const int q2 = q1 >= 0 ? v.indexOf('\'', q1 + 1) : -1;
            QByteArray cs = "utf-8";
            if (q2 > 0) {
                cs = v.left(q1);
                v = v.mid(q2 + 1);
            }
            params.insert(it.key(), decodeText(QByteArray::fromPercentEncoding(v), cs));
        } else {
            params.insert(it.key(), decodeHeader(v));
        }
    }
    return type;
}

QDateTime parseDate(const QByteArray &value)
{
    QString s = QString::fromLatin1(value).simplified();
    const int paren = s.indexOf(QLatin1Char('('));
    if (paren > 0)
        s = s.left(paren).trimmed();
    const int comma = s.indexOf(QLatin1Char(','));
    if (comma >= 0)
        s = s.mid(comma + 1).trimmed();
    const QStringList f = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (f.size() < 4)
        return QDateTime();
    static const QStringList months = {QStringLiteral("jan"), QStringLiteral("feb"), QStringLiteral("mar"), QStringLiteral("apr"),
                                       QStringLiteral("may"), QStringLiteral("jun"), QStringLiteral("jul"), QStringLiteral("aug"),
                                       QStringLiteral("sep"), QStringLiteral("oct"), QStringLiteral("nov"), QStringLiteral("dec")};
    const int day = f[0].toInt();
    const int month = months.indexOf(f[1].left(3).toLower()) + 1;
    int year = f[2].toInt();
    if (year < 50)
        year += 2000;
    else if (year < 100)
        year += 1900;
    const QStringList t = f[3].split(QLatin1Char(':'));
    const QTime time(t.value(0).toInt(), t.value(1).toInt(), t.value(2).toInt());
    int offset = 0;
    if (f.size() > 4) {
        const QString z = f[4];
        if ((z.startsWith(QLatin1Char('+')) || z.startsWith(QLatin1Char('-'))) && z.size() >= 5) {
            offset = (z.mid(1, 2).toInt() * 3600 + z.mid(3, 2).toInt() * 60) * (z[0] == QLatin1Char('-') ? -1 : 1);
        } else {
            static const QHash<QString, int> zones = {{QStringLiteral("EST"), -5}, {QStringLiteral("EDT"), -4}, {QStringLiteral("CST"), -6},
                                                       {QStringLiteral("CDT"), -5}, {QStringLiteral("MST"), -7}, {QStringLiteral("MDT"), -6},
                                                       {QStringLiteral("PST"), -8}, {QStringLiteral("PDT"), -7}};
            offset = zones.value(z.toUpper()) * 3600;
        }
    }
    const QDate date(year, month, day);
    if (!date.isValid() || !time.isValid())
        return QDateTime();
    return QDateTime(date, time, QTimeZone(offset)).toLocalTime();
}

QByteArray formatDate(const QDateTime &dIn)
{
    static const char *days[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const QDateTime d = dIn.toLocalTime();
    const int off = d.offsetFromUtc();
    const int a = qAbs(off) / 60;
    return QByteArray(days[d.date().dayOfWeek() - 1]) + ", " + QByteArray::number(d.date().day()) + ' ' + months[d.date().month() - 1] + ' ' +
           QByteArray::number(d.date().year()) + ' ' + d.time().toString(QStringLiteral("HH:mm:ss")).toLatin1() + ' ' + (off < 0 ? '-' : '+') +
           QByteArray::number(a / 60).rightJustified(2, '0') + QByteArray::number(a % 60).rightJustified(2, '0');
}

static void split(const QByteArray &raw, QByteArray &head, QByteArray &body)
{
    int i = raw.indexOf("\r\n\r\n");
    int skip = 4;
    const int j = raw.indexOf("\n\n");
    if (i < 0 || (j >= 0 && j < i)) {
        i = j;
        skip = 2;
    }
    if (i < 0) {
        head = raw;
        body.clear();
        return;
    }
    head = raw.left(i);
    body = raw.mid(i + skip);
}

static Part parsePart(const QList<QPair<QByteArray, QByteArray>> &h, const QByteArray &rawBody, int depth)
{
    Part p;
    const QByteArray ct = headerOf(h, "Content-Type");
    if (!ct.isEmpty())
        p.type = splitParams(ct, p.params);
    QMap<QByteArray, QString> dparams;
    const QByteArray cd = headerOf(h, "Content-Disposition");
    if (!cd.isEmpty())
        p.disposition = splitParams(cd, dparams);
    p.filename = dparams.value("filename", p.params.value("name"));
    p.contentId = headerOf(h, "Content-ID").trimmed();
    if (p.contentId.startsWith('<') && p.contentId.endsWith('>'))
        p.contentId = p.contentId.mid(1, p.contentId.size() - 2);
    const QByteArray cte = headerOf(h, "Content-Transfer-Encoding").trimmed().toLower();

    if (p.type.startsWith("multipart/") && depth < 20) {
        const QByteArray boundary = "--" + p.params.value("boundary").toUtf8();
        if (boundary.size() > 2) {
            int pos = rawBody.indexOf(boundary);
            while (pos >= 0) {
                int start = rawBody.indexOf('\n', pos);
                if (start < 0)
                    break;
                if (rawBody.mid(pos + boundary.size(), 2) == "--")
                    break;
                ++start;
                int next = rawBody.indexOf("\n" + boundary, start);
                const int end = next < 0 ? rawBody.size() : next;
                QByteArray chunk = rawBody.mid(start, end - start);
                if (chunk.endsWith('\r'))
                    chunk.chop(1);
                QByteArray ph, pb;
                if (chunk.startsWith("\r\n") || chunk.startsWith('\n')) {
                    pb = chunk.mid(chunk.indexOf('\n') + 1);
                } else {
                    split(chunk, ph, pb);
                }
                p.children << parsePart(readHeaders(ph), pb, depth + 1);
                pos = next < 0 ? -1 : next + 1;
            }
        }
        return p;
    }
    if (p.type == "message/rfc822" && depth < 20 && cte != "base64") {
        QByteArray ph, pb;
        split(rawBody, ph, pb);
        p.body = rawBody;
        return p;
    }
    if (cte == "base64")
        p.body = QByteArray::fromBase64(rawBody);
    else if (cte == "quoted-printable")
        p.body = decodeQP(rawBody);
    else
        p.body = rawBody;
    return p;
}

QString htmlToText(const QString &html)
{
    QTextDocument doc;
    QString h = html;
    h.remove(QRegularExpression(QStringLiteral("<(script|style)[^>]*>.*?</\\1>"),
                                QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption));
    doc.setHtml(h);
    return doc.toPlainText();
}

static void collect(const Part &p, Message &m, bool inAlternative)
{
    if (p.type.startsWith("multipart/")) {
        if (p.type == "multipart/alternative") {
            const Part *text = nullptr, *html = nullptr, *other = nullptr;
            for (const Part &c : p.children) {
                if (c.type == "text/plain" && !text)
                    text = &c;
                else if (c.type == "text/html" && !html)
                    html = &c;
                else if (c.type.startsWith("multipart/"))
                    other = &c;
            }
            if (other)
                collect(*other, m, true);
            if (text && m.text.isEmpty())
                m.text = decodeText(text->body, text->params.value("charset").toLatin1());
            if (html && m.html.isEmpty())
                m.html = decodeText(html->body, html->params.value("charset").toLatin1());
            return;
        }
        for (const Part &c : p.children)
            collect(c, m, inAlternative);
        return;
    }
    const bool attachment = p.disposition == "attachment" || (!p.filename.isEmpty() && !p.type.startsWith("text/"));
    if (!attachment && p.type == "text/plain") {
        const QString t = decodeText(p.body, p.params.value("charset").toLatin1());
        m.text += m.text.isEmpty() ? t : QStringLiteral("\n\n") + t;
        return;
    }
    if (!attachment && p.type == "text/html") {
        const QString t = decodeText(p.body, p.params.value("charset").toLatin1());
        if (m.html.isEmpty())
            m.html = t;
        return;
    }
    if (p.type == "message/rfc822" && !attachment) {
        const Message inner = parse(p.body);
        m.text += QStringLiteral("\n\n---------- Forwarded message ----------\nFrom: %1\nSubject: %2\n\n%3")
                      .arg(inner.from.display(), inner.subject, inner.text);
        m.attachments << inner.attachments;
        return;
    }
    Attachment a;
    a.filename = p.filename;
    if (a.filename.isEmpty()) {
        const QString ext = QMimeDatabase().mimeTypeForName(QString::fromLatin1(p.type)).preferredSuffix();
        a.filename = QObject::tr("Attachment") + (ext.isEmpty() ? QString() : QLatin1Char('.') + ext);
    }
    a.type = p.type;
    a.contentId = p.contentId;
    a.data = p.body;
    a.inlineImage = p.type.startsWith("image/") && (!p.contentId.isEmpty() || p.disposition == "inline");
    m.attachments << a;
}

static void fillHeaders(Message &m)
{
    m.subject = decodeHeader(m.header("Subject"));
    m.from = parseAddresses(decodeHeader(m.header("From"))).value(0);
    m.to = parseAddresses(decodeHeader(m.header("To")));
    m.cc = parseAddresses(decodeHeader(m.header("Cc")));
    m.replyTo = parseAddresses(decodeHeader(m.header("Reply-To")));
    m.date = parseDate(m.header("Date"));
    m.messageId = m.header("Message-ID").trimmed();
    m.inReplyTo = m.header("In-Reply-To").trimmed();
    m.references = m.header("References").simplified();
}

Message parseHeaders(const QByteArray &raw)
{
    Message m;
    QByteArray head, body;
    split(raw, head, body);
    m.headers = readHeaders(head);
    fillHeaders(m);
    return m;
}

Message parse(const QByteArray &raw)
{
    Message m;
    QByteArray head, body;
    split(raw, head, body);
    m.headers = readHeaders(head);
    fillHeaders(m);
    m.root = parsePart(m.headers, body, 0);
    collect(m.root, m, false);
    if (m.text.isEmpty() && !m.html.isEmpty())
        m.text = htmlToText(m.html);
    return m;
}

QByteArray guessType(const QString &filename)
{
    const QByteArray t = QMimeDatabase().mimeTypeForFile(filename, QMimeDatabase::MatchExtension).name().toLatin1();
    return t.isEmpty() ? QByteArray("application/octet-stream") : t;
}

static QByteArray boundary()
{
    return "Mavernix-Mail-" + QByteArray::number(QRandomGenerator::global()->generate64(), 16).toUpper() + "-part";
}

static QByteArray textPart(const QByteArray &type, const QString &text)
{
    return "Content-Type: " + type + "; charset=utf-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n" + encodeQP(text.toUtf8()) +
           "\r\n";
}

static QByteArray attachmentPart(const Attachment &a)
{
    QString name = a.filename;
    name.replace(QLatin1Char('"'), QLatin1Char('\''));
    QByteArray nameParam = encodeHeader(name);
    QByteArray part = "Content-Type: " + (a.type.isEmpty() ? QByteArray("application/octet-stream") : a.type) + "; name=\"" + nameParam + "\"\r\n";
    part += "Content-Transfer-Encoding: base64\r\n";
    if (!a.contentId.isEmpty())
        part += "Content-ID: <" + a.contentId + ">\r\n";
    part += QByteArray("Content-Disposition: ") + (a.inlineImage ? "inline" : "attachment") + "; filename=\"" + nameParam + "\"\r\n\r\n";
    part += wrap76(a.data.toBase64());
    return part;
}

QByteArray build(Outgoing &m)
{
    if (m.messageId.isEmpty()) {
        QString host = m.from.email.section(QLatin1Char('@'), 1);
        if (host.isEmpty())
            host = QSysInfo::machineHostName();
        m.messageId = '<' + QByteArray::number(QDateTime::currentMSecsSinceEpoch(), 36).toUpper() + '.' +
                      QByteArray::number(QRandomGenerator::global()->generate64(), 36).toUpper() + '@' + host.toUtf8() + '>';
    }
    QByteArray h;
    h += "From: " + encodeAddresses({m.from}) + "\r\n";
    if (!m.to.isEmpty())
        h += "To: " + encodeAddresses(m.to) + "\r\n";
    if (!m.cc.isEmpty())
        h += "Cc: " + encodeAddresses(m.cc) + "\r\n";
    h += "Subject: " + encodeHeader(m.subject) + "\r\n";
    h += "Date: " + formatDate(QDateTime::currentDateTime()) + "\r\n";
    h += "Message-ID: " + m.messageId + "\r\n";
    if (!m.inReplyTo.isEmpty())
        h += "In-Reply-To: " + m.inReplyTo + "\r\n";
    if (!m.references.isEmpty())
        h += "References: " + m.references + "\r\n";
    h += "X-Mailer: Mavernix Mail\r\nMIME-Version: 1.0\r\n";

    QByteArray body;
    QByteArray bodyType;
    if (m.html.isEmpty()) {
        body = textPart("text/plain", m.text);
    } else {
        const QByteArray b = boundary();
        body = "Content-Type: multipart/alternative; boundary=\"" + b + "\"\r\n\r\n";
        body += "--" + b + "\r\n" + textPart("text/plain", m.text);
        body += "--" + b + "\r\n" + textPart("text/html", m.html);
        body += "--" + b + "--\r\n";
    }
    if (!m.attachments.isEmpty()) {
        const QByteArray b = boundary();
        QByteArray mixed = "Content-Type: multipart/mixed; boundary=\"" + b + "\"\r\n\r\n";
        mixed += "--" + b + "\r\n" + body;
        for (const Attachment &a : m.attachments)
            mixed += "--" + b + "\r\n" + attachmentPart(a);
        mixed += "--" + b + "--\r\n";
        body = mixed;
    }
    return h + body;
}
}
