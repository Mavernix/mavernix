#include "AquaPaint.h"
#include "AquaTheme.h"

#include <QLinearGradient>
#include <QHash>
#include <QIcon>
#include <QPainter>
#include <QRadialGradient>
#include <QSettings>
#include <QVector>

namespace Aqua::Paint {
QPainterPath roundRect(const QRectF &r, qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    return path;
}

QPainterPath capsule(const QRectF &r)
{
    const qreal rad = qMin(r.width(), r.height()) / 2.0;
    return roundRect(r, rad);
}

void vgradient(QPainter &p, const QRectF &r, const QColor &top, const QColor &bottom)
{
    QLinearGradient lg(r.topLeft(), r.bottomLeft());
    lg.setColorAt(0, top);
    lg.setColorAt(1, bottom);
    p.fillRect(r, lg);
}

static void flatControl(QPainter &p, const QPainterPath &shape, const QRectF &b, const QColor &fill, bool disabled)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    if (disabled)
        p.setOpacity(0.5);
    if (!Theme::dark()) {
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawPath(shape.translated(0, 0.5));
        p.setBrush(QColor(0, 0, 0, 30));
        p.drawPath(shape);
        QTransform t;
        t.translate(b.center().x(), b.center().y());
        t.scale((b.width() - 1) / b.width(), (b.height() - 1) / b.height());
        t.translate(-b.center().x(), -b.center().y());
        p.setBrush(fill);
        p.drawPath(t.map(shape));
        p.restore();
        return;
    }
    p.setBrush(fill);
    p.drawPath(shape);
    p.setClipPath(shape);
    p.setBrush(QColor(255, 255, 255, 34));
    p.drawRect(QRectF(b.left(), b.top(), b.width(), 1));
    p.restore();
}

void glossy(QPainter &p, const QPainterPath &shape, const QRectF &b, Gloss g, bool shadow)
{
    const Colors &c = Theme::c();
    if (c.mojave) {
        const QColor fill = g == Gloss::Blue ? c.blueTop : g == Gloss::BluePressed ? c.bluePressedTop
                          : g == Gloss::WhitePressed ? c.ctrlPressedTop : c.ctrlTop;
        flatControl(p, shape, b, fill, g == Gloss::Disabled);
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (shadow && g != Gloss::Disabled) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, c.dark ? 70 : 28));
        p.drawPath(shape.translated(0, 1));
    }
    QColor top, midTop, midBottom, bottom, borderTop, borderBottom;
    switch (g) {
    case Gloss::White:
    case Gloss::Disabled:
        top = c.ctrlTop, midTop = c.ctrlMidTop, midBottom = c.ctrlMidBottom, bottom = c.ctrlBottom;
        borderTop = c.ctrlBorderTop, borderBottom = c.ctrlBorderBottom;
        break;
    case Gloss::WhitePressed:
        top = c.ctrlPressedTop, midTop = c.ctrlPressedMidTop, midBottom = c.ctrlPressedMidBottom, bottom = c.ctrlPressedBottom;
        borderTop = c.ctrlBorderTop.darker(115), borderBottom = c.ctrlBorderBottom.darker(115);
        break;
    case Gloss::Blue:
        top = c.blueTop, midTop = c.blueMidTop, midBottom = c.blueMidBottom, bottom = c.blueBottom;
        borderTop = c.blueBorder, borderBottom = c.blueBorder.darker(115);
        break;
    case Gloss::BluePressed:
        top = c.bluePressedTop, midTop = c.bluePressedMidTop, midBottom = c.bluePressedMidBottom, bottom = c.bluePressedBottom;
        borderTop = c.blueBorder.darker(120), borderBottom = c.blueBorder.darker(140);
        break;
    }
    if (g == Gloss::Disabled) {
        const qreal a = 0.55;
        for (QColor *col : {&top, &midTop, &midBottom, &bottom, &borderTop, &borderBottom})
            col->setAlphaF(col->alphaF() * a);
    }
    QLinearGradient border(b.topLeft(), b.bottomLeft());
    border.setColorAt(0, borderTop);
    border.setColorAt(1, borderBottom);
    p.setPen(Qt::NoPen);
    p.setBrush(border);
    p.drawPath(shape);

    const QRectF ib = b.adjusted(1, 1, -1, -1);
    QPainterPath inner;
    {
        const qreal ratio = ib.height() / b.height();
        QTransform t;
        t.translate(ib.center().x(), ib.center().y());
        t.scale(ib.width() / b.width(), ratio);
        t.translate(-b.center().x(), -b.center().y());
        inner = t.map(shape);
    }
    QLinearGradient body(ib.topLeft(), ib.bottomLeft());
    body.setColorAt(0, top);
    if (c.mavericks) {
        body.setColorAt(0.4, midTop);
        body.setColorAt(0.6, midBottom);
    } else {
        body.setColorAt(0.5, midTop);
        body.setColorAt(0.5001, midBottom);
    }
    body.setColorAt(1, bottom);
    p.setBrush(body);
    p.drawPath(inner);

    if ((g == Gloss::Blue || g == Gloss::BluePressed) && !c.mavericks) {
        QRectF hl(ib.left() + ib.height() * 0.25, ib.top() + 0.5, ib.width() - ib.height() * 0.5, ib.height() * 0.48);
        QLinearGradient hg(hl.topLeft(), hl.bottomLeft());
        hg.setColorAt(0, QColor(255, 255, 255, g == Gloss::Blue ? 200 : 120));
        hg.setColorAt(1, QColor(255, 255, 255, 30));
        p.setBrush(hg);
        p.drawRoundedRect(hl, hl.height() / 2, hl.height() / 2);
    }
    p.restore();
}

void graphite(QPainter &p, const QPainterPath &shape, const QRectF &b)
{
    const Colors &c = Theme::c();
    if (c.mojave) {
        flatControl(p, shape, b, c.dark ? QColor(200, 201, 203) : QColor(106, 107, 107), false);
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(c.dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 120));
    p.drawPath(shape.translated(0, 1));
    QLinearGradient border(b.topLeft(), b.bottomLeft());
    border.setColorAt(0, c.dark ? QColor(10, 10, 10) : QColor(84, 84, 84));
    border.setColorAt(1, c.dark ? QColor(20, 20, 20) : QColor(118, 118, 118));
    p.setBrush(border);
    p.drawPath(shape);
    const QRectF ib = b.adjusted(1, 1, -1, -1);
    QTransform t;
    t.translate(ib.center().x(), ib.center().y());
    t.scale(ib.width() / b.width(), ib.height() / b.height());
    t.translate(-b.center().x(), -b.center().y());
    QLinearGradient body(ib.topLeft(), ib.bottomLeft());
    body.setColorAt(0, c.dark ? QColor(34, 34, 34) : QColor(112, 112, 112));
    body.setColorAt(0.25, c.dark ? QColor(44, 44, 44) : QColor(134, 134, 134));
    body.setColorAt(1, c.dark ? QColor(58, 58, 58) : QColor(158, 158, 158));
    p.setBrush(body);
    p.drawPath(t.map(shape));
    p.restore();
}

void focusRing(QPainter &p, const QPainterPath &shape)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QColor ring = Theme::c().focusRing;
    p.setBrush(Qt::NoBrush);
    QColor outer = ring;
    outer.setAlpha(ring.alpha() / 3);
    p.setPen(QPen(outer, 5));
    p.drawPath(shape);
    p.setPen(QPen(ring, 3));
    p.drawPath(shape);
    p.restore();
}

void textured(QPainter &p, const QRectF &r, qreal radius, bool pressed, bool on)
{
    const Colors &c = Theme::c();
    if (c.mojave) {
        Q_UNUSED(radius);
        const QPainterPath shape = roundRect(r, 3);
        if (c.dark || on || pressed) {
            flatControl(p, shape, r,
                        on ? (c.dark ? QColor(200, 201, 203) : QColor(106, 107, 107)) : pressed ? (c.dark ? c.texPressedTop : QColor(224, 224, 224)) : c.texTop, false);
            return;
        }
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 75));
        p.drawPath(roundRect(r.translated(0, 0.5), 3));
        p.setBrush(QColor(0, 0, 0, 26));
        p.drawPath(shape);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, QColor(252, 252, 252));
        g.setColorAt(1, QColor(242, 242, 242));
        p.setBrush(g);
        p.drawPath(roundRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 2.6));
        p.restore();
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(c.dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 110));
    p.drawRoundedRect(r.translated(0, 1), radius, radius);
    p.setBrush(c.texBorder);
    p.drawRoundedRect(r, radius, radius);
    const QRectF in = r.adjusted(1, 1, -1, -1);
    QLinearGradient lg(in.topLeft(), in.bottomLeft());
    if (pressed || on) {
        lg.setColorAt(0, c.texPressedTop);
        lg.setColorAt(1, c.texPressedBottom);
    } else {
        lg.setColorAt(0, c.texTop);
        lg.setColorAt(1, c.texBottom);
    }
    p.setBrush(lg);
    p.drawRoundedRect(in, qMax<qreal>(0, radius - 1), qMax<qreal>(0, radius - 1));
    if (pressed || on) {
        QLinearGradient sh(in.topLeft(), QPointF(in.left(), in.top() + 4));
        sh.setColorAt(0, QColor(0, 0, 0, 70));
        sh.setColorAt(1, QColor(0, 0, 0, 0));
        p.setBrush(sh);
        p.drawRoundedRect(in, radius - 1, radius - 1);
    }
    p.restore();
}

static QIcon captionIcon(const QString &name)
{
    static QHash<QString, QIcon> cache;
    static QString cachedDir;
    const QString curDir = Theme::themeDirectory();
    if (curDir != cachedDir) {
        cache.clear();
        cachedDir = curDir;
    }
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return *it;
    QIcon icon;
    const QString base = QStringLiteral("aqua/caption/") + name;
    const QString p1 = Theme::assetPath(base + QStringLiteral(".png"));
    const QString p2 = Theme::assetPath(base + QStringLiteral("@2x.png"));
    QImage one = p1.isEmpty() ? QImage() : QImage(p1);
    QImage two = p2.isEmpty() ? QImage() : QImage(p2);
    if (!one.isNull())
        icon.addPixmap(QPixmap::fromImage(one));
    if (!two.isNull()) {
        QPixmap pm = QPixmap::fromImage(two);
        pm.setDevicePixelRatio(2);
        icon.addPixmap(pm);
    }
    if (!icon.isNull())
        cache.insert(name, icon);
    return icon;
}

static void drawDoubleArrowFullscreen(QPainter &p, const QRectF &r, const QColor &col)
{
    const QPointF c = r.center();
    const qreal s = qMin(r.width(), r.height()) * 0.28;
    const qreal head = s * 0.92;
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    QPolygonF tr;
    tr << c + QPointF(s, -s) << c + QPointF(s - head, -s) << c + QPointF(s, -s + head);
    QPolygonF bl;
    bl << c + QPointF(-s, s) << c + QPointF(-s + head, s) << c + QPointF(-s, s - head);
    p.drawPolygon(tr);
    p.drawPolygon(bl);
    QPen pen(col, qMax(1.2, s * 0.30));
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.drawLine(c + QPointF(s * 0.56, -s * 0.56), c + QPointF(s * 0.14, -s * 0.14));
    p.drawLine(c + QPointF(-s * 0.56, s * 0.56), c + QPointF(-s * 0.14, s * 0.14));
}

static void drawVectorTrafficLight(QPainter &p, const QRectF &r, int which, bool active, bool hover, bool pressed,
                                   bool dirty, bool disabled)
{
    static const QColor fills[3] = {QColor(255, 95, 87), QColor(254, 188, 46), QColor(40, 200, 64)};
    static const QColor rims[3] = {QColor(224, 68, 62), QColor(222, 161, 35), QColor(29, 173, 43)};
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const int i = qBound(0, which, 2);
    QColor fill = fills[i], rim = rims[i];
    if (disabled || !active) {
        fill = Theme::dark() ? QColor(77, 77, 80) : QColor(221, 221, 221);
        rim = Theme::dark() ? QColor(66, 66, 69) : QColor(204, 204, 204);
    }
    if (pressed)
        fill = fill.darker(125);
    p.setPen(QPen(rim, 0.6));
    p.setBrush(fill);
    p.drawEllipse(r.adjusted(0.3, 0.3, -0.3, -0.3));
    if (hover && !disabled) {
        const QPointF ctr = r.center();
        const qreal k = r.width() / 12.0;
        p.setPen(QPen(QColor(0, 0, 0, 150), 1.1 * k, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(QColor(0, 0, 0, 150));
        if (i == 0) {
            p.drawLine(ctr + QPointF(-2.6, -2.6) * k, ctr + QPointF(2.6, 2.6) * k);
            p.drawLine(ctr + QPointF(-2.6, 2.6) * k, ctr + QPointF(2.6, -2.6) * k);
        } else if (i == 1) {
            p.drawLine(ctr + QPointF(-3.3, 0) * k, ctr + QPointF(3.3, 0) * k);
        } else {
            p.setPen(Qt::NoPen);
            QPolygonF a, b2;
            a << ctr + QPointF(-3.2, -3.2) * k << ctr + QPointF(1.2, -3.2) * k << ctr + QPointF(-3.2, 1.2) * k;
            b2 << ctr + QPointF(3.2, 3.2) * k << ctr + QPointF(-1.2, 3.2) * k << ctr + QPointF(3.2, -1.2) * k;
            p.drawPolygon(a);
            p.drawPolygon(b2);
        }
    } else if (dirty && i == 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 120));
        p.drawEllipse(r.center(), r.width() * 0.16, r.width() * 0.16);
    }
    p.restore();
}

void trafficLight(QPainter &p, const QRectF &r, int which, bool active, bool hover, bool pressed, bool dirty, bool disabled)
{
    if (Theme::mojave() || Theme::plain()) {
        drawVectorTrafficLight(p, r, which, active, hover, pressed, dirty, disabled);
        return;
    }
    static const char *const names[3] = {"close", "minimize", "maximize"};
    const char *state = disabled ? "disabled" : pressed ? "pressed" : hover ? "hover" : active ? "normal" : "inactive";
    QString name = QStringLiteral("%1-%2").arg(QLatin1String(names[qBound(0, which, 2)]), QLatin1String(state));
    if (Theme::dark())
        name.prepend(QStringLiteral("dark/"));
    const QIcon icon = captionIcon(name);
    if (icon.isNull()) {
        drawVectorTrafficLight(p, r, which, active, hover, pressed, dirty, disabled);
        return;
    }
    const qreal scale = r.width() / 12.0;
    const QRectF box(r.left() - 2 * scale, r.top() - 2 * scale, 16 * scale, 16 * scale);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.drawPixmap(box, icon.pixmap(QSize(16, 16) * scale, p.device() ? p.device()->devicePixelRatioF() : 1.0),
                 QRectF());
    if (dirty && which == 0 && !hover && !disabled) {
        p.setPen(Qt::NoPen);
        p.setBrush(active ? QColor(90, 0, 0, 200) : QColor(70, 70, 70, 190));
        p.drawEllipse(r.center(), r.width() * 0.16, r.width() * 0.16);
    }
    p.restore();
}

void fullscreenButton(QPainter &p, const QRectF &r, bool pressed)
{
    const QIcon icon = captionIcon(Theme::dark() ? QStringLiteral("dark/fullscreen") : QStringLiteral("fullscreen"));
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (pressed)
        p.setOpacity(0.6);
    if (!icon.isNull())
        icon.paint(&p, r.toRect());
    else
        drawDoubleArrowFullscreen(p, r, Theme::dark() ? QColor(200, 200, 200) : QColor(78, 78, 78));
    p.restore();
}

void toolbarPill(QPainter &p, const QRectF &r, bool active, bool pressed)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool d = Theme::dark();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, d ? 20 : 120));
    p.drawRoundedRect(r.translated(0, 0.8), r.height() / 2, r.height() / 2);
    p.setBrush(d ? QColor(20, 20, 20) : QColor(active ? 118 : 160, active ? 118 : 160, active ? 118 : 160));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const QRectF in = r.adjusted(0.9, 0.9, -0.9, -0.9);
    QLinearGradient lg(in.topLeft(), in.bottomLeft());
    if (pressed) {
        lg.setColorAt(0, d ? QColor(60, 60, 60) : QColor(170, 170, 170));
        lg.setColorAt(1, d ? QColor(80, 80, 80) : QColor(210, 210, 210));
    } else {
        lg.setColorAt(0, d ? QColor(120, 120, 120) : QColor(255, 255, 255));
        lg.setColorAt(0.5, d ? QColor(96, 96, 96) : QColor(238, 238, 238));
        lg.setColorAt(0.51, d ? QColor(84, 84, 84) : QColor(222, 222, 222));
        lg.setColorAt(1, d ? QColor(104, 104, 104) : QColor(250, 250, 250));
    }
    p.setBrush(lg);
    p.drawRoundedRect(in, in.height() / 2, in.height() / 2);
    p.restore();
}

void triangle(QPainter &p, const QPointF &c, qreal size, Qt::ArrowType dir, const QColor &color)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const qreal h = size * 0.5, w = size * 0.5;
    QPolygonF poly;
    switch (dir) {
    case Qt::UpArrow:
        poly << QPointF(c.x() - w, c.y() + h * 0.6) << QPointF(c.x() + w, c.y() + h * 0.6) << QPointF(c.x(), c.y() - h * 0.7);
        break;
    case Qt::DownArrow:
        poly << QPointF(c.x() - w, c.y() - h * 0.6) << QPointF(c.x() + w, c.y() - h * 0.6) << QPointF(c.x(), c.y() + h * 0.7);
        break;
    case Qt::LeftArrow:
        poly << QPointF(c.x() + h * 0.6, c.y() - w) << QPointF(c.x() + h * 0.6, c.y() + w) << QPointF(c.x() - h * 0.7, c.y());
        break;
    default:
        poly << QPointF(c.x() - h * 0.6, c.y() - w) << QPointF(c.x() - h * 0.6, c.y() + w) << QPointF(c.x() + h * 0.7, c.y());
        break;
    }
    p.drawPolygon(poly);
    p.restore();
}

void popupArrows(QPainter &p, const QRectF &r, const QColor &color)
{
    const QPointF c = r.center();
    if (Theme::mojave()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(color, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(QPolygonF() << c + QPointF(-3, -1.8) << c + QPointF(0, -4.6) << c + QPointF(3, -1.8));
        p.drawPolyline(QPolygonF() << c + QPointF(-3, 1.8) << c + QPointF(0, 4.6) << c + QPointF(3, 1.8));
        p.restore();
        return;
    }
    triangle(p, QPointF(c.x(), c.y() - 3.2), 7, Qt::UpArrow, color);
    triangle(p, QPointF(c.x(), c.y() + 3.2), 7, Qt::DownArrow, color);
}

void embossText(QPainter &p, const QRectF &r, int flags, const QString &text, const QColor &color, const QColor &shadow)
{
    p.save();
    if (shadow.alpha() > 0) {
        p.setPen(shadow);
        const bool darkShadow = shadow.lightness() < 128;
        p.drawText(r.translated(0, darkShadow ? -1 : 1), flags, text);
    }
    p.setPen(color);
    p.drawText(r, flags, text);
    p.restore();
}

static const int kShadowBlur = 14;
static const int kShadowOffsetY = 16;
static const int kShadowCore = 160;

bool ownShadow()
{
    const QSettings s(QStringLiteral("Mavernix"), QStringLiteral("Apps"));
    if (s.contains(QStringLiteral("Window/Shadow")))
        return s.value(QStringLiteral("Window/Shadow")).toBool();
    static const bool framedByCompositor = [] {
        if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") || qEnvironmentVariableIsSet("SWAYSOCK") ||
            qEnvironmentVariableIsSet("NIRI_SOCKET"))
            return true;
        const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
        for (const char *wm : {"hyprland", "sway", "niri", "river"})
            if (desktop.contains(QLatin1String(wm)))
                return true;
        return false;
    }();
    return !framedByCompositor;
}

QMargins shadowMargins()
{
    return QMargins(44, 28, 44, 60);
}

static void blurAlpha(QImage &img, int radius)
{
    const int w = img.width(), h = img.height();
    QVector<int> a(w * h), t(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            a[y * w + x] = qAlpha(img.pixel(x, y));
    const int div = 2 * radius + 1;
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            int sum = 0;
            for (int x = -radius; x <= radius; ++x)
                sum += (x >= 0 && x < w) ? a[y * w + x] : 0;
            for (int x = 0; x < w; ++x) {
                t[y * w + x] = sum / div;
                const int out = x - radius, in = x + radius + 1;
                sum += (in < w ? a[y * w + in] : 0) - (out >= 0 ? a[y * w + out] : 0);
            }
        }
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int y = -radius; y <= radius; ++y)
                sum += (y >= 0 && y < h) ? t[y * w + x] : 0;
            for (int y = 0; y < h; ++y) {
                a[y * w + x] = sum / div;
                const int out = y - radius, in = y + radius + 1;
                sum += (in < h ? t[in * w + x] : 0) - (out >= 0 ? t[out * w + x] : 0);
            }
        }
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            img.setPixel(x, y, qRgba(0, 0, 0, a[y * w + x]));
}

QImage makeShadow(int alpha)
{
    const QMargins m = shadowMargins();
    QImage img(m.left() + m.right() + kShadowCore, m.top() + m.bottom() + kShadowCore, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, alpha));
        p.drawRoundedRect(QRectF(m.left(), m.top() + kShadowOffsetY, kShadowCore, kShadowCore), 5, 5);
    }
    blurAlpha(img, kShadowBlur);
    return img;
}

void drawNinePatch(QPainter &p, const QRect &target, const QImage &src, const QMargins &b)
{
    const int sw = src.width(), sh = src.height();
    const int tw = target.width(), th = target.height();
    int l = b.left(), r = b.right(), t = b.top(), bo = b.bottom();
    if (l + r > tw && l + r > 0) {
        l = int(qint64(tw) * l / (l + r));
        r = tw - l;
    }
    if (t + bo > th && t + bo > 0) {
        t = int(qint64(th) * t / (t + bo));
        bo = th - t;
    }
    const int xs[4] = {0, l, sw - r, sw};
    const int ys[4] = {0, t, sh - bo, sh};
    const int xt[4] = {target.x(), target.x() + l, target.x() + tw - r, target.x() + tw};
    const int yt[4] = {target.y(), target.y() + t, target.y() + th - bo, target.y() + th};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            if (i == 1 && j == 1)
                continue;
            p.drawImage(QRect(xt[i], yt[j], xt[i + 1] - xt[i], yt[j + 1] - yt[j]), src,
                        QRect(xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j]));
        }
}
}
