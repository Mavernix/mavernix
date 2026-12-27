#include "Markdown.h"
#include "Images.h"
#include "Store.h"
#include "Style.h"

#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>

namespace {
QString timestampText(qint64 secs, const QString &fmt)
{
    const QDateTime t = QDateTime::fromSecsSinceEpoch(secs).toLocalTime();
    const QLocale loc;
    if (fmt == QLatin1String("t"))
        return Style::timeText(t.time());
    if (fmt == QLatin1String("T"))
        return loc.toString(t.time(), QLocale::LongFormat);
    if (fmt == QLatin1String("d"))
        return loc.toString(t.date(), QLocale::ShortFormat);
    if (fmt == QLatin1String("D"))
        return loc.toString(t.date(), QLocale::LongFormat);
    if (fmt == QLatin1String("F"))
        return loc.toString(t, QStringLiteral("dddd, MMMM d, yyyy h:mm AP"));
    if (fmt == QLatin1String("R")) {
        const qint64 d = secs - QDateTime::currentSecsSinceEpoch();
        const qint64 a = qAbs(d);
        QString n;
        if (a < 60)
            n = QStringLiteral("%1 seconds").arg(a);
        else if (a < 3600)
            n = QStringLiteral("%1 minutes").arg(a / 60);
        else if (a < 86400)
            n = QStringLiteral("%1 hours").arg(a / 3600);
        else if (a < 86400 * 30)
            n = QStringLiteral("%1 days").arg(a / 86400);
        else if (a < 86400 * 365)
            n = QStringLiteral("%1 months").arg(a / (86400 * 30));
        else
            n = QStringLiteral("%1 years").arg(a / (86400 * 365));
        return d >= 0 ? QStringLiteral("in ") + n : n + QStringLiteral(" ago");
    }
    return loc.toString(t, QStringLiteral("MMMM d, yyyy h:mm AP"));
}

bool isEmojiOnly(const QString &text)
{
    static const QRegularExpression custom(QStringLiteral("<a?:\\w+:\\d+>"));
    QString rest = text;
    const int customCount = int(rest.count(custom));
    rest.remove(custom);
    rest.remove(QRegularExpression(QStringLiteral("\\s")));
    if (rest.isEmpty())
        return customCount > 0 && customCount <= 27;
    int count = customCount;
    const QVector<uint> cps = rest.toUcs4();
    for (uint cp : cps) {
        const bool emoji = (cp >= 0x1F000 && cp <= 0x1FAFF) || (cp >= 0x2600 && cp <= 0x27BF) || cp == 0x200D || cp == 0xFE0F
            || (cp >= 0x1F1E6 && cp <= 0x1F1FF) || (cp >= 0x1F3FB && cp <= 0x1F3FF) || cp == 0x2B50 || cp == 0x2764 || cp == 0x20E3
            || (cp >= 0xE0020 && cp <= 0xE007F);
        if (!emoji)
            return false;
        if (cp != 0x200D && cp != 0xFE0F && !(cp >= 0x1F3FB && cp <= 0x1F3FF))
            ++count;
    }
    return count > 0 && count <= 27;
}
}

QString Markdown::escape(const QString &s)
{
    return s.toHtmlEscaped();
}

Markdown::Result Markdown::toHtml(const QString &input, const QString &guildId, bool revealed, const QString &textColor)
{
    const Palette &pal = Style::c();
    const Store &st = Store::instance();
    Result res;
    res.jumbo = isEmojiOnly(input);

    QStringList pieces;
    auto stash = [&pieces](const QString &html) {
        pieces << html;
        return QStringLiteral("\x01%1\x02").arg(pieces.size() - 1);
    };

    QString s = input;
    static const QRegularExpression block(QStringLiteral("```(?:([\\w+-]+)\\n)?\\n?([\\s\\S]*?)\\n?```"));
    for (QRegularExpressionMatch m = block.match(s); m.hasMatch(); m = block.match(s)) {
        QString code = m.captured(2).toHtmlEscaped();
        code.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
        code.replace(QLatin1Char(' '), QStringLiteral("&nbsp;"));
        const QString html = QStringLiteral("<table width=\"100%\" cellpadding=\"5\" style=\"background-color:%1; margin-top:2px; margin-bottom:2px\"><tr><td>"
                                            "<span style=\"font-family:'DejaVu Sans Mono',monospace; font-size:%2px\">%3</span></td></tr></table>")
                                 .arg(pal.codeBg.name(QColor::HexArgb))
                                 .arg(Style::instance().textSize() - 1)
                                 .arg(code);
        s.replace(m.capturedStart(), m.capturedLength(), stash(html));
    }
    static const QRegularExpression inl(QStringLiteral("(``?)([^`]+?)\\1"));
    for (QRegularExpressionMatch m = inl.match(s); m.hasMatch(); m = inl.match(s)) {
        const QString html = QStringLiteral("<span style=\"font-family:'DejaVu Sans Mono',monospace; background-color:%1\">&nbsp;%2&nbsp;</span>")
                                 .arg(pal.codeBg.name(QColor::HexArgb), m.captured(2).toHtmlEscaped());
        s.replace(m.capturedStart(), m.capturedLength(), stash(html));
    }

    static const QRegularExpression esc(QStringLiteral("\\\\([*_~|`>#\\\\\\[\\]()-])"));
    for (QRegularExpressionMatch m = esc.match(s); m.hasMatch(); m = esc.match(s))
        s.replace(m.capturedStart(), m.capturedLength(), stash(m.captured(1).toHtmlEscaped()));

    static const QRegularExpression masked(QStringLiteral("\\[([^\\]\\n]+)\\]\\(<?(https?://[^)\\s>]+)>?\\)"));
    for (QRegularExpressionMatch m = masked.match(s); m.hasMatch(); m = masked.match(s)) {
        const QString html = QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:none\">%3</a>")
                                 .arg(m.captured(2).toHtmlEscaped(), pal.link.name(), m.captured(1).toHtmlEscaped());
        s.replace(m.capturedStart(), m.capturedLength(), stash(html));
    }
    static const QRegularExpression url(QStringLiteral("<?(https?://[^\\s<>]*[^\\s<>.,:;\"')\\]!?])>?"));
    for (QRegularExpressionMatch m = url.match(s); m.hasMatch(); m = url.match(s)) {
        const QString u = m.captured(1);
        QString shown = u.toHtmlEscaped();
        if (shown.size() > 60)
            shown = shown.left(57) + QStringLiteral("…");
        const QString html = QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:underline\">%3</a>").arg(u.toHtmlEscaped(), pal.link.name(), shown);
        s.replace(m.capturedStart(), m.capturedLength(), stash(html));
    }

    const QString pill = QStringLiteral("<a href=\"%1\" style=\"color:%2; background-color:%3; text-decoration:none; font-weight:bold\">%4</a>");
    static const QRegularExpression user(QStringLiteral("<@!?(\\d+)>"));
    for (QRegularExpressionMatch m = user.match(s); m.hasMatch(); m = user.match(s)) {
        const QString id = m.captured(1);
        const QString html = pill.arg(QStringLiteral("user:") + id, pal.mentionText.name(), pal.mentionBg.name(QColor::HexArgb),
                                      QStringLiteral("@") + st.displayName(id, guildId).toHtmlEscaped());
        s.replace(m.capturedStart(), m.capturedLength(), stash(html));
    }
    static const QRegularExpression role(QStringLiteral("<@&(\\d+)>"));
    for (QRegularExpressionMatch m = role.match(s); m.hasMatch(); m = role.match(s)) {
        QString name = QStringLiteral("deleted-role");
        QColor color = pal.mentionText;
        for (const Role &r : st.guild(guildId).roles)
            if (r.id == m.captured(1)) {
                name = r.name;
                if (r.color)
                    color = QColor::fromRgb(QRgb(r.color));
            }
        s.replace(m.capturedStart(), m.capturedLength(),
                  stash(pill.arg(QStringLiteral("role:") + m.captured(1), color.name(), pal.mentionBg.name(QColor::HexArgb),
                                 QStringLiteral("@") + name.toHtmlEscaped())));
    }
    static const QRegularExpression chan(QStringLiteral("<#(\\d+)>"));
    for (QRegularExpressionMatch m = chan.match(s); m.hasMatch(); m = chan.match(s)) {
        const Channel c = st.channel(m.captured(1));
        const QString name = c.name.isEmpty() ? QStringLiteral("unknown") : c.name;
        s.replace(m.capturedStart(), m.capturedLength(),
                  stash(pill.arg(QStringLiteral("channel:") + m.captured(1), pal.mentionText.name(), pal.mentionBg.name(QColor::HexArgb),
                                 QStringLiteral("#") + name.toHtmlEscaped())));
    }
    static const QRegularExpression emoji(QStringLiteral("<(a?):(\\w+):(\\d+)>"));
    const int emojiPx = res.jumbo ? 44 : qRound(Style::instance().textSize() * 1.45);
    for (QRegularExpressionMatch m = emoji.match(s); m.hasMatch(); m = emoji.match(s)) {
        const QString src = Images::emojiUrl(m.captured(3), !m.captured(1).isEmpty(), res.jumbo ? 96 : 48);
        s.replace(m.capturedStart(), m.capturedLength(),
                  stash(QStringLiteral("<img src=\"%1\" width=\"%2\" height=\"%2\" title=\":%3:\" style=\"vertical-align:middle\">")
                            .arg(src)
                            .arg(emojiPx)
                            .arg(m.captured(2))));
    }
    static const QRegularExpression ts(QStringLiteral("<t:(-?\\d+)(?::([tTdDfFR]))?>"));
    for (QRegularExpressionMatch m = ts.match(s); m.hasMatch(); m = ts.match(s)) {
        const QString html = QStringLiteral("<span style=\"background-color:%1\">%2</span>")
                                 .arg(pal.codeBg.name(QColor::HexArgb), timestampText(m.captured(1).toLongLong(), m.captured(2)).toHtmlEscaped());
        s.replace(m.capturedStart(), m.capturedLength(), stash(html));
    }
    s.replace(QStringLiteral("@everyone"), stash(pill.arg(QStringLiteral("everyone:"), pal.mentionText.name(), pal.mentionBg.name(QColor::HexArgb), QStringLiteral("@everyone"))));
    s.replace(QStringLiteral("@here"), stash(pill.arg(QStringLiteral("everyone:"), pal.mentionText.name(), pal.mentionBg.name(QColor::HexArgb), QStringLiteral("@here"))));

    s = s.toHtmlEscaped();

    struct Rule {
        QRegularExpression re;
        QString open, close;
    };
    static const QVector<Rule> rules = {
        {QRegularExpression(QStringLiteral("\\*\\*\\*(.+?)\\*\\*\\*")), QStringLiteral("<b><i>"), QStringLiteral("</i></b>")},
        {QRegularExpression(QStringLiteral("\\*\\*(.+?)\\*\\*")), QStringLiteral("<b>"), QStringLiteral("</b>")},
        {QRegularExpression(QStringLiteral("__(.+?)__")), QStringLiteral("<u>"), QStringLiteral("</u>")},
        {QRegularExpression(QStringLiteral("(?<![\\w*])\\*(?!\\s)(.+?)(?<!\\s)\\*(?![\\w*])")), QStringLiteral("<i>"), QStringLiteral("</i>")},
        {QRegularExpression(QStringLiteral("(?<!\\w)_(.+?)_(?!\\w)")), QStringLiteral("<i>"), QStringLiteral("</i>")},
        {QRegularExpression(QStringLiteral("~~(.+?)~~")), QStringLiteral("<s>"), QStringLiteral("</s>")},
    };
    for (const Rule &r : rules)
        s.replace(r.re, r.open + QStringLiteral("\\1") + r.close);
    static const QRegularExpression spoiler(QStringLiteral("\\|\\|([\\s\\S]+?)\\|\\|"));
    if (spoiler.match(s).hasMatch()) {
        res.hasSpoiler = true;
        if (revealed)
            s.replace(spoiler, QStringLiteral("<span style=\"background-color:%1\">\\1</span>").arg(pal.codeBg.name(QColor::HexArgb)));
        else
            s.replace(spoiler, QStringLiteral("<a href=\"spoiler:\" style=\"text-decoration:none; color:%1; background-color:%1\">\\1</a>").arg(pal.spoiler.name()));
    }

    const QStringList lines = s.split(QLatin1Char('\n'));
    QStringList out;
    bool inQuoteAll = false;
    for (QString line : lines) {
        if (line.startsWith(QStringLiteral("&gt;&gt;&gt; "))) {
            inQuoteAll = true;
            line = line.mid(13);
        }
        bool quote = inQuoteAll;
        if (line.startsWith(QStringLiteral("&gt; "))) {
            quote = true;
            line = line.mid(5);
        } else if (line == QLatin1String("&gt;")) {
            quote = true;
            line.clear();
        }
        static const QRegularExpression heading(QStringLiteral("^(#{1,3}) (.+)$"));
        static const QRegularExpression sub(QStringLiteral("^-# (.+)$"));
        static const QRegularExpression list(QStringLiteral("^(\\s*)[-*] (.+)$"));
        static const QRegularExpression olist(QStringLiteral("^(\\s*)(\\d+)\\. (.+)$"));
        QRegularExpressionMatch m;
        const int base = Style::instance().textSize();
        if ((m = heading.match(line)).hasMatch()) {
            const int px = base + (4 - m.captured(1).size()) * 3;
            line = QStringLiteral("<span style=\"font-size:%1px; font-weight:bold\">%2</span>").arg(px).arg(m.captured(2));
        } else if ((m = sub.match(line)).hasMatch()) {
            line = QStringLiteral("<span style=\"font-size:%1px; color:%2\">%3</span>").arg(base - 2).arg(pal.chatInfo.name(), m.captured(1));
        } else if ((m = list.match(line)).hasMatch()) {
            line = QStringLiteral("%1&nbsp;&nbsp;•&nbsp;%2").arg(QString(m.captured(1).size() * 2, QLatin1Char(' ')).replace(QLatin1Char(' '), QStringLiteral("&nbsp;")), m.captured(2));
        } else if ((m = olist.match(line)).hasMatch()) {
            line = QStringLiteral("&nbsp;&nbsp;%1.&nbsp;%2").arg(m.captured(2), m.captured(3));
        }
        if (quote)
            line = QStringLiteral("<span style=\"color:%1\">▍</span>&nbsp;%2").arg(pal.quoteBar.name(QColor::HexArgb), line);
        out << line;
    }
    s = out.join(QStringLiteral("<br>"));

    static const QRegularExpression slot(QStringLiteral("\x01(\\d+)\x02"));
    for (int pass = 0; pass < 3 && s.contains(QChar(1)); ++pass) {
        QString rebuilt;
        int last = 0;
        for (auto it = slot.globalMatch(s); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            rebuilt += s.mid(last, m.capturedStart() - last);
            rebuilt += pieces.value(m.captured(1).toInt());
            last = m.capturedEnd();
        }
        rebuilt += s.mid(last);
        s = rebuilt;
    }
    const int px = res.jumbo ? 40 : Style::instance().textSize();
    res.html = QStringLiteral("<span style=\"color:%1; font-size:%2px\">%3</span>").arg(textColor).arg(px).arg(s);
    return res;
}

QString Markdown::toPlain(const QString &input, const QString &guildId)
{
    const Store &st = Store::instance();
    QString s = input;
    static const QRegularExpression user(QStringLiteral("<@!?(\\d+)>"));
    for (QRegularExpressionMatch m = user.match(s); m.hasMatch(); m = user.match(s))
        s.replace(m.capturedStart(), m.capturedLength(), QStringLiteral("@") + st.displayName(m.captured(1), guildId));
    static const QRegularExpression chan(QStringLiteral("<#(\\d+)>"));
    for (QRegularExpressionMatch m = chan.match(s); m.hasMatch(); m = chan.match(s))
        s.replace(m.capturedStart(), m.capturedLength(), QStringLiteral("#") + st.channel(m.captured(1)).name);
    static const QRegularExpression role(QStringLiteral("<@&(\\d+)>"));
    s.replace(role, QStringLiteral("@role"));
    static const QRegularExpression emoji(QStringLiteral("<a?(:\\w+:)\\d+>"));
    s.replace(emoji, QStringLiteral("\\1"));
    static const QRegularExpression ts(QStringLiteral("<t:(-?\\d+)(?::([tTdDfFR]))?>"));
    for (QRegularExpressionMatch m = ts.match(s); m.hasMatch(); m = ts.match(s))
        s.replace(m.capturedStart(), m.capturedLength(), timestampText(m.captured(1).toLongLong(), m.captured(2)));
    static const QRegularExpression spoiler(QStringLiteral("\\|\\|[\\s\\S]+?\\|\\|"));
    s.replace(spoiler, QStringLiteral("▒▒▒▒"));
    static const QRegularExpression marks(QStringLiteral("(\\*\\*|__|~~|```\\w*|`)"));
    s.remove(marks);
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return s.simplified();
}
