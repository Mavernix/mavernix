#pragma once

#include <QColor>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QStringList>

struct Recurrence {
    enum Freq { None, Daily, Weekly, Monthly, Yearly };
    Freq freq = None;
    int interval = 1;
    int count = 0;
    QDate until;
    QList<int> byDay;
    bool isSet() const { return freq != None; }
};

struct Event {
    QString uid;
    QString calendar;
    QString summary, location, notes, url;
    QDateTime start, end;
    bool allDay = false;
    Recurrence rule;
    QList<QDate> exdates;
    int alarm = -1;
    QDateTime created;
};

struct Occurrence {
    QString uid;
    QString calendar;
    QDateTime start, end;
    QDateTime original;
    bool repeating = false;
    const Event *event = nullptr;
};

struct Calendar {
    QString id, name;
    QColor color;
    bool visible = true;
    QString url;
    QDateTime refreshed;
    QList<Event> events;
    bool subscribed() const { return !url.isEmpty(); }
};

namespace Ics {
QList<Event> parse(const QByteArray &data, QString *calName = nullptr, QColor *color = nullptr);
QByteArray write(const Calendar &cal);
QDateTime parseDateTime(const QString &value, const QString &tzid, bool *dateOnly);
}

class Store : public QObject {
    Q_OBJECT
public:
    static Store &instance();
    static QString directory();
    static QList<QColor> palette();

    void load();
    const QList<Calendar> &calendars() const { return m_cals; }
    const Calendar *calendar(const QString &id) const;
    QColor color(const QString &calId) const;
    QString defaultCalendar() const;

    QString addCalendar(const QString &name, const QColor &color, const QString &url = QString());
    void updateCalendar(const QString &id, const QString &name, const QColor &color);
    void setVisible(const QString &id, bool on);
    void removeCalendar(const QString &id);
    void moveCalendar(int from, int to);

    QList<Occurrence> occurrences(const QDateTime &from, const QDateTime &to, bool visibleOnly = true) const;
    const Event *event(const QString &uid) const;

    QString addEvent(Event e);
    void updateEvent(const Event &e);
    void removeEvent(const QString &uid);
    void detachOccurrence(const Occurrence &o, const QDateTime &newStart, const QDateTime &newEnd, Event *out = nullptr);
    void splitSeries(const Occurrence &o, const QDateTime &newStart, const QDateTime &newEnd);
    void removeOccurrence(const Occurrence &o);
    void removeFuture(const Occurrence &o);

    int import(const QString &file, const QString &calId, QString *error);
    bool exportCalendar(const QString &calId, const QString &file) const;
    void refreshSubscriptions(bool force = false);
    QList<Event> search(const QString &text) const;

signals:
    void changed();

private:
    Store();
    void save(const QString &calId);
    void saveOrder();
    Calendar *mutableCalendar(const QString &id);
    Event *mutableEvent(const QString &uid, Calendar **cal = nullptr);

    QList<Calendar> m_cals;
    bool m_saving = false;
};

QString newUid();
