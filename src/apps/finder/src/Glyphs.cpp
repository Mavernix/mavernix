#include "Glyphs.h"

#include <QPixmap>
#include <QImage>
#include <QIcon>
#include <QHash>
#include <cmath>

#include "Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPolygonF>
#include <QTransform>

namespace Glyph {
static QColor withAlpha(QColor c, qreal f)
{
    c.setAlphaF(c.alphaF() * f);
    return c;
}

void paint(QPainter &p, Id id, const QRectF &box, const QColor &c)
{
    if (id == None)
        return;
    p.save();
    p.translate(qRound(box.center().x() - 8.0), qRound(box.center().y() - 8.0));
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor soft = withAlpha(c, 0.42);
    auto px = [&](int x, int y, int w, int h) { p.fillRect(QRect(x, y, w, h), c); };
    auto pen = [&](qreal w, Qt::PenCapStyle cap = Qt::FlatCap) {
        QPen pn(c, w);
        pn.setCapStyle(cap);
        pn.setJoinStyle(Qt::MiterJoin);
        return pn;
    };
    auto fillPoly = [&](std::initializer_list<QPointF> pts, const QColor &col) {
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawPolygon(QPolygonF(QVector<QPointF>(pts)));
    };
    auto outline = [&](const QPainterPath &path, bool softFill) {
        p.setBrush(softFill ? QBrush(soft) : QBrush(Qt::NoBrush));
        p.setPen(pen(1.0));
        p.drawPath(path);
    };

    if (Theme::mojave() || Theme::plain()) {
        QPen thin(c, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        const bool solid = Theme::dark();
        auto cell = [&](qreal x, qreal y, qreal w, qreal h) {
            if (solid) {
                p.setPen(Qt::NoPen);
                p.setBrush(c);
                p.drawRoundedRect(QRectF(x, y, w, h), 0.9, 0.9);
            } else {
                p.setPen(QPen(c, 1.0));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(QRectF(x + 0.5, y + 0.5, w - 1, h - 1), 0.7, 0.7);
            }
        };
        bool done = true;
        switch (id) {
        case Back:
            p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({QPointF(10.5, 2.5), QPointF(5, 8), QPointF(10.5, 13.5)}));
            break;
        case Forward:
            p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({QPointF(5.5, 2.5), QPointF(11, 8), QPointF(5.5, 13.5)}));
            break;
        case ViewIcons:
            for (qreal y : {3.6, 8.4})
                for (qreal x : {1.0, 6.3, 11.6})
                    cell(x, y, 4.4, 4.0);
            break;
        case ViewList:
            for (int y : {3, 6, 9, 12})
                px(1, y, 14, 1);
            break;
        case ViewCoverFlow:
            if (solid) {
                p.setPen(QPen(c, 1.0));
                p.setBrush(withAlpha(c, 0.78));
                p.drawRoundedRect(QRectF(1.3, 2.7, 14.2, 6.6), 0.7, 0.7);
            } else {
                cell(0.8, 2.2, 15.2, 7.6);
            }
            for (qreal x : {0.8, 3.9, 7.0, 10.1, 13.2})
                p.fillRect(QRectF(x, 11.2, 2.2, 2.0), c);
            break;
        case Arrange:
            px(1, 1, 15, 1);
            px(1, 8, 15, 1);
            for (qreal y : {3.0, 9.9})
                for (qreal x : {1.0, 6.3, 11.6})
                    cell(x, y, 4.4, 4.4);
            break;
        case Dropdown:
            p.setPen(thin);
            p.drawPolyline(QPolygonF({QPointF(4.5, 6.5), QPointF(8, 10), QPointF(11.5, 6.5)}));
            break;
        case Share:
            p.setPen(QPen(c, 1.1, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF({QPointF(5.5, 6.5), QPointF(3, 6.5), QPointF(3, 15), QPointF(13, 15), QPointF(13, 6.5), QPointF(10.5, 6.5)}));
            p.drawLine(QPointF(8, 1.2), QPointF(8, 10.5));
            p.setPen(thin);
            p.drawPolyline(QPolygonF({QPointF(5.4, 3.6), QPointF(8, 1), QPointF(10.6, 3.6)}));
            break;
        case Tags: {
            QPainterPath tag;
            tag.moveTo(0.8, 8);
            tag.lineTo(4.3, 4.5);
            tag.lineTo(14, 4.5);
            tag.quadTo(15.5, 4.5, 15.5, 6);
            tag.lineTo(15.5, 10);
            tag.quadTo(15.5, 11.5, 14, 11.5);
            tag.lineTo(4.3, 11.5);
            tag.closeSubpath();
            if (solid) {
                QPainterPath hole;
                hole.addEllipse(QPointF(4.8, 8), 1.1, 1.1);
                p.setPen(Qt::NoPen);
                p.setBrush(c);
                p.drawPath(tag.subtracted(hole));
                break;
            }
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(c, 1.0, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
            p.drawPath(tag);
            p.drawEllipse(QPointF(4.6, 8), 1, 1);
            break;
        }
        case Search:
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(c, 1.1));
            p.drawEllipse(QPointF(6.5, 6.5), 4.3, 4.3);
            p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(9.7, 9.7), QPointF(13.3, 13.3));
            break;
        default:
            done = false;
        }
        if (done) {
            p.restore();
            return;
        }
    }

    switch (id) {
    case Back:
        fillPoly({{3.5, 8}, {11, 3}, {11, 13}}, c);
        break;
    case Forward:
        fillPoly({{12.5, 8}, {5, 3}, {5, 13}}, c);
        break;
    case ViewIcons:
        for (QPoint o : {QPoint(3, 3), QPoint(9, 3), QPoint(3, 9), QPoint(9, 9)}) {
            px(o.x(), o.y(), 4, 1);
            px(o.x(), o.y() + 3, 4, 1);
            px(o.x(), o.y() + 1, 1, 2);
            px(o.x() + 3, o.y() + 1, 1, 2);
        }
        break;
    case ViewList:
        for (int y : {3, 6, 9, 12})
            px(2, y, 11, 1);
        break;
    case ViewColumns:
        px(1, 3, 14, 2);
        px(1, 12, 14, 1);
        px(1, 3, 1, 10);
        px(14, 3, 1, 10);
        px(5, 3, 1, 10);
        px(10, 3, 1, 10);
        break;
    case ViewCoverFlow:
        px(1, 3, 1, 10);
        px(3, 4, 1, 8);
        px(5, 4, 7, 4);
        p.fillRect(QRect(6, 8, 5, 3), withAlpha(c, 0.45));
        px(5, 8, 1, 4);
        px(11, 8, 1, 4);
        px(5, 11, 7, 1);
        px(13, 4, 1, 8);
        px(15, 3, 1, 10);
        break;
    case Arrange:
        px(2, 3, 11, 1);
        px(2, 9, 11, 1);
        for (int y : {5, 11})
            for (int x : {2, 6, 10}) {
                px(x, y, 3, 1);
                px(x, y + 2, 3, 1);
                px(x, y + 1, 1, 1);
                px(x + 2, y + 1, 1, 1);
            }
        break;
    case Share: {
        px(2, 6, 1, 8);
        px(2, 13, 11, 1);
        px(12, 9, 1, 5);
        px(2, 6, 3, 1);
        QPainterPath a;
        a.moveTo(5.5, 11.5);
        a.cubicTo(5.5, 7.5, 7.5, 5.5, 11, 5.5);
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.7));
        p.drawPath(a);
        fillPoly({{10, 2.2}, {14.8, 5.5}, {10, 8.8}}, c);
        break;
    }
    case Tags: {
        QPainterPath pill;
        pill.addRoundedRect(QRectF(-1.5, 3.5, 19, 9), 4.5, 4.5);
        QPainterPath hole;
        hole.addEllipse(QPointF(2.6, 8), 1.6, 1.6);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(c, 0.45));
        p.drawPath(pill.subtracted(hole));
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.0));
        p.drawPath(pill);
        p.drawPath(hole);
        break;
    }
    case QuickLook: {
        QPainterPath eye;
        eye.moveTo(0.8, 8);
        eye.quadTo(8, 0.8, 15.2, 8);
        eye.quadTo(8, 15.2, 0.8, 8);
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.1));
        p.drawPath(eye);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(8, 8), 2.7, 2.7);
        break;
    }
    case Action: {
        QPainterPath gear;
        gear.setFillRule(Qt::WindingFill);
        gear.addEllipse(QPointF(8, 8), 4.7, 4.7);
        for (int i = 0; i < 8; ++i) {
            QTransform t;
            t.translate(8, 8);
            t.rotate(i * 45.0);
            gear.addPolygon(t.map(QPolygonF(QRectF(-1.35, -7.2, 2.7, 3.4))));
        }
        QPainterPath hole;
        hole.addEllipse(QPointF(8, 8), 1.9, 1.9);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(gear.simplified().subtracted(hole));
        break;
    }
    case Search:
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.5));
        p.drawEllipse(QPointF(6.5, 6.5), 4.1, 4.1);
        p.setPen(pen(2.0, Qt::RoundCap));
        p.drawLine(QPointF(9.8, 9.8), QPointF(13.2, 13.2));
        break;
    case Dropdown:
        fillPoly({{5.5, 6.5}, {10.5, 6.5}, {8, 9.6}}, c);
        break;
    case Fullscreen:
        p.setPen(pen(1.6));
        p.drawLine(QPointF(8.6, 7.4), QPointF(12.2, 3.8));
        p.drawLine(QPointF(3.8, 12.2), QPointF(7.4, 8.6));
        fillPoly({{9.2, 2.6}, {13.4, 2.6}, {13.4, 6.8}}, c);
        fillPoly({{2.6, 9.2}, {2.6, 13.4}, {6.8, 13.4}}, c);
        break;
    case NewItem: {
        QPainterPath page;
        page.moveTo(2.5, 1.5);
        page.lineTo(8.5, 1.5);
        page.lineTo(11.5, 4.5);
        page.lineTo(11.5, 8);
        page.moveTo(7.5, 13.5);
        page.lineTo(2.5, 13.5);
        page.lineTo(2.5, 1.5);
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.0));
        p.drawPath(page);
        px(8, 2, 1, 3);
        px(8, 4, 3, 1);
        px(9, 11, 7, 2);
        px(11, 9, 2, 7);
        break;
    }
    case Plus:
        px(3, 7, 9, 1);
        px(7, 3, 1, 9);
        break;
    case Close:
        p.setPen(pen(1.3));
        p.drawLine(QPointF(5, 5), QPointF(11, 11));
        p.drawLine(QPointF(11, 5), QPointF(5, 11));
        break;
    case Eject:
        fillPoly({{3, 9}, {8, 3.5}, {13, 9}}, c);
        px(3, 11, 10, 2);
        break;
    case Disclosure:
        fillPoly({{5.5, 3.6}, {12.5, 8}, {5.5, 12.4}}, c);
        break;
    case DisclosureOpen:
        fillPoly({{3.6, 5.5}, {12.4, 5.5}, {8, 12.5}}, c);
        break;
    case PathArrow:
        fillPoly({{6, 4.5}, {10.5, 8}, {6, 11.5}}, c);
        break;
    case ClearField: {
        QPainterPath circle;
        circle.addEllipse(QPointF(8, 8), 6.5, 6.5);
        QPainterPath cross;
        cross.moveTo(5.3, 5.3);
        cross.lineTo(10.7, 10.7);
        cross.moveTo(10.7, 5.3);
        cross.lineTo(5.3, 10.7);
        QPainterPathStroker st;
        st.setWidth(1.6);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(circle.subtracted(st.createStroke(cross)));
        break;
    }

    case SbFolder: {
        QPainterPath f;
        f.moveTo(1.5, 3.5);
        f.lineTo(6, 3.5);
        f.lineTo(7.5, 5);
        f.lineTo(14.5, 5);
        f.lineTo(14.5, 13.5);
        f.lineTo(1.5, 13.5);
        f.closeSubpath();
        outline(f, true);
        px(2, 6, 12, 1);
        break;
    }
    case SbDesktop: {
        QPainterPath r;
        r.addRect(QRectF(1.5, 2.5, 13, 10));
        outline(r, true);
        px(2, 10, 12, 2);
        break;
    }
    case SbHome: {
        px(11, 2, 2, 4);
        QPolygonF body({{3.5, 7}, {8, 3}, {12.5, 7}, {12.5, 14.5}, {3.5, 14.5}});
        p.setPen(Qt::NoPen);
        p.setBrush(soft);
        p.drawPolygon(body);
        QPainterPath walls;
        walls.moveTo(3.5, 7);
        walls.lineTo(3.5, 14.5);
        walls.lineTo(12.5, 14.5);
        walls.lineTo(12.5, 7);
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.0));
        p.drawPath(walls);
        QPainterPath roof;
        roof.moveTo(0.8, 8.4);
        roof.lineTo(8, 1.6);
        roof.lineTo(15.2, 8.4);
        p.setPen(pen(1.6));
        p.drawPath(roof);
        px(7, 10, 2, 5);
        break;
    }
    case SbApplications: {
        // Classic macOS Finder Applications "A" (crossed brush and ruler strokes).
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(2.0, Qt::RoundCap));
        p.drawLine(QPointF(3.5, 13.5), QPointF(8.4, 2.5));
        p.setPen(pen(1.85, Qt::RoundCap));
        p.drawLine(QPointF(7.7, 2.5), QPointF(12.6, 13.5));
        p.setPen(pen(1.65, Qt::RoundCap));
        p.drawLine(QPointF(2.2, 10.6), QPointF(13.8, 10.6));
        break;
    }
    case SbDocuments: {
        QPainterPath page;
        page.moveTo(3, 1.5);
        page.lineTo(9.5, 1.5);
        page.lineTo(13, 5);
        page.lineTo(13, 14.5);
        page.lineTo(3, 14.5);
        page.closeSubpath();
        QPainterPath cut;
        cut.addRect(QRectF(5, 6.5, 6, 1.1));
        cut.addRect(QRectF(5, 8.7, 6, 1.1));
        cut.addRect(QRectF(5, 10.9, 6, 1.1));
        cut.addRect(QRectF(5, 4.3, 3, 1.1));
        QPainterPath fold;
        fold.moveTo(9.5, 1.5);
        fold.lineTo(9.5, 5);
        fold.lineTo(13, 5);
        fold.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(page.subtracted(cut).subtracted(fold));
        p.setBrush(soft);
        p.drawPath(fold);
        break;
    }
    case SbDownloads: {
        QPainterPath circle;
        circle.addEllipse(QPointF(8, 8), 7, 7);
        QPainterPath arrow;
        arrow.addPolygon(QPolygonF({{6.8, 3.4}, {9.2, 3.4}, {9.2, 8}, {11.9, 8}, {8, 12.3}, {4.1, 8}, {6.8, 8}}));
        arrow.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(circle.subtracted(arrow));
        break;
    }
    case SbMovies: {
        QPainterPath frame;
        frame.addRect(QRectF(1, 2, 14, 12));
        QPainterPath cut;
        cut.addRect(QRectF(4.5, 3, 7, 10));
        for (qreal y : {3.5, 7.25, 11.0}) {
            cut.addRect(QRectF(2, y, 1.6, 1.6));
            cut.addRect(QRectF(12.4, y, 1.6, 1.6));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(soft);
        p.drawRect(QRectF(4.5, 3, 7, 10));
        p.setBrush(c);
        p.drawPath(frame.subtracted(cut));
        break;
    }
    case SbMusic:
        px(5, 4, 1, 8);
        px(12, 3, 1, 8);
        fillPoly({{5, 3}, {13, 1.4}, {13, 4.1}, {5, 5.7}}, c);
        p.setBrush(c);
        p.drawEllipse(QPointF(3.7, 11.9), 2.3, 1.75);
        p.drawEllipse(QPointF(10.7, 10.9), 2.3, 1.75);
        break;
    case SbPictures: {
        QPainterPath body;
        body.addRoundedRect(QRectF(1.5, 4.5, 13, 9.5), 1.5, 1.5);
        outline(body, true);
        px(5, 3, 6, 2);
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.2));
        p.drawEllipse(QPointF(8, 9.2), 2.8, 2.8);
        px(12, 6, 1, 1);
        break;
    }
    case SbRecents: {
        QPainterPath page;
        page.addRect(QRectF(4.5, 1.5, 7, 8));
        outline(page, true);
        px(6, 4, 4, 1);
        px(6, 6, 4, 1);
        fillPoly({{1, 8.5}, {4.5, 8.5}, {4.5, 10.5}, {11.5, 10.5}, {11.5, 8.5}, {15, 8.5}, {15, 14.5}, {1, 14.5}}, c);
        break;
    }
    case SbDrive:
    case SbRemovable: {
        QPainterPath box;
        box.addRoundedRect(QRectF(2.5, 1.5, 11, 13), 1.5, 1.5);
        outline(box, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.0));
        p.drawEllipse(QPointF(8, 7), 3.2, 3.2);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(8, 7), 0.9, 0.9);
        px(5, 12, 6, 1);
        if (id == SbRemovable)
            px(5, 10, 6, 1);
        break;
    }
    case SbNetwork: {
        QPainterPath screen;
        screen.addRect(QRectF(1.5, 2.5, 13, 9));
        outline(screen, true);
        px(7, 12, 2, 1);
        px(4, 13, 8, 1);
        break;
    }
    case SbTrash: {
        px(2, 3, 12, 1);
        px(6, 1, 4, 2);
        QPainterPath can;
        can.moveTo(3.5, 4.5);
        can.lineTo(4.5, 14.5);
        can.lineTo(11.5, 14.5);
        can.lineTo(12.5, 4.5);
        outline(can, true);
        px(6, 6, 1, 7);
        px(9, 6, 1, 7);
        break;
    }
    case SbDiskImage: {
        QPainterPath disc;
        disc.addEllipse(QPointF(8, 8), 6.5, 6.5);
        QPainterPath hole;
        hole.addEllipse(QPointF(8, 8), 1.6, 1.6);
        p.setPen(Qt::NoPen);
        p.setBrush(soft);
        p.drawPath(disc.subtracted(hole));
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.0));
        p.drawEllipse(QPointF(8, 8), 6.5, 6.5);
        p.drawEllipse(QPointF(8, 8), 3.4, 3.4);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(8, 8), 1.0, 1.0);
        break;
    }
    case SbPhone: {
        QPainterPath body;
        body.addRoundedRect(QRectF(4, 1.5, 8, 13), 1.8, 1.8);
        outline(body, true);
        px(5, 3, 6, 9);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(8, 13.2), 0.7, 0.7);
        break;
    }
    case SbSmartFolder: {
        QPainterPath f;
        f.moveTo(1.5, 3.5);
        f.lineTo(6, 3.5);
        f.lineTo(7.5, 5);
        f.lineTo(14.5, 5);
        f.lineTo(14.5, 13.5);
        f.lineTo(1.5, 13.5);
        f.closeSubpath();
        QPainterPath gear;
        const QPointF o(8, 9.4);
        for (int k = 0; k < 8; ++k) {
            const qreal a = k * M_PI / 4;
            QPainterPath tooth;
            tooth.addEllipse(o + QPointF(std::cos(a) * 2.9, std::sin(a) * 2.9), 0.9, 0.9);
            gear = gear.united(tooth);
        }
        QPainterPath ring;
        ring.addEllipse(o, 2.6, 2.6);
        gear = gear.united(ring);
        QPainterPath hub;
        hub.addEllipse(o, 1.0, 1.0);
        gear = gear.subtracted(hub);
        p.setPen(Qt::NoPen);
        p.setBrush(soft);
        p.drawPath(f.subtracted(gear));
        p.setBrush(Qt::NoBrush);
        p.setPen(pen(1.0));
        p.drawPath(f);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(gear);
        break;
    }
    case None:
        break;
    }
    p.restore();
}

void paintEmbossed(QPainter &p, Id id, const QRectF &box, const QColor &color, const QColor &emboss)
{
    if (emboss.alpha() > 0)
        paint(p, id, box.translated(0, 1), emboss);
    paint(p, id, box, color);
}

static QString sidebarArt(Id id)
{
    switch (id) {
    case SbRecents: return QStringLiteral("recents");
    case SbDesktop: return QStringLiteral("desktop");
    case SbHome: return QStringLiteral("home");
    case SbApplications: return QStringLiteral("applications");
    case SbDocuments: return QStringLiteral("documents");
    case SbDownloads: return QStringLiteral("downloads");
    case SbMovies: return QStringLiteral("movies");
    case SbMusic: return QStringLiteral("music");
    case SbPictures: return QStringLiteral("pictures");
    case SbFolder: return QStringLiteral("folder");
    case SbDrive:
    case SbRemovable: return QStringLiteral("harddisk");
    case SbNetwork: return QStringLiteral("server");
    case SbTrash: return QStringLiteral("trash");
    case SbDiskImage: return QStringLiteral("disc");
    case SbSmartFolder: return QStringLiteral("smartfolder");
    case SbPhone: return QStringLiteral("phone");
    case Eject: return QStringLiteral("eject");
    default: return QString();
    }
}

static QStringList sidebarThemeIconNames(const QString &name)
{
    if (name == QLatin1String("recents"))
        return {QStringLiteral("document-open-recent"), QStringLiteral("view-calendar-day")};
    if (name == QLatin1String("desktop"))
        return {QStringLiteral("user-desktop")};
    if (name == QLatin1String("home"))
        return {QStringLiteral("user-home")};
    if (name == QLatin1String("applications"))
        return {QStringLiteral("folder-applications")};
    if (name == QLatin1String("documents"))
        return {QStringLiteral("folder-documents")};
    if (name == QLatin1String("downloads"))
        return {QStringLiteral("folder-downloads"), QStringLiteral("folder-download")};
    if (name == QLatin1String("movies"))
        return {QStringLiteral("folder-videos")};
    if (name == QLatin1String("music"))
        return {QStringLiteral("folder-music")};
    if (name == QLatin1String("pictures"))
        return {QStringLiteral("folder-pictures")};
    if (name == QLatin1String("folder"))
        return {QStringLiteral("folder")};
    if (name == QLatin1String("harddisk"))
        return {QStringLiteral("folder-root"), QStringLiteral("drive-harddisk")};
    if (name == QLatin1String("server"))
        return {QStringLiteral("folder-network"), QStringLiteral("network-workgroup")};
    if (name == QLatin1String("smartfolder"))
        return {QStringLiteral("folder-saved-search")};
    if (name == QLatin1String("disc"))
        return {QStringLiteral("media-optical")};
    return {};
}

static QImage loadMojaveSidebarFallback(const QString &name)
{
    const QStringList xdgNames = sidebarThemeIconNames(name);
    if (xdgNames.isEmpty())
        return QImage();
    const QString themeDir = Theme::themeDirectory();
    if (themeDir.isEmpty())
        return QImage();
    // Prefer Mojave's 22x22@2/places monochrome masks (44x44 with 6px margin),
    // then 32x32/{places,devices}/*-symbolic.png masks. Never pick full-color icons
    // because tinting them by alpha turns them into solid silhouettes.
    const QStringList iconDirs = {
        themeDir + QStringLiteral("/share/icons/Mojave"),
        themeDir + QStringLiteral("/share/icons/MojaveDark"),
        themeDir + QStringLiteral("/../mojave/share/icons/Mojave"),
    };
    for (const QString &xdg : xdgNames) {
        for (const QString &base : iconDirs) {
            const QString p22 = base + QStringLiteral("/22x22@2/places/") + xdg + QStringLiteral(".png");
            QImage img(p22);
            if (!img.isNull()) {
                if (img.width() == 44 && img.height() == 44)
                    return img.copy(6, 6, 32, 32);
                return img;
            }
        }
        for (const QString &base : iconDirs) {
            for (const QLatin1String ctx : {QLatin1String("places"), QLatin1String("devices")}) {
                const QString psym = base + QStringLiteral("/32x32/") + ctx + QLatin1Char('/') + xdg + QStringLiteral("-symbolic.png");
                QImage img(psym);
                if (!img.isNull())
                    return img;
            }
        }
    }
    return QImage();
}

static QImage sidebarImage(const QString &name, int state)
{
    static QHash<QString, QImage> cache;
    const bool moj = Theme::mojave();
    const QString themeDir = Theme::themeDirectory();
    const QString key = themeDir + QLatin1Char('|') + name + QLatin1Char('/') + QString::number(state) + (moj ? QStringLiteral("/moj") : QString());
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return *it;
    if (moj) {
        const QString mp = Theme::assetPath(QStringLiteral("finder/sidebar/moj-%1@2x.png").arg(name));
        QImage t = mp.isEmpty() ? QImage() : QImage(mp);
        if (t.isNull())
            t = loadMojaveSidebarFallback(name);
        if (!t.isNull()) {
            t = t.convertToFormat(QImage::Format_ARGB32);
            t.setDevicePixelRatio(1);
            const QColor c = state == 1 ? QColor(Qt::white) : state == 2 ? QColor(64, 144, 250) : QColor(28, 122, 238);
            for (int y = 0; y < t.height(); ++y) {
                auto *l = reinterpret_cast<QRgb *>(t.scanLine(y));
                for (int x = 0; x < t.width(); ++x)
                    l[x] = qRgba(c.red(), c.green(), c.blue(), qAlpha(l[x]));
            }
            t.setDevicePixelRatio(2);
            cache.insert(key, t);
            return t;
        }
    }
    const QString sp = Theme::assetPath(QStringLiteral("finder/sidebar/%1@2x.png").arg(name));
    QImage src = sp.isEmpty() ? QImage() : QImage(sp);
    if (src.isNull())
        return QImage();
    src = src.convertToFormat(QImage::Format_ARGB32);
    src.setDevicePixelRatio(1);
    int maxLum = 0;
    for (int y = 0; y < src.height(); ++y) {
        const auto *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        for (int x = 0; x < src.width(); ++x)
            if (qAlpha(s[x]) > 24)
                maxLum = qMax(maxLum, qGray(s[x]));
    }
    const bool isMask = (maxLum <= 40);
    QImage out(src.size(), QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    if (isMask) {
        // Mavericks/Sea Lion top-level Sidebar*.icns masks are pure black alpha shapes;
        // tint them into the soft blue-grey engraved Finder sidebar look with 1px emboss.
        const QColor topCol = state == 1 ? QColor(255, 255, 255)
                            : state == 2 ? QColor(198, 203, 212)
                                         : QColor(148, 160, 174);
        const QColor botCol = state == 1 ? QColor(240, 244, 250)
                            : state == 2 ? QColor(152, 158, 168)
                                         : QColor(102, 114, 129);
        const QColor embCol = state == 1 ? QColor(0, 0, 0, 68)
                            : state == 2 ? QColor(0, 0, 0, 120)
                                         : QColor(255, 255, 255, 145);
        QImage fg(src.size(), QImage::Format_ARGB32);
        QImage emb(src.size(), QImage::Format_ARGB32);
        const int h = qMax(1, src.height() - 1);
        for (int y = 0; y < src.height(); ++y) {
            const qreal t = qreal(y) / h;
            const int r = qRound(topCol.red() + (botCol.red() - topCol.red()) * t);
            const int g = qRound(topCol.green() + (botCol.green() - topCol.green()) * t);
            const int b = qRound(topCol.blue() + (botCol.blue() - topCol.blue()) * t);
            const auto *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            auto *fl = reinterpret_cast<QRgb *>(fg.scanLine(y));
            auto *el = reinterpret_cast<QRgb *>(emb.scanLine(y));
            for (int x = 0; x < src.width(); ++x) {
                const int a = qAlpha(s[x]);
                fl[x] = qRgba(r, g, b, a);
                el[x] = qRgba(embCol.red(), embCol.green(), embCol.blue(), a * embCol.alpha() / 255);
            }
        }
        QPainter q(&out);
        q.drawImage(0, 2, emb);
        q.drawImage(0, 0, fg);
    } else if (state == 0) {
        out = src;
    } else if (state == 1) {
        QImage white = src;
        for (int y = 0; y < white.height(); ++y) {
            auto *l = reinterpret_cast<QRgb *>(white.scanLine(y));
            for (int x = 0; x < white.width(); ++x)
            {
                const int g = qGray(l[x]);
                l[x] = qRgba(255, 255, 255, g > 228 ? 0 : qAlpha(l[x]) * (255 - qMax(0, g - 110) * 150 / 118) / 255);
            }
        }
        QImage shade = white;
        for (int y = 0; y < shade.height(); ++y) {
            auto *l = reinterpret_cast<QRgb *>(shade.scanLine(y));
            for (int x = 0; x < shade.width(); ++x)
                l[x] = qRgba(0, 0, 0, qAlpha(l[x]) * 60 / 255);
        }
        QPainter q(&out);
        q.drawImage(0, 2, shade);
        q.drawImage(0, 0, white);
    } else {
        for (int y = 0; y < src.height(); ++y) {
            const auto *s = reinterpret_cast<const QRgb *>(src.scanLine(y));
            auto *l = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < src.width(); ++x) {
                const int g = qGray(s[x]), a = qAlpha(s[x]);
                if (g > 222)
                    l[x] = qRgba(0, 0, 0, a / 2);
                else {
                    const int v = qBound(0, 255 - g + 20, 235);
                    l[x] = qRgba(v, v, qMin(255, v + 4), a);
                }
            }
        }
    }
    out.setDevicePixelRatio(2);
    cache.insert(key, out);
    return out;
}

bool hasSidebarArt(Id id)
{
    return !sidebarArt(id).isEmpty();
}

void paintSidebar(QPainter &p, Id id, const QRectF &box, const QColor &color, const QColor &emboss)
{
    const bool moj = Theme::mojave();
    const QString art = sidebarArt(id);
    if (!art.isEmpty()) {
        const int state = color == QColor(Qt::white) ? 1 : Theme::dark() ? 2 : 0;
        const QImage img = sidebarImage(art, state);
        if (!img.isNull()) {
            // Keep Mojave's larger 20px look; Mavericks/Sea Lion uses 18px icons (between 16px and 20px).
            const qreal s = moj ? (box.width() * 20.0 / 18.0) : box.width();
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(QRectF(box.center().x() - s / 2, box.center().y() - s / 2, s, s), img);
            p.restore();
            return;
        }
    }
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QRectF drawBox = box;
    const qreal scale = drawBox.width() / 16.0;
    const QSize px = (QSizeF(drawBox.width(), drawBox.height() + scale) * dpr).toSize() + QSize(1, 1);
    QImage shape(px, QImage::Format_ARGB32_Premultiplied);
    shape.fill(Qt::transparent);
    {
        QPainter q(&shape);
        q.setRenderHint(QPainter::Antialiasing, true);
        q.scale(dpr * scale, dpr * scale);
        paint(q, id, QRectF(0, 0, 16, 16), Qt::white);
    }
    auto tinted = [&](const QBrush &brush) {
        QImage img = shape;
        QPainter q(&img);
        q.setCompositionMode(QPainter::CompositionMode_SourceIn);
        q.fillRect(img.rect(), brush);
        q.end();
        img.setDevicePixelRatio(dpr);
        return img;
    };
    if (emboss.alpha() > 0)
        p.drawImage(drawBox.topLeft() + QPointF(0, qMax<qreal>(1.0, scale * 0.9)), tinted(emboss));
    QLinearGradient g(0, 0, 0, px.height());
    g.setColorAt(0, color.lighter(128));
    g.setColorAt(1, color.darker(112));
    p.drawImage(drawBox.topLeft(), tinted(g));
}

static QImage darkVersion(const QImage &src)
{
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb px = line[x];
            const int a = qAlpha(px);
            if (a == 0)
                continue;
            line[x] = qGray(px) > 200 ? qRgba(0, 0, 0, a * 3 / 5) : qRgba(178, 178, 178, a);
        }
    }
    return img;
}

void fullscreenButton(QPainter &p, const QRectF &r, bool dark)
{
    static QIcon icons[2];
    static QString cachedDir;
    const QString curDir = Theme::themeDirectory();
    if (curDir != cachedDir) {
        icons[0] = QIcon();
        icons[1] = QIcon();
        cachedDir = curDir;
    }
    QIcon &icon = icons[dark ? 1 : 0];
    if (icon.isNull()) {
        for (const QString &rel : {QStringLiteral("finder/caption/fullscreen.png"),
                                   QStringLiteral("finder/caption/fullscreen@2x.png")}) {
            QString chosen = dark ? Theme::assetPath(QString(rel).replace(QStringLiteral("finder/caption/"), QStringLiteral("finder/caption/dark/")))
                                  : Theme::assetPath(rel);
            QImage img = chosen.isEmpty() ? QImage() : QImage(chosen);
            if (img.isNull() && dark) {
                const QString lp = Theme::assetPath(rel);
                if (!lp.isEmpty())
                    img = darkVersion(QImage(lp));
            }
            if (!img.isNull())
                icon.addPixmap(QPixmap::fromImage(img));
        }
    }
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (!icon.isNull())
        icon.paint(&p, QRect(qRound(r.x()), qRound(r.y()), 15, 16));
    else {
        const QPointF c = r.center();
        const qreal s = 4.4;
        const qreal head = 3.9;
        const QColor col = dark ? QColor(200, 200, 200) : QColor(78, 78, 78);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        QPolygonF tr;
        tr << c + QPointF(s, -s) << c + QPointF(s - head, -s) << c + QPointF(s, -s + head);
        QPolygonF bl;
        bl << c + QPointF(-s, s) << c + QPointF(-s + head, s) << c + QPointF(-s, s - head);
        p.drawPolygon(tr);
        p.drawPolygon(bl);
        QPen pen(col, 1.35);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        p.drawLine(c + QPointF(s * 0.56, -s * 0.56), c + QPointF(s * 0.14, -s * 0.14));
        p.drawLine(c + QPointF(-s * 0.56, s * 0.56), c + QPointF(-s * 0.14, s * 0.14));
    }
    p.restore();
}

static void drawVectorTrafficLight(QPainter &p, const QRectF &r, Light which, bool active, bool symbol, bool pressed,
                                   bool disabled)
{
    static const QColor fills[3] = {QColor(255, 95, 87), QColor(254, 188, 46), QColor(40, 200, 64)};
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QColor fill = (active || symbol) && !disabled ? fills[int(which)] : Theme::dark() ? QColor(78, 78, 82) : QColor(221, 221, 221);
    if (pressed)
        fill = fill.darker(125);
    p.setPen(QPen(fill.darker(118), 0.6));
    p.setBrush(fill);
    p.drawEllipse(r.adjusted(0.3, 0.3, -0.3, -0.3));
    if (symbol && !disabled) {
        const QPointF m = r.center();
        QPen pen(QColor(0, 0, 0, 150), 1.1);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        p.setBrush(QColor(0, 0, 0, 150));
        if (which == Light(0)) {
            p.drawLine(m + QPointF(-2.4, -2.4), m + QPointF(2.4, 2.4));
            p.drawLine(m + QPointF(2.4, -2.4), m + QPointF(-2.4, 2.4));
        } else if (which == Light(1)) {
            p.drawLine(m + QPointF(-3, 0), m + QPointF(3, 0));
        } else {
            p.setPen(Qt::NoPen);
            p.drawPolygon(QPolygonF({m + QPointF(-3, -3), m + QPointF(1, -3), m + QPointF(-3, 1)}));
            p.drawPolygon(QPolygonF({m + QPointF(3, 3), m + QPointF(-1, 3), m + QPointF(3, -1)}));
        }
    }
    p.restore();
}

void trafficLight(QPainter &p, const QRectF &r, Light which, bool active, bool symbol, bool pressed, bool disabled)
{
    if (Theme::mojave() || Theme::plain()) {
        drawVectorTrafficLight(p, r, which, active, symbol, pressed, disabled);
        return;
    }
    static const char *const names[3] = {"close", "minimize", "maximize"};
    const char *state = disabled ? "disabled" : pressed ? "pressed" : symbol ? "hover" : active ? "normal" : "inactive";
    const QString key = QStringLiteral("%1-%2").arg(QLatin1String(names[int(which)]), QLatin1String(state));
    const bool darkSet = Theme::dark();
    const QString file = darkSet ? QStringLiteral("dark/") + key : key;
    static QHash<QString, QIcon> cache;
    static QString cachedDir;
    const QString curDir = Theme::themeDirectory();
    if (curDir != cachedDir) {
        cache.clear();
        cachedDir = curDir;
    }
    auto it = cache.constFind(file);
    QIcon icon;
    if (it != cache.constEnd()) {
        icon = *it;
    } else {
        const QString p1 = Theme::assetPath(QStringLiteral("finder/caption/%1.png").arg(file));
        const QString p2 = Theme::assetPath(QStringLiteral("finder/caption/%1@2x.png").arg(file));
        if (!p1.isEmpty())
            icon.addFile(p1, QSize(16, 16));
        if (!p2.isEmpty())
            icon.addFile(p2, QSize(32, 32));
        if (!icon.isNull())
            cache.insert(file, icon);
    }
    if (icon.isNull()) {
        drawVectorTrafficLight(p, r, which, active, symbol, pressed, disabled);
        return;
    }
    const qreal scale = r.width() / 12.0;
    const QRectF box(r.left() - 2 * scale, r.top() - 2 * scale, 16 * scale, 16 * scale);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    icon.paint(&p, box.toRect());
    p.restore();
}

void tagDot(QPainter &p, const QPointF &centre, qreal radius, const QColor &fill, bool outline)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(fill);
    p.setPen(outline ? QPen(fill.darker(135), 1.0) : Qt::NoPen);
    p.drawEllipse(centre, radius, radius);
    p.restore();
}
}
