#include "Store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimeZone>
#include <QUuid>

#include <algorithm>

QString newUid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();
}

namespace {
QString unescape(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == QLatin1Char('\\') && i + 1 < s.size()) {
            const QChar n = s[++i];
            out += (n == QLatin1Char('n') || n == QLatin1Char('N')) ? QChar(u'\n') : n;
        } else {
            out += s[i];
        }
    }
    return out;
}

QString escape(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    out.replace(QLatin1Char(','), QStringLiteral("\\,"));
    out.replace(QStringLiteral("\r\n"), QStringLiteral("\\n"));
    out.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    return out;
}

int durationSecs(const QString &v)
{
    static const QRegularExpression re(QStringLiteral("^([+-])?P(?:(\\d+)W)?(?:(\\d+)D)?(?:T(?:(\\d+)H)?(?:(\\d+)M)?(?:(\\d+)S)?)?$"));
    const auto m = re.match(v.trimmed());
    if (!m.hasMatch())
        return 0;
    const int secs = m.captured(2).toInt() * 7 * 86400 + m.captured(3).toInt() * 86400 + m.captured(4).toInt() * 3600 + m.captured(5).toInt() * 60
                     + m.captured(6).toInt();
    return m.captured(1) == QLatin1String("-") ? -secs : secs;
}

struct Line {
    QString name;
    QHash<QString, QString> params;
    QString value;
};

Line splitLine(const QString &raw)
{
    Line l;
    bool quoted = false;
    int colon = -1;
    for (int i = 0; i < raw.size(); ++i) {
        if (raw[i] == QLatin1Char('"'))
            quoted = !quoted;
        else if (raw[i] == QLatin1Char(':') && !quoted) {
            colon = i;
            break;
        }
    }
    if (colon < 0)
        return l;
    const QString head = raw.left(colon);
    l.value = raw.mid(colon + 1);
    const QStringList parts = head.split(QLatin1Char(';'));
    l.name = parts.value(0).toUpper();
    for (int i = 1; i < parts.size(); ++i) {
        const int eq = parts[i].indexOf(QLatin1Char('='));
        if (eq > 0) {
            QString v = parts[i].mid(eq + 1);
            if (v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"')))
                v = v.mid(1, v.size() - 2);
            l.params.insert(parts[i].left(eq).toUpper(), v);
        }
    }
    return l;
}

QByteArray fold(const QString &line)
{
    const QByteArray u = line.toUtf8();
    QByteArray out;
    int start = 0, width = 75;
    while (u.size() - start > width) {
        int cut = start + width;
        while (cut > start && (uchar(u[cut]) & 0xC0) == 0x80)
            --cut;
        out += u.mid(start, cut - start) + "\r\n ";
        start = cut;
        width = 74;
    }
    out += u.mid(start) + "\r\n";
    return out;
}

QString utcStamp(const QDateTime &dt)
{
    return dt.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
}
}

QDateTime Ics::parseDateTime(const QString &value, const QString &tzid, bool *dateOnly)
{
    const QString v = value.trimmed();
    if (v.size() == 8) {
        if (dateOnly)
            *dateOnly = true;
        return QDateTime(QDate::fromString(v, QStringLiteral("yyyyMMdd")), QTime(0, 0));
    }
    if (dateOnly)
        *dateOnly = false;
    const QDate d = QDate::fromString(v.left(8), QStringLiteral("yyyyMMdd"));
    const QTime t = QTime::fromString(v.mid(9, 6), QStringLiteral("HHmmss"));
    if (v.endsWith(QLatin1Char('Z')))
        return QDateTime(d, t, QTimeZone::utc()).toLocalTime();
    if (!tzid.isEmpty()) {
        const QTimeZone tz(tzid.toUtf8());
        if (tz.isValid())
            return QDateTime(d, t, tz).toLocalTime();
    }
    return QDateTime(d, t);
}

QList<Event> Ics::parse(const QByteArray &data, QString *calName, QColor *color)
{
    QString text = QString::fromUtf8(data);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QStringList lines;
    for (const QString &l : text.split(QLatin1Char('\n'))) {
        if ((l.startsWith(QLatin1Char(' ')) || l.startsWith(QLatin1Char('\t'))) && !lines.isEmpty())
            lines.last() += l.mid(1);
        else if (!l.isEmpty())
            lines << l;
    }
    QList<Event> events;
    QList<QPair<Event, QDate>> overrides;
    Event cur;
    QDate recurrenceId;
    int depth = 0;
    int durSecs = -1;
    bool haveEnd = false;
    for (const QString &raw : std::as_const(lines)) {
        const Line l = splitLine(raw);
        if (l.name == QLatin1String("BEGIN")) {
            if (l.value.compare(QLatin1String("VEVENT"), Qt::CaseInsensitive) == 0) {
                depth = 1;
                cur = Event();
                recurrenceId = QDate();
                durSecs = -1;
                haveEnd = false;
            } else if (depth >= 1) {
                ++depth;
            }
            continue;
        }
        if (l.name == QLatin1String("END")) {
            if (depth == 1 && l.value.compare(QLatin1String("VEVENT"), Qt::CaseInsensitive) == 0) {
                depth = 0;
                if (!cur.start.isValid())
                    continue;
                if (!haveEnd)
                    cur.end = durSecs >= 0 ? cur.start.addSecs(durSecs) : cur.allDay ? cur.start.addDays(1) : cur.start;
                if (cur.allDay && cur.end <= cur.start)
                    cur.end = cur.start.addDays(1);
                if (cur.uid.isEmpty())
                    cur.uid = newUid();
                if (recurrenceId.isValid())
                    overrides << qMakePair(cur, recurrenceId);
                else
                    events << cur;
            } else if (depth > 1) {
                --depth;
            }
            continue;
        }
        if (depth == 0) {
            if (l.name == QLatin1String("X-WR-CALNAME") && calName)
                *calName = unescape(l.value);
            else if (l.name == QLatin1String("X-APPLE-CALENDAR-COLOR") && color)
                *color = QColor(l.value.left(7));
            continue;
        }
        if (depth == 2) {
            if (l.name == QLatin1String("TRIGGER") && !l.params.contains(QStringLiteral("VALUE")))
                cur.alarm = qMax(0, -durationSecs(l.value) / 60);
            continue;
        }
        if (depth != 1)
            continue;
        const QString tz = l.params.value(QStringLiteral("TZID"));
        if (l.name == QLatin1String("UID"))
            cur.uid = l.value.trimmed();
        else if (l.name == QLatin1String("SUMMARY"))
            cur.summary = unescape(l.value);
        else if (l.name == QLatin1String("LOCATION"))
            cur.location = unescape(l.value);
        else if (l.name == QLatin1String("DESCRIPTION"))
            cur.notes = unescape(l.value);
        else if (l.name == QLatin1String("URL"))
            cur.url = l.value.trimmed();
        else if (l.name == QLatin1String("CREATED"))
            cur.created = parseDateTime(l.value, QString(), nullptr);
        else if (l.name == QLatin1String("DTSTART")) {
            bool dateOnly = false;
            cur.start = parseDateTime(l.value, tz, &dateOnly);
            cur.allDay = dateOnly;
        } else if (l.name == QLatin1String("DTEND")) {
            cur.end = parseDateTime(l.value, tz, nullptr);
            haveEnd = true;
        } else if (l.name == QLatin1String("DURATION")) {
            durSecs = durationSecs(l.value);
        } else if (l.name == QLatin1String("RECURRENCE-ID")) {
            recurrenceId = parseDateTime(l.value, tz, nullptr).date();
        } else if (l.name == QLatin1String("EXDATE")) {
            for (const QString &v : l.value.split(QLatin1Char(',')))
                cur.exdates << parseDateTime(v, tz, nullptr).date();
        } else if (l.name == QLatin1String("RRULE")) {
            for (const QString &part : l.value.split(QLatin1Char(';'))) {
                const QString k = part.section(QLatin1Char('='), 0, 0).toUpper();
                const QString v = part.section(QLatin1Char('='), 1);
                if (k == QLatin1String("FREQ")) {
                    const QString f = v.toUpper();
                    cur.rule.freq = f == QLatin1String("DAILY")     ? Recurrence::Daily
                                    : f == QLatin1String("WEEKLY")  ? Recurrence::Weekly
                                    : f == QLatin1String("MONTHLY") ? Recurrence::Monthly
                                    : f == QLatin1String("YEARLY")  ? Recurrence::Yearly
                                                                    : Recurrence::None;
                } else if (k == QLatin1String("INTERVAL")) {
                    cur.rule.interval = qMax(1, v.toInt());
                } else if (k == QLatin1String("COUNT")) {
                    cur.rule.count = v.toInt();
                } else if (k == QLatin1String("UNTIL")) {
                    cur.rule.until = parseDateTime(v, QString(), nullptr).date();
                } else if (k == QLatin1String("BYDAY")) {
                    static const QStringList days{QStringLiteral("MO"), QStringLiteral("TU"), QStringLiteral("WE"), QStringLiteral("TH"),
                                                  QStringLiteral("FR"), QStringLiteral("SA"), QStringLiteral("SU")};
                    for (const QString &d : v.split(QLatin1Char(','))) {
                        const int i = days.indexOf(d.right(2).toUpper());
                        if (i >= 0)
                            cur.rule.byDay << i + 1;
                    }
                }
            }
        }
    }
    for (auto &o : overrides) {
        for (Event &e : events)
            if (e.uid == o.first.uid)
                e.exdates << o.second;
        o.first.uid += QLatin1Char('-') + o.second.toString(QStringLiteral("yyyyMMdd"));
        o.first.rule = Recurrence();
        events << o.first;
    }
    return events;
}

QByteArray Ics::write(const Calendar &cal)
{
    QByteArray out;
    auto put = [&](const QString &l) { out += fold(l); };
    put(QStringLiteral("BEGIN:VCALENDAR"));
    put(QStringLiteral("VERSION:2.0"));
    put(QStringLiteral("PRODID:-//Mavernix//iCal 4.0//EN"));
    put(QStringLiteral("CALSCALE:GREGORIAN"));
    put(QStringLiteral("X-WR-CALNAME:") + escape(cal.name));
    put(QStringLiteral("X-APPLE-CALENDAR-COLOR:") + cal.color.name().toUpper());
    const QString now = utcStamp(QDateTime::currentDateTime());
    for (const Event &e : cal.events) {
        put(QStringLiteral("BEGIN:VEVENT"));
        put(QStringLiteral("UID:") + e.uid);
        put(QStringLiteral("DTSTAMP:") + now);
        if (e.created.isValid())
            put(QStringLiteral("CREATED:") + utcStamp(e.created));
        put(QStringLiteral("SUMMARY:") + escape(e.summary));
        if (!e.location.isEmpty())
            put(QStringLiteral("LOCATION:") + escape(e.location));
        if (!e.notes.isEmpty())
            put(QStringLiteral("DESCRIPTION:") + escape(e.notes));
        if (!e.url.isEmpty())
            put(QStringLiteral("URL:") + e.url);
        if (e.allDay) {
            put(QStringLiteral("DTSTART;VALUE=DATE:") + e.start.date().toString(QStringLiteral("yyyyMMdd")));
            put(QStringLiteral("DTEND;VALUE=DATE:") + e.end.date().toString(QStringLiteral("yyyyMMdd")));
        } else {
            put(QStringLiteral("DTSTART:") + utcStamp(e.start));
            put(QStringLiteral("DTEND:") + utcStamp(e.end));
        }
        if (e.rule.isSet()) {
            static const char *freqs[] = {"", "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
            QString r = QStringLiteral("RRULE:FREQ=") + QString::fromLatin1(freqs[e.rule.freq]);
            if (e.rule.interval > 1)
                r += QStringLiteral(";INTERVAL=%1").arg(e.rule.interval);
            if (e.rule.count > 0)
                r += QStringLiteral(";COUNT=%1").arg(e.rule.count);
            if (e.rule.until.isValid())
                r += QStringLiteral(";UNTIL=") + (e.allDay ? e.rule.until.toString(QStringLiteral("yyyyMMdd"))
                                                           : utcStamp(QDateTime(e.rule.until, QTime(23, 59, 59))));
            if (!e.rule.byDay.isEmpty()) {
                static const char *days[] = {"", "MO", "TU", "WE", "TH", "FR", "SA", "SU"};
                QStringList d;
                for (int x : e.rule.byDay)
                    d << QString::fromLatin1(days[x]);
                r += QStringLiteral(";BYDAY=") + d.join(QLatin1Char(','));
            }
            put(r);
        }
        for (const QDate &x : e.exdates)
            put(e.allDay ? QStringLiteral("EXDATE;VALUE=DATE:") + x.toString(QStringLiteral("yyyyMMdd"))
                         : QStringLiteral("EXDATE:") + utcStamp(QDateTime(x, e.start.time())));
        if (e.alarm >= 0) {
            put(QStringLiteral("BEGIN:VALARM"));
            put(QStringLiteral("ACTION:DISPLAY"));
            put(QStringLiteral("DESCRIPTION:") + escape(e.summary));
            put(QStringLiteral("TRIGGER:-PT%1M").arg(e.alarm));
            put(QStringLiteral("END:VALARM"));
        }
        put(QStringLiteral("END:VEVENT"));
    }
    put(QStringLiteral("END:VCALENDAR"));
    return out;
}

Store &Store::instance()
{
    static Store s;
    return s;
}

Store::Store()
{
    load();
}

QString Store::directory()
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/iCal");
    QDir().mkpath(d);
    return d;
}

QList<QColor> Store::palette()
{
    return {QColor(0x2B, 0x6C, 0xE0), QColor(0x2C, 0xA3, 0x1E), QColor(0xE0, 0x24, 0x1B), QColor(0xF5, 0x88, 0x00),
            QColor(0xE5, 0x4F, 0xA8), QColor(0x8E, 0x45, 0xC8), QColor(0x8C, 0x67, 0x3E)};
}

void Store::load()
{
    m_cals.clear();
    QSettings s;
    const QStringList order = s.value(QStringLiteral("Calendars/Order")).toStringList();
    QStringList files = QDir(directory()).entryList({QStringLiteral("*.ics")}, QDir::Files);
    std::sort(files.begin(), files.end(), [&](const QString &a, const QString &b) {
        int ia = order.indexOf(QFileInfo(a).completeBaseName()), ib = order.indexOf(QFileInfo(b).completeBaseName());
        if (ia < 0)
            ia = 1 << 20;
        if (ib < 0)
            ib = 1 << 20;
        return ia != ib ? ia < ib : a < b;
    });
    for (const QString &f : files) {
        QFile file(QDir(directory()).filePath(f));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        Calendar c;
        c.id = QFileInfo(f).completeBaseName();
        c.events = Ics::parse(file.readAll(), &c.name, &c.color);
        for (Event &e : c.events)
            e.calendar = c.id;
        if (c.name.isEmpty())
            c.name = c.id;
        if (!c.color.isValid())
            c.color = palette().value(m_cals.size() % palette().size());
        c.visible = s.value(QStringLiteral("Calendars/%1/Visible").arg(c.id), true).toBool();
        c.url = s.value(QStringLiteral("Calendars/%1/Url").arg(c.id)).toString();
        c.refreshed = s.value(QStringLiteral("Calendars/%1/Refreshed").arg(c.id)).toDateTime();
        m_cals << c;
    }
    if (m_cals.isEmpty() && !s.value(QStringLiteral("Calendars/Created")).toBool()) {
        s.setValue(QStringLiteral("Calendars/Created"), true);
        addCalendar(tr("Home"), palette()[0]);
        addCalendar(tr("Work"), palette()[1]);
        return;
    }
    emit changed();
}

void Store::save(const QString &calId)
{
    const Calendar *c = calendar(calId);
    if (!c)
        return;
    QSaveFile f(QDir(directory()).filePath(calId + QStringLiteral(".ics")));
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(Ics::write(*c));
    f.commit();
}

void Store::saveOrder()
{
    QStringList order;
    for (const Calendar &c : std::as_const(m_cals))
        order << c.id;
    QSettings().setValue(QStringLiteral("Calendars/Order"), order);
}

const Calendar *Store::calendar(const QString &id) const
{
    for (const Calendar &c : m_cals)
        if (c.id == id)
            return &c;
    return nullptr;
}

Calendar *Store::mutableCalendar(const QString &id)
{
    for (Calendar &c : m_cals)
        if (c.id == id)
            return &c;
    return nullptr;
}

QColor Store::color(const QString &calId) const
{
    const Calendar *c = calendar(calId);
    return c ? c->color : palette()[0];
}

QString Store::defaultCalendar() const
{
    const QString d = QSettings().value(QStringLiteral("DefaultCalendar")).toString();
    if (const Calendar *c = calendar(d); c && !c->subscribed())
        return d;
    for (const Calendar &c : m_cals)
        if (!c.subscribed())
            return c.id;
    return QString();
}

QString Store::addCalendar(const QString &name, const QColor &color, const QString &url)
{
    Calendar c;
    c.id = newUid();
    c.name = name;
    c.color = color;
    c.url = url;
    m_cals << c;
    if (!url.isEmpty())
        QSettings().setValue(QStringLiteral("Calendars/%1/Url").arg(c.id), url);
    save(c.id);
    saveOrder();
    emit changed();
    if (!url.isEmpty())
        refreshSubscriptions(true);
    return c.id;
}

void Store::updateCalendar(const QString &id, const QString &name, const QColor &color)
{
    if (Calendar *c = mutableCalendar(id)) {
        c->name = name;
        c->color = color;
        save(id);
        emit changed();
    }
}

void Store::setVisible(const QString &id, bool on)
{
    if (Calendar *c = mutableCalendar(id)) {
        c->visible = on;
        QSettings().setValue(QStringLiteral("Calendars/%1/Visible").arg(id), on);
        emit changed();
    }
}

void Store::removeCalendar(const QString &id)
{
    for (int i = 0; i < m_cals.size(); ++i)
        if (m_cals[i].id == id) {
            m_cals.removeAt(i);
            break;
        }
    QFile::moveToTrash(QDir(directory()).filePath(id + QStringLiteral(".ics")));
    QSettings().remove(QStringLiteral("Calendars/") + id);
    saveOrder();
    emit changed();
}

void Store::moveCalendar(int from, int to)
{
    if (from < 0 || from >= m_cals.size() || to < 0 || to >= m_cals.size() || from == to)
        return;
    m_cals.move(from, to);
    saveOrder();
    emit changed();
}

static void expand(const Event &e, const QDateTime &from, const QDateTime &to, QList<Occurrence> &out)
{
    const qint64 dur = e.start.secsTo(e.end);
    auto add = [&](const QDateTime &s, const QDateTime &original, bool rep) {
        Occurrence o;
        o.uid = e.uid;
        o.calendar = e.calendar;
        o.start = s;
        o.end = s.addSecs(dur);
        o.original = original;
        o.repeating = rep;
        o.event = &e;
        out << o;
    };
    if (!e.rule.isSet()) {
        if (e.start < to && (e.end > from || (e.end == e.start && e.start >= from)))
            add(e.start, e.start, false);
        return;
    }
    const QDate d0 = e.start.date();
    const QTime t = e.start.time();
    int n = 0;
    auto take = [&](const QDate &d) -> bool {
        if (e.rule.until.isValid() && d > e.rule.until)
            return false;
        if (e.rule.count > 0 && n >= e.rule.count)
            return false;
        ++n;
        const QDateTime s(d, t);
        if (s >= to)
            return false;
        if (!e.exdates.contains(d) && s.addSecs(dur) > from)
            add(s, s, true);
        return true;
    };
    const int iv = qMax(1, e.rule.interval);
    switch (e.rule.freq) {
    case Recurrence::Daily:
        for (int k = 0; k < 400000; k += iv)
            if (!take(d0.addDays(k)))
                break;
        break;
    case Recurrence::Weekly: {
        QList<int> days = e.rule.byDay;
        if (days.isEmpty())
            days << d0.dayOfWeek();
        std::sort(days.begin(), days.end());
        const QDate week0 = d0.addDays(1 - d0.dayOfWeek());
        for (int w = 0; w < 60000; w += iv) {
            bool go = true;
            for (int d : std::as_const(days)) {
                const QDate day = week0.addDays(7 * w + d - 1);
                if (day < d0)
                    continue;
                if (!take(day)) {
                    go = false;
                    break;
                }
            }
            if (!go)
                break;
        }
        break;
    }
    case Recurrence::Monthly:
        for (int k = 0; k < 20000; k += iv) {
            const QDate m = QDate(d0.year(), d0.month(), 1).addMonths(k);
            if (d0.day() > m.daysInMonth())
                continue;
            if (!take(QDate(m.year(), m.month(), d0.day())))
                break;
        }
        break;
    case Recurrence::Yearly:
        for (int k = 0; k < 2000; k += iv) {
            const int y = d0.year() + k;
            if (!QDate::isValid(y, d0.month(), d0.day()))
                continue;
            if (!take(QDate(y, d0.month(), d0.day())))
                break;
        }
        break;
    case Recurrence::None:
        break;
    }
}

QList<Occurrence> Store::occurrences(const QDateTime &from, const QDateTime &to, bool visibleOnly) const
{
    QList<Occurrence> out;
    for (const Calendar &c : m_cals) {
        if (visibleOnly && !c.visible)
            continue;
        for (const Event &e : c.events)
            expand(e, from, to, out);
    }
    std::sort(out.begin(), out.end(), [](const Occurrence &a, const Occurrence &b) {
        if (a.start != b.start)
            return a.start < b.start;
        return a.end > b.end;
    });
    return out;
}

const Event *Store::event(const QString &uid) const
{
    for (const Calendar &c : m_cals)
        for (const Event &e : c.events)
            if (e.uid == uid)
                return &e;
    return nullptr;
}

Event *Store::mutableEvent(const QString &uid, Calendar **cal)
{
    for (Calendar &c : m_cals)
        for (Event &e : c.events)
            if (e.uid == uid) {
                if (cal)
                    *cal = &c;
                return &e;
            }
    return nullptr;
}

QString Store::addEvent(Event e)
{
    if (e.uid.isEmpty())
        e.uid = newUid();
    if (e.calendar.isEmpty() || !calendar(e.calendar))
        e.calendar = defaultCalendar();
    if (!e.created.isValid())
        e.created = QDateTime::currentDateTime();
    Calendar *c = mutableCalendar(e.calendar);
    if (!c)
        return QString();
    c->events << e;
    save(c->id);
    emit changed();
    return e.uid;
}

void Store::updateEvent(const Event &e)
{
    Calendar *old = nullptr;
    Event *cur = mutableEvent(e.uid, &old);
    if (!cur)
        return;
    if (old->id != e.calendar && calendar(e.calendar)) {
        const QString oldId = old->id;
        for (int i = 0; i < old->events.size(); ++i)
            if (old->events[i].uid == e.uid) {
                old->events.removeAt(i);
                break;
            }
        mutableCalendar(e.calendar)->events << e;
        save(oldId);
        save(e.calendar);
    } else {
        *cur = e;
        save(old->id);
    }
    emit changed();
}

void Store::removeEvent(const QString &uid)
{
    for (Calendar &c : m_cals)
        for (int i = 0; i < c.events.size(); ++i)
            if (c.events[i].uid == uid) {
                c.events.removeAt(i);
                save(c.id);
                emit changed();
                return;
            }
}

void Store::detachOccurrence(const Occurrence &o, const QDateTime &newStart, const QDateTime &newEnd, Event *out)
{
    const Event *src = event(o.uid);
    if (!src)
        return;
    Event single = *src;
    Event master = *src;
    master.exdates << o.original.date();
    single.uid = newUid();
    single.rule = Recurrence();
    single.exdates.clear();
    single.start = newStart;
    single.end = newEnd;
    single.created = QDateTime::currentDateTime();
    updateEvent(master);
    addEvent(single);
    if (out)
        *out = single;
}

void Store::splitSeries(const Occurrence &o, const QDateTime &newStart, const QDateTime &newEnd)
{
    const Event *src = event(o.uid);
    if (!src)
        return;
    Event master = *src;
    const qint64 shift = o.start.secsTo(newStart);
    const qint64 dur = newStart.secsTo(newEnd);
    if (o.original.date() == master.start.date()) {
        master.start = master.start.addSecs(shift);
        master.end = master.start.addSecs(dur);
        if (master.rule.freq == Recurrence::Weekly && !master.rule.byDay.isEmpty()) {
            const int dd = int(o.start.date().daysTo(newStart.date()));
            for (int &d : master.rule.byDay)
                d = ((d - 1 + dd) % 7 + 7) % 7 + 1;
        }
        updateEvent(master);
        return;
    }
    Event future = master;
    master.rule.until = o.original.date().addDays(-1);
    master.rule.count = 0;
    future.uid = newUid();
    future.start = newStart;
    future.end = newStart.addSecs(dur);
    future.rule.count = 0;
    future.exdates.erase(std::remove_if(future.exdates.begin(), future.exdates.end(), [&](const QDate &d) { return d < o.original.date(); }),
                         future.exdates.end());
    if (future.rule.freq == Recurrence::Weekly && !future.rule.byDay.isEmpty()) {
        const int dd = int(o.start.date().daysTo(newStart.date()));
        for (int &d : future.rule.byDay)
            d = ((d - 1 + dd) % 7 + 7) % 7 + 1;
    }
    updateEvent(master);
    addEvent(future);
}

void Store::removeOccurrence(const Occurrence &o)
{
    const Event *src = event(o.uid);
    if (!src)
        return;
    Event e = *src;
    e.exdates << o.original.date();
    updateEvent(e);
}

void Store::removeFuture(const Occurrence &o)
{
    const Event *src = event(o.uid);
    if (!src)
        return;
    if (o.original.date() <= src->start.date()) {
        removeEvent(o.uid);
        return;
    }
    Event e = *src;
    e.rule.until = o.original.date().addDays(-1);
    e.rule.count = 0;
    updateEvent(e);
}

int Store::import(const QString &file, const QString &calId, QString *error)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return -1;
    }
    QList<Event> events = Ics::parse(f.readAll());
    Calendar *c = mutableCalendar(calId);
    if (!c) {
        if (error)
            *error = tr("Choose a calendar to import into.");
        return -1;
    }
    QSet<QString> existing;
    for (const Event &e : std::as_const(c->events))
        existing.insert(e.uid);
    int n = 0;
    for (Event &e : events) {
        e.calendar = calId;
        if (existing.contains(e.uid))
            e.uid = newUid();
        c->events << e;
        ++n;
    }
    save(calId);
    emit changed();
    return n;
}

bool Store::exportCalendar(const QString &calId, const QString &file) const
{
    const Calendar *c = calendar(calId);
    if (!c)
        return false;
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(Ics::write(*c));
    return f.commit();
}

void Store::refreshSubscriptions(bool force)
{
    static QNetworkAccessManager *nam = new QNetworkAccessManager;
    for (const Calendar &c : std::as_const(m_cals)) {
        if (!c.subscribed())
            continue;
        if (!force && c.refreshed.isValid() && c.refreshed.secsTo(QDateTime::currentDateTime()) < 3600)
            continue;
        QString url = c.url;
        if (url.startsWith(QLatin1String("webcal://")))
            url.replace(0, 9, QStringLiteral("https://"));
        QNetworkRequest req{QUrl(url)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *r = nam->get(req);
        const QString id = c.id;
        connect(r, &QNetworkReply::finished, this, [this, r, id] {
            r->deleteLater();
            Calendar *cal = mutableCalendar(id);
            if (!cal || r->error() != QNetworkReply::NoError)
                return;
            QString name;
            QColor color;
            QList<Event> events = Ics::parse(r->readAll(), &name, &color);
            for (Event &e : events)
                e.calendar = id;
            cal->events = events;
            if (cal->name.isEmpty() || cal->name == cal->url)
                cal->name = name.isEmpty() ? QUrl(cal->url).host() : name;
            cal->refreshed = QDateTime::currentDateTime();
            QSettings().setValue(QStringLiteral("Calendars/%1/Refreshed").arg(id), cal->refreshed);
            save(id);
            emit changed();
        });
    }
}

QList<Event> Store::search(const QString &text) const
{
    QList<Event> out;
    for (const Calendar &c : m_cals) {
        if (!c.visible)
            continue;
        for (const Event &e : c.events)
            if (e.summary.contains(text, Qt::CaseInsensitive) || e.location.contains(text, Qt::CaseInsensitive)
                || e.notes.contains(text, Qt::CaseInsensitive))
                out << e;
    }
    std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
    return out;
}
