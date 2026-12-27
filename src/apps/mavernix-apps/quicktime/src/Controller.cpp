#include "Controller.h"

#include "AquaTheme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

using Aqua::Theme;

namespace {
constexpr int kRow = 20;
constexpr int kTime = 44;
constexpr qreal kVRow = 22;
constexpr qreal kVTime = 55.5;
}

Controller::Controller(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
    resize(sizeHint());
}

QSize Controller::sizeHint() const
{
    return m_style == Vibrant ? QSize(440, 75) : QSize(440, 58);
}

void Controller::setStyle(Style s)
{
    m_style = s;
    resize(sizeHint());
    update();
}

void Controller::setPlaying(bool playing)
{
    m_playing = playing;
    update();
}

void Controller::setPosition(double seconds)
{
    m_pos = seconds;
    update();
}

void Controller::setDuration(double seconds)
{
    m_dur = seconds;
    update();
}

void Controller::setVolume(double volume, bool muted)
{
    m_volume = volume;
    m_muted = muted;
    update();
}

void Controller::setHasAudio(bool on)
{
    m_hasAudio = on;
    update();
}

void Controller::setSpeed(double speed)
{
    m_speed = speed;
    update();
}

void Controller::setFullScreen(bool on)
{
    m_full = on;
    update();
}

void Controller::setAudioOnly(bool on)
{
    m_audioOnly = on;
    update();
}

void Controller::setFade(qreal f)
{
    m_fade = f;
    setVisible(f > 0.01);
    update();
}

QString Controller::timeText(double s, bool negative) const
{
    if (!(s >= 0) || qIsInf(s))
        s = 0;
    const qint64 t = qint64(s + 0.5);
    const int h = int(t / 3600), m = int(t / 60 % 60), sec = int(t % 60);
    QString out;
    out = h ? QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(sec, 2, 10, QLatin1Char('0'))
                : QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0')).arg(sec, 2, 10, QLatin1Char('0'));
    return negative ? (m_style == Glossy ? QStringLiteral("\u2013") : QStringLiteral("-")) + out : out;
}

QRectF Controller::trackRect() const
{
    if (m_style == Glossy)
        return QRectF(45, 39, qMax<qreal>(20, width() - 92), 9);
    if (m_style == Vibrant)
        return QRectF(61, kVTime - 1, qMax<qreal>(20, width() - 122), 2);
    const QFontMetricsF fm(Theme::font(11));
    const QString longest = timeText(m_dur, true);
    const qreal tw = qMax(fm.horizontalAdvance(longest), fm.horizontalAdvance(QStringLiteral("-0:00")));
    const qreal left = 12 + tw + 9, right = width() - 12 - tw - 9;
    return QRectF(left, kTime - 1.5, qMax<qreal>(20, right - left), 3);
}

QRectF Controller::partRect(Part p) const
{
    const qreal cx = width() / 2.0, w = width();
    if (m_style == Glossy) {
        switch (p) {
        case Speaker:
            return m_hasAudio ? QRectF(11.5, 16, 9, 9) : QRectF();
        case Volume:
            return m_hasAudio ? QRectF(28, 16, 49, 10) : QRectF();
        case SpeakerMax:
            return m_hasAudio ? QRectF(83.5, 14.5, 14, 12.5) : QRectF();
        case Rewind:
            return QRectF(cx - 57, 13.5, 25.5, 14);
        case Play:
            return QRectF(cx - 2, 10, 22, 22.5);
        case Forward:
            return QRectF(cx + 40, 13.5, 25, 14);
        case Share:
            return m_full ? QRectF(w - 57, 15, 15.5, 11.5) : QRectF(w - 31, 15, 15.5, 11.5);
        case Full:
            return m_full && !m_audioOnly ? QRectF(w - 30, 13.5, 14, 14) : QRectF();
        case Track:
            return trackRect().adjusted(-4, -4, 4, 4);
        case Remaining:
            return QRectF(trackRect().right() + 2, kTime - 8, w - trackRect().right() - 4, 16);
        default:
            return QRectF();
        }
    }
    if (m_style == Vibrant) {
        switch (p) {
        case Speaker:
            return m_hasAudio ? QRectF(12, kVRow - 6, 12, 12) : QRectF();
        case Volume:
            return m_hasAudio ? QRectF(29, kVRow - 6, 52, 12) : QRectF();
        case SpeakerMax:
            return m_hasAudio ? QRectF(88, kVRow - 7, 20, 14) : QRectF();
        case Rewind:
            return QRectF(cx - 54.75 - 12, kVRow - 6.5, 24, 13);
        case Play:
            return QRectF(cx + 1.25 - 10.5, kVRow - 12, 21, 24);
        case Forward:
            return QRectF(cx + 55 - 12, kVRow - 6.5, 24, 13);
        case Share:
            return QRectF(w - 17 - 6, kVRow - 9, 12, 17);
        case Full:
            return m_full && !m_audioOnly ? QRectF(w - 55 - 8, kVRow - 8, 16, 16) : QRectF();
        case Track:
            return trackRect().adjusted(-4, -8, 4, 8);
        case Remaining:
            return QRectF(trackRect().right() + 2, kVTime - 8, w - trackRect().right() - 4, 16);
        default:
            return QRectF();
        }
    }
    switch (p) {
    case Play:
        return QRectF(cx - 15, kRow - 15, 30, 30);
    case Rewind:
        return QRectF(cx - 48 - 18, kRow - 12, 36, 24);
    case Forward:
        return QRectF(cx + 48 - 18, kRow - 12, 36, 24);
    case Share:
        return m_audioOnly ? QRectF(w - 24 - 11, kRow - 11, 22, 22) : QRectF(w - 58 - 11, kRow - 11, 22, 22);
    case Full:
        return m_audioOnly ? QRectF() : QRectF(w - 24 - 10, kRow - 10, 20, 20);
    case Speaker:
        return m_hasAudio ? QRectF(11, kRow - 9, 18, 18) : QRectF();
    case Volume:
        return m_hasAudio ? QRectF(32, kRow - 6, 56, 12) : QRectF();
    case Track:
        return trackRect().adjusted(-4, -7, 4, 7);
    case Remaining:
        return QRectF(trackRect().right() + 2, kTime - 8, w - trackRect().right() - 4, 16);
    default:
        return QRectF();
    }
}

Controller::Part Controller::partAt(const QPointF &pos) const
{
    for (Part p : {Play, Rewind, Forward, Share, Full, Speaker, SpeakerMax, Volume, Track, Remaining})
        if (partRect(p).contains(pos))
            return p;
    return Body;
}

double Controller::timeAt(qreal x) const
{
    const QRectF t = trackRect().adjusted(m_style == Glossy ? 4 : 0, 0, m_style == Glossy ? -4 : 0, 0);
    return m_dur * qBound(0.0, (x - t.left()) / t.width(), 1.0);
}

void Controller::paintGlyph(QPainter &p, Part part, const QRectF &r, bool pressed) const
{
    const bool glossy = m_style == Glossy;
    QPainterPath path;
    QPainterPath line;
    qreal lineWidth = glossy ? 1.6 : 1.8;
    switch (part) {
    case Play:
        if (m_playing && m_speed > 0) {
            const qreal bw = r.width() * 0.3;
            path.addRect(QRectF(r.left() + r.width() * 0.08, r.top() + 0.5, bw, r.height() - 1));
            path.addRect(QRectF(r.right() - r.width() * 0.08 - bw, r.top() + 0.5, bw, r.height() - 1));
        } else {
            path.moveTo(r.left(), r.top());
            path.lineTo(r.right(), r.center().y());
            path.lineTo(r.left(), r.bottom());
            path.closeSubpath();
        }
        break;
    case Rewind:
    case Forward: {
        const qreal half = r.width() / 2;
        for (int i = 0; i < 2; ++i) {
            const qreal x0 = r.left() + i * half;
            QPainterPath tri;
            if (part == Rewind) {
                tri.moveTo(x0 + half, r.top());
                tri.lineTo(x0, r.center().y());
                tri.lineTo(x0 + half, r.bottom());
            } else {
                tri.moveTo(x0, r.top());
                tri.lineTo(x0 + half, r.center().y());
                tri.lineTo(x0, r.bottom());
            }
            tri.closeSubpath();
            path = path.united(tri);
        }
        break;
    }
    case Speaker:
    case SpeakerMax: {
        const qreal bodyW = glossy ? (part == Speaker ? r.width() * 0.62 : r.width() * 0.45) : r.width() * 0.45;
        const qreal cy = r.center().y(), bh = glossy ? (part == Speaker ? r.height() : r.height() * 0.82) : r.height() * 0.8;
        path.moveTo(r.left(), cy - bh * 0.18);
        path.lineTo(r.left() + bodyW * 0.38, cy - bh * 0.18);
        path.lineTo(r.left() + bodyW, cy - bh / 2);
        path.lineTo(r.left() + bodyW, cy + bh / 2);
        path.lineTo(r.left() + bodyW * 0.38, cy + bh * 0.18);
        path.lineTo(r.left(), cy + bh * 0.18);
        path.closeSubpath();
        int waves = 0;
        if (glossy || m_style == Vibrant)
            waves = part == Speaker ? 1 : 3;
        else
            waves = m_muted || m_volume <= 0 ? 0 : m_volume < 34 ? 1 : m_volume < 67 ? 2 : 3;
        const qreal step = glossy ? (part == Speaker ? 3 : 2.6) : 3;
        lineWidth = glossy ? 1.25 : 1.4;
        for (int i = 0; i < waves; ++i) {
            const qreal rad = (part == Speaker ? 2.2 : 2.6) + i * step;
            const QRectF arc(r.left() + bodyW - rad + 0.5, cy - rad, 2 * rad, 2 * rad);
            line.arcMoveTo(arc, -55);
            line.arcTo(arc, -55, 110);
        }
        break;
    }
    case Share:
        if (m_style == Vibrant) {
            const qreal w = r.width(), h = r.height();
            line.moveTo(r.left() + w * 0.3, r.top() + h * 0.4);
            line.lineTo(r.left(), r.top() + h * 0.4);
            line.lineTo(r.left(), r.bottom());
            line.lineTo(r.right(), r.bottom());
            line.lineTo(r.right(), r.top() + h * 0.4);
            line.lineTo(r.right() - w * 0.3, r.top() + h * 0.4);
            line.moveTo(r.center().x(), r.top() + 1);
            line.lineTo(r.center().x(), r.top() + h * 0.68);
            line.moveTo(r.center().x() - w * 0.28, r.top() + h * 0.2);
            line.lineTo(r.center().x(), r.top() + 1);
            line.lineTo(r.center().x() + w * 0.28, r.top() + h * 0.2);
            lineWidth = 1.2;
            break;
        }
        {
        const qreal w = r.width(), h = r.height();
        line.moveTo(r.left() + w * 0.42, r.top() + h * 0.18);
        line.lineTo(r.left(), r.top() + h * 0.18);
        line.lineTo(r.left(), r.bottom());
        line.lineTo(r.right() - w * 0.12, r.bottom());
        line.lineTo(r.right() - w * 0.12, r.top() + h * 0.62);
        line.moveTo(r.left() + w * 0.25, r.top() + h * 0.78);
        line.cubicTo(r.left() + w * 0.25, r.top() + h * 0.35, r.left() + w * 0.45, r.top() + h * 0.3, r.left() + w * 0.72, r.top() + h * 0.3);
        path.moveTo(r.left() + w * 0.66, r.top() - h * 0.06);
        path.lineTo(r.right() + w * 0.02, r.top() + h * 0.3);
        path.lineTo(r.left() + w * 0.66, r.top() + h * 0.66);
        path.closeSubpath();
        lineWidth = glossy ? 1.7 : 1.8;
        }
        break;
    case Full: {
        const QPointF c = r.center();
        const qreal e = r.width() / 2;
        for (int s : {1, -1}) {
            const QPointF corner = c + QPointF(e * s, -e * s);
            const QPointF inner = c + QPointF(1.2 * s, -1.2 * s);
            const QPointF tip = m_full ? inner : corner, tail = m_full ? corner : inner;
            const QPointF d = tip - tail;
            const QPointF dir = d / qSqrt(QPointF::dotProduct(d, d));
            const QPointF n(-dir.y(), dir.x());
            line.moveTo(tail);
            line.lineTo(tip - dir * 3.5);
            path.moveTo(tip);
            path.lineTo(tip - dir * 5 + n * 3.6);
            path.lineTo(tip - dir * 5 - n * 3.6);
            path.closeSubpath();
        }
        break;
    }
    default:
        return;
    }

    if (glossy) {
        const QPen shadowPen(QColor(0, 0, 0, 190), lineWidth, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
        p.fillPath(path.translated(0, 1), QColor(0, 0, 0, 190));
        p.strokePath(line.translated(0, 1), shadowPen);
        QLinearGradient g(0, r.top(), 0, r.bottom());
        const int dim = pressed ? 70 : 0;
        g.setColorAt(0, QColor(247 - dim, 247 - dim, 247 - dim));
        g.setColorAt(0.06, QColor(226 - dim, 226 - dim, 226 - dim));
        g.setColorAt(0.5, QColor(222 - dim, 222 - dim, 222 - dim));
        g.setColorAt(0.52, QColor(212 - dim, 212 - dim, 212 - dim));
        g.setColorAt(1, QColor(214 - dim, 214 - dim, 214 - dim));
        p.fillPath(path, g);
        p.strokePath(line, QPen(QBrush(g), lineWidth, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    } else {
        QColor ink = pressed ? QColor(150, 150, 150) : QColor(245, 245, 245);
        if (part == Speaker || part == SpeakerMax)
            ink = QColor(255, 255, 255, 190);
        p.fillPath(path, ink);
        p.strokePath(line, QPen(ink, lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    }
}

void Controller::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(m_fade);
    const QRectF body = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool glossy = m_style == Glossy;

    if (glossy) {
        QPainterPath shape;
        shape.addRoundedRect(body, 5, 5);
        QLinearGradient g(0, 0, 0, height());
        const qreal split = 20.5 / height();
        g.setColorAt(0.0, QColor(64, 64, 64, 246));
        g.setColorAt(split, QColor(44, 44, 44, 246));
        g.setColorAt(split + 0.004, QColor(29, 29, 29, 248));
        g.setColorAt(1.0, QColor(18, 18, 18, 248));
        p.fillPath(shape, g);
        p.save();
        p.setClipRect(QRectF(0, 0, width(), 7));
        p.setPen(QPen(QColor(255, 255, 255, 52), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body.adjusted(1, 1, -1, -1), 4, 4);
        p.restore();
        p.setPen(QPen(QColor(255, 255, 255, 16), 1));
        p.drawLine(QPointF(5, height() - 1.5), QPointF(width() - 5, height() - 1.5));
        p.setPen(QPen(QColor(0, 0, 0, 200), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shape);
    } else {
        QPainterPath shape;
        shape.addRoundedRect(body, 7, 7);
        p.fillPath(shape, QColor(40, 40, 42, 214));
        p.setPen(QPen(QColor(0, 0, 0, 110), 1));
        p.drawPath(shape);
        p.setPen(QPen(QColor(255, 255, 255, 30), 1));
        p.drawRoundedRect(body.adjusted(1, 1, -1, -1), 6, 6);
    }

    for (Part part : {Rewind, Play, Forward, Share, Full, Speaker, SpeakerMax}) {
        if (part == SpeakerMax && m_style != Glossy && m_style != Vibrant)
            continue;
        const QRectF r = partRect(part);
        if (!r.isEmpty())
            paintGlyph(p, part, r, m_pressed == part);
    }

    if (!qFuzzyCompare(m_speed, 1.0) && m_playing) {
        p.setFont(Theme::font(9, true));
        p.setPen(QColor(220, 220, 220));
        const QString t = QStringLiteral("%1×").arg(qAbs(m_speed), 0, 'g', 3);
        const QRectF r = m_speed < 0 ? partRect(Rewind).translated(-30, 0) : partRect(Forward).translated(30, 0);
        p.drawText(r.adjusted(-6, -4, 6, 4), Qt::AlignCenter, t);
    }

    if (m_hasAudio) {
        const QRectF v = partRect(Volume);
        const qreal frac = m_muted ? 0 : qBound(0.0, m_volume / 100.0, 1.0);
        if (glossy) {
            const QRectF groove(v.left(), v.center().y() - 3, v.width(), 6);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 18));
            p.drawRoundedRect(groove.translated(0, 1), 3, 3);
            p.setBrush(QColor(9, 9, 9));
            p.drawRoundedRect(groove, 3, 3);
            p.setBrush(QColor(25, 25, 25));
            p.drawRoundedRect(groove.adjusted(0.5, 1, -0.5, 0), 2.5, 2.5);
            const QPointF k(groove.left() + 5 + (groove.width() - 10) * frac, groove.center().y());
            p.setBrush(QColor(0, 0, 0, 200));
            p.drawEllipse(k + QPointF(0, 0.6), 5.2, 5.2);
            QLinearGradient kg(0, k.y() - 5, 0, k.y() + 5);
            kg.setColorAt(0, QColor(202, 202, 202));
            kg.setColorAt(0.25, QColor(156, 156, 156));
            kg.setColorAt(1, QColor(110, 110, 110));
            p.setBrush(kg);
            p.drawEllipse(k, 4.8, 4.8);
        } else {
            const qreal y = v.center().y();
            const QRectF track(v.left() + 2, y - 1, v.width() - 4, 2);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 70));
            p.drawRoundedRect(track, 1, 1);
            p.setBrush(QColor(42, 120, 238));
            p.drawRoundedRect(QRectF(track.left(), track.top(), track.width() * frac, track.height()), 1, 1);
            const QPointF k(track.left() + 5.5 + (track.width() - 11) * frac, y);
            p.setBrush(QColor(0, 0, 0, 50));
            p.drawEllipse(k + QPointF(0, 0.5), 5.8, 5.8);
            p.setBrush(QColor(222, 222, 222));
            p.drawEllipse(k, 5.5, 5.5);
        }
    }

    const bool vib = m_style == Vibrant;
    p.setFont(Theme::font(glossy ? 10 : vib ? 12 : 11));
    const double shown = m_scrub >= 0 ? m_scrub : m_pos;
    const QRectF tr = trackRect();
    const QColor textColor = glossy ? QColor(255, 255, 255) : vib ? QColor(240, 240, 240) : QColor(205, 205, 205);
    const qreal tl = glossy ? 9.5 : 12, trr = glossy ? width() - 12.5 : width() - 12.5;
    const qreal ty = vib ? kVTime : kTime;
    p.setPen(textColor);
    p.drawText(QRectF(tl, ty - 8, tr.left() - tl, 16), Qt::AlignLeft | Qt::AlignVCenter, timeText(shown, false));
    p.drawText(QRectF(tr.right(), ty - 8, trr - tr.right(), 16), Qt::AlignRight | Qt::AlignVCenter,
               m_showRemaining ? timeText(qMax(0.0, m_dur - shown), true) : timeText(m_dur, false));

    const qreal frac = m_dur > 0 ? qBound(0.0, shown / m_dur, 1.0) : 0;
    if (glossy) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 24));
        p.drawRoundedRect(tr.translated(0, 1), 4.5, 4.5);
        QLinearGradient gg(0, tr.top(), 0, tr.bottom());
        gg.setColorAt(0, QColor(5, 5, 5));
        gg.setColorAt(0.12, QColor(12, 12, 12));
        gg.setColorAt(1, QColor(17, 17, 17));
        p.setBrush(gg);
        p.drawRoundedRect(tr, 4.5, 4.5);
        const QPointF k(tr.left() + 4 + (tr.width() - 8) * frac, tr.center().y());
        QPainterPath diamond;
        diamond.moveTo(k.x(), k.y() - 4);
        diamond.lineTo(k.x() + 4, k.y());
        diamond.lineTo(k.x(), k.y() + 4);
        diamond.lineTo(k.x() - 4, k.y());
        diamond.closeSubpath();
        p.fillPath(diamond.translated(0, 0.5), QColor(0, 0, 0, 220));
        QLinearGradient kg(0, k.y() - 3.5, 0, k.y() + 3.5);
        kg.setColorAt(0, QColor(193, 193, 193));
        kg.setColorAt(0.2, QColor(155, 155, 155));
        kg.setColorAt(1, QColor(119, 119, 119));
        QPainterPath inner;
        inner.moveTo(k.x(), k.y() - 3.4);
        inner.lineTo(k.x() + 3.4, k.y());
        inner.lineTo(k.x(), k.y() + 3.4);
        inner.lineTo(k.x() - 3.4, k.y());
        inner.closeSubpath();
        p.fillPath(inner, kg);
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 50));
        p.drawRoundedRect(tr, 1.5, 1.5);
        p.setBrush(QColor(255, 255, 255, 175));
        p.drawRoundedRect(QRectF(tr.left(), tr.top(), tr.width() * frac, tr.height()), 1.5, 1.5);
        const qreal x = tr.left() + tr.width() * frac;
        p.setBrush(QColor(240, 240, 240));
        if (vib)
            p.drawRoundedRect(QRectF(x - 1, tr.center().y() - 5.5, 2, 11), 1, 1);
        else
            p.drawRoundedRect(QRectF(x - 1.5, tr.center().y() - 6.5, 3, 13), 1.5, 1.5);
    }
}

void Controller::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_alt = e->modifiers() & Qt::AltModifier;
    const Part part = partAt(e->position());
    switch (part) {
    case Track:
        m_drag = Track;
        m_scrub = timeAt(e->position().x());
        emit seekTo(m_scrub, false);
        break;
    case Volume:
        m_drag = Volume;
        mouseMoveEvent(e);
        break;
    case Body:
        m_drag = Body;
        m_dragOffset = e->pos();
        break;
    case Remaining:
        m_showRemaining = !m_showRemaining;
        break;
    default:
        m_pressed = part;
        break;
    }
    update();
}

void Controller::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag == Track) {
        m_scrub = timeAt(e->position().x());
        emit seekTo(m_scrub, false);
        update();
    } else if (m_drag == Volume) {
        const QRectF v = partRect(Volume).adjusted(5, 0, -5, 0);
        emit volumeTo(100.0 * qBound(0.0, (e->position().x() - v.left()) / v.width(), 1.0));
    } else if (m_drag == Body) {
        QPoint to = parentWidget()->mapFromGlobal(e->globalPosition().toPoint()) - m_dragOffset;
        const QRect area = parentWidget()->rect();
        to.setX(qBound(0, to.x(), area.width() - width()));
        to.setY(qBound(0, to.y(), area.height() - height()));
        move(to);
        emit moved(to);
    }
}

void Controller::mouseReleaseEvent(QMouseEvent *e)
{
    const Part released = partAt(e->position());
    if (m_drag == Track) {
        emit seekTo(timeAt(e->position().x()), true);
        m_scrub = -1;
    }
    if (m_pressed != None && released == m_pressed) {
        switch (m_pressed) {
        case Play:
            emit playPause();
            break;
        case Rewind:
            m_alt ? emit stepBack() : emit rewind();
            break;
        case Forward:
            m_alt ? emit stepForward() : emit fastForward();
            break;
        case Share:
            emit share(mapToGlobal(partRect(Share).bottomLeft().toPoint() + QPoint(0, 4)));
            break;
        case Full:
            emit fullScreen();
            break;
        case Speaker:
            if (m_style == Glossy)
                emit volumeTo(0);
            else
                emit muteToggled();
            break;
        case SpeakerMax:
            emit volumeTo(100);
            break;
        default:
            break;
        }
    }
    m_pressed = None;
    m_drag = None;
    update();
}

void Controller::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (partAt(e->position()) != Body)
        mousePressEvent(e);
}
