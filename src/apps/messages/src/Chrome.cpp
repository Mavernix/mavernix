#include "Chrome.h"
#include "Style.h"

#include <QIcon>
#include <QHash>
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QWindow>
#include <cmath>

static QString mavernixWindowSetting(const QString &key, const QString &fallback)
{
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/mavernix/plain.json");
    QFile f(cfg);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonValue v = QJsonDocument::fromJson(f.readAll()).object()
            .value(QStringLiteral("window")).toObject().value(key);
        if (v.isString())
            return v.toString();
    }
    return fallback;
}

void Glyphs::paint(QPainter &p, Id id, const QRectF &box, const QColor &color)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = qMin(box.width(), box.height()) / 16.0;
    p.translate(box.center().x() - 8 * s, box.center().y() - 8 * s);
    p.scale(s, s);
    QPen pen(color, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (id) {
    case Compose: {
        p.drawRoundedRect(QRectF(2.5, 4.5, 10, 10), 1.5, 1.5);
        QPainterPath pencil;
        pencil.moveTo(7, 10);
        pencil.lineTo(7.6, 8.2);
        pencil.lineTo(14, 1.8);
        pencil.lineTo(15.2, 3);
        pencil.lineTo(8.8, 9.4);
        pencil.closeSubpath();
        p.setBrush(color);
        p.drawPath(pencil);
        break;
    }
    case Search:
        p.setPen(QPen(color, 1.5));
        p.drawEllipse(QRectF(2.5, 2.5, 8, 8));
        p.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(9.8, 9.8), QPointF(13.5, 13.5));
        break;
    case Clear:
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QRectF(1, 1, 14, 14));
        p.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(5.5, 5.5), QPointF(10.5, 10.5));
        p.drawLine(QPointF(10.5, 5.5), QPointF(5.5, 10.5));
        break;
    case Smiley:
        p.drawEllipse(QRectF(1.5, 1.5, 13, 13));
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(5, 5, 1.8, 2.4));
        p.drawEllipse(QRectF(9.2, 5, 1.8, 2.4));
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(4.5, 5.5, 7, 6), 200 * 16, 140 * 16);
        break;
    case Camera: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(1, 4, 10, 8), 1.5, 1.5);
        QPolygonF tri({QPointF(11.5, 8), QPointF(15, 5), QPointF(15, 11)});
        p.drawPolygon(tri);
        break;
    }
    case Pin: {
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.translate(8, 8);
        p.rotate(40);
        p.drawRoundedRect(QRectF(-2.5, -7, 5, 6), 1, 1);
        p.drawRect(QRectF(-4.5, -1.5, 9, 1.6));
        p.setPen(QPen(color, 1.2));
        p.drawLine(QPointF(0, 0), QPointF(0, 7));
        break;
    }
    case People:
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(3.5, 2, 5, 5.5));
        p.drawChord(QRectF(1, 8, 10, 10), 0, 180 * 16);
        p.setBrush(color.lighter(130));
        p.drawEllipse(QRectF(9.5, 3.5, 4, 4.5));
        p.drawChord(QRectF(9, 8.5, 7, 8), 0, 180 * 16);
        break;
    case Back:
        p.setPen(QPen(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({QPointF(10, 3), QPointF(5, 8), QPointF(10, 13)}));
        break;
    case Hash:
        p.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(6.5, 2), QPointF(5, 14));
        p.drawLine(QPointF(11.5, 2), QPointF(10, 14));
        p.drawLine(QPointF(2.5, 5.5), QPointF(14, 5.5));
        p.drawLine(QPointF(2, 10.5), QPointF(13.5, 10.5));
        break;
    case Speaker: {
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        QPolygonF sp({QPointF(2, 6), QPointF(5, 6), QPointF(9, 2.5), QPointF(9, 13.5), QPointF(5, 10), QPointF(2, 10)});
        p.drawPolygon(sp);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(7, 5, 5, 6), -60 * 16, 120 * 16);
        p.drawArc(QRectF(7, 2.5, 8, 11), -60 * 16, 120 * 16);
        break;
    }
    case Thread:
        p.drawPolyline(QPolygonF({QPointF(4, 2), QPointF(4, 10), QPointF(13, 10)}));
        p.drawPolyline(QPolygonF({QPointF(10, 7), QPointF(13, 10), QPointF(10, 13)}));
        break;
    case Megaphone: {
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        QPolygonF m({QPointF(2, 6), QPointF(6, 6), QPointF(13, 2), QPointF(13, 14), QPointF(6, 10), QPointF(2, 10)});
        p.drawPolygon(m);
        p.drawRect(QRectF(4, 10, 2.5, 4));
        break;
    }
    case Forum:
        p.drawRoundedRect(QRectF(1.5, 2.5, 9, 7), 2, 2);
        p.drawRoundedRect(QRectF(5.5, 6.5, 9, 7), 2, 2);
        break;
    case Lock:
        p.drawArc(QRectF(4.5, 1.5, 7, 8), 0, 180 * 16);
        p.drawLine(QPointF(4.5, 5.5), QPointF(4.5, 7));
        p.drawLine(QPointF(11.5, 5.5), QPointF(11.5, 7));
        p.setBrush(color);
        p.drawRoundedRect(QRectF(3, 7, 10, 7.5), 1.5, 1.5);
        break;
    case Paperclip: {
        QPainterPath c;
        c.moveTo(11, 5);
        c.lineTo(5.5, 10.5);
        c.cubicTo(4, 12, 6, 14, 7.5, 12.5);
        c.lineTo(13, 7);
        c.cubicTo(16, 4, 12, 0, 9, 3);
        c.lineTo(3.5, 8.5);
        c.cubicTo(0, 12, 5, 17, 8.5, 13.5);
        c.lineTo(13, 9);
        p.drawPath(c);
        break;
    }
    case Reply:
        p.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({QPointF(6, 3), QPointF(2, 7), QPointF(6, 11)}));
        {
            QPainterPath r;
            r.moveTo(2, 7);
            r.lineTo(10, 7);
            r.cubicTo(13, 7, 14, 9, 14, 13);
            p.drawPath(r);
        }
        break;
    case Plus:
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8, 3), QPointF(8, 13));
        p.drawLine(QPointF(3, 8), QPointF(13, 8));
        break;
    case Gear:
        p.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::FlatCap));
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * M_PI / 4;
            p.drawLine(QPointF(8 + 4.5 * std::cos(a), 8 + 4.5 * std::sin(a)), QPointF(8 + 6.8 * std::cos(a), 8 + 6.8 * std::sin(a)));
        }
        p.setPen(QPen(color, 1.6));
        p.drawEllipse(QPointF(8, 8), 4, 4);
        break;
    case Folder:
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(1.5, 3, 6, 3), 1, 1);
        p.drawRoundedRect(QRectF(1.5, 4.5, 13, 9), 1.2, 1.2);
        break;
    case At:
        p.drawEllipse(QRectF(5.5, 5.5, 5, 5));
        p.drawArc(QRectF(1.5, 1.5, 13, 13), -40 * 16, 340 * 16);
        p.drawLine(QPointF(10.5, 6), QPointF(10.5, 10));
        break;
    }
    p.restore();
}

void Glyphs::trafficLight(QPainter &p, const QRectF &r, Light which, bool active, bool symbol, bool pressed, bool disabled)
{
    static const char *const names[3] = {"close", "minimize", "maximize"};
    const char *state = disabled ? "disabled" : pressed ? "pressed" : symbol ? "hover" : active ? "normal" : "inactive";
    const QString key = QStringLiteral("%1-%2").arg(QLatin1String(names[int(which)]), QLatin1String(state));
    static QHash<QString, QIcon> cache;
    static QString cachedDir;
    const QString curDir = Style::themeDirectory();
    if (curDir != cachedDir) {
        cache.clear();
        cachedDir = curDir;
    }
    auto it = cache.constFind(key);
    QIcon icon;
    if (it != cache.constEnd()) {
        icon = *it;
    } else {
        const QString p1 = Style::assetPath(QStringLiteral("messages/caption/%1.png").arg(key));
        const QString p2 = Style::assetPath(QStringLiteral("messages/caption/%1@2x.png").arg(key));
        if (!p1.isEmpty())
            icon.addFile(p1, QSize(16, 16));
        if (!p2.isEmpty())
            icon.addFile(p2, QSize(32, 32));
        if (!icon.isNull())
            cache.insert(key, icon);
    }
    if (icon.isNull()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        static const QColor fills[3] = {QColor(210, 96, 96), QColor(180, 180, 180), QColor(160, 160, 160)};
        QColor fill = (active || symbol) && !disabled ? fills[qBound(0, int(which), 2)] : QColor(200, 200, 200);
        if (pressed)
            fill = fill.darker(120);
        p.setPen(QPen(fill.darker(125), 0.7));
        p.setBrush(fill);
        p.drawEllipse(r.adjusted(0.5, 0.5, -0.5, -0.5));
        p.restore();
        return;
    }
    const qreal scale = r.width() / 12.0;
    const QRectF box(r.left() - 2 * scale, r.top() - 2 * scale, 16 * scale, 16 * scale);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    icon.paint(&p, box.toRect());
    p.restore();
}

void Glyphs::statusDot(QPainter &p, const QPointF &c, qreal r, const QString &status, const QColor &ring)
{
    QColor col;
    if (status == QLatin1String("online"))
        col = QColor(0x4c, 0xc7, 0x3f);
    else if (status == QLatin1String("idle"))
        col = QColor(0xf5, 0xb3, 0x26);
    else if (status == QLatin1String("dnd"))
        col = QColor(0xe8, 0x45, 0x3c);
    else
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ring, 1.5));
    QRadialGradient g(c - QPointF(r * 0.3, r * 0.3), r * 1.4);
    g.setColorAt(0, col.lighter(135));
    g.setColorAt(1, col);
    p.setBrush(g);
    p.drawEllipse(c, r, r);
    if (status == QLatin1String("dnd")) {
        p.setPen(QPen(Qt::white, qMax(1.0, r * 0.4), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c - QPointF(r * 0.45, 0), c + QPointF(r * 0.45, 0));
    }
    p.restore();
}

int Frame::shadowMargin()
{
    return 22;
}

void Frame::paintShadow(QPainter &p, const QRect &w, int radius)
{
    static QImage cache;
    static bool cachedDark = false;
    const int m = shadowMargin();
    const int core = radius * 2 + 4;
    const int size = core + m * 2;
    if (cache.isNull() || cachedDark != Style::dark()) {
        cachedDark = Style::dark();
        cache = QImage(size, size, QImage::Format_ARGB32_Premultiplied);
        cache.fill(Qt::transparent);
        const qreal sigma = 9.0;
        const QRectF inner(m, m + 6, core, core - 6);
        for (int y = 0; y < size; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(cache.scanLine(y));
            for (int x = 0; x < size; ++x) {
                const qreal dx = qMax(0.0, qMax(inner.left() - x, x - inner.right()));
                const qreal dy = qMax(0.0, qMax(inner.top() - y, y - inner.bottom()));
                const qreal d = std::sqrt(dx * dx + dy * dy);
                const int a = int((cachedDark ? 150 : 95) * std::exp(-(d * d) / (2 * sigma * sigma)));
                line[x] = qRgba(0, 0, 0, a);
            }
        }
    }
    const QRect outer = w.adjusted(-m, -m, m, m);
    const int c = m + radius + 2;
    auto part = [&](const QRect &dst, const QRect &src) { p.drawImage(dst, cache, src); };
    const int sw = size - 2 * c;
    part(QRect(outer.left(), outer.top(), c, c), QRect(0, 0, c, c));
    part(QRect(outer.right() - c + 1, outer.top(), c, c), QRect(size - c, 0, c, c));
    part(QRect(outer.left(), outer.bottom() - c + 1, c, c), QRect(0, size - c, c, c));
    part(QRect(outer.right() - c + 1, outer.bottom() - c + 1, c, c), QRect(size - c, size - c, c, c));
    part(QRect(outer.left() + c, outer.top(), outer.width() - 2 * c, c), QRect(c, 0, sw, c));
    part(QRect(outer.left() + c, outer.bottom() - c + 1, outer.width() - 2 * c, c), QRect(c, size - c, sw, c));
    part(QRect(outer.left(), outer.top() + c, c, outer.height() - 2 * c), QRect(0, c, c, sw));
    part(QRect(outer.right() - c + 1, outer.top() + c, c, outer.height() - 2 * c), QRect(size - c, c, c, sw));
}

ToolButton::ToolButton(Glyphs::Id glyph, QWidget *parent)
    : QWidget(parent)
    , m_glyph(glyph)
{
    setFixedSize(30, 22);
    setCursor(Qt::ArrowCursor);
}

void ToolButton::setChecked(bool on)
{
    m_checked = on;
    update();
}

static void paintAquaButton(QPainter &p, const QRectF &r, bool down, bool active)
{
    const Palette &c = Style::c();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Style::dark() ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 160), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r.adjusted(0.5, 1.5, -0.5, 0.5), 4, 4);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, down ? c.btnPressedTop : c.btnTop);
    g.setColorAt(1, down ? c.btnPressedBottom : c.btnBottom);
    p.setBrush(g);
    QColor border = c.btnBorder;
    if (!active)
        border.setAlpha(150);
    p.setPen(QPen(border, 1));
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -1.5), 4, 4);
}

void ToolButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const bool down = m_pressed || m_checked;
    paintAquaButton(p, rect(), down, isActiveWindow());
    QColor g = Style::c().btnGlyph;
    if (!isEnabled())
        g.setAlpha(90);
    Glyphs::paint(p, m_glyph, QRectF(7, 2.5, 16, 16), g);
}

void ToolButton::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_pressed = true;
        update();
    }
}

void ToolButton::mouseReleaseEvent(QMouseEvent *e)
{
    const bool was = m_pressed;
    m_pressed = false;
    update();
    if (was && rect().contains(e->position().toPoint())) {
        if (m_checkable)
            m_checked = !m_checked;
        emit clicked();
    }
}

SearchField::SearchField(QWidget *parent)
    : QWidget(parent)
    , m_edit(new QLineEdit(this))
{
    setFixedHeight(22);
    m_edit->setFrame(false);
    m_edit->setAttribute(Qt::WA_MacShowFocusRect, false);
    m_edit->setStyleSheet(QStringLiteral("background: transparent; border: none; padding: 0;"));
    m_edit->setFont(Style::font(12));
    m_edit->installEventFilter(this);
    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
        update();
        emit textChanged(t);
    });
    connect(m_edit, &QLineEdit::returnPressed, this, &SearchField::returnPressed);
}

QString SearchField::text() const
{
    return m_edit->text();
}

void SearchField::clear()
{
    m_edit->clear();
}

void SearchField::setPlaceholder(const QString &t)
{
    m_edit->setPlaceholderText(t);
}

void SearchField::resizeEvent(QResizeEvent *)
{
    m_edit->setGeometry(24, 2, width() - 24 - 20, height() - 4);
}

void SearchField::mousePressEvent(QMouseEvent *e)
{
    if (!m_edit->text().isEmpty() && e->position().x() > width() - 20) {
        m_edit->clear();
        emit escapePressed();
        return;
    }
    m_edit->setFocus();
}

bool SearchField::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit) {
        if (e->type() == QEvent::KeyPress) {
            auto *k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape) {
                m_edit->clear();
                emit escapePressed();
                return true;
            }
            if (k->key() == Qt::Key_Down) {
                emit downPressed();
                return true;
            }
        }
        if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
            update();
    }
    return QWidget::eventFilter(o, e);
}

void SearchField::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -1.5);
    const qreal rad = r.height() / 2;
    p.setPen(QPen(Style::dark() ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 170), 1));
    p.drawRoundedRect(r.translated(0, 1), rad, rad);
    p.setPen(QPen(c.fieldBorder, 1));
    p.setBrush(c.fieldFill);
    p.drawRoundedRect(r, rad, rad);
    p.setPen(QPen(QColor(0, 0, 0, Style::dark() ? 60 : 22), 1));
    p.drawLine(QPointF(r.left() + rad, r.top() + 1.5), QPointF(r.right() - rad, r.top() + 1.5));
    if (m_edit->hasFocus()) {
        p.setPen(QPen(QColor(0x5d, 0x9b, 0xf2, 200), 3));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(-1, -1, 1, 1), rad + 1, rad + 1);
    }
    Glyphs::paint(p, Glyphs::Search, QRectF(7, 4, 13, 13), c.fieldPlaceholder.darker(115));
    if (!m_edit->text().isEmpty())
        Glyphs::paint(p, Glyphs::Clear, QRectF(width() - 18, 4, 13, 13), c.fieldPlaceholder);
}

Segmented::Segmented(const QStringList &labels, QWidget *parent)
    : QWidget(parent)
    , m_labels(labels)
    , m_dots(labels.size(), false)
{
    setFixedHeight(22);
}

QSize Segmented::sizeHint() const
{
    return QSize(m_labels.size() * 86, 22);
}

void Segmented::setCurrent(int i)
{
    if (i == m_current)
        return;
    m_current = i;
    update();
}

void Segmented::setDot(int i, bool on)
{
    if (m_dots.value(i) == on)
        return;
    m_dots[i] = on;
    update();
}

QRectF Segmented::segRect(int i) const
{
    const qreal w = (width() - 1.0) / m_labels.size();
    return QRectF(0.5 + i * w, 0.5, w, height() - 2.0);
}

void Segmented::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF all = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -1.5);
    paintAquaButton(p, rect(), false, isActiveWindow());
    for (int i = 0; i < m_labels.size(); ++i) {
        const QRectF r = segRect(i);
        if (i == m_current) {
            QPainterPath clip;
            clip.addRoundedRect(all, 4, 4);
            p.save();
            p.setClipPath(clip);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, c.btnPressedTop);
            g.setColorAt(1, c.btnPressedBottom);
            p.fillRect(r.adjusted(0, 0, 0, -1), g);
            p.fillRect(QRectF(r.left(), r.top() + 1, r.width(), 2), QColor(0, 0, 0, 25));
            p.restore();
        }
        if (i > 0) {
            p.setPen(QPen(c.btnBorder, 1));
            p.drawLine(QPointF(r.left(), all.top() + 1), QPointF(r.left(), all.bottom() - 1));
        }
        p.setFont(Style::font(11.5, i == m_current));
        p.setPen(Style::dark() ? QColor(0, 0, 0, 120) : QColor(255, 255, 255, 200));
        p.drawText(r.translated(0, 1), Qt::AlignCenter, m_labels[i]);
        p.setPen(i == m_current ? c.btnGlyph.darker(Style::dark() ? 80 : 140) : c.btnGlyph);
        p.drawText(r, Qt::AlignCenter, m_labels[i]);
        if (m_dots.value(i)) {
            const int tw = QFontMetrics(p.font()).horizontalAdvance(m_labels[i]);
            p.setPen(Qt::NoPen);
            p.setBrush(c.unreadDot);
            p.drawEllipse(QPointF(r.center().x() - tw / 2.0 - 7, r.center().y()), 3.2, 3.2);
        }
    }
}

void Segmented::mousePressEvent(QMouseEvent *e)
{
    for (int i = 0; i < m_labels.size(); ++i) {
        if (segRect(i).contains(e->position())) {
            if (i != m_current) {
                m_current = i;
                update();
                emit currentChanged(i);
            }
            return;
        }
    }
}

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
    , compose(new ToolButton(Glyphs::Compose, this))
    , pins(new ToolButton(Glyphs::Pin, this))
    , details(new ToolButton(Glyphs::People, this))
    , search(new SearchField(this))
{
    setMouseTracking(true);
    setFixedHeight(m_titleH + 33);
    compose->setToolTip(tr("New Message"));
    pins->setToolTip(tr("Pinned Messages"));
    details->setToolTip(tr("Details"));
    details->setCheckable(true);
    pins->setCheckable(true);
    search->setPlaceholder(tr("Search"));
    m_title = tr("Messages");
}

void TitleBar::setTitle(const QString &t)
{
    m_title = t;
    update();
}

void TitleBar::setSidebarWidth(int w)
{
    m_sidebar = w;
    relayout();
    update();
}

void TitleBar::setRecipient(const QString &label, const QString &text)
{
    m_toLabel = label;
    m_toText = text;
    update();
}

void TitleBar::setSystemFrame(bool on)
{
    m_system = on;
    m_titleH = on ? 0 : 22;
    setFixedHeight(m_titleH + 33);
    relayout();
    update();
}

void TitleBar::resizeEvent(QResizeEvent *)
{
    relayout();
}

void TitleBar::relayout()
{
    const int y = m_titleH + 5;
    compose->move(m_sidebar - 30 - 10, y);
    search->setGeometry(10, y, m_sidebar - 30 - 10 - 10 - 8, 22);
    details->move(width() - 30 - 10, y);
    pins->move(width() - 30 - 10 - 30 - 6, y);
}

void TitleBar::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    const bool active = isActiveWindow();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = rect();
    QPainterPath shape;
    if (m_rounded && !m_system) {
        const qreal rad = 5;
        shape.moveTo(r.left(), r.bottom() + 1);
        shape.lineTo(r.left(), r.top() + rad);
        shape.quadTo(r.topLeft(), QPointF(r.left() + rad, r.top()));
        shape.lineTo(r.right() - rad, r.top());
        shape.quadTo(r.topRight(), QPointF(r.right(), r.top() + rad));
        shape.lineTo(r.right(), r.bottom() + 1);
        shape.closeSubpath();
    } else {
        shape.addRect(r);
    }
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, active ? c.barTop : c.barTopInactive);
    g.setColorAt(1, active ? c.barBottom : c.barBottomInactive);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPath(shape);
    p.setPen(QPen(c.barHighlight, 1));
    p.drawLine(QPointF(r.left() + 5, 0.5), QPointF(r.right() - 5, 0.5));
    p.setPen(QPen(c.barLine, 1));
    p.drawLine(QPointF(0, r.bottom() + 0.5), QPointF(r.right(), r.bottom() + 0.5));

    if (!m_system) {
        for (int i = 0; i < 3; ++i)
            Glyphs::trafficLight(p, lightRect(i), Glyphs::Light(i), active, m_hoverLights, m_pressedLight == i);
        static QIcon fsIcons[2];
        static QString fsCachedDir;
        const QString fsCurDir = Style::themeDirectory();
        if (fsCurDir != fsCachedDir) {
            fsIcons[0] = QIcon();
            fsIcons[1] = QIcon();
            fsCachedDir = fsCurDir;
        }
        QIcon &fsIcon = fsIcons[Style::dark() ? 1 : 0];
        if (fsIcon.isNull()) {
            const QString prefix = Style::dark() ? QStringLiteral("messages/caption/dark/fullscreen") : QStringLiteral("messages/caption/fullscreen");
            const QString fp1 = Style::assetPath(prefix + QStringLiteral(".png"));
            const QString fp2 = Style::assetPath(prefix + QStringLiteral("@2x.png"));
            if (!fp1.isEmpty())
                fsIcon.addFile(fp1, QSize(15, 16));
            if (!fp2.isEmpty())
                fsIcon.addFile(fp2, QSize(30, 32));
        }
        p.save();
        if (m_pressedLight == 3)
            p.setOpacity(0.6);
        if (!fsIcon.isNull())
            fsIcon.paint(&p, QRect(width() - 22, 3, 15, 16));
        else {
            const QPointF ctr(width() - 14.5, 11);
            const qreal s = 4.4;
            const qreal head = 3.9;
            const QColor col = Style::dark() ? QColor(200, 200, 200) : QColor(78, 78, 78);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            QPolygonF tr;
            tr << ctr + QPointF(s, -s) << ctr + QPointF(s - head, -s) << ctr + QPointF(s, -s + head);
            QPolygonF bl;
            bl << ctr + QPointF(-s, s) << ctr + QPointF(-s + head, s) << ctr + QPointF(-s, s - head);
            p.drawPolygon(tr);
            p.drawPolygon(bl);
            QPen pen(col, 1.35);
            pen.setCapStyle(Qt::RoundCap);
            p.setPen(pen);
            p.drawLine(ctr + QPointF(s * 0.56, -s * 0.56), ctr + QPointF(s * 0.14, -s * 0.14));
            p.drawLine(ctr + QPointF(-s * 0.56, s * 0.56), ctr + QPointF(-s * 0.14, s * 0.14));
        }
        p.restore();
        p.setFont(Style::font(13));
        p.setPen(Style::dark() ? QColor(0, 0, 0, 110) : QColor(255, 255, 255, 190));
        const QRectF tr(80, 0, width() - 160, m_titleH);
        const QString t = QFontMetrics(p.font()).elidedText(m_title, Qt::ElideRight, int(tr.width()));
        p.drawText(tr.translated(0, 1), Qt::AlignCenter, t);
        p.setPen(active ? c.title : c.titleInactive);
        p.drawText(tr, Qt::AlignCenter, t);
    }

    const int x = m_sidebar + 12;
    const int y = m_titleH + 5;
    if (!m_toLabel.isEmpty()) {
        p.setFont(Style::font(12));
        p.setPen(active ? c.title.lighter(Style::dark() ? 80 : 150) : c.titleInactive);
        const int lw = QFontMetrics(p.font()).horizontalAdvance(m_toLabel);
        p.drawText(QRect(x, y, lw + 4, 22), Qt::AlignVCenter | Qt::AlignLeft, m_toLabel);
        const QRect field(x + lw + 6, y + 1, pins->x() - (x + lw + 6) - 14, 20);
        if (!m_toText.isEmpty()) {
            p.setFont(Style::font(12));
            const QString t = QFontMetrics(p.font()).elidedText(m_toText, Qt::ElideRight, field.width() - 14);
            const int tw = QFontMetrics(p.font()).horizontalAdvance(t);
            const QRectF tok(field.left(), field.top() + 2, tw + 14, 16);
            QLinearGradient tg(tok.topLeft(), tok.bottomLeft());
            tg.setColorAt(0, Style::dark() ? QColor(0x3d, 0x5c, 0x86) : QColor(0xdd, 0xe8, 0xfb));
            tg.setColorAt(1, Style::dark() ? QColor(0x33, 0x4f, 0x76) : QColor(0xc9, 0xdb, 0xf8));
            p.setBrush(tg);
            p.setPen(QPen(Style::dark() ? QColor(0x23, 0x38, 0x56) : QColor(0xa2, 0xbd, 0xe8), 1));
            p.drawRoundedRect(tok.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
            p.setPen(Style::dark() ? QColor(0xe8, 0xf0, 0xff) : QColor(0x1a, 0x2a, 0x44));
            p.drawText(tok, Qt::AlignCenter, t);
        }
    }
    p.setPen(QPen(c.divider, 1));
    p.drawLine(QPointF(m_sidebar + 0.5, m_titleH + 2), QPointF(m_sidebar + 0.5, r.bottom()));
}

int TitleBar::lightAt(const QPoint &pos) const
{
    if (m_system)
        return -1;
    for (int i = 0; i < 3; ++i)
        if (lightRect(i).adjusted(-2, -2, 2, 2).contains(pos))
            return i;
    if (QRect(width() - 25, 0, 22, m_titleH).contains(pos))
        return 3;
    return -1;
}

void TitleBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::RightButton) {
        emit contextMenuAt(e->globalPosition().toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    m_pressedLight = lightAt(e->position().toPoint());
    if (m_pressedLight >= 0) {
        update();
        return;
    }
    m_pressPos = e->position().toPoint();
    m_dragArmed = true;
}

void TitleBar::mouseMoveEvent(QMouseEvent *e)
{
    const bool hover = !m_system && QRectF(4, 0, 68, m_titleH).contains(e->position());
    if (hover != m_hoverLights) {
        m_hoverLights = hover;
        update();
    }
    if (m_dragArmed && (e->buttons() & Qt::LeftButton) && (e->position().toPoint() - m_pressPos).manhattanLength() > 3) {
        m_dragArmed = false;
        if (window()->windowHandle())
            window()->windowHandle()->startSystemMove();
    }
}

void TitleBar::mouseReleaseEvent(QMouseEvent *e)
{
    m_dragArmed = false;
    const int was = m_pressedLight;
    m_pressedLight = -1;
    update();
    if (was >= 0 && lightAt(e->position().toPoint()) == was) {
        if (was == 0)
            emit closeClicked();
        else if (was == 1)
            emit minimizeClicked();
        else if (was == 2)
            emit zoomClicked();
        else
            emit fullscreenClicked();
    }
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && lightAt(e->position().toPoint()) < 0 && e->position().y() < m_titleH + 33) {
        const QString act = mavernixWindowSetting(QStringLiteral("title_double_click"), QStringLiteral("maximize"));
        if (act == QLatin1String("maximize"))
            emit zoomClicked();
        else if (act == QLatin1String("minimize"))
            emit minimizeClicked();
    }
}

void TitleBar::leaveEvent(QEvent *)
{
    if (m_hoverLights) {
        m_hoverLights = false;
        update();
    }
}
