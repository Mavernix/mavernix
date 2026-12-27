#include "Views.h"

#include "AquaPaint.h"
#include "AquaTheme.h"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QSettings>

#include <algorithm>
#include <cmath>

using namespace Aqua;

int Prefs::daysPerWeek()
{
    return QSettings().value(QStringLiteral("DaysPerWeek"), 7).toInt() == 5 ? 5 : 7;
}

int Prefs::weekStart()
{
    return QSettings().value(QStringLiteral("WeekStart"), int(QLocale().firstDayOfWeek())).toInt();
}

int Prefs::dayStart()
{
    return qBound(0, QSettings().value(QStringLiteral("DayStart"), 8).toInt(), 23);
}

int Prefs::dayEnd()
{
    return qBound(dayStart() + 1, QSettings().value(QStringLiteral("DayEnd"), 18).toInt(), 24);
}

int Prefs::hoursShown()
{
    return qBound(6, QSettings().value(QStringLiteral("HoursShown"), 12).toInt(), 24);
}

bool Prefs::timeInMonth()
{
    return QSettings().value(QStringLiteral("TimeInMonth"), false).toBool();
}

QDate Prefs::startOfWeek(const QDate &d)
{
    const int ws = daysPerWeek() == 5 ? Qt::Monday : weekStart();
    return d.addDays(-((d.dayOfWeek() - ws + 7) % 7));
}

QString shortTimeFormat()
{
    QString f = QLocale().timeFormat(QLocale::ShortFormat);
    f.remove(QStringLiteral(":ss")).remove(QStringLiteral(".ss"));
    return f.trimmed();
}

QString timeText(const QTime &t)
{
    return QLocale().toString(t, shortTimeFormat());
}

static QString hourLabel(int h)
{
    const QString fmt = QLocale().timeFormat(QLocale::ShortFormat);
    if (!fmt.contains(QLatin1Char('a'), Qt::CaseInsensitive))
        return QStringLiteral("%1:00").arg(h, 2, 10, QLatin1Char('0'));
    if (h == 12)
        return QObject::tr("Noon");
    return QStringLiteral("%1 %2").arg(h % 12 == 0 ? 12 : h % 12).arg(h < 12 ? QLocale().amText() : QLocale().pmText());
}

QColor eventFill(const QColor &c)
{
    if (Theme::dark())
        return QColor::fromRgbF(c.redF() * 0.45 + 0.10, c.greenF() * 0.45 + 0.10, c.blueF() * 0.45 + 0.11);
    return QColor::fromRgbF(c.redF() * 0.28 + 0.72, c.greenF() * 0.28 + 0.72, c.blueF() * 0.28 + 0.72);
}

static QColor eventText(const QColor &c)
{
    return Theme::dark() ? c.lighter(170) : c.darker(190);
}

static bool cal7only() { return Theme::mavericks() && !Theme::mountainLion() && !Theme::mojave(); }

static QColor gridBg()
{
    return Theme::dark() ? QColor(34, 34, 36) : QColor(Qt::white);
}

static QColor gridShade()
{
    if (cal7only() && !Theme::dark())
        return QColor(245, 245, 245);
    return Theme::dark() ? QColor(28, 28, 30) : QColor(242, 242, 242);
}

static QColor gridLine()
{
    if (Theme::mountainLion() && !Theme::dark())
        return QColor(204, 204, 204);
    if (Theme::mojave() && !Theme::dark())
        return QColor(230, 229, 230);
    return Theme::dark() ? QColor(62, 62, 66) : QColor(214, 214, 214);
}

static bool lion() { return Theme::mountainLion(); }
static qreal boxGap() { return cal7only() ? 5.33 : 0; }

static QColor todayTint()
{
    if (lion())
        return Theme::dark() ? QColor(36, 48, 70) : QColor(233, 239, 247);
    if (Theme::mojave())
        return Qt::transparent;
    if (Theme::mavericks())
        return Theme::dark() ? QColor(70, 40, 44) : QColor(255, 240, 240);
    return Theme::dark() ? QColor(36, 48, 70) : QColor(227, 236, 251);
}

static bool mav() { return Theme::mavericks() || lion(); }

static QColor todayRed()
{
    if (Theme::mojave() && !Theme::dark())
        return QColor(236, 77, 61);
    return Theme::dark() ? QColor(255, 110, 100) : QColor(212, 48, 44);
}

static QColor todayAccent()
{
    return lion() ? QColor(38, 120, 228) : todayRed();
}

static bool weekend(const QDate &d)
{
    return d.dayOfWeek() >= 6;
}

static bool isAllDayLike(const Occurrence &o)
{
    if (o.event && o.event->allDay)
        return true;
    return o.start.secsTo(o.end) >= 86400;
}

static QDateTime midnight(const QDate &d)
{
    return QDateTime(d, QTime(0, 0));
}

ViewEvents &ViewEvents::instance()
{
    static ViewEvents v;
    return v;
}

void ViewEvents::select(const Occurrence &o)
{
    selUid = o.uid;
    selOriginal = o.original;
    emit selectionChanged();
}

void ViewEvents::clear()
{
    if (selUid.isEmpty())
        return;
    selUid.clear();
    selOriginal = QDateTime();
    emit selectionChanged();
}

static bool readOnly(const Occurrence &o)
{
    const Calendar *c = Store::instance().calendar(o.calendar);
    return c && c->subscribed();
}

TimeHeader::TimeHeader(TimeView *view)
    : QWidget(view)
    , m_view(view)
{
}

void TimeHeader::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    m_view->paintHeader(p, width());
}

void TimeHeader::mousePressEvent(QMouseEvent *e)
{
    m_view->setFocus();
    const TimeView::Hit *h = m_view->hitAt(e->position().toPoint(), true);
    if (!h) {
        ViewEvents::instance().clear();
        return;
    }
    ViewEvents::instance().select(h->occ);
    m_view->m_dragOcc = h->occ;
    m_view->m_drag = readOnly(h->occ) ? TimeView::None : TimeView::MoveAllDay;
    m_view->m_dragged = false;
    m_view->m_pressPos = e->position().toPoint();
    m_view->m_pressDay = m_view->dayAt(e->position().toPoint().x());
    m_view->m_ghostStart = h->occ.start;
    m_view->m_ghostEnd = h->occ.end;
}

void TimeHeader::mouseMoveEvent(QMouseEvent *e)
{
    if (m_view->m_drag != TimeView::MoveAllDay)
        return;
    if ((e->position().toPoint() - m_view->m_pressPos).manhattanLength() > 3)
        m_view->m_dragged = true;
    const int dd = m_view->dayAt(e->position().toPoint().x()) - m_view->m_pressDay;
    m_view->m_ghostStart = m_view->m_dragOcc.start.addDays(dd);
    m_view->m_ghostEnd = m_view->m_dragOcc.end.addDays(dd);
    update();
}

void TimeHeader::mouseReleaseEvent(QMouseEvent *)
{
    if (m_view->m_drag == TimeView::MoveAllDay && m_view->m_dragged && m_view->m_ghostStart != m_view->m_dragOcc.start)
        emit ViewEvents::instance().moveRequested(m_view->m_dragOcc, m_view->m_ghostStart, m_view->m_ghostEnd);
    m_view->m_drag = TimeView::None;
    update();
}

void TimeHeader::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (const TimeView::Hit *h = m_view->hitAt(e->position().toPoint(), true)) {
        emit ViewEvents::instance().activated(h->occ, QRect(mapToGlobal(h->rect.topLeft().toPoint()), h->rect.size().toSize()));
        return;
    }
    if (e->position().x() < m_view->gutter())
        return;
    const QDate d = m_view->m_first.addDays(m_view->dayAt(e->position().toPoint().x()));
    emit ViewEvents::instance().createRequested(midnight(d), midnight(d.addDays(1)), true);
}

TimeView::TimeView(int days, QWidget *parent)
    : QAbstractScrollArea(parent)
    , m_days(days)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Theme::mojave() ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAlwaysOn);
    setFocusPolicy(Qt::StrongFocus);
    m_header = new TimeHeader(this);
    viewport()->setMouseTracking(true);
    connect(&Store::instance(), &Store::changed, this, &TimeView::refresh);
    connect(&ViewEvents::instance(), &ViewEvents::selectionChanged, this, [this] {
        viewport()->update();
        m_header->update();
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        viewport()->update();
        m_header->update();
    });
    setDate(QDate::currentDate());
}

void TimeView::setDate(const QDate &d)
{
    m_first = m_days == 1 ? d : Prefs::startOfWeek(d);
    if (m_days > 1)
        m_days = Prefs::daysPerWeek();
    refresh();
}

void TimeView::refresh()
{
    m_occ = Store::instance().occurrences(midnight(m_first), midnight(m_first.addDays(m_days)));
    layoutAllDay();
    setViewportMargins(0, headerHeight(), 0, 0);
    const QRect cr = contentsRect();
    m_header->setGeometry(cr.left(), cr.top(), cr.width(), headerHeight());
    updateScroll();
    viewport()->update();
    m_header->update();
}

void TimeView::layoutAllDay()
{
    m_allDay.clear();
    QList<QList<QPair<int, int>>> rows;
    for (const Occurrence &o : std::as_const(m_occ)) {
        if (!isAllDayLike(o))
            continue;
        const int d0 = qMax(0, int(m_first.daysTo(o.start.date())));
        const int d1 = qMin(m_days - 1, int(m_first.daysTo(o.end.addSecs(-1).date())));
        int row = 0;
        for (;; ++row) {
            if (row >= rows.size())
                rows.append(QList<QPair<int, int>>());
            bool free = true;
            for (const auto &span : rows[row])
                if (!(d1 < span.first || d0 > span.second))
                    free = false;
            if (free)
                break;
        }
        rows[row] << qMakePair(d0, d1);
        m_allDay << qMakePair(o, row);
    }
    m_allDayRows = int(rows.size());
}

int TimeView::headerHeight() const
{
    if (Theme::mojave())
        return 31 + qMax(1, qMin(m_allDayRows, 6)) * 22 + 3;
    return 22 + qMax(1, qMin(m_allDayRows, 6)) * 18 + (lion() ? 8 : cal7only() ? 15 : 6);
}

qreal TimeView::hourHeight() const
{
    if (lion())
        return qMax<qreal>(26, std::floor(viewport()->height() / (Prefs::hoursShown() + 0.5)));
    return qMax<qreal>(26, viewport()->height() / qreal(Prefs::hoursShown()));
}

int TimeView::gutter() const
{
    return Theme::mojave() ? 75 : cal7only() ? 60 : 54;
}

qreal TimeView::colWidth() const
{
    return (viewport()->width() - gutter()) / qreal(m_days);
}

int TimeView::dayAt(int x) const
{
    return qBound(0, int(std::floor((x - gutter()) / colWidth())), m_days - 1);
}

QDateTime TimeView::timeAt(const QPoint &vp, bool snap) const
{
    const int day = dayAt(vp.x());
    qreal secs = (vp.y() + verticalScrollBar()->value()) / hourHeight() * 3600;
    secs = qBound<qreal>(0, secs, 86400);
    if (snap)
        secs = std::round(secs / 900) * 900;
    return midnight(m_first.addDays(day)).addSecs(qint64(secs));
}

void TimeView::updateScroll()
{
    const int total = int(24 * hourHeight());
    verticalScrollBar()->setRange(0, qMax(0, total - viewport()->height()));
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setSingleStep(int(hourHeight() / 2));
}

void TimeView::scrollToHour(int h)
{
    updateScroll();
    verticalScrollBar()->setValue(qMax(0, int(h * hourHeight()) - 18));
}

void TimeView::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    const int value = verticalScrollBar()->value();
    const qreal oldH = verticalScrollBar()->property("hh").toReal();
    const QRect cr = contentsRect();
    m_header->setGeometry(cr.left(), cr.top(), cr.width(), headerHeight());
    updateScroll();
    if (!m_scrolled && viewport()->height() > 150) {
        m_scrolled = true;
        verticalScrollBar()->setValue(qMax(0, int(Prefs::dayStart() * hourHeight()) - 18));
    } else if (oldH > 0) {
        verticalScrollBar()->setValue(int(value / oldH * hourHeight()));
    }
    verticalScrollBar()->setProperty("hh", hourHeight());
}

void TimeView::scrollContentsBy(int, int)
{
    viewport()->update();
}

bool TimeView::eventFilter(QObject *o, QEvent *e)
{
    return QAbstractScrollArea::eventFilter(o, e);
}

void TimeView::paintEventBox(QPainter &p, const QRectF &r, const Occurrence &o, const QDateTime &s, const QDateTime &e, bool ghost)
{
    const QColor c = Store::instance().color(o.calendar);
    const bool sel = ghost || ViewEvents::instance().isSelected(o);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QColor fill = sel ? c : eventFill(c);
    if (ghost)
        fill.setAlpha(200);
    p.setPen(QPen(sel ? c.darker(130) : c, 1));
    p.setBrush(fill);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    if (!sel) {
        QPainterPath clip;
        clip.addRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        p.setClipPath(clip);
        QColor band = c;
        band.setAlpha(Theme::dark() ? 120 : 70);
        p.fillRect(QRectF(r.left(), r.top(), r.width(), qMin<qreal>(15, r.height())), band);
        p.setClipping(false);
    }
    const QColor text = sel ? QColor(Qt::white) : eventText(c);
    const QRectF tr = r.adjusted(4, 1, -3, -1);
    p.setClipRect(tr);
    const QFont tf = Theme::font(10, true);
    const QFont nf = Theme::font(11);
    const QString time = timeText(s.time());
    const QString title = o.event ? (o.event->summary.isEmpty() ? QObject::tr("New Event") : o.event->summary) : QString();
    p.setPen(text);
    if (r.height() < 30) {
        p.setFont(tf);
        const int tw = p.fontMetrics().horizontalAdvance(time + QLatin1Char(' '));
        p.drawText(tr, Qt::AlignLeft | Qt::AlignTop, time);
        p.setFont(nf);
        p.setPen(sel ? QColor(Qt::white) : (Theme::dark() ? QColor(235, 235, 235) : QColor(30, 30, 30)));
        p.drawText(tr.adjusted(tw, 0, 0, 0), Qt::AlignLeft | Qt::AlignTop, title);
    } else {
        p.setFont(tf);
        p.drawText(tr, Qt::AlignLeft | Qt::AlignTop, time);
        p.setFont(nf);
        p.setPen(sel ? QColor(Qt::white) : (Theme::dark() ? QColor(235, 235, 235) : QColor(30, 30, 30)));
        QString body = title;
        if (o.event && !o.event->location.isEmpty())
            body += QLatin1Char('\n') + o.event->location;
        p.drawText(tr.adjusted(0, 14, 0, 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, body);
    }
    Q_UNUSED(e)
    p.restore();
}

void TimeView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const int w = viewport()->width(), h = viewport()->height();
    const qreal hh = hourHeight();
    const qreal y0 = -verticalScrollBar()->value();
    const qreal cw = colWidth();
    const int g = gutter();
    p.fillRect(QRect(0, 0, w, h), gridBg());
    const QDate today = QDate::currentDate();
    for (int d = 0; d < m_days; ++d) {
        const QRectF col(g + d * cw, y0, cw, 24 * hh);
        if (mav() && !lion()) {
            const QRectF box = col.adjusted(0, 0, -boxGap(), 0);
            if (m_first.addDays(d) == today)
                p.fillRect(box, todayTint());
            else if (weekend(m_first.addDays(d)) && m_days > 1)
                p.fillRect(box, gridShade());
            continue;
        }
        if (m_first.addDays(d) == today)
            p.fillRect(col, todayTint());
        QColor shade = gridShade();
        if (m_first.addDays(d) == today)
            shade = lion() && !Theme::dark() ? QColor(221, 226, 234) : todayTint().darker(104);
        p.fillRect(QRectF(col.left(), y0, cw, Prefs::dayStart() * hh), shade);
        p.fillRect(QRectF(col.left(), y0 + Prefs::dayEnd() * hh, cw, (24 - Prefs::dayEnd()) * hh), shade);
    }
    p.setFont(Theme::font(10));
    for (int hr = 0; hr <= 24; ++hr) {
        const qreal y = std::floor(y0 + hr * hh) + 0.5;
        const bool ml = lion() && !Theme::dark();
        if (cal7only()) {
            const QColor hl = Theme::dark() ? QColor(58, 58, 62) : QColor(230, 228, 228);
            const QColor hf = Theme::dark() ? QColor(50, 50, 54) : QColor(236, 235, 235);
            for (int d = 0; d < m_days; ++d) {
                const qreal l = g + d * cw + (d == 0 ? 0 : 3), rr = g + (d + 1) * cw - boxGap() - (d == m_days - 1 ? 0 : 3);
                p.setPen(hl);
                p.drawLine(QPointF(l, y), QPointF(rr, y));
                const qreal hy = std::floor(y + hh / 2) + 0.5;
                p.setPen(Theme::dark() ? QColor(44, 44, 48) : QColor(249, 248, 248));
                p.drawLine(QPointF(l, hy), QPointF(rr, hy));
                QPen dots(hf, 1);
                dots.setDashPattern({1, 1});
                p.setPen(dots);
                p.drawLine(QPointF(l, hy), QPointF(rr, hy));
            }
            if (hr > 0 && hr < 24) {
                p.setFont(Theme::helvetica(10, true));
                p.setPen(hr == 12 ? (Theme::dark() ? QColor(210, 210, 214) : QColor(51, 51, 51))
                                  : Theme::dark() ? QColor(130, 130, 134) : QColor(176, 176, 176));
                p.drawText(QRectF(0, y - 8, g - 6, 16), Qt::AlignRight | Qt::AlignVCenter, hourLabel(hr));
            }
            continue;
        }
        p.setPen(ml ? QColor(0, 0, 0, 51) : gridLine());
        p.drawLine(QPointF(g, y), QPointF(w, y));
        QPen dotted(ml ? QColor(0, 0, 0, 47) : gridLine().lighter(Theme::dark() ? 80 : 108), 1, Qt::DotLine);
        if (ml)
            dotted.setDashPattern({1, 1});
        p.setPen(dotted);
        if (!Theme::mojave())
            p.drawLine(QPointF(g, y + hh / 2), QPointF(w, y + hh / 2));
        if (hr > 0 && hr < 24) {
            if (mav()) {
                p.setFont(Theme::font(10, true));
                p.setPen(Theme::dark() ? QColor(170, 170, 170) : QColor(80, 80, 80));
            } else {
                p.setPen(Theme::c().secondaryText);
            }
            if (lion()) {
                p.setFont(Theme::helvetica(11));
                p.setPen(Theme::dark() ? QColor(150, 150, 154) : QColor(140, 140, 140));
            } else if (Theme::mojave()) {
                p.setFont(Theme::font(11));
                p.setPen(Theme::dark() ? QColor(120, 120, 124) : QColor(191, 191, 191));
            }
            p.drawText(QRectF(0, y - 8, g - (Theme::mojave() ? 8 : 6), 16), Qt::AlignRight | Qt::AlignVCenter, hourLabel(hr));
        }
    }
    p.setFont(Theme::font(10));
    p.setPen(gridLine());
    for (int d = 0; d <= m_days && !cal7only(); ++d) {
        const qreal x = std::floor(g + d * cw) + 0.5;
        p.drawLine(QPointF(x, 0), QPointF(x, h));
    }

    m_hits.clear();
    const bool ghosting = m_dragged && (m_drag == Move || m_drag == Resize);
    for (int d = 0; d < m_days; ++d) {
        const QDateTime ds = midnight(m_first.addDays(d)), de = midnight(m_first.addDays(d + 1));
        struct Seg {
            Occurrence o;
            QDateTime s, e;
            int lane = 0, lanes = 1;
        };
        QList<Seg> segs;
        for (const Occurrence &o : std::as_const(m_occ)) {
            if (isAllDayLike(o) || o.end <= ds || o.start >= de)
                continue;
            if (ghosting && o.uid == m_dragOcc.uid && o.original == m_dragOcc.original)
                continue;
            segs << Seg{o, qMax(o.start, ds), qMin(o.end, de)};
        }
        int i = 0;
        while (i < segs.size()) {
            int j = i;
            QDateTime clusterEnd = segs[i].e.addSecs(qMax<qint64>(0, 1800 - segs[i].s.secsTo(segs[i].e)));
            QList<QDateTime> laneEnds;
            for (; j < segs.size() && segs[j].s < clusterEnd; ++j) {
                int lane = 0;
                while (lane < laneEnds.size() && laneEnds[lane] > segs[j].s)
                    ++lane;
                const QDateTime visualEnd = qMax(segs[j].e, segs[j].s.addSecs(1800));
                if (lane == laneEnds.size())
                    laneEnds << visualEnd;
                else
                    laneEnds[lane] = visualEnd;
                segs[j].lane = lane;
                clusterEnd = qMax(clusterEnd, visualEnd);
            }
            for (int k = i; k < j; ++k)
                segs[k].lanes = int(laneEnds.size());
            i = j;
        }
        for (const Seg &s : std::as_const(segs)) {
            const qreal x = g + d * cw + 1 + s.lane * (cw - 3) / s.lanes;
            const qreal top = y0 + ds.secsTo(s.s) / 3600.0 * hh;
            const qreal height = qMax(hh / 2 - 1, s.s.secsTo(s.e) / 3600.0 * hh - 1);
            const QRectF r(x + 1, top + 1, (cw - 3) / s.lanes - 1, height);
            paintEventBox(p, r, s.o, s.o.start, s.o.end, false);
            m_hits << Hit{r, s.o, false};
        }
    }
    if (m_dragged && (m_drag == Move || m_drag == Resize || m_drag == Create)) {
        Occurrence o = m_drag == Create ? Occurrence() : m_dragOcc;
        if (m_drag == Create)
            o.calendar = Store::instance().defaultCalendar();
        for (int d = 0; d < m_days; ++d) {
            const QDateTime ds = midnight(m_first.addDays(d)), de = midnight(m_first.addDays(d + 1));
            if (m_ghostEnd <= ds || m_ghostStart >= de)
                continue;
            const QDateTime s = qMax(m_ghostStart, ds), e = qMin(m_ghostEnd, de);
            const QRectF r(g + d * cw + 2, y0 + ds.secsTo(s) / 3600.0 * hh + 1, cw - 4, qMax(hh / 4, s.secsTo(e) / 3600.0 * hh - 1));
            paintEventBox(p, r, o, m_ghostStart, m_ghostEnd, true);
        }
    }
    if (mav()) {
        const QDateTime now = QDateTime::currentDateTime();
        const int td = int(m_first.daysTo(now.date()));
        if (td >= 0 && td < m_days) {
            const qreal y = std::floor(y0 + (now.time().hour() + now.time().minute() / 60.0) * hh) + 0.5;
            p.setRenderHint(QPainter::Antialiasing, false);
            if (Theme::mojave()) {
                QColor faint = todayRed();
                faint.setAlpha(90);
                p.setPen(faint);
                p.drawLine(QPointF(g, y), QPointF(w, y));
                p.fillRect(QRectF(g + td * cw, y - 0.5, cw, 1.5), todayRed());
            } else {
                p.setPen(Theme::dark() ? QColor(200, 200, 200) : QColor(90, 90, 90));
                p.drawLine(QPointF(g, y), QPointF(w, y));
            }
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(todayRed());
            p.drawEllipse(QPointF(g + td * cw, y), 3.5, 3.5);
            p.setFont(Theme::font(10, true));
            p.setPen(todayRed());
            p.fillRect(QRectF(0, y - 8, g - 2, 16), gridBg());
            p.drawText(QRectF(0, y - 8, g - 6, 16), Qt::AlignRight | Qt::AlignVCenter, timeText(now.time()));
        }
        return;
    }
    QLinearGradient sh(0, 0, 0, 4);
    sh.setColorAt(0, QColor(0, 0, 0, 40));
    sh.setColorAt(1, QColor(0, 0, 0, 0));
    p.fillRect(QRect(0, 0, w, 4), sh);
}

void TimeView::paintHeader(QPainter &p, int width)
{
    const qreal cw = colWidth();
    const int g = gutter();
    const int hh = headerHeight();
    if (mav()) {
        p.fillRect(QRect(0, 0, width, hh), gridBg());
    } else {
        Paint::vgradient(p, QRectF(0, 0, width, 22), Theme::c().headerTop, Theme::c().headerBottom);
        p.fillRect(QRect(0, 21, width, 1), Theme::c().headerLine);
        p.fillRect(QRect(0, 22, width, hh - 22), gridBg());
    }
    const QDate today = QDate::currentDate();
    QLocale loc;
    for (int d = 0; d < m_days; ++d) {
        const QDate day = m_first.addDays(d);
        const QRectF col(g + d * cw, 22, cw - boxGap(), hh - 22);
        if (day == today)
            p.fillRect(col, todayTint());
        else if (mav() && !lion() && weekend(day) && m_days > 1)
            p.fillRect(col, gridShade());
        if (cal7only())
            p.fillRect(QRectF(col.left(), 21, col.width(), 1), Theme::dark() ? QColor(70, 70, 74) : QColor(0, 0, 0, 28));
        QString label;
        if (mav()) {
            label = m_days == 1 ? loc.toString(day, QStringLiteral("dddd, MMMM d"))
                                : QStringLiteral("%1 %2").arg(loc.dayName(day.dayOfWeek(), QLocale::ShortFormat)).arg(day.day());
            p.setFont(Theme::font(Theme::mojave() ? 16 : 13));
            if (lion()) {
                const QFont nf = Theme::helvetica(13), wf = Theme::helvetica(11);
                const QString num = QString::number(day.day()) + QLatin1Char(' ');
                const QString name = m_days == 1 ? loc.toString(day, QStringLiteral("dddd")) : loc.dayName(day.dayOfWeek());
                p.setPen(day == today ? todayAccent() : Theme::dark() ? QColor(170, 170, 174) : QColor(140, 140, 140));
                const qreal x = g + d * cw + 7, base = 18;
                p.setFont(nf);
                p.drawText(QPointF(x, base), num);
                const qreal nw = QFontMetricsF(nf).horizontalAdvance(num);
                p.setFont(wf);
                p.drawText(QPointF(x + nw, base), QFontMetrics(wf).elidedText(name, Qt::ElideRight, int(cw - 12 - nw)));
                continue;
            }
            if (Theme::mojave() && day == today) {
                const QString name = m_days == 1 ? loc.toString(day, QStringLiteral("dddd, MMMM")) : loc.dayName(day.dayOfWeek(), QLocale::ShortFormat);
                const QString num = QString::number(day.day());
                const QFontMetricsF fm(p.font());
                const qreal dia = qMax(25.0, fm.horizontalAdvance(num) + 8);
                const qreal tw = fm.horizontalAdvance(name + QLatin1Char(' ')) + dia;
                const qreal x = g + d * cw + (cw - tw) / 2;
                p.setPen(Theme::c().text);
                p.drawText(QRectF(x, 0, tw, 27), Qt::AlignLeft | Qt::AlignVCenter, name);
                const QRectF circ(x + tw - dia, 1, dia, 25);
                p.setRenderHint(QPainter::Antialiasing, true);
                p.setPen(Qt::NoPen);
                p.setBrush(todayRed());
                p.drawRoundedRect(circ, 12.5, 12.5);
                p.setRenderHint(QPainter::Antialiasing, false);
                p.setPen(Qt::white);
                p.drawText(circ, Qt::AlignCenter, num);
                continue;
            }
            p.setPen(day == today ? todayRed() : weekend(day) ? Theme::c().secondaryText : Theme::c().text);
            if (cal7only()) {
                p.setFont(Theme::helvetica(13));
                if (!Theme::dark())
                    p.setPen(day == today ? QColor(203, 108, 107) : weekend(day) ? QColor(184, 184, 184) : QColor(51, 51, 51));
            }
            p.drawText(QRectF(g + d * cw, 0, cw - boxGap(), Theme::mojave() ? 27 : 21), Qt::AlignCenter, label);
            continue;
        }
        if (m_days == 1)
            label = loc.toString(day, QLocale::LongFormat);
        else if (cw > 78)
            label = QStringLiteral("%1, %2 %3").arg(loc.dayName(day.dayOfWeek(), QLocale::ShortFormat), loc.monthName(day.month(), QLocale::ShortFormat))
                        .arg(day.day());
        else
            label = QStringLiteral("%1 %2").arg(loc.dayName(day.dayOfWeek(), QLocale::ShortFormat)).arg(day.day());
        p.setFont(Theme::font(11, day == today));
        p.setPen(day == today ? QColor(28, 90, 200) : Theme::c().headerText);
        if (Theme::dark() && day == today)
            p.setPen(QColor(120, 170, 255));
        p.drawText(QRectF(g + d * cw, 0, cw, 21), Qt::AlignCenter, label);
    }
    p.setPen(gridLine());
    const qreal lineTop = lion() ? 2 : Theme::mojave() ? 30 : 22;
    if (lion())
        p.drawLine(QPointF(g, lineTop + 0.5), QPointF(g + m_days * cw, lineTop + 0.5));
    if (Theme::mojave())
        p.drawLine(QPointF(15, lineTop + 0.5), QPointF(width, lineTop + 0.5));
    for (int d = 0; d <= m_days && (!mav() || lion() || Theme::mojave()); ++d) {
        const qreal x = std::floor(g + d * cw) + 0.5;
        p.drawLine(QPointF(x, lineTop), QPointF(x, hh));
    }
    if (lion()) {
        p.fillRect(QRectF(g, hh - 4, width - g, 1), gridLine());
    } else if (cal7only()) {
        const qreal right = g + m_days * cw - boxGap();
        p.fillRect(QRectF(g, hh - 5, right - g, 4), Theme::dark() ? QColor(70, 70, 74) : QColor(212, 212, 212));
        const int td = int(m_first.daysTo(today));
        if (td >= 0 && td < m_days)
            p.fillRect(QRectF(g + td * cw, hh - 5, cw - boxGap(), 4), Theme::dark() ? todayRed() : QColor(203, 108, 107));
        p.fillRect(QRectF(g, hh - 1, right - g, 1), QColor(0, 0, 0, 14));
    } else if (Theme::mojave()) {
        p.fillRect(QRectF(15, hh - 3, width - 15, 3), Theme::dark() ? QColor(70, 70, 74) : QColor(217, 217, 217));
    } else if (mav()) {
        p.fillRect(QRectF(g, hh - 4, width - g, 3), Theme::dark() ? QColor(70, 70, 74) : QColor(214, 214, 214));
        const int td = int(m_first.daysTo(today));
        if (td >= 0 && td < m_days && !lion())
            p.fillRect(QRectF(g + td * cw, hh - 4, cw, 3), todayRed());
    }
    p.setFont(lion() ? Theme::helvetica(11) : cal7only() ? Theme::helvetica(12, true) : Theme::font(Theme::mojave() ? 12 : 10));
    p.setPen(lion() && !Theme::dark() ? QColor(140, 140, 140)
             : cal7only() ? (Theme::dark() ? QColor(200, 200, 204) : QColor(51, 51, 51))
             : Theme::mojave() ? (Theme::dark() ? QColor(120, 120, 124) : QColor(191, 191, 191))
                          : Theme::c().secondaryText);
    if (Theme::mojave())
        p.drawText(QRectF(0, 31, g - 7, 22), Qt::AlignRight | Qt::AlignVCenter, QObject::tr("all-day"));
    else
        p.drawText(QRectF(0, lion() ? 4 : cal7only() ? 25 : 22, g - 6, lion() ? 22 : 18), Qt::AlignRight | Qt::AlignVCenter, QObject::tr("all-day"));

    m_headerHits.clear();
    p.setRenderHint(QPainter::Antialiasing);
    for (const auto &pair : std::as_const(m_allDay)) {
        Occurrence o = pair.first;
        if (pair.second >= 6)
            continue;
        QDateTime s = o.start, e = o.end;
        if (m_drag == MoveAllDay && m_dragged && o.uid == m_dragOcc.uid && o.original == m_dragOcc.original) {
            s = m_ghostStart;
            e = m_ghostEnd;
        }
        const int d0 = qMax(0, int(m_first.daysTo(s.date())));
        const int d1 = qMin(m_days - 1, int(m_first.daysTo(e.addSecs(-1).date())));
        if (d1 < d0)
            continue;
        const QRectF r = Theme::mojave() ? QRectF(g + d0 * cw + 2, 32 + pair.second * 22, (d1 - d0 + 1) * cw - 4, 20)
                                         : QRectF(g + d0 * cw + 2, 24 + pair.second * 18, (d1 - d0 + 1) * cw - 4, 16);
        const QColor c = Store::instance().color(o.calendar);
        const bool sel = ViewEvents::instance().isSelected(o);
        p.setPen(QPen(sel ? c.darker(130) : c, 1));
        p.setBrush(sel ? c : eventFill(c));
        p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        p.setFont(Theme::font(11));
        p.setPen(sel ? QColor(Qt::white) : eventText(c));
        QString title = o.event ? o.event->summary : QString();
        if (!o.event || !o.event->allDay)
            title = timeText(o.start.time()) + QLatin1Char(' ') + title;
        p.drawText(r.adjusted(6, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(title, Qt::ElideRight, int(r.width() - 10)));
        m_headerHits << Hit{r, o, true};
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    if (!cal7only() && !Theme::mojave())
        p.fillRect(QRect(0, hh - 1, width, 1), Theme::c().headerLine);
}

const TimeView::Hit *TimeView::hitAt(const QPoint &pt, bool header) const
{
    const QList<Hit> &list = header ? m_headerHits : m_hits;
    for (int i = int(list.size()) - 1; i >= 0; --i)
        if (list[i].rect.contains(pt))
            return &list[i];
    return nullptr;
}

void TimeView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (e->button() != Qt::LeftButton)
        return;
    const QPoint pos = e->position().toPoint();
    m_pressPos = pos;
    m_dragged = false;
    if (pos.x() < gutter()) {
        m_drag = None;
        return;
    }
    if (const Hit *h = hitAt(pos, false)) {
        ViewEvents::instance().select(h->occ);
        m_dragOcc = h->occ;
        m_drag = readOnly(h->occ) ? None : (pos.y() > h->rect.bottom() - 5 ? Resize : Move);
        m_pressTime = timeAt(pos, false);
        m_ghostStart = h->occ.start;
        m_ghostEnd = h->occ.end;
        return;
    }
    ViewEvents::instance().clear();
    m_drag = Create;
    m_pressTime = timeAt(pos, true);
    m_ghostStart = m_pressTime;
    m_ghostEnd = m_pressTime.addSecs(900);
}

void TimeView::mouseMoveEvent(QMouseEvent *e)
{
    const QPoint pos = e->position().toPoint();
    if (m_drag == None) {
        const Hit *h = hitAt(pos, false);
        viewport()->setCursor(h && !readOnly(h->occ) && pos.y() > h->rect.bottom() - 5 ? Qt::SizeVerCursor : Qt::ArrowCursor);
        return;
    }
    if (!m_dragged && (pos - m_pressPos).manhattanLength() < 4)
        return;
    m_dragged = true;
    if (m_drag == Move) {
        const QDateTime now = timeAt(pos, false);
        qint64 delta = m_pressTime.secsTo(now);
        QDateTime s = m_dragOcc.start.addSecs(delta);
        const qint64 off = midnight(s.date()).secsTo(s);
        s = midnight(s.date()).addSecs(qint64(std::round(off / 900.0) * 900));
        m_ghostStart = s;
        m_ghostEnd = s.addSecs(m_dragOcc.start.secsTo(m_dragOcc.end));
    } else if (m_drag == Resize) {
        QDateTime t = timeAt(pos, true);
        if (t.date() != m_dragOcc.start.date() && t > m_dragOcc.start)
            t = QDateTime(m_ghostStart.date(), QTime(0, 0)).addSecs(midnight(t.date()).secsTo(t));
        m_ghostEnd = qMax(m_dragOcc.start.addSecs(900), t);
    } else if (m_drag == Create) {
        QDateTime t = timeAt(QPoint(m_pressPos.x(), pos.y()), true);
        if (t >= m_pressTime) {
            m_ghostStart = m_pressTime;
            m_ghostEnd = qMax(t, m_pressTime.addSecs(900));
        } else {
            m_ghostStart = t;
            m_ghostEnd = m_pressTime;
        }
    }
    if (pos.y() < 10)
        verticalScrollBar()->setValue(verticalScrollBar()->value() - 10);
    else if (pos.y() > viewport()->height() - 10)
        verticalScrollBar()->setValue(verticalScrollBar()->value() + 10);
    viewport()->update();
}

void TimeView::mouseReleaseEvent(QMouseEvent *)
{
    const Drag d = m_drag;
    m_drag = None;
    if (m_dragged) {
        m_dragged = false;
        if ((d == Move || d == Resize) && (m_ghostStart != m_dragOcc.start || m_ghostEnd != m_dragOcc.end))
            emit ViewEvents::instance().moveRequested(m_dragOcc, m_ghostStart, m_ghostEnd);
        else if (d == Create)
            emit ViewEvents::instance().createRequested(m_ghostStart, m_ghostEnd, false);
    }
    viewport()->update();
}

void TimeView::mouseDoubleClickEvent(QMouseEvent *e)
{
    const QPoint pos = e->position().toPoint();
    if (pos.x() < gutter())
        return;
    if (const Hit *h = hitAt(pos, false)) {
        emit ViewEvents::instance().activated(h->occ, QRect(viewport()->mapToGlobal(h->rect.topLeft().toPoint()), h->rect.size().toSize()));
        return;
    }
    QDateTime t = timeAt(pos, false);
    const qint64 off = midnight(t.date()).secsTo(t);
    t = midnight(t.date()).addSecs(off / 1800 * 1800);
    emit ViewEvents::instance().createRequested(t, t.addSecs(3600), false);
}

void TimeView::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
        emit ViewEvents::instance().deleteRequested();
        return;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

MonthView::MonthView(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&Store::instance(), &Store::changed, this, &MonthView::refresh);
    connect(&ViewEvents::instance(), &ViewEvents::selectionChanged, this, qOverload<>(&QWidget::update));
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    setDate(QDate::currentDate());
}

void MonthView::setDate(const QDate &d)
{
    m_month = QDate(d.year(), d.month(), 1);
    const int ws = Prefs::weekStart();
    m_first = m_month.addDays(-((m_month.dayOfWeek() - ws + 7) % 7));
    const QDate last = m_month.addDays(m_month.daysInMonth() - 1);
    m_weeks = int(m_first.daysTo(last)) / 7 + 1;
    refresh();
}

void MonthView::refresh()
{
    m_occ = Store::instance().occurrences(midnight(m_first), midnight(m_first.addDays(m_weeks * 7)));
    update();
}

QRectF MonthView::cellRect(int i) const
{
    const qreal cw = width() / 7.0;
    const qreal ch = (height() - headerHeight()) / qreal(m_weeks);
    return QRectF((i % 7) * cw, headerHeight() + (i / 7) * ch, cw, ch);
}

int MonthView::cellAt(const QPoint &p) const
{
    if (p.y() < headerHeight())
        return -1;
    const int col = qBound(0, int(p.x() / (width() / 7.0)), 6);
    const int row = qBound(0, int((p.y() - headerHeight()) / ((height() - headerHeight()) / qreal(m_weeks))), m_weeks - 1);
    return row * 7 + col;
}

void MonthView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), gridBg());
    QLocale loc;
    if (mav()) {
        p.fillRect(QRect(0, headerHeight() - 1, width(), 1), gridLine());
        p.setFont(Theme::font(13));
    } else {
        Paint::vgradient(p, QRectF(0, 0, width(), headerHeight()), Theme::c().headerTop, Theme::c().headerBottom);
        p.fillRect(QRect(0, headerHeight() - 1, width(), 1), Theme::c().headerLine);
        p.setFont(Theme::font(11));
    }
    p.setPen(Theme::c().headerText);
    const qreal cw = width() / 7.0;
    for (int i = 0; i < 7; ++i) {
        const int dow = m_first.addDays(i).dayOfWeek();
        const QString name = loc.dayName(dow, cw > 90 ? QLocale::LongFormat : QLocale::ShortFormat);
        p.drawText(QRectF(i * cw, 0, cw, headerHeight() - 1), Qt::AlignCenter, name);
    }
    const QDate today = QDate::currentDate();
    m_hits.clear();
    m_more.clear();
    const int lineH = 15;
    for (int w = 0; w < m_weeks; ++w) {
        const QDate ws = m_first.addDays(w * 7);
        QList<QList<QPair<int, int>>> rows;
        QList<QPair<Occurrence, QPair<int, QPair<int, int>>>> bars;
        for (const Occurrence &o : std::as_const(m_occ)) {
            if (!isAllDayLike(o) || o.end <= midnight(ws) || o.start >= midnight(ws.addDays(7)))
                continue;
            const int d0 = qMax(0, int(ws.daysTo(o.start.date())));
            const int d1 = qMin(6, int(ws.daysTo(o.end.addSecs(-1).date())));
            int row = 0;
            for (;; ++row) {
                if (row >= rows.size())
                    rows.append(QList<QPair<int, int>>());
                bool free = true;
                for (const auto &span : rows[row])
                    if (!(d1 < span.first || d0 > span.second))
                        free = false;
                if (free)
                    break;
            }
            rows[row] << qMakePair(d0, d1);
            bars << qMakePair(o, qMakePair(row, qMakePair(d0, d1)));
        }
        const QRectF rowRect = cellRect(w * 7).united(cellRect(w * 7 + 6));
        const int capacity = qMax(0, int((rowRect.height() - 20) / lineH));
        for (int c = 0; c < 7; ++c) {
            const int i = w * 7 + c;
            const QDate day = m_first.addDays(i);
            const QRectF r = cellRect(i);
            if (mav()) {
                if (day.month() != m_month.month() || weekend(day))
                    p.fillRect(r, gridShade());
                if (m_dragging && i == m_dropCell)
                    p.fillRect(r, QColor(56, 117, 215, 50));
                p.setFont(Theme::font(13));
                const QString label = QString::number(day.day());
                const QRectF nr(r.right() - 30, r.top() + 3, 24, 20);
                if (day == today) {
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(Qt::NoPen);
                    p.setBrush(todayAccent());
                    p.drawEllipse(QPointF(nr.center().x(), nr.center().y()), 11, 11);
                    p.restore();
                    p.setPen(Qt::white);
                } else {
                    p.setPen(day.month() == m_month.month() ? Theme::c().text : Theme::c().disabledText);
                }
                p.drawText(nr, Qt::AlignCenter, label);
                if (day.day() == 1 && day != today) {
                    p.setPen(Theme::c().secondaryText);
                    p.drawText(r.adjusted(6, 3, -34, 0), Qt::AlignLeft | Qt::AlignTop, loc.monthName(day.month(), QLocale::ShortFormat));
                }
                continue;
            }
            if (day == today)
                p.fillRect(r, todayTint());
            else if (day.month() != m_month.month())
                p.fillRect(r, gridShade());
            if (m_dragging && i == m_dropCell)
                p.fillRect(r, QColor(56, 117, 215, 50));
            p.setFont(Theme::font(12, true));
            QColor num = day.month() == m_month.month() ? (Theme::dark() ? QColor(220, 220, 220) : QColor(60, 60, 60)) : Theme::c().disabledText;
            if (day == today)
                num = Theme::dark() ? QColor(120, 170, 255) : QColor(28, 90, 200);
            p.setPen(num);
            QString label = QString::number(day.day());
            if (day.day() == 1 || i == 0)
                label = loc.monthName(day.month(), QLocale::ShortFormat) + QLatin1Char(' ') + label;
            p.drawText(r.adjusted(4, 2, -6, 0), Qt::AlignRight | Qt::AlignTop, label);
        }
        p.setPen(gridLine());
        p.drawLine(QPointF(0, std::floor(rowRect.bottom()) + 0.5), QPointF(width(), std::floor(rowRect.bottom()) + 0.5));
        for (int c = 1; c < 7; ++c) {
            const qreal x = std::floor(c * cw) + 0.5;
            p.drawLine(QPointF(x, rowRect.top()), QPointF(x, rowRect.bottom()));
        }
        p.setRenderHint(QPainter::Antialiasing);
        int barRows = 0;
        for (const auto &b : std::as_const(bars)) {
            const int row = b.second.first;
            if (row >= capacity)
                continue;
            barRows = qMax(barRows, row + 1);
            const Occurrence &o = b.first;
            const int d0 = b.second.second.first, d1 = b.second.second.second;
            const QRectF r(d0 * cw + 2, rowRect.top() + 19 + row * lineH, (d1 - d0 + 1) * cw - 4, lineH - 1);
            const QColor col = Store::instance().color(o.calendar);
            const bool sel = ViewEvents::instance().isSelected(o);
            p.setPen(QPen(sel ? col.darker(130) : col, 1));
            p.setBrush(sel ? col : eventFill(col));
            p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
            p.setFont(Theme::font(10));
            p.setPen(sel ? QColor(Qt::white) : eventText(col));
            const QString t = o.event ? o.event->summary : QString();
            p.drawText(r.adjusted(5, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(t, Qt::ElideRight, int(r.width() - 8)));
            m_hits << Hit{r, o};
        }
        for (int c = 0; c < 7; ++c) {
            const QDate day = ws.addDays(c);
            const QRectF cell = cellRect(w * 7 + c);
            QList<Occurrence> timed;
            for (const Occurrence &o : std::as_const(m_occ))
                if (!isAllDayLike(o) && o.start.date() == day)
                    timed << o;
            int usedBars = 0;
            for (const auto &b : std::as_const(bars))
                if (c >= b.second.second.first && c <= b.second.second.second)
                    usedBars = qMax(usedBars, b.second.first + 1);
            usedBars = qMin(usedBars, capacity);
            int line = qMax(usedBars, 0);
            const int room = capacity - line;
            for (int k = 0; k < timed.size(); ++k) {
                const Occurrence &o = timed[k];
                const QRectF r(cell.left() + 2, cell.top() + 19 + line * lineH, cell.width() - 4, lineH - 1);
                if (k >= room - 1 && timed.size() > room) {
                    p.setFont(Theme::font(10));
                    p.setPen(Theme::c().secondaryText);
                    const QString more = QObject::tr("%n more…", nullptr, int(timed.size()) - k);
                    p.drawText(r.adjusted(14, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, more);
                    m_more << qMakePair(r, day);
                    break;
                }
                const QColor col = Store::instance().color(o.calendar);
                const bool sel = ViewEvents::instance().isSelected(o);
                if (sel) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(col);
                    p.drawRoundedRect(r, 4, 4);
                }
                p.setPen(Qt::NoPen);
                p.setBrush(sel ? QColor(Qt::white) : col);
                p.drawEllipse(QPointF(r.left() + 7, r.center().y()), 3.2, 3.2);
                p.setFont(Theme::font(10));
                QString t = o.event ? o.event->summary : QString();
                if (Prefs::timeInMonth())
                    t = timeText(o.start.time()) + QLatin1Char(' ') + t;
                p.setPen(sel ? QColor(Qt::white) : (Theme::dark() ? QColor(225, 225, 225) : QColor(40, 40, 40)));
                p.drawText(r.adjusted(14, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           p.fontMetrics().elidedText(t, Qt::ElideRight, int(r.width() - 16)));
                m_hits << Hit{r, o};
                ++line;
            }
        }
        p.setRenderHint(QPainter::Antialiasing, false);
    }
}

void MonthView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    m_pressPos = e->position().toPoint();
    for (const auto &m : std::as_const(m_more))
        if (m.first.contains(m_pressPos)) {
            emit ViewEvents::instance().dayActivated(m.second);
            return;
        }
    for (int i = int(m_hits.size()) - 1; i >= 0; --i)
        if (m_hits[i].rect.contains(m_pressPos)) {
            ViewEvents::instance().select(m_hits[i].occ);
            m_dragOcc = m_hits[i].occ;
            m_dragging = !readOnly(m_dragOcc);
            m_dropCell = -1;
            return;
        }
    ViewEvents::instance().clear();
}

void MonthView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging || (e->position().toPoint() - m_pressPos).manhattanLength() < 4)
        return;
    m_dropCell = cellAt(e->position().toPoint());
    update();
}

void MonthView::mouseReleaseEvent(QMouseEvent *)
{
    if (m_dragging && m_dropCell >= 0) {
        const QDate target = m_first.addDays(m_dropCell);
        const int dd = int(m_dragOcc.start.date().daysTo(target));
        if (dd != 0)
            emit ViewEvents::instance().moveRequested(m_dragOcc, m_dragOcc.start.addDays(dd), m_dragOcc.end.addDays(dd));
    }
    m_dragging = false;
    m_dropCell = -1;
    update();
}

void MonthView::mouseDoubleClickEvent(QMouseEvent *e)
{
    const QPoint pos = e->position().toPoint();
    for (int i = int(m_hits.size()) - 1; i >= 0; --i)
        if (m_hits[i].rect.contains(pos)) {
            emit ViewEvents::instance().activated(m_hits[i].occ, QRect(mapToGlobal(m_hits[i].rect.topLeft().toPoint()), m_hits[i].rect.size().toSize()));
            return;
        }
    const int c = cellAt(pos);
    if (c < 0)
        return;
    const QDate d = m_first.addDays(c);
    if (pos.y() < cellRect(c).top() + 18 && pos.x() > cellRect(c).right() - 40) {
        emit ViewEvents::instance().dayActivated(d);
        return;
    }
    emit ViewEvents::instance().createRequested(midnight(d), midnight(d.addDays(1)), true);
}

void MonthView::wheelEvent(QWheelEvent *e)
{
    static int acc = 0;
    acc += e->angleDelta().y();
    if (qAbs(acc) >= 120) {
        emit navigate(acc > 0 ? -1 : 1);
        acc = 0;
    }
}

void MonthView::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
        emit ViewEvents::instance().deleteRequested();
        return;
    }
    QWidget::keyPressEvent(e);
}

MiniMonth::MiniMonth(QWidget *parent)
    : QWidget(parent)
{
    setMonth(QDate::currentDate());
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void MiniMonth::setMonth(const QDate &d)
{
    m_month = QDate(d.year(), d.month(), 1);
    update();
}

void MiniMonth::setRange(const QDate &from, const QDate &to)
{
    m_from = from;
    m_to = to;
    update();
}

QDate MiniMonth::firstCell() const
{
    const int ws = Prefs::weekStart();
    return m_month.addDays(-((m_month.dayOfWeek() - ws + 7) % 7));
}

QSize MiniMonth::sizeHint() const
{
    if (Theme::mojave())
        return QSize(180, 51 + 6 * 17 + 8);
    return cal7only() ? QSize(180, 44 + 6 * 24 + 2) : QSize(180, 40 + 6 * 23 + 4);
}

void MiniMonth::paintCal7(QPainter &p)
{
    const bool dk = Theme::dark();
    p.fillRect(rect(), dk ? QColor(40, 40, 42) : QColor(245, 245, 245));
    p.fillRect(QRectF(6, 0, width() - 12, 1), dk ? QColor(60, 60, 64) : QColor(0, 0, 0, 18));
    QLocale loc;
    const qreal cw = (width() - 12) / 7.0;
    const qreal x0 = 6;
    const QColor ink = dk ? QColor(215, 215, 218) : QColor(51, 51, 51);
    p.setFont(Theme::helvetica(13, true));
    p.setPen(ink);
    p.drawText(QRectF(0, 6, width(), 19), Qt::AlignCenter, loc.standaloneMonthName(m_month.month()) + QLatin1Char(' ') + QString::number(m_month.year()));
    const QColor arrow = dk ? QColor(170, 170, 174) : QColor(110, 110, 110);
    Paint::triangle(p, QPointF(x0 + cw / 2, 15.5), 7, Qt::LeftArrow, arrow);
    Paint::triangle(p, QPointF(x0 + 6.5 * cw, 15.5), 7, Qt::RightArrow, arrow);
    p.setFont(Theme::helvetica(11, true));
    p.setPen(dk ? QColor(150, 150, 154) : QColor(120, 120, 120));
    const QDate first = firstCell();
    for (int i = 0; i < 7; ++i)
        p.drawText(QRectF(x0 + i * cw, 23, cw, 15), Qt::AlignCenter, loc.dayName(first.addDays(i).dayOfWeek(), QLocale::ShortFormat).left(2));
    const QDate today = QDate::currentDate();
    for (int i = 0; i < 42; ++i) {
        const QDate d = first.addDays(i);
        const QRectF r(x0 + (i % 7) * cw, 44 + (i / 7) * 24, cw, 24);
        if (d == today) {
            p.setPen(Qt::NoPen);
            p.setBrush(dk ? QColor(110, 50, 52) : QColor(254, 214, 215));
            p.drawRoundedRect(r.adjusted(0.5, 2, -0.5, -2), 3, 3);
        }
        p.setFont(Theme::helvetica(13, d == today));
        p.setPen(d == today ? (dk ? QColor(255, 150, 150) : QColor(203, 108, 107))
                 : d.month() == m_month.month() ? ink : dk ? QColor(105, 105, 108) : QColor(190, 190, 190));
        p.drawText(r, Qt::AlignCenter, QString::number(d.day()));
    }
}

void MiniMonth::paintMojave(QPainter &p)
{
    const bool dk = Theme::dark();
    p.fillRect(rect(), Theme::c().sideBg);
    p.fillRect(QRectF(0, 0, width(), 1), dk ? QColor(0, 0, 0) : QColor(214, 213, 212));
    QLocale loc;
    const qreal cw = (width() - 9.5) / 7.0;
    const qreal x0 = 6;
    const QColor grey = dk ? QColor(152, 152, 152) : QColor(109, 108, 107);
    const QColor ink = dk ? QColor(223, 223, 223) : QColor(38, 38, 38);
    const QColor out = dk ? QColor(98, 98, 98) : QColor(179, 178, 177);
    p.setFont(Theme::font(13, false));
    p.setPen(grey);
    p.drawText(QRectF(0, 11, width(), 18), Qt::AlignCenter, loc.standaloneMonthName(m_month.month()) + QLatin1Char(' ') + QString::number(m_month.year()));
    for (int side = 0; side < 2; ++side) {
        const qreal cx = side ? x0 + 6.5 * cw : x0 + 0.5 * cw, d = side ? -1 : 1;
        p.setPen(QPen(grey, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({QPointF(cx + d * 2, 15.5), QPointF(cx - d * 2, 20), QPointF(cx + d * 2, 24.5)}));
    }
    QFont wf = Theme::font(11);
    wf.setWeight(QFont::Medium);
    p.setFont(wf);
    p.setPen(grey);
    const QDate first = firstCell();
    for (int i = 0; i < 7; ++i)
        p.drawText(QRectF(x0 + i * cw, 35, cw, 15), Qt::AlignCenter, loc.dayName(first.addDays(i).dayOfWeek(), QLocale::NarrowFormat));
    const QDate today = QDate::currentDate();
    QFont nf = Theme::font(11);
    nf.setWeight(QFont::Medium);
    for (int i = 0; i < 42; ++i) {
        const QDate d = first.addDays(i);
        const QRectF r(x0 + (i % 7) * cw, 51 + (i / 7) * 17, cw, 17);
        QFont f = nf;
        if (d == today) {
            p.setPen(Qt::NoPen);
            p.setBrush(dk ? QColor(255, 69, 58) : QColor(212, 54, 38));
            p.drawEllipse(QRectF(r.center().x() - 8.5, r.center().y() - 8.5, 17, 17));
            f.setBold(true);
        }
        p.setFont(f);
        p.setPen(d == today ? QColor(Qt::white) : d.month() != m_month.month() ? out : weekend(d) ? grey : ink);
        p.drawText(r, Qt::AlignCenter, QString::number(d.day()));
    }
}

void MiniMonth::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (Theme::mojave()) {
        paintMojave(p);
        return;
    }
    if (cal7only()) {
        paintCal7(p);
        return;
    }
    p.fillRect(rect(), lion() ? (Theme::dark() ? QColor(36, 36, 38) : QColor(232, 232, 232)) : Theme::c().sideBg);
    p.fillRect(QRect(0, 0, width(), 1), Theme::c().sideBorder);
    QLocale loc;
    const qreal cw = (width() - 12) / 7.0;
    const int x0 = 6;
    p.setFont(Theme::font(11, true));
    p.setPen(Theme::c().sideText);
    p.drawText(QRectF(0, 4, width(), 18), Qt::AlignCenter, loc.standaloneMonthName(m_month.month()) + QLatin1Char(' ') + QString::number(m_month.year()));
    Paint::triangle(p, QPointF(14, 13), 7, Qt::LeftArrow, Theme::c().secondaryText);
    Paint::triangle(p, QPointF(width() - 14, 13), 7, Qt::RightArrow, Theme::c().secondaryText);
    p.setFont(Theme::font(9, true));
    p.setPen(Theme::c().secondaryText);
    const QDate first = firstCell();
    for (int i = 0; i < 7; ++i)
        p.drawText(QRectF(x0 + i * cw, 24, cw, 14), Qt::AlignCenter, loc.dayName(first.addDays(i).dayOfWeek(), QLocale::ShortFormat));
    const QDate today = QDate::currentDate();
    const qreal rh = 23;
    for (int i = 0; i < 42; ++i) {
        const QDate d = first.addDays(i);
        const QRectF r(x0 + (i % 7) * cw, 40 + (i / 7) * rh, cw, rh);
        if (lion()) {
            p.setFont(Theme::font(12, d == today));
            p.setPen(d == today ? todayAccent() : d.month() == m_month.month() ? (Theme::dark() ? QColor(205, 205, 208) : QColor(96, 96, 96)) : Theme::dark() ? QColor(110, 110, 114) : QColor(176, 176, 176));
            p.drawText(r, Qt::AlignCenter, QString::number(d.day()));
            continue;
        }
        if (m_from.isValid() && d >= m_from && d <= m_to) {
            p.setPen(Qt::NoPen);
            p.setBrush(Theme::dark() ? QColor(60, 76, 104) : QColor(194, 208, 230));
            p.drawRect(r.adjusted(0, 1, 0, -1));
        }
        if (d == today) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(56, 117, 215));
            p.drawRoundedRect(r.adjusted(2, 1.5, -2, -1.5), 3, 3);
        }
        p.setFont(Theme::font(13, true));
        p.setPen(d == today ? QColor(Qt::white) : d.month() == m_month.month() ? Theme::c().sideText : Theme::c().disabledText);
        p.drawText(r, Qt::AlignCenter, QString::number(d.day()));
    }
}

void MiniMonth::mousePressEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    if (pos.y() < (Theme::mojave() ? 32 : 24)) {
        if (pos.x() < 30)
            setMonth(m_month.addMonths(-1));
        else if (pos.x() > width() - 30)
            setMonth(m_month.addMonths(1));
        return;
    }
    const qreal cw = (width() - (Theme::mojave() ? 9.5 : 12)) / 7.0;
    const int col = int((pos.x() - 6) / cw);
    const int row = Theme::mojave() ? int((pos.y() - 51) / 17) : cal7only() ? int((pos.y() - 44) / 24) : int((pos.y() - 40) / 23);
    if (col < 0 || col > 6 || row < 0 || row > 5)
        return;
    emit dateClicked(firstCell().addDays(row * 7 + col));
}

YearView::YearView(QWidget *parent)
    : QWidget(parent)
    , m_date(QDate::currentDate())
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void YearView::setDate(const QDate &d)
{
    m_date = d;
    update();
}

QRectF YearView::monthRect(int m) const
{
    const int cols = width() > 900 ? 4 : 3;
    const int rows = 12 / cols;
    const qreal cw = (width() - 20) / qreal(cols), ch = (height() - 10) / qreal(rows);
    return QRectF(10 + (m % cols) * cw, 5 + (m / cols) * ch, cw, ch);
}

static QDate yearFirstCell(const QDate &month)
{
    const int ws = Prefs::weekStart();
    return month.addDays(-((month.dayOfWeek() - ws + 7) % 7));
}

QDate YearView::dayAt(const QPoint &p) const
{
    for (int m = 0; m < 12; ++m) {
        const QRectF r = monthRect(m).adjusted(12, 30, -12, -6);
        if (!r.contains(p))
            continue;
        const qreal cw = r.width() / 7.0, ch = (r.height() - 18) / 6.0;
        const int col = int((p.x() - r.left()) / cw), row = int((p.y() - r.top() - 18) / ch);
        if (row < 0)
            return QDate();
        const QDate month(m_date.year(), m + 1, 1);
        const QDate d = yearFirstCell(month).addDays(row * 7 + col);
        return d.month() == month.month() ? d : QDate();
    }
    return QDate();
}

void YearView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), gridBg());
    p.setRenderHint(QPainter::Antialiasing);
    const QDate today = QDate::currentDate();
    QLocale loc;
    for (int m = 0; m < 12; ++m) {
        const QRectF box = monthRect(m);
        const QDate month(m_date.year(), m + 1, 1);
        p.setFont(Theme::font(17));
        p.setPen(month.month() == today.month() && month.year() == today.year() ? todayAccent() : Theme::c().text);
        p.drawText(box.adjusted(14, 4, 0, 0), Qt::AlignLeft | Qt::AlignTop, loc.monthName(m + 1));
        const QRectF r = box.adjusted(12, 30, -12, -6);
        const qreal cw = r.width() / 7.0, ch = (r.height() - 18) / 6.0;
        p.setFont(Theme::font(10));
        p.setPen(Theme::c().secondaryText);
        const QDate first = yearFirstCell(month);
        for (int c = 0; c < 7; ++c)
            p.drawText(QRectF(r.left() + c * cw, r.top(), cw, 16), Qt::AlignCenter,
                       loc.dayName(first.addDays(c).dayOfWeek(), QLocale::NarrowFormat));
        p.setFont(Theme::font(qBound(10, int(ch * 0.55), 13)));
        for (int i = 0; i < 42; ++i) {
            const QDate d = first.addDays(i);
            if (d.month() != month.month())
                continue;
            const QRectF cell(r.left() + (i % 7) * cw, r.top() + 18 + (i / 7) * ch, cw, ch);
            if (d == today) {
                p.setPen(Qt::NoPen);
                p.setBrush(todayAccent());
                const qreal rad = qMin(cw, ch) / 2 - 1;
                p.drawEllipse(cell.center(), rad, rad);
                p.setPen(Qt::white);
            } else {
                p.setPen(weekend(d) ? Theme::c().secondaryText : Theme::c().text);
            }
            p.drawText(cell, Qt::AlignCenter, QString::number(d.day()));
        }
    }
}

void YearView::mouseDoubleClickEvent(QMouseEvent *e)
{
    const QDate d = dayAt(e->position().toPoint());
    if (d.isValid())
        emit dayActivated(d);
}
