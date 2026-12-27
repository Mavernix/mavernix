#pragma once

#include <QColor>
#include <QImage>
#include <QMargins>
#include <QString>
#include <QPainterPath>
#include <QRectF>

class QPainter;

namespace Aqua::Paint {
enum class Gloss { White, WhitePressed, Blue, BluePressed, Disabled };

QPainterPath roundRect(const QRectF &r, qreal radius);
QPainterPath capsule(const QRectF &r);

void glossy(QPainter &p, const QPainterPath &shape, const QRectF &bounds, Gloss g, bool shadow = true);
void graphite(QPainter &p, const QPainterPath &shape, const QRectF &bounds);
void focusRing(QPainter &p, const QPainterPath &shape);
void textured(QPainter &p, const QRectF &r, qreal radius, bool pressed, bool on = false);
void trafficLight(QPainter &p, const QRectF &r, int which, bool active, bool hover, bool pressed, bool dirty = false,
                  bool disabled = false);
void fullscreenButton(QPainter &p, const QRectF &r, bool pressed);
void toolbarPill(QPainter &p, const QRectF &r, bool active, bool pressed);
void triangle(QPainter &p, const QPointF &c, qreal size, Qt::ArrowType dir, const QColor &color);
void popupArrows(QPainter &p, const QRectF &r, const QColor &color);
void vgradient(QPainter &p, const QRectF &r, const QColor &top, const QColor &bottom);
void embossText(QPainter &p, const QRectF &r, int flags, const QString &text, const QColor &color, const QColor &shadow);
QImage makeShadow(int alpha);
void drawNinePatch(QPainter &p, const QRect &target, const QImage &src, const QMargins &b);
QMargins shadowMargins();
bool ownShadow();
}
