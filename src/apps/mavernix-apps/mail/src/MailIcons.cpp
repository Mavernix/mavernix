#include "Notes.h"

#include "AquaTheme.h"

#include <QPainter>
#include <QPainterPath>
#include <QImage>
#include <QPixmap>

using namespace Aqua;

static QIcon paint(int size, const std::function<void(QPainter &)> &draw)
{
    QPixmap pm(size * 2, size * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    draw(p);
    p.end();
    pm.setDevicePixelRatio(2);
    return QIcon(pm);
}

static void replyArrow(QPainter &p, qreal dx, qreal dy, qreal s, bool flip, bool twice)
{
    p.save();
    p.translate(dx, dy);
    p.scale(s, s);
    if (flip) {
        p.translate(32, 0);
        p.scale(-1, 1);
    }
    auto arrow = [](qreal x) {
        QPainterPath a;
        a.moveTo(x + 3, 14);
        a.lineTo(x + 12, 6);
        a.lineTo(x + 12, 10.5);
        a.lineTo(28, 10.5);
        a.lineTo(28, 17.5);
        a.lineTo(x + 12, 17.5);
        a.lineTo(x + 12, 22);
        a.closeSubpath();
        return a;
    };
    QPainterPath path = arrow(twice ? 6 : 0);
    if (twice) {
        QPainterPath head;
        head.moveTo(1, 14);
        head.lineTo(10, 6);
        head.lineTo(10, 22);
        head.closeSubpath();
        path = path.united(head);
    }
    const bool dark = Theme::dark();
    QLinearGradient g(0, 6, 0, 22);
    g.setColorAt(0, dark ? QColor(235, 235, 235) : QColor(250, 250, 250));
    g.setColorAt(1, dark ? QColor(170, 170, 170) : QColor(150, 152, 156));
    p.setPen(QPen(dark ? QColor(30, 30, 30) : QColor(85, 88, 94), 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(g);
    p.drawPath(path);
    p.restore();
}

static void smallArrow(QPainter &p, bool flip)
{
    p.save();
    if (flip) {
        p.translate(16, 0);
        p.scale(-1, 1);
    }
    QPainterPath a;
    a.moveTo(2, 8);
    a.lineTo(7, 3.5);
    a.lineTo(7, 6.2);
    a.lineTo(14, 6.2);
    a.lineTo(14, 9.8);
    a.lineTo(7, 9.8);
    a.lineTo(7, 12.5);
    a.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(Theme::c().secondaryText);
    p.drawPath(a);
    p.restore();
}

static void envelope(QPainter &p, const QRectF &r, qreal pen)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, Qt::white);
    g.setColorAt(1, QColor(222, 226, 232));
    p.setPen(QPen(QColor(120, 125, 135), pen));
    p.setBrush(g);
    p.drawRect(r);
    QPainterPath flap;
    flap.moveTo(r.topLeft());
    flap.lineTo(r.center().x(), r.top() + r.height() * 0.58);
    flap.lineTo(r.topRight());
    p.setBrush(Qt::NoBrush);
    p.drawPath(flap);
}

static void page(QPainter &p, const QRectF &r, qreal pen)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, Qt::white);
    g.setColorAt(1, QColor(228, 230, 236));
    p.setPen(QPen(QColor(130, 135, 145), pen));
    p.setBrush(g);
    p.drawRect(r);
    p.setPen(QPen(QColor(175, 185, 205), pen));
    const qreal step = r.height() / 6;
    for (qreal y = r.top() + step * 1.4; y < r.bottom() - step * 0.6; y += step)
        p.drawLine(QPointF(r.left() + r.width() * 0.15, y), QPointF(r.right() - r.width() * 0.15, y));
}

static void pencil(QPainter &p, const QPointF &tip, qreal len, qreal w, qreal angle)
{
    p.save();
    p.translate(tip);
    p.rotate(angle);
    QLinearGradient g(0, -w / 2, 0, w / 2);
    g.setColorAt(0, QColor(255, 214, 70));
    g.setColorAt(1, QColor(222, 150, 20));
    p.setPen(QPen(QColor(140, 95, 10), w * 0.14));
    p.setBrush(g);
    p.drawRect(QRectF(w * 1.6, -w / 2, len - w * 2.4, w));
    p.setBrush(QColor(238, 150, 160));
    p.drawRect(QRectF(len - w * 0.8, -w / 2, w * 0.8, w));
    QPainterPath cone;
    cone.moveTo(0, 0);
    cone.lineTo(w * 1.6, -w / 2);
    cone.lineTo(w * 1.6, w / 2);
    cone.closeSubpath();
    p.setBrush(QColor(236, 206, 160));
    p.drawPath(cone);
    QPainterPath lead;
    lead.moveTo(0, 0);
    lead.lineTo(w * 0.55, -w * 0.18);
    lead.lineTo(w * 0.55, w * 0.18);
    lead.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(40, 40, 40));
    p.drawPath(lead);
    p.restore();
}

static void bag(QPainter &p, const QRectF &r, qreal pen)
{
    QPainterPath b;
    b.moveTo(r.left() + r.width() * 0.12, r.top() + r.height() * 0.22);
    b.lineTo(r.right() - r.width() * 0.12, r.top() + r.height() * 0.22);
    b.lineTo(r.right(), r.bottom());
    b.lineTo(r.left(), r.bottom());
    b.closeSubpath();
    QLinearGradient g(r.topLeft(), r.topRight());
    g.setColorAt(0, QColor(150, 105, 60));
    g.setColorAt(0.45, QColor(205, 160, 105));
    g.setColorAt(1, QColor(140, 95, 50));
    p.setPen(QPen(QColor(95, 60, 25), pen));
    p.setBrush(g);
    p.drawPath(b);
    QPainterPath top;
    top.moveTo(r.left() + r.width() * 0.12, r.top() + r.height() * 0.22);
    top.lineTo(r.left() + r.width() * 0.3, r.top());
    top.lineTo(r.left() + r.width() * 0.5, r.top() + r.height() * 0.12);
    top.lineTo(r.left() + r.width() * 0.7, r.top() + r.height() * 0.02);
    top.lineTo(r.right() - r.width() * 0.12, r.top() + r.height() * 0.22);
    top.closeSubpath();
    p.setBrush(QColor(175, 130, 80));
    p.drawPath(top);
}

static void tray(QPainter &p, const QRectF &r, qreal pen)
{
    QPainterPath t;
    t.moveTo(r.left(), r.top() + r.height() * 0.45);
    t.lineTo(r.left() + r.width() * 0.3, r.top() + r.height() * 0.45);
    t.lineTo(r.left() + r.width() * 0.36, r.top() + r.height() * 0.62);
    t.lineTo(r.right() - r.width() * 0.36, r.top() + r.height() * 0.62);
    t.lineTo(r.right() - r.width() * 0.3, r.top() + r.height() * 0.45);
    t.lineTo(r.right(), r.top() + r.height() * 0.45);
    t.lineTo(r.right(), r.bottom());
    t.lineTo(r.left(), r.bottom());
    t.closeSubpath();
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(140, 185, 235));
    g.setColorAt(1, QColor(55, 110, 190));
    p.setPen(QPen(QColor(40, 85, 155), pen));
    p.setBrush(g);
    p.drawPath(t);
    QPainterPath back;
    back.moveTo(r.left() + r.width() * 0.1, r.top() + r.height() * 0.45);
    back.lineTo(r.left() + r.width() * 0.18, r.top() + r.height() * 0.1);
    back.lineTo(r.right() - r.width() * 0.18, r.top() + r.height() * 0.1);
    back.lineTo(r.right() - r.width() * 0.1, r.top() + r.height() * 0.45);
    p.setPen(QPen(QColor(90, 100, 115), pen));
    p.setBrush(Qt::NoBrush);
    p.drawPath(back);
}

static void plane(QPainter &p, qreal s)
{
    p.save();
    p.scale(s, s);
    QPainterPath top;
    top.moveTo(3, 15);
    top.lineTo(29, 5);
    top.lineTo(13, 18);
    top.closeSubpath();
    QPainterPath wing;
    wing.moveTo(13, 18);
    wing.lineTo(29, 5);
    wing.lineTo(22, 27);
    wing.closeSubpath();
    p.setPen(QPen(QColor(100, 110, 125), 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QLinearGradient g(3, 5, 29, 27);
    g.setColorAt(0, Qt::white);
    g.setColorAt(1, QColor(205, 214, 228));
    p.setBrush(g);
    p.drawPath(top);
    p.setBrush(QColor(232, 237, 245));
    p.drawPath(wing);
    p.restore();
}

static void can(QPainter &p, qreal s)
{
    p.save();
    p.scale(s, s);
    QPainterPath c;
    c.moveTo(7, 9);
    c.lineTo(25, 9);
    c.lineTo(23, 29);
    c.lineTo(9, 29);
    c.closeSubpath();
    QLinearGradient g(7, 0, 25, 0);
    g.setColorAt(0, QColor(140, 145, 150));
    g.setColorAt(0.4, QColor(235, 238, 240));
    g.setColorAt(1, QColor(120, 125, 130));
    p.setPen(QPen(QColor(80, 85, 90), 1.2));
    p.setBrush(g);
    p.drawPath(c);
    p.setBrush(QColor(200, 203, 207));
    p.drawEllipse(QRectF(6, 6.5, 20, 5));
    p.restore();
}

static QImage engraved(QImage art, bool box, int scale, bool selected);

static QIcon mailArt(const QString &name)
{
    static const QStringList boxes = {QStringLiteral("box-inbox"), QStringLiteral("box-drafts"), QStringLiteral("box-sent"),
                                      QStringLiteral("box-trash"), QStringLiteral("box-junk"), QStringLiteral("box-archive"),
                                      QStringLiteral("box-outbox"), QStringLiteral("box-flags")};
    QString file = name == QLatin1String("box-all") ? QStringLiteral("box-archive") : name;
    if (file == QLatin1String("flag") && !Theme::mountainLion())
        file = QStringLiteral("flag-mavericks");
    const bool box = boxes.contains(file);
    if (Theme::mojave() && (box || file == QLatin1String("folder"))) {
        const QString mp = Theme::assetPath(QStringLiteral("mail/moj-%1@2x.png").arg(file));
        QImage art = mp.isEmpty() ? QImage() : QImage(mp);
        if (!art.isNull()) {
            art = art.convertToFormat(QImage::Format_ARGB32);
            const QColor ink = Theme::dark() ? QColor(190, 190, 192) : QColor(100, 100, 100);
            const QColor fill = Theme::dark() ? QColor(175, 175, 177) : QColor(252, 252, 252);
            for (int y = 0; y < art.height(); ++y) {
                QRgb *row = reinterpret_cast<QRgb *>(art.scanLine(y));
                for (int x = 0; x < art.width(); ++x) {
                    const int a = qAlpha(row[x]);
                    if (a >= 160)
                        row[x] = qRgba(ink.red(), ink.green(), ink.blue(), a);
                    else if (a > 0)
                        row[x] = qRgba(fill.red(), fill.green(), fill.blue(), qMin(255, a * 3));
                }
            }
            QRect bb;
            for (int y = 0; y < art.height(); ++y)
                for (int x = 0; x < art.width(); ++x)
                    if (qAlpha(art.pixel(x, y)) > 40)
                        bb |= QRect(x, y, 1, 1);
            const int side = qMax(bb.width(), bb.height());
            art = art.copy(QRect(bb.center().x() - side / 2, bb.center().y() - side / 2, side, side))
                      .scaled(36, 36, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            art.setDevicePixelRatio(2);
            return QIcon(QPixmap::fromImage(art));
        }
    }
    if (!box && file != QLatin1String("unread") && !file.startsWith(QLatin1String("flag")))
        return QIcon();
    QIcon icon;
    for (const QString &suffix : {QString(), QStringLiteral("@2x")}) {
        const QString mp = Theme::assetPath(QStringLiteral("mail/%1%2.png").arg(file, suffix));
        QImage art = mp.isEmpty() ? QImage() : QImage(mp);
        if (art.isNull())
            continue;
        const int scale = suffix.isEmpty() ? 1 : 2;
        icon.addPixmap(QPixmap::fromImage(engraved(art, box, scale, false)));
        if (box)
            icon.addPixmap(QPixmap::fromImage(engraved(art, box, scale, true)), QIcon::Selected);
    }
    return icon;
}

static QImage engraved(QImage art, bool box, int scale, bool selected)
{
    art.setDevicePixelRatio(1);
    art = art.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (box) {
        const bool dark = Theme::dark();
        QImage glyph = art;
        {
            QPainter q(&glyph);
            q.setCompositionMode(QPainter::CompositionMode_SourceIn);
            QLinearGradient g(0, 0, 0, glyph.height());
            g.setColorAt(0, selected ? QColor(255, 255, 255) : dark ? QColor(200, 204, 210) : QColor(132, 146, 165));
            g.setColorAt(1, selected ? QColor(255, 255, 255) : dark ? QColor(160, 164, 170) : QColor(88, 101, 120));
            q.fillRect(glyph.rect(), g);
        }
        QImage shadow = art;
        {
            QPainter q(&shadow);
            q.setCompositionMode(QPainter::CompositionMode_SourceIn);
            q.fillRect(shadow.rect(), dark || selected ? QColor(0, 0, 0, 90) : QColor(255, 255, 255, 170));
        }
        QImage out(art.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QPainter q(&out);
        q.drawImage(QPoint(0, scale), shadow);
        q.drawImage(QPoint(0, 0), glyph);
        q.end();
        art = out;
    }
    return art;
}

QIcon NotesUi::mailIcon(const QString &name)
{
    if (!Theme::mojave() || name.startsWith(QLatin1String("box-")) || name == QLatin1String("folder")) {
        const QIcon real = mailArt(name);
        if (!real.isNull())
            return real;
    }
    if (name == QLatin1String("getmail")) {
        return paint(32, [](QPainter &p) {
            envelope(p, QRectF(4.5, 11.5, 23, 15), 0.9);
            QPainterPath a;
            a.moveTo(13, 2);
            a.lineTo(19, 2);
            a.lineTo(19, 9);
            a.lineTo(23, 9);
            a.lineTo(16, 16);
            a.lineTo(9, 9);
            a.lineTo(13, 9);
            a.closeSubpath();
            p.setPen(QPen(QColor(25, 80, 30), 0.8));
            QLinearGradient g(0, 2, 0, 16);
            g.setColorAt(0, QColor(130, 210, 110));
            g.setColorAt(1, QColor(45, 140, 50));
            p.setBrush(g);
            p.drawPath(a);
        });
    }
    if (name == QLatin1String("junk"))
        return paint(32, [](QPainter &p) { bag(p, QRectF(6, 4, 20, 25), 0.9); });
    if (name == QLatin1String("reply"))
        return paint(32, [](QPainter &p) { replyArrow(p, 0, 2, 1, false, false); });
    if (name == QLatin1String("replyall"))
        return paint(32, [](QPainter &p) { replyArrow(p, 0, 2, 1, false, true); });
    if (name == QLatin1String("forward"))
        return paint(32, [](QPainter &p) { replyArrow(p, 0, 2, 1, true, false); });
    if (name == QLatin1String("erase")) {
        return paint(32, [](QPainter &p) {
            const QRectF d(5, 5, 22, 22);
            QRadialGradient g(QPointF(14, 11), 14);
            g.setColorAt(0, QColor(255, 120, 110));
            g.setColorAt(1, QColor(200, 25, 20));
            p.setPen(QPen(QColor(140, 15, 10), 1));
            p.setBrush(g);
            QPainterPath ring;
            ring.addEllipse(d);
            ring.addEllipse(d.adjusted(4, 4, -4, -4));
            QPainterPath bar;
            bar.moveTo(8.5, 11.3);
            bar.lineTo(11.3, 8.5);
            bar.lineTo(23.5, 20.7);
            bar.lineTo(20.7, 23.5);
            bar.closeSubpath();
            ring.setFillRule(Qt::OddEvenFill);
            p.drawPath(ring.united(bar));
        });
    }
    if (name == QLatin1String("newmessage") || name == QLatin1String("draft"))
        return paint(32, [](QPainter &p) {
            page(p, QRectF(5.5, 3.5, 18, 24), 0.9);
            pencil(p, QPointF(14, 22), 18, 4.2, -50);
        });
    if (name == QLatin1String("account"))
        return paint(32, [](QPainter &p) {
            QRadialGradient g(QPointF(13, 11), 16);
            g.setColorAt(0, QColor(130, 175, 235));
            g.setColorAt(1, QColor(40, 95, 180));
            p.setPen(QPen(QColor(30, 70, 140), 0.9));
            p.setBrush(g);
            p.drawEllipse(QRectF(3, 3, 26, 26));
            QFont f = Theme::font(18, true);
            p.setFont(f);
            p.setPen(Qt::white);
            p.drawText(QRectF(3, 2, 26, 26), Qt::AlignCenter, QStringLiteral("@"));
        });
    if (Theme::mojave() && (name.startsWith(QLatin1String("box-")) || name == QLatin1String("folder")))
        return paint(16, [name](QPainter &p) {
            const QColor c = Theme::dark() ? QColor(178, 178, 178) : QColor(112, 112, 112);
            p.setRenderHint(QPainter::Antialiasing);
            QPen pen(c, 1.1);
            pen.setJoinStyle(Qt::RoundJoin);
            pen.setCapStyle(Qt::RoundCap);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            if (name == QLatin1String("box-inbox")) {
                QPainterPath t;
                t.moveTo(1.5, 9);
                t.lineTo(4, 3.5);
                t.lineTo(12, 3.5);
                t.lineTo(14.5, 9);
                t.lineTo(14.5, 13.5);
                t.lineTo(1.5, 13.5);
                t.closeSubpath();
                p.setBrush(c);
                p.drawPath(t);
                p.setPen(Qt::NoPen);
                p.setBrush(Theme::dark() ? QColor(40, 40, 40) : QColor(236, 236, 236));
                QPainterPath dip;
                dip.moveTo(3, 9);
                dip.lineTo(5.5, 9);
                dip.quadTo(6, 11, 8, 11);
                dip.quadTo(10, 11, 10.5, 9);
                dip.lineTo(13, 9);
                dip.lineTo(11.2, 5);
                dip.lineTo(4.8, 5);
                dip.closeSubpath();
                p.drawPath(dip);
            } else if (name == QLatin1String("box-drafts")) {
                QPainterPath d;
                d.moveTo(3.5, 1.5);
                d.lineTo(9.5, 1.5);
                d.lineTo(12.5, 4.5);
                d.lineTo(12.5, 14.5);
                d.lineTo(3.5, 14.5);
                d.closeSubpath();
                p.setBrush(c);
                p.drawPath(d);
            } else if (name == QLatin1String("box-sent")) {
                QPainterPath pl;
                pl.moveTo(1.5, 8);
                pl.lineTo(14.5, 2);
                pl.lineTo(10, 14);
                pl.lineTo(7.5, 9);
                pl.closeSubpath();
                p.setBrush(c);
                p.drawPath(pl);
            } else if (name == QLatin1String("box-trash")) {
                p.setBrush(c);
                p.drawRect(QRectF(2.5, 3, 11, 1.2));
                p.drawRect(QRectF(6, 1.5, 4, 1.5));
                QPainterPath can;
                can.moveTo(3.5, 5);
                can.lineTo(12.5, 5);
                can.lineTo(11.7, 14.5);
                can.lineTo(4.3, 14.5);
                can.closeSubpath();
                p.drawPath(can);
            } else if (name == QLatin1String("box-junk")) {
                p.drawRect(QRectF(2, 3, 12, 3));
                p.drawRect(QRectF(3, 6, 10, 8));
                p.drawLine(QPointF(6, 8.2), QPointF(10, 12.2));
                p.drawLine(QPointF(6, 12.2), QPointF(10, 8.2));
            } else if (name == QLatin1String("box-account")) {
                p.drawRect(QRectF(1.5, 3.5, 13, 9));
                p.drawPolyline(QPolygonF{QPointF(1.5, 3.5), QPointF(8, 8.5), QPointF(14.5, 3.5)});
            } else if (name == QLatin1String("folder")) {
                QPainterPath f;
                f.moveTo(1.5, 13.5);
                f.lineTo(1.5, 3);
                f.lineTo(6, 3);
                f.lineTo(7.5, 4.8);
                f.lineTo(14.5, 4.8);
                f.lineTo(14.5, 13.5);
                f.closeSubpath();
                p.setBrush(c);
                p.drawPath(f);
            } else {
                p.drawRect(QRectF(1.5, 3, 13, 3));
                p.drawRect(QRectF(2.5, 6, 11, 8));
                p.drawLine(QPointF(6.5, 8.5), QPointF(9.5, 8.5));
            }
        });
    if (name == QLatin1String("box-inbox"))
        return paint(16, [](QPainter &p) { tray(p, QRectF(1.5, 3, 13, 10.5), 0.7); });
    if (name == QLatin1String("box-drafts"))
        return paint(16, [](QPainter &p) {
            page(p, QRectF(2.5, 1.5, 10, 13), 0.6);
            pencil(p, QPointF(7, 11), 10, 2.4, -50);
        });
    if (name == QLatin1String("box-sent"))
        return paint(16, [](QPainter &p) { plane(p, 0.5); });
    if (name == QLatin1String("box-trash"))
        return paint(16, [](QPainter &p) { can(p, 0.5); });
    if (name == QLatin1String("box-junk"))
        return paint(16, [](QPainter &p) { bag(p, QRectF(3, 1.5, 10, 13), 0.6); });
    if (name == QLatin1String("box-archive") || name == QLatin1String("box-all"))
        return paint(16, [](QPainter &p) {
            QLinearGradient g(0, 4, 0, 14);
            g.setColorAt(0, QColor(220, 190, 140));
            g.setColorAt(1, QColor(170, 130, 80));
            p.setPen(QPen(QColor(110, 80, 40), 0.7));
            p.setBrush(g);
            p.drawRect(QRectF(2.5, 6, 11, 8));
            p.drawRect(QRectF(1.5, 3, 13, 3));
            p.drawLine(QPointF(6.5, 8.5), QPointF(9.5, 8.5));
        });
    if (name == QLatin1String("box-account"))
        return paint(16, [](QPainter &p) { envelope(p, QRectF(1.5, 3.5, 13, 9), 0.7); });
    if (name == QLatin1String("unread"))
        return paint(16, [](QPainter &p) {
            QRadialGradient g(QPointF(7, 6.5), 5);
            g.setColorAt(0, QColor(150, 195, 250));
            g.setColorAt(1, QColor(40, 110, 215));
            p.setPen(QPen(QColor(30, 85, 175), 0.6));
            p.setBrush(g);
            p.drawEllipse(QRectF(4, 4, 8, 8));
        });
    if (name == QLatin1String("flag"))
        return paint(16, [](QPainter &p) {
            p.setPen(QPen(QColor(90, 90, 90), 1));
            p.drawLine(QPointF(4.5, 2), QPointF(4.5, 14));
            QPainterPath f;
            f.moveTo(5, 2.5);
            f.cubicTo(8, 1, 10, 4.5, 13, 3);
            f.lineTo(13, 9);
            f.cubicTo(10, 10.5, 8, 7, 5, 8.5);
            f.closeSubpath();
            p.setPen(QPen(QColor(170, 40, 20), 0.6));
            p.setBrush(QColor(235, 80, 40));
            p.drawPath(f);
        });
    if (name == QLatin1String("replied"))
        return paint(16, [](QPainter &p) { smallArrow(p, false); });
    if (name == QLatin1String("forwarded"))
        return paint(16, [](QPainter &p) { smallArrow(p, true); });
    return QIcon();
}
