#pragma once

#include "Store.h"

#include <QAbstractScrollArea>
#include <QDate>
#include <QWidget>

class QPainter;

namespace Prefs {
int daysPerWeek();
int weekStart();
int dayStart();
int dayEnd();
int hoursShown();
bool timeInMonth();
QDate startOfWeek(const QDate &d);
}

QString timeText(const QTime &t);
QString shortTimeFormat();
QColor eventFill(const QColor &c);

class ViewEvents : public QObject {
    Q_OBJECT
public:
    static ViewEvents &instance();
    QString selUid;
    QDateTime selOriginal;
    bool isSelected(const Occurrence &o) const { return o.uid == selUid && o.original == selOriginal; }
    void select(const Occurrence &o);
    void clear();

signals:
    void selectionChanged();
    void activated(const Occurrence &o, const QRect &globalRect);
    void createRequested(const QDateTime &start, const QDateTime &end, bool allDay);
    void moveRequested(const Occurrence &o, const QDateTime &start, const QDateTime &end);
    void deleteRequested();
    void dayActivated(const QDate &d);
};

class TimeView : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit TimeView(int days, QWidget *parent = nullptr);
    void setDate(const QDate &d);
    QDate firstDay() const { return m_first; }
    int days() const { return m_days; }
    void scrollToHour(int h);
    void refresh();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    friend class TimeHeader;
    struct Hit {
        QRectF rect;
        Occurrence occ;
        bool allDay;
    };
    qreal hourHeight() const;
    int headerHeight() const;
    qreal colWidth() const;
    int gutter() const;
    QDateTime timeAt(const QPoint &vp, bool snap = true) const;
    int dayAt(int x) const;
    void updateScroll();
    void layoutAllDay();
    void paintHeader(QPainter &p, int width);
    void paintEventBox(QPainter &p, const QRectF &r, const Occurrence &o, const QDateTime &s, const QDateTime &e, bool ghost);
    const Hit *hitAt(const QPoint &p, bool header) const;

    int m_days;
    QDate m_first;
    QList<Occurrence> m_occ;
    QList<QPair<Occurrence, int>> m_allDay;
    int m_allDayRows = 0;
    QWidget *m_header;
    mutable QList<Hit> m_hits, m_headerHits;

    enum Drag { None, Move, Resize, Create, MoveAllDay };
    Drag m_drag = None;
    bool m_dragged = false;
    Occurrence m_dragOcc;
    QPoint m_pressPos;
    QDateTime m_pressTime, m_ghostStart, m_ghostEnd;
    int m_pressDay = 0;
    bool m_scrolled = false;
};

class TimeHeader : public QWidget {
public:
    explicit TimeHeader(TimeView *view);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    TimeView *m_view;
};

class MonthView : public QWidget {
    Q_OBJECT
public:
    explicit MonthView(QWidget *parent = nullptr);
    void setDate(const QDate &d);
    QDate month() const { return m_month; }
    QDate firstDay() const { return m_first; }
    int weeks() const { return m_weeks; }
    void refresh();

signals:
    void navigate(int months);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QRectF cellRect(int i) const;
    int cellAt(const QPoint &p) const;
    int headerHeight() const { return 22; }
    struct Hit {
        QRectF rect;
        Occurrence occ;
    };
    QDate m_month, m_first;
    int m_weeks = 6;
    QList<Occurrence> m_occ;
    QList<Hit> m_hits;
    QList<QPair<QRectF, QDate>> m_more;
    bool m_dragging = false;
    Occurrence m_dragOcc;
    QPoint m_pressPos;
    int m_dropCell = -1;
};

class YearView : public QWidget {
    Q_OBJECT
public:
    explicit YearView(QWidget *parent = nullptr);
    void setDate(const QDate &d);
    QDate date() const { return m_date; }

signals:
    void dayActivated(const QDate &d);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    QRectF monthRect(int m) const;
    QDate dayAt(const QPoint &p) const;
    QDate m_date;
};

class MiniMonth : public QWidget {
    Q_OBJECT
public:
    explicit MiniMonth(QWidget *parent = nullptr);
    void setMonth(const QDate &d);
    void setRange(const QDate &from, const QDate &to);
    QSize sizeHint() const override;

signals:
    void dateClicked(const QDate &d);

protected:
    void paintCal7(QPainter &p);
    void paintMojave(QPainter &p);
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    QDate firstCell() const;
    QDate m_month;
    QDate m_from, m_to;
};
