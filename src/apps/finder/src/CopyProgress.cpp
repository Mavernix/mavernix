#include "CopyProgress.h"

#include "FileOps.h"
#include "FileUtil.h"
#include "Theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>

namespace {
const int kWidth = 380;
const int kArrow = 9;
const int kPad = 16;
const int kListRows = 5;

struct Sample {
    qint64 ms, bytes;
};

QElapsedTimer &sampleClock()
{
    static QElapsedTimer t;
    if (!t.isValid())
        t.start();
    return t;
}

QHash<const FileJob *, QVector<Sample>> &history()
{
    static QHash<const FileJob *, QVector<Sample>> h;
    return h;
}

QString destFolderName(FileJob *job)
{
    const QVector<FileJob::Item> items = job->items();
    if (items.isEmpty())
        return QString();
    const QFileInfo dir(QFileInfo(items.first().dest).absolutePath());
    return dir.absoluteFilePath() == QLatin1String("/") ? FileUtil::rootDiskName() : FileUtil::displayName(dir);
}

QColor ink(int light, int dark, int alpha = 255)
{
    const int v = Theme::dark() ? dark : light;
    return QColor(v, v, v, alpha);
}
}

QPointer<CopyProgress> CopyProgress::s_open;

double CopyProgress::speedOf(FileJob *job)
{
    QHash<const FileJob *, QVector<Sample>> &h = history();
    const QList<FileJob *> running = FileOps::Notifier::instance().jobs();
    for (auto it = h.begin(); it != h.end();) {
        if (!running.contains(const_cast<FileJob *>(it.key())))
            it = h.erase(it);
        else
            ++it;
    }
    const qint64 now = sampleClock().elapsed();
    const FileJob::Snapshot s = job->snapshot();
    QVector<Sample> &v = h[job];
    if (v.isEmpty() || now - v.last().ms >= 200)
        v.append({now, s.bytesDone});
    while (v.size() > 2 && now - v.first().ms > 4000)
        v.removeFirst();
    if (v.size() < 2 || s.preparing)
        return 0;
    const qint64 dt = v.last().ms - v.first().ms;
    return dt > 0 ? (v.last().bytes - v.first().bytes) * 1000.0 / dt : 0;
}

QString CopyProgress::timeLeft(qint64 seconds)
{
    if (seconds < 5)
        return QApplication::translate("Finder", "A few seconds");
    if (seconds < 60)
        return QApplication::translate("Finder", "About %1 seconds").arg((seconds + 4) / 5 * 5);
    const qint64 minutes = (seconds + 30) / 60;
    if (minutes < 60)
        return minutes == 1 ? QApplication::translate("Finder", "About a minute")
                            : QApplication::translate("Finder", "About %1 minutes").arg(minutes);
    const qint64 hours = minutes / 60, rest = minutes % 60;
    return rest == 0 ? QApplication::translate("Finder", "About %n hour(s)", nullptr, int(hours))
                     : QApplication::translate("Finder", "About %1 h %2 min").arg(hours).arg(rest);
}

void CopyProgress::open(QWidget *window, const QPoint &tip)
{
    if (FileOps::Notifier::instance().jobs().isEmpty())
        return;
    if (s_open && s_open->parentWidget() != window->window()) {
        s_open->close();
        s_open = nullptr;
    }
    if (!s_open)
        s_open = new CopyProgress(window->window());
    s_open->m_tip = tip;
    s_open->refresh();
    s_open->show();
}

CopyProgress::CopyProgress(QWidget *window)
    : QWidget(window, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setMouseTracking(true);
    if (QSettings().value(QStringLiteral("Window/Shadow"), true).toBool()) {
        setAttribute(Qt::WA_TranslucentBackground);
        m_margin = 12;
    }
    m_timer.setInterval(250);
    connect(&m_timer, &QTimer::timeout, this, &CopyProgress::refresh);
    m_timer.start();
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

int CopyProgress::jobHeight(FileJob *job) const
{
    const int rows = qMin(kListRows, job->items().size()) + (job->items().size() > kListRows ? 1 : 0);
    return 12 + 18 + 18 + 14 + 18 + 18 + (rows > 1 ? 8 + rows * 18 : 0) + 12;
}

void CopyProgress::refresh()
{
    m_jobs.clear();
    for (FileJob *j : FileOps::Notifier::instance().jobs())
        m_jobs << j;
    if (m_jobs.isEmpty()) {
        close();
        return;
    }
    for (const QPointer<FileJob> &j : m_jobs)
        speedOf(j);
    place();
    update();
}

void CopyProgress::place()
{
    int h = 0;
    for (const QPointer<FileJob> &j : m_jobs)
        h += jobHeight(j) + 1;
    h -= 1;
    const QSize size(kWidth + 2 * m_margin, h + kArrow + 2 * m_margin);
    if (this->size() != size)
        resize(size);
    QPoint at(m_tip.x() - size.width() / 2, m_tip.y() - size.height() + m_margin);
    if (QScreen *s = QGuiApplication::screenAt(m_tip)) {
        const QRect a = s->availableGeometry();
        at.setX(qBound(a.left(), at.x(), a.right() - size.width()));
        at.setY(qMax(a.top(), at.y()));
    }
    if (pos() != at)
        move(at);
}

QRect CopyProgress::stopRect(int top) const
{
    return QRect(m_margin + kWidth - kPad - 16, top + 12 + 18 + 18 - 5, 16, 16);
}

void CopyProgress::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = Theme::dark();
    const QRectF box(m_margin + 0.5, m_margin + 0.5, kWidth - 1, height() - 2 * m_margin - kArrow - 1);
    const qreal tipX = qBound(box.left() + 20, qreal(mapFromGlobal(m_tip).x()), box.right() - 20);

    QPainterPath shape;
    shape.addRoundedRect(box, 7, 7);
    QPainterPath arrow;
    arrow.moveTo(tipX - kArrow - 1, box.bottom() - 1);
    arrow.lineTo(tipX, box.bottom() + kArrow);
    arrow.lineTo(tipX + kArrow + 1, box.bottom() - 1);
    arrow.closeSubpath();
    shape = shape.united(arrow);

    for (int i = m_margin; i > 0; i -= 2) {
        p.setPen(QPen(QColor(0, 0, 0, (dark ? 26 : 14) * (m_margin - i + 2) / qMax(1, m_margin)), i));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shape.translated(0, 3));
    }
    p.setPen(QPen(dark ? QColor(0, 0, 0, 220) : QColor(0, 0, 0, 70), 1));
    p.setBrush(dark ? QColor(48, 48, 50, 250) : QColor(246, 246, 246, 250));
    p.drawPath(shape);

    int top = m_margin;
    for (int index = 0; index < m_jobs.size(); ++index) {
        FileJob *job = m_jobs[index];
        if (!job)
            continue;
        const FileJob::Snapshot s = job->snapshot();
        const QVector<FileJob::Item> items = job->items();
        const int left = m_margin + kPad, right = m_margin + kWidth - kPad;
        if (index > 0) {
            p.setPen(ink(210, 30));
            p.drawLine(QPointF(m_margin + 8, top - 0.5), QPointF(m_margin + kWidth - 8, top - 0.5));
        }
        int y = top + 12;

        const QString what = items.size() == 1 ? QStringLiteral("“%1”").arg(QFileInfo(items.first().src).fileName())
                                               : QApplication::translate("Finder", "%1 items").arg(items.size());
        const QString title = !job->title().isEmpty()
                                  ? job->title()
                                  : QApplication::translate("Finder", "%1 %2 to “%3”").arg(job->verb(), what, destFolderName(job));
        p.setFont(Theme::font(13, true));
        p.setPen(ink(0, 236));
        p.drawText(QRect(left, y, right - left, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(title, Qt::ElideMiddle, right - left));
        y += 18;

        p.setFont(Theme::font(11));
        p.setPen(ink(90, 175));
        const QString current = s.preparing ? QApplication::translate("Finder", "Preparing…")
                                            : QFileInfo(s.currentFile).fileName();
        p.drawText(QRect(left, y, right - left - 24, 16), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(current, Qt::ElideMiddle, right - left - 24));
        y += 18;

        const QRectF track(left, y, right - left - 26, 7);
        QLinearGradient tg(track.topLeft(), track.bottomLeft());
        tg.setColorAt(0, dark ? QColor(30, 30, 30) : QColor(196, 196, 196));
        tg.setColorAt(1, dark ? QColor(58, 58, 58) : QColor(226, 226, 226));
        p.setPen(QPen(dark ? QColor(0, 0, 0, 160) : QColor(0, 0, 0, 60), 1));
        p.setBrush(tg);
        p.drawRoundedRect(track, 3.5, 3.5);
        const double frac = s.bytesTotal > 0 ? double(s.bytesDone) / s.bytesTotal
                                             : (s.filesTotal > 0 ? double(s.filesDone) / s.filesTotal : 0);
        if (!s.preparing && frac > 0) {
            QRectF fill = track;
            fill.setWidth(qMax(7.0, track.width() * qBound(0.0, frac, 1.0)));
            QLinearGradient fg(fill.topLeft(), fill.bottomLeft());
            fg.setColorAt(0, QColor(128, 190, 255));
            fg.setColorAt(0.5, QColor(64, 146, 245));
            fg.setColorAt(1, QColor(38, 118, 232));
            p.setPen(QPen(QColor(24, 84, 190), 1));
            p.setBrush(fg);
            p.drawRoundedRect(fill, 3.5, 3.5);
        }
        const QRect stop = stopRect(top);
        p.setPen(Qt::NoPen);
        p.setBrush(m_hoverStop == index ? ink(110, 200) : ink(165, 140));
        p.drawEllipse(stop);
        p.setPen(QPen(dark ? QColor(40, 40, 40) : Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = QRectF(stop).center();
        p.drawLine(c + QPointF(-3, -3), c + QPointF(3, 3));
        p.drawLine(c + QPointF(-3, 3), c + QPointF(3, -3));
        y += 14;

        p.setFont(Theme::font(11));
        p.setPen(ink(70, 190));
        QString detail;
        if (s.preparing) {
            detail = qobject_cast<ArchiveJob *>(job) && s.filesTotal == 0
                         ? QApplication::translate("Finder", "Reading the archive…")
                         : QApplication::translate("Finder", "Counting %n file(s)…", nullptr, s.filesTotal);
        } else if (qobject_cast<RemoveJob *>(job)) {
            detail = QApplication::translate("Finder", "%1 of %2 items").arg(s.filesDone).arg(s.filesTotal);
        } else if (s.bytesTotal <= 0) {
            const double speed = speedOf(job);
            detail = QApplication::translate("Finder", "%1 so far").arg(FileUtil::sizeString(s.bytesDone));
            if (speed > 0)
                detail += QStringLiteral(" (%1/s)").arg(FileUtil::sizeString(qint64(speed)));
        } else {
            const double speed = speedOf(job);
            detail = QApplication::translate("Finder", "%1 of %2").arg(FileUtil::sizeString(s.bytesDone), FileUtil::sizeString(s.bytesTotal));
            if (speed > 0) {
                detail += QStringLiteral(" (%1/s)").arg(FileUtil::sizeString(qint64(speed)));
                const qint64 left = qint64((s.bytesTotal - s.bytesDone) / speed);
                detail += QStringLiteral(" — ") + timeLeft(left);
            }
        }
        p.drawText(QRect(left, y, right - left, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(detail, Qt::ElideRight, right - left));
        y += 18;
        if (!s.preparing && s.filesTotal > 0 && !qobject_cast<RemoveJob *>(job)) {
            p.drawText(QRect(left, y, right - left, 18), Qt::AlignLeft | Qt::AlignVCenter,
                       QApplication::translate("Finder", "File %1 of %2").arg(qMin(s.filesDone + 1, s.filesTotal)).arg(s.filesTotal));
        }
        y += 18;

        if (items.size() > 1) {
            y += 8;
            const int first = qBound(0, s.itemsDone - 1, qMax(0, items.size() - kListRows));
            const int last = qMin(items.size(), first + kListRows);
            for (int k = first; k < last; ++k) {
                const QFileInfo fi(items[k].src);
                const bool done = k < s.itemsDone, now = k == s.itemsDone;
                const QRect row(left, y, right - left, 18);
                FileUtil::icon(fi).paint(&p, QRect(row.x(), row.y() + 1, 16, 16));
                p.setFont(Theme::font(12, now));
                p.setPen(done || now ? ink(20, 225) : ink(140, 120));
                p.drawText(row.adjusted(22, 0, -24, 0), Qt::AlignLeft | Qt::AlignVCenter,
                           p.fontMetrics().elidedText(fi.fileName(), Qt::ElideMiddle, row.width() - 46));
                if (done) {
                    p.setPen(QPen(QColor(52, 170, 70), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    const QPointF o(row.right() - 14, row.center().y());
                    p.drawPolyline(QPolygonF({o + QPointF(-4, 0), o + QPointF(-1, 3), o + QPointF(5, -4)}));
                } else if (now && !s.preparing) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(52, 132, 240));
                    p.drawEllipse(QPointF(row.right() - 13, row.center().y() + 0.5), 3.5, 3.5);
                }
                y += 18;
            }
            if (items.size() > kListRows) {
                p.setFont(Theme::font(11));
                p.setPen(ink(120, 150));
                p.drawText(QRect(left + 22, y, right - left, 18), Qt::AlignLeft | Qt::AlignVCenter,
                           QApplication::translate("Finder", "%1 items in all").arg(items.size()));
            }
        }
        top += jobHeight(job) + 1;
    }
}

void CopyProgress::mouseMoveEvent(QMouseEvent *e)
{
    int hover = -1, top = m_margin;
    for (int i = 0; i < m_jobs.size(); ++i) {
        if (m_jobs[i] && stopRect(top).adjusted(-3, -3, 3, 3).contains(e->pos()))
            hover = i;
        if (m_jobs[i])
            top += jobHeight(m_jobs[i]) + 1;
    }
    if (hover != m_hoverStop) {
        m_hoverStop = hover;
        update();
    }
}

void CopyProgress::mousePressEvent(QMouseEvent *e)
{
    if (!rect().adjusted(m_margin, m_margin, -m_margin, -m_margin).contains(e->pos())) {
        close();
        return;
    }
    int top = m_margin;
    for (const QPointer<FileJob> &j : m_jobs) {
        if (!j)
            continue;
        if (stopRect(top).adjusted(-3, -3, 3, 3).contains(e->pos())) {
            j->cancel();
            return;
        }
        top += jobHeight(j) + 1;
    }
}

void CopyProgress::leaveEvent(QEvent *)
{
    m_hoverStop = -1;
    update();
}
