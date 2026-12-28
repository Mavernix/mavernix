#include "Display.h"
#include "Library.h"
#include "Player.h"

#include "AquaPaint.h"
#include "AquaTheme.h"

#include <QFileInfo>
#include <QHash>
#include <QMouseEvent>
#include <QFontDatabase>
#include <QImage>
#include <QPainter>
#include <QRawFont>
#include <QPainterPath>
#include <QWheelEvent>

using namespace Aqua;

Transport::Transport(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(sizeHint());
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    connect(&Player::instance(), &Player::currentChanged, this, qOverload<>(&QWidget::update));
}

QSize Transport::sizeHint() const
{
    if (Theme::mojave())
        return QSize(104, 40);
    return Theme::mavericks() ? QSize(114, 40) : QSize(110, 40);
}

QRectF Transport::button(int i) const
{
    if (Theme::mojave()) {
        const qreal cx[3] = {15.0, 52.0, 89.0};
        return QRectF(cx[i] - 15, height() / 2.0 - 15, 30, 30);
    }
    if (Theme::mavericks() && !Theme::mojave()) {
        const qreal cx[3] = {13, 57, 98.5};
        return QRectF(cx[i] - 15, height() / 2.0 - 12.5, 30, 30);
    }
    if (i == 1)
        return QRectF(37, 2, 36, 36);
    return i == 0 ? QRectF(4, 5, 30, 30) : QRectF(76, 5, 30, 30);
}

int Transport::at(const QPointF &p) const
{
    for (int i = 0; i < 3; ++i) {
        const QRectF r = button(i);
        if (QLineF(r.center(), p).length() <= r.width() / 2 + 1)
            return i;
    }
    return -1;
}

void Transport::setPlaying(bool on)
{
    m_playing = on;
    update();
}

static void roundButton(QPainter &p, const QRectF &r, bool pressed, bool active)
{
    const bool dark = Theme::dark();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, dark ? 30 : 140));
    p.drawEllipse(r.translated(0, 1));
    QLinearGradient border(r.topLeft(), r.bottomLeft());
    border.setColorAt(0, dark ? QColor(20, 20, 20) : QColor(90, 90, 90));
    border.setColorAt(1, dark ? QColor(10, 10, 10) : QColor(60, 60, 60));
    p.setBrush(border);
    p.drawEllipse(r);
    const QRectF in = r.adjusted(1, 1, -1, -1);
    QLinearGradient g(in.topLeft(), in.bottomLeft());
    if (dark) {
        g.setColorAt(0, pressed ? QColor(55, 55, 58) : QColor(105, 105, 110));
        g.setColorAt(0.5, pressed ? QColor(40, 40, 42) : QColor(70, 70, 74));
        g.setColorAt(1, pressed ? QColor(60, 60, 62) : QColor(82, 82, 86));
    } else if (pressed) {
        g.setColorAt(0, QColor(150, 150, 150));
        g.setColorAt(0.5, QColor(125, 125, 125));
        g.setColorAt(1, QColor(170, 170, 170));
    } else {
        g.setColorAt(0, active ? QColor(253, 253, 253) : QColor(248, 248, 248));
        g.setColorAt(0.5, active ? QColor(214, 214, 214) : QColor(226, 226, 226));
        g.setColorAt(1, active ? QColor(236, 236, 236) : QColor(240, 240, 240));
    }
    p.setBrush(g);
    p.drawEllipse(in);
    QLinearGradient gloss(in.topLeft(), QPointF(in.left(), in.center().y()));
    gloss.setColorAt(0, QColor(255, 255, 255, dark ? 50 : 170));
    gloss.setColorAt(1, QColor(255, 255, 255, 0));
    p.setBrush(gloss);
    p.drawEllipse(QRectF(in.left() + in.width() * 0.12, in.top() + 0.5, in.width() * 0.76, in.height() * 0.5));
}

QImage itunesTemplate(const QString &name, const QColor &color)
{
    static QString cachedDir;
    static QHash<QString, QImage> rawCache;
    const QString dir = Theme::themeDirectory();
    if (dir != cachedDir) {
        cachedDir = dir;
        rawCache.clear();
    }
    auto it = rawCache.constFind(name);
    if (it == rawCache.constEnd()) {
        QString ip = Theme::assetPath(QStringLiteral("itunes/moj-%1@2x.png").arg(name));
        if (ip.isEmpty())
            ip = Theme::assetPath(QStringLiteral("itunes/moj-%1.png").arg(name));
        QImage raw = ip.isEmpty() ? QImage() : QImage(ip);
        if (!raw.isNull())
            raw.setDevicePixelRatio(
                (ip.endsWith(QLatin1String("@2x.png")) || ip.contains(QLatin1String("/app-assets/"))) ? 2.0 : 1.0);
        it = rawCache.insert(name, raw);
    }
    if (it->isNull())
        return QImage();
    QImage img = it->convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(img.rect(), color);
    p.end();
    img.setDevicePixelRatio(it->devicePixelRatio());
    return img;
}

static QImage musicImage(const QString &name)
{
    static QString cachedDir;
    static QHash<QString, QImage> cache;
    const QString dir = Theme::themeDirectory();
    if (dir != cachedDir) {
        cachedDir = dir;
        cache.clear();
    }
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return *it;
    QString ip = Theme::assetPath(QStringLiteral("music/%1@2x.png").arg(name));
    qreal dpr = 2.0;
    if (ip.isEmpty()) {
        ip = Theme::assetPath(QStringLiteral("music/%1.png").arg(name));
        dpr = 1.0;
    }
    QImage img = ip.isEmpty() ? QImage() : QImage(ip);
    if (!img.isNull())
        img.setDevicePixelRatio(dpr);
    cache.insert(name, img);
    return img;
}

static const QImage &cachedTransportSheet(const QString &key, const QString &relPath)
{
    static QString cachedDir;
    static QHash<QString, QImage> cache;
    const QString dir = Theme::themeDirectory();
    if (dir != cachedDir) {
        cachedDir = dir;
        cache.clear();
    }
    auto it = cache.constFind(key);
    if (it == cache.constEnd()) {
        const QString p = Theme::assetPath(relPath);
        it = cache.insert(key, p.isEmpty() ? QImage() : QImage(p));
    }
    return *it;
}

static const QImage &sheet(int i)
{
    static const QString names[3] = {QStringLiteral("itunes/transport-back.png"),
                                     QStringLiteral("itunes/transport-play.png"),
                                     QStringLiteral("itunes/transport-forward.png")};
    return cachedTransportSheet(names[i], names[i]);
}

void Transport::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool active = window()->isActiveWindow();
    const QColor glyph = Theme::dark() ? QColor(225, 225, 225) : active ? QColor(45, 45, 45) : QColor(120, 120, 120);
    const QColor shadow = Theme::dark() ? QColor(0, 0, 0, 160) : QColor(255, 255, 255, 200);
    auto tri = [&](QPainterPath &path, qreal x, qreal cy, qreal w, qreal h, bool right) {
        path.moveTo(right ? x : x + w, cy - h / 2);
        path.lineTo(right ? x + w : x, cy);
        path.lineTo(right ? x : x + w, cy + h / 2);
        path.closeSubpath();
    };
    const bool mav = Theme::mavericks();
    if (!mav && !Theme::dark() && sheet(0).width() > 0) {
        for (int i = 0; i < 3; ++i) {
            const QImage &art = sheet(i);
            const bool off = i != 1 && !m_playing && Player::instance().current() <= 0;
            const int state = off ? (active ? 0 : 3) : m_pressed == i ? 2 : active ? 1 : 4;
            const int w = art.width() / 5;
            const int h = i == 1 ? art.height() / 3 : art.height();
            const int row = i == 1 && m_playing ? 1 : 0;
            const QPointF c = button(i).center();
            p.drawImage(QPointF(qRound(c.x() - w / 2.0), qRound(c.y() - h / 2.0 + 0.5)), art,
                        QRect(state * w, row * h, w, h));
        }
        return;
    }
    const QImage &mavBack = cachedTransportSheet(QStringLiteral("mav-0"), QStringLiteral("itunes/mav-back.png"));
    const QImage &mavPlay = cachedTransportSheet(QStringLiteral("mav-1"), QStringLiteral("itunes/mav-play.png"));
    const QImage &mavFwd = cachedTransportSheet(QStringLiteral("mav-2"), QStringLiteral("itunes/mav-forward.png"));
    if (mav && !Theme::mojave() && !Theme::dark() && !mavBack.isNull()) {
        const QImage *mavArt[3] = {&mavBack, &mavPlay, &mavFwd};
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        for (int i = 0; i < 3; ++i) {
            const QImage &art = *mavArt[i];
            const bool off = i != 1 && !m_playing && Player::instance().current() <= 0;
            const int state = off ? 0 : m_pressed == i ? 2 : active ? 1 : 3;
            const int w = art.width() / 5;
            const int h = i == 1 ? art.height() / 3 : art.height();
            const int row = i == 1 && m_playing ? 1 : 0;
            const QPointF c = button(i).center();
            p.drawImage(QRectF(c.x() - w / 4.0, c.y() - h / 4.0, w / 2.0, h / 2.0), art, QRect(state * w, row * h, w, h));
        }
        return;
    }
    if (mav && !Theme::mojave()) {
        QImage imgs[3];
        qreal ops[3] = {1.0, 1.0, 1.0};
        bool allFound = true;
        for (int i = 0; i < 3; ++i) {
            const QString base = i == 0 ? QStringLiteral("previous")
                : i == 2 ? QStringLiteral("next")
                : (m_playing ? QStringLiteral("pause") : QStringLiteral("play"));
            const bool off = i != 1 && !m_playing && Player::instance().current() <= 0;
            if (off) {
                imgs[i] = musicImage(base + QStringLiteral("-disabled"));
                if (imgs[i].isNull())
                    imgs[i] = musicImage(base);
            } else if (m_pressed == i) {
                imgs[i] = musicImage(base + QStringLiteral("-pressed"));
                if (imgs[i].isNull())
                    imgs[i] = musicImage(base);
            } else if (!active) {
                imgs[i] = musicImage(base + QStringLiteral("-inactive"));
                if (imgs[i].isNull()) {
                    imgs[i] = musicImage(base);
                    ops[i] = 0.55;
                }
            } else {
                imgs[i] = musicImage(base);
            }
            if (imgs[i].isNull())
                allFound = false;
        }
        if (allFound) {
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            for (int i = 0; i < 3; ++i) {
                const QSizeF sz = imgs[i].deviceIndependentSize();
                const QPointF c = button(i).center();
                p.setOpacity(ops[i]);
                p.drawImage(QPointF(qRound(c.x() - sz.width() / 2.0), qRound(c.y() - sz.height() / 2.0)), imgs[i]);
            }
            p.restore();
            return;
        }
    }
    if (Theme::mojave()) {
        const bool dk = Theme::dark();
        const bool loaded = Player::instance().current() > 0;
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i) {
            const QPointF c = button(i).center();
            QColor col = dk ? QColor(200, 200, 202) : QColor(92, 92, 92);
            if (i != 1 && !loaded)
                col = dk ? QColor(110, 110, 112) : QColor(164, 163, 163);
            if (!active)
                col = dk ? QColor(120, 120, 122) : QColor(170, 170, 170);
            if (m_pressed == i)
                col = dk ? QColor(255, 255, 255) : QColor(40, 40, 40);
            const QString name = i == 0 ? QStringLiteral("prev") : i == 2 ? QStringLiteral("next") : m_playing ? QStringLiteral("pause") : QStringLiteral("play");
            const QImage img = itunesTemplate(name, col);
            if (!img.isNull()) {
                p.drawImage(QPointF(qRound(c.x() - 15.0), qRound(c.y() - 15.0)), img);
                continue;
            }
            // Crisp iTunes 12 / Mojave vector transport fallback when app-assets/itunes/ is absent.
            QPainterPath g;
            if (i == 1) {
                if (m_playing) {
                    g.addRoundedRect(QRectF(c.x() - 7.0, c.y() - 9.5, 4.8, 19.0), 1.0, 1.0);
                    g.addRoundedRect(QRectF(c.x() + 2.2, c.y() - 9.5, 4.8, 19.0), 1.0, 1.0);
                } else {
                    tri(g, c.x() - 7.5, c.y(), 18.0, 21.0, true);
                }
            } else {
                const bool right = i == 2;
                tri(g, c.x() - 11.5, c.y(), 11.5, 13.5, right);
                tri(g, c.x(), c.y(), 11.5, 13.5, right);
            }
            p.setBrush(col);
            p.drawPath(g);
        }
        return;
    }
    if (mav && !Theme::mojave()) {
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i) {
            const QPointF c = button(i).center();
            QPainterPath g;
            if (i == 1) {
                if (m_playing) {
                    g.addRect(QRectF(c.x() - 7, c.y() - 10, 5, 20));
                    g.addRect(QRectF(c.x() + 2, c.y() - 10, 5, 20));
                } else {
                    tri(g, c.x() - 8, c.y(), 20, 22, true);
                }
            } else {
                const bool right = i == 2;
                tri(g, c.x() - 12.5, c.y(), 12.5, 14, right);
                tri(g, c.x(), c.y(), 12.5, 14, right);
            }
            p.setBrush(m_pressed == i ? QColor(20, 20, 20) : Theme::dark() ? QColor(215, 215, 215) : active ? QColor(62, 62, 62) : QColor(150, 150, 150));
            p.drawPath(g);
        }
        return;
    }
    for (int i = 0; i < 3; ++i) {
        const QRectF r = button(i);
        if (!mav)
            roundButton(p, r, m_pressed == i, active);
        QPainterPath g;
        const QPointF c = r.center();
        if (i == 1) {
            if (m_playing) {
                g.addRect(QRectF(c.x() - 6, c.y() - 7.5, 4.5, 15));
                g.addRect(QRectF(c.x() + 1.5, c.y() - 7.5, 4.5, 15));
            } else {
                tri(g, c.x() - 4.5, c.y(), 12, 16, true);
            }
        } else {
            const bool right = i == 2;
            const qreal w = 7, h = 10;
            if (right) {
                tri(g, c.x() - 7.5, c.y(), w, h, true);
                tri(g, c.x() - 1.5, c.y(), w, h, true);
                g.addRect(QRectF(c.x() + 5, c.y() - h / 2, 2, h));
            } else {
                g.addRect(QRectF(c.x() - 7, c.y() - h / 2, 2, h));
                tri(g, c.x() - 5.5, c.y(), w, h, false);
                tri(g, c.x() + 0.5, c.y(), w, h, false);
            }
        }
        p.setPen(Qt::NoPen);
        if (mav) {
            const QPointF c0 = r.center();
            const qreal k = i == 1 ? 1.35 : 1.3;
            QTransform tf;
            tf.translate(c0.x(), c0.y());
            tf.scale(k, k);
            tf.translate(-c0.x(), -c0.y());
            g = tf.map(g);
            p.setBrush(m_pressed == i ? QColor(20, 20, 20) : Theme::dark() ? QColor(215, 215, 215) : active ? QColor(74, 74, 74) : QColor(150, 150, 150));
            p.drawPath(g);
            continue;
        }
        p.setBrush(shadow);
        p.drawPath(g.translated(0, 1));
        p.setBrush(glyph);
        p.drawPath(g);
    }
}

void Transport::mousePressEvent(QMouseEvent *e)
{
    m_pressed = at(e->position());
    update();
}

void Transport::mouseReleaseEvent(QMouseEvent *e)
{
    const int was = m_pressed;
    m_pressed = -1;
    update();
    if (was < 0 || at(e->position()) != was)
        return;
    if (was == 0)
        emit previous();
    else if (was == 1)
        emit playPause();
    else
        emit next();
}

VolumeSlider::VolumeSlider(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(sizeHint());
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

QRectF VolumeSlider::track() const
{
    if (Theme::mavericks() && !Theme::mojave())
        return QRectF(7.5, height() / 2.0 - 2.25, width() - 15, 9);
    if (Theme::mojave())
        return QRectF(8, height() / 2.0 - 2.5, width() - 16, 5);
    return QRectF(30, height() / 2.0 - 2.5, width() - 60, 5);
}

static void speakerOutline(QPainter &p, const QPointF &at, int waves, const QColor &c)
{
    QPainterPath s;
    s.moveTo(at.x(), at.y() - 2);
    s.lineTo(at.x() + 2.5, at.y() - 2);
    s.lineTo(at.x() + 5.5, at.y() - 4.5);
    s.lineTo(at.x() + 5.5, at.y() + 4.5);
    s.lineTo(at.x() + 2.5, at.y() + 2);
    s.lineTo(at.x(), at.y() + 2);
    s.closeSubpath();
    p.setPen(QPen(c, 1, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.setBrush(QColor(c.red(), c.green(), c.blue(), 40));
    p.drawPath(s);
    p.setPen(QPen(c, 1, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < waves; ++i) {
        const qreal r = 2 + i * 2.3;
        p.drawArc(QRectF(at.x() + 6.5 - r, at.y() - r, 2 * r, 2 * r), -55 * 16, 110 * 16);
    }
}

static void speaker(QPainter &p, const QPointF &at, int waves, const QColor &c)
{
    QPainterPath s;
    s.moveTo(at.x(), at.y() - 2);
    s.lineTo(at.x() + 2.5, at.y() - 2);
    s.lineTo(at.x() + 6, at.y() - 5);
    s.lineTo(at.x() + 6, at.y() + 5);
    s.lineTo(at.x() + 2.5, at.y() + 2);
    s.lineTo(at.x(), at.y() + 2);
    s.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(s);
    p.setPen(QPen(c, 1.1, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < waves; ++i) {
        const qreal r = 3 + i * 2.6;
        p.drawArc(QRectF(at.x() + 5 - r + 2, at.y() - r, 2 * r, 2 * r), -50 * 16, 100 * 16);
    }
}

static void metalKnob(QPainter &p, const QPointF &c)
{
    const qreal x = c.x();
    const QRectF k(x - 8, c.y() - 8, 16, 16);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 45));
    p.drawEllipse(k.translated(0, 1).adjusted(-0.3, -0.3, 0.3, 0.3));
    QConicalGradient cg(k.center(), -15);
    const struct { qreal at; int v; } stops[] = {
        {0.00, 196}, {0.13, 200}, {0.22, 245}, {0.27, 255}, {0.33, 232}, {0.42, 199},
        {0.50, 194}, {0.63, 200}, {0.72, 245}, {0.77, 255}, {0.83, 232}, {0.92, 199}, {1.00, 196},
    };
    for (const auto &st : stops)
        cg.setColorAt(st.at, QColor(st.v, st.v, st.v));
    p.setPen(QPen(QColor(104, 104, 104), 0.9));
    p.setBrush(cg);
    p.drawEllipse(k.adjusted(0.45, 0.45, -0.45, -0.45));
}

void VolumeSlider::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Theme::dark();
    const QColor ic = dark ? QColor(200, 200, 200) : QColor(70, 70, 70);
    const QRectF t = track();
    if (!Theme::mavericks() && !dark) {
        speakerOutline(p, QPointF(7.5, height() / 2.0), 1, QColor(72, 72, 72));
        speakerOutline(p, QPointF(width() - 12.5, height() / 2.0), 3, QColor(72, 72, 72));
    } else if (!Theme::mavericks()) {
        speaker(p, QPointF(3, height() / 2.0), 0, ic);
        speaker(p, QPointF(width() - 17, height() / 2.0), 3, ic);
    } else if (!Theme::mojave() && !dark) {
        const QRectF g(0.5, t.top(), width() - 1, 9);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 220));
        p.drawRoundedRect(g.translated(0, 0.5), 4.5, 4.5);
        QLinearGradient gg(g.topLeft(), g.bottomLeft());
        gg.setColorAt(0, QColor(75, 75, 75));
        gg.setColorAt(0.08, QColor(112, 112, 112));
        gg.setColorAt(0.45, QColor(155, 155, 155));
        gg.setColorAt(0.85, QColor(172, 172, 172));
        gg.setColorAt(1, QColor(131, 131, 131));
        p.setBrush(gg);
        p.drawRoundedRect(g, 4.5, 4.5);
        const qreal x = t.left() + m_value * t.width();
        metalKnob(p, QPointF(x, t.center().y()));
        return;
    } else {
        const QRectF line(t.left(), t.center().y() - 1.5, t.width(), 3);
        const qreal x = t.left() + m_value * t.width();
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor(90, 90, 90) : QColor(196, 196, 196));
        p.drawRoundedRect(line, 1.5, 1.5);
        p.setBrush(dark ? QColor(200, 200, 200) : QColor(100, 100, 100));
        p.drawRoundedRect(QRectF(line.left(), line.top(), x - line.left(), line.height()), 1.5, 1.5);
        const QRectF k(x - 7.5, t.center().y() - 7.5, 15, 15);
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawEllipse(k.translated(0, 0.8));
        QLinearGradient kg(k.topLeft(), k.bottomLeft());
        kg.setColorAt(0, dark ? QColor(170, 170, 170) : Qt::white);
        kg.setColorAt(1, dark ? QColor(130, 130, 130) : QColor(236, 236, 236));
        p.setPen(QPen(dark ? QColor(40, 40, 40) : QColor(160, 160, 160), 0.8));
        p.setBrush(kg);
        p.drawEllipse(k);
        return;
    }
    if (!dark) {
        const QRectF g(t.left() - 8, t.center().y() - 5, t.width() + 16, 10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 150));
        p.drawRoundedRect(g.translated(0, 0.8), 5, 5);
        QLinearGradient gg(g.topLeft(), g.bottomLeft());
        gg.setColorAt(0, QColor(80, 80, 80));
        gg.setColorAt(0.12, QColor(100, 100, 100));
        gg.setColorAt(0.3, QColor(124, 124, 124));
        gg.setColorAt(0.6, QColor(138, 138, 138));
        gg.setColorAt(0.9, QColor(150, 150, 150));
        gg.setColorAt(1, QColor(138, 138, 138));
        p.setBrush(gg);
        p.drawRoundedRect(g, 5, 5);
        metalKnob(p, QPointF(t.left() + m_value * t.width(), g.center().y()));
        return;
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, dark ? 25 : 150));
    p.drawRoundedRect(t.translated(0, 1), 2.5, 2.5);
    QLinearGradient g(t.topLeft(), t.bottomLeft());
    g.setColorAt(0, dark ? QColor(15, 15, 15) : QColor(85, 85, 85));
    g.setColorAt(1, dark ? QColor(40, 40, 40) : QColor(135, 135, 135));
    p.setBrush(g);
    p.drawRoundedRect(t, 2.5, 2.5);
    const QPointF c(t.left() + m_value * t.width(), t.center().y());
    const QRectF k(c.x() - 7, c.y() - 7, 14, 14);
    p.setBrush(QColor(0, 0, 0, 60));
    p.drawEllipse(k.translated(0, 1));
    QLinearGradient kg(k.topLeft(), k.bottomLeft());
    kg.setColorAt(0, dark ? QColor(140, 140, 145) : Qt::white);
    kg.setColorAt(1, dark ? QColor(80, 80, 84) : QColor(190, 190, 190));
    p.setPen(QPen(dark ? QColor(20, 20, 20) : QColor(105, 105, 105), 0.8));
    p.setBrush(kg);
    p.drawEllipse(k);
}

void VolumeSlider::setFromX(qreal x)
{
    const QRectF t = track();
    m_value = float(qBound<qreal>(0, (x - t.left()) / t.width(), 1));
    update();
    emit changed(m_value);
}

void VolumeSlider::mousePressEvent(QMouseEvent *e)
{
    setFromX(e->position().x());
}

void VolumeSlider::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton)
        setFromX(e->position().x());
}

void VolumeSlider::wheelEvent(QWheelEvent *e)
{
    m_value = qBound(0.f, m_value + (e->angleDelta().y() > 0 ? 0.05f : -0.05f), 1.f);
    update();
    emit changed(m_value);
}

void VolumeSlider::setValue(float v)
{
    m_value = qBound(0.f, v, 1.f);
    update();
}

Lcd::Lcd(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(48);
    setMaximumWidth(520);
    m_cycle.setInterval(3500);
    connect(&m_cycle, &QTimer::timeout, this, [this] {
        m_line = (m_line + 1) % 2;
        update();
    });
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    connect(&Library::instance(), &Library::trackChanged, this, [this](int id) {
        if (id == m_track)
            update();
    });
}

QString Lcd::time(qint64 ms)
{
    const qint64 s = ms / 1000;
    if (s >= 3600)
        return QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QRectF Lcd::bar() const
{
    if (Theme::mavericks() && !Theme::mojave() && !Theme::dark()) {
        const qreal x0 = height() + 59;
        return QRectF(x0, 35.5, width() - x0 - 104, 6.5);
    }
    if (Theme::mavericks()) {
        const qreal x0 = height() + 56;
        return QRectF(x0, 33, width() - x0 - 56, 8);
    }
    return QRectF(62, height() - 16.5, width() - 124, 8);
}

QRectF Lcd::rightTime() const
{
    if (Theme::mavericks())
        return QRectF(bar().right() + 2, 29, 48, 16);
    return QRectF(width() - 60, bar().center().y() - 8, 54, 16);
}

void Lcd::setTrack(int id)
{
    m_track = id;
    m_pos = 0;
    m_line = 0;
    if (id)
        m_cycle.start();
    else
        m_cycle.stop();
    update();
}

void Lcd::setPosition(qint64 ms)
{
    if (!m_dragging)
        m_pos = ms;
    update();
}

void Lcd::setDuration(qint64 ms)
{
    m_dur = ms;
    update();
}

void Lcd::setImport(const QString &file, int done, int total)
{
    m_importFile = file;
    m_importDone = done;
    m_importTotal = total;
    update();
}

void Lcd::setMessage(const QString &text)
{
    m_message = text;
    update();
}

static bool drawAppleArt(QPainter &p, const QString &name, const QPointF &c, qreal height, bool firstHalf = false,
                         qreal glassEdge = -1, const QColor &tint = QColor())
{
    static QString cachedDir;
    static QHash<QString, QImage> rawCache;
    const QString dir = Theme::themeDirectory();
    if (dir != cachedDir) {
        cachedDir = dir;
        rawCache.clear();
    }
    auto it = rawCache.constFind(name);
    if (it == rawCache.constEnd()) {
        QString ip;
        if (name == QLatin1String("panel-logo")) {
            ip = Theme::assetPath(QStringLiteral("panel-logo@2x.png"));
            if (ip.isEmpty())
                ip = Theme::assetPath(QStringLiteral("panel-logo.png"));
        } else {
            ip = Theme::assetPath(QStringLiteral("itunes/%1@2x.png").arg(name));
            if (ip.isEmpty())
                ip = Theme::assetPath(QStringLiteral("itunes/%1.png").arg(name));
        }
        it = rawCache.insert(name, ip.isEmpty() ? QImage() : QImage(ip));
    }
    if (it->isNull())
        return false;
    QImage img = *it;
    if (tint.isValid()) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter tp(&img);
        tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tp.fillRect(img.rect(), tint);
    }
    if (firstHalf)
        img = img.copy(0, 0, img.width() / 2, img.height());
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < a.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            if (qAlpha(line[x]) > 8)
                x0 = qMin(x0, x), x1 = qMax(x1, x), y0 = qMin(y0, y), y1 = qMax(y1, y);
    }
    if (x1 < 0)
        return false;
    const QRect src(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    const qreal k = height / src.height();
    const QRectF dst(c.x() - src.width() * k / 2, c.y() - height / 2, src.width() * k, height);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (glassEdge < 0) {
        p.drawImage(dst, a, src);
        p.restore();
        return true;
    }
    p.setCompositionMode(QPainter::CompositionMode_Multiply);
    p.drawImage(dst, a, src);
    p.setOpacity(0.2);
    p.drawImage(dst, a, src);
    p.setOpacity(1);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    QImage lift = a.copy(src);
    QPainter lp(&lift);
    lp.setCompositionMode(QPainter::CompositionMode_SourceIn);
    lp.fillRect(lift.rect(), QColor(255, 255, 255, 14));
    lp.end();
    p.setClipRect(QRectF(dst.left() - 1, dst.top() - 1, dst.width() + 2, glassEdge - dst.top() + 1));
    p.drawImage(dst, lift);
    p.restore();
    return true;
}

void Lcd::paintEvent(QPaintEvent *)
{
    m_upNextHit = QRectF();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Theme::dark();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -1.5);
    if (Theme::mavericks()) {
        paintMavericks(p, r);
        return;
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, dark ? 30 : 160));
    p.drawRoundedRect(r.translated(0, 1), 5, 5);
    p.setBrush(dark ? QColor(10, 10, 10) : QColor(98, 98, 98));
    p.drawRoundedRect(r, 5, 5);
    const QRectF face = r.adjusted(1, 1, -1, -1);
    QLinearGradient g(face.topLeft(), face.bottomLeft());
    if (dark) {
        const qreal e = 0.49;
        g.setColorAt(0, QColor(78, 80, 82));
        g.setColorAt(e, QColor(66, 68, 70));
        g.setColorAt(e + 0.001, QColor(52, 54, 56));
        g.setColorAt(1, QColor(62, 64, 66));
    } else {
        const qreal e = 0.49;
        g.setColorAt(0, QColor(237, 240, 226));
        g.setColorAt(e, QColor(231, 234, 214));
        g.setColorAt(e + 0.001, QColor(224, 227, 201));
        g.setColorAt(1, QColor(246, 248, 224));
    }
    p.setBrush(g);
    p.drawRoundedRect(face, 4, 4);
    QLinearGradient sh(face.topLeft(), QPointF(face.left(), face.top() + 4));
    sh.setColorAt(0, QColor(0, 0, 0, dark ? 90 : 45));
    sh.setColorAt(1, QColor(0, 0, 0, 0));
    p.setBrush(sh);
    p.drawRoundedRect(face, 4, 4);

    const QColor text = dark ? QColor(225, 225, 220) : QColor(40, 42, 38);
    const QColor soft = dark ? QColor(175, 175, 170) : QColor(80, 82, 76);
    auto drawBar = [&](qreal frac) {
        const QRectF b = bar();
        p.setPen(QPen(text, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(b, 4, 4);
        if (frac > 0) {
            QRectF fill = b.adjusted(1.5, 1.5, -1.5, -1.5);
            fill.setWidth(fill.width() * qBound<qreal>(0, frac, 1));
            p.setPen(Qt::NoPen);
            p.setBrush(text);
            p.drawRoundedRect(fill, 2.5, 2.5);
        }
    };

    if (m_importTotal > 0) {
        p.setFont(Theme::font(11, true));
        p.setPen(text);
        p.drawText(QRectF(0, height() - 44, width(), 15), Qt::AlignCenter, tr("Importing “%1”").arg(QFileInfo(m_importFile).completeBaseName()));
        p.setFont(Theme::font(11));
        p.setPen(soft);
        p.drawText(QRectF(0, height() - 31, width(), 14), Qt::AlignCenter, tr("%1 of %2").arg(m_importDone).arg(m_importTotal));
        drawBar(double(m_importDone) / m_importTotal);
        return;
    }
    const Track *t = Library::instance().track(m_track);
    if (!t) {
        if (!m_message.isEmpty()) {
            p.setFont(Theme::font(11));
            p.setPen(soft);
            p.drawText(face, Qt::AlignCenter, m_message);
        } else {
            const qreal h = qMin<qreal>(28, face.height() - 14);
            const QPointF c = face.center() + QPointF(0, 1);
            const qreal u = h / 28;
            if (!drawAppleArt(p, QStringLiteral("it10-apple"), c - QPointF(0, 1.75 * u - 0.5), 33.4 * u, false,
                              face.top() + face.height() * 0.49)) {
                drawAppleArt(p, QStringLiteral("panel-logo"), c - QPointF(0, 1.75 * u - 0.5), 31.0 * u, false,
                             face.top() + face.height() * 0.49,
                             dark ? QColor(150, 154, 146) : QColor(68, 72, 60));
            }
        }
        return;
    }
    const QFontMetrics fm(Theme::font(11, true));
    p.setFont(Theme::font(11, true));
    p.setPen(text);
    p.save();
    p.setClipRect(face.adjusted(1, 1, -1, -1));
    const qreal top = qMax<qreal>(face.top(), height() - 46.5);
    p.drawText(QRectF(10, top, width() - 20, 15), Qt::AlignCenter, fm.elidedText(t->displayTitle(), Qt::ElideRight, width() - 30));
    QString second = m_line == 0 ? t->artist : t->album;
    if (second.isEmpty())
        second = m_line == 0 ? t->album : t->artist;
    p.setFont(Theme::font(11));
    p.setPen(soft);
    p.drawText(QRectF(10, top + 12, width() - 20, 13), Qt::AlignCenter, QFontMetrics(Theme::font(11)).elidedText(second, Qt::ElideRight, width() - 30));
    const qint64 dur = m_dur > 0 ? m_dur : t->duration;
    p.setFont(Theme::font(10));
    p.setPen(text);
    p.drawText(QRectF(6, bar().center().y() - 8, 52, 16), Qt::AlignRight | Qt::AlignVCenter, time(m_pos));
    p.drawText(rightTime(), Qt::AlignLeft | Qt::AlignVCenter,
               m_remaining ? QStringLiteral("-") + time(qMax<qint64>(0, dur - m_pos)) : time(dur));
    const QRectF b = bar();
    p.setPen(QPen(text, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(b, 4, 4);
    const qreal frac = dur > 0 ? qBound<qreal>(0, double(m_pos) / dur, 1) : 0;
    const qreal x = b.left() + 2 + frac * (b.width() - 4);
    if (frac > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(text);
        p.drawRoundedRect(QRectF(b.left() + 1.5, b.top() + 1.5, x - b.left() - 1.5, b.height() - 3), 2.5, 2.5);
    }
    QPainterPath diamond;
    diamond.moveTo(x, b.top() - 1.5);
    diamond.lineTo(x + 5, b.center().y());
    diamond.lineTo(x, b.bottom() + 1.5);
    diamond.lineTo(x - 5, b.center().y());
    diamond.closeSubpath();
    p.setPen(QPen(dark ? QColor(30, 30, 30) : QColor(245, 245, 240), 1));
    p.setBrush(text);
    p.drawPath(diamond);
    p.restore();
}

void Lcd::paintMavericks(QPainter &p, const QRectF &r)
{
    const bool dark = Theme::dark();
    if (Theme::mojave()) {
        const QRectF full = QRectF(rect()).adjusted(0, -6, 0, 6);
        const QColor edge = dark ? QColor(24, 24, 26) : QColor(208, 208, 208);
        p.fillRect(full, dark ? QColor(40, 40, 43) : QColor(238, 238, 238));
        p.fillRect(QRectF(full.left(), full.top(), 1, full.height()), edge);
        p.fillRect(QRectF(full.right(), full.top(), 1, full.height()), edge);
    } else if (!Theme::mojave() && !dark) {
        const QImage lcd = musicImage(QStringLiteral("lcd"));
        if (!lcd.isNull() && lcd.width() >= 100) {
            const qreal cap = 16.0;
            const int srcCap = qRound(cap * lcd.devicePixelRatio());
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(QRectF(r.left(), r.top(), cap, r.height()), lcd,
                        QRect(0, 0, srcCap, lcd.height()));
            p.drawImage(QRectF(r.left() + cap, r.top(), r.width() - 2 * cap, r.height()), lcd,
                        QRect(srcCap, 0, lcd.width() - 2 * srcCap, lcd.height()));
            p.drawImage(QRectF(r.right() - cap, r.top(), cap, r.height()), lcd,
                        QRect(lcd.width() - srcCap, 0, srcCap, lcd.height()));
            p.restore();
        } else if (Library::instance().track(m_track)) {
            QLinearGradient rim(r.topLeft(), r.bottomLeft());
            rim.setColorAt(0, QColor(104, 107, 113));
            rim.setColorAt(0.15, QColor(139, 141, 145));
            rim.setColorAt(1, QColor(170, 172, 176));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 170));
            p.drawRoundedRect(r.translated(0, 1), 3, 3);
            p.setBrush(rim);
            p.drawRoundedRect(r, 3, 3);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, QColor(160, 163, 172));
            g.setColorAt(0.5, QColor(193, 196, 199));
            g.setColorAt(1, QColor(235, 238, 239));
            p.setBrush(g);
            p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 2.5, 2.5);
            QRadialGradient glow(QPointF(r.center().x(), r.top()), r.width() * 0.42);
            glow.setColorAt(0, QColor(255, 255, 255, 64));
            glow.setColorAt(0.6, QColor(255, 255, 255, 30));
            glow.setColorAt(1, QColor(255, 255, 255, 0));
            p.save();
            p.scale(1, 1);
            QTransform tr;
            tr.translate(r.center().x(), r.top());
            tr.scale(1, 2.2 * r.height() / r.width());
            tr.translate(-r.center().x(), -r.top());
            glow.setCenter(r.center().x(), r.top());
            p.setBrush(glow);
            p.setClipRect(r.adjusted(1, 1, -1, -1));
            p.setTransform(tr, true);
            p.drawEllipse(QPointF(r.center().x(), r.top()), r.width() * 0.42, r.width() * 0.42);
            p.restore();
        } else {
            p.setPen(QPen(QColor(168, 168, 168), 1));
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, QColor(250, 250, 250));
            g.setColorAt(1, QColor(232, 232, 232));
            p.setBrush(g);
            p.drawRoundedRect(r, 3, 3);
        }
    } else {
    p.setPen(QPen(dark ? QColor(20, 20, 20) : QColor(168, 168, 168), 1));
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, dark ? QColor(70, 70, 70) : QColor(250, 250, 250));
    g.setColorAt(1, dark ? QColor(56, 56, 56) : QColor(232, 232, 232));
    p.setBrush(g);
    p.drawRoundedRect(r, 3, 3);
    }
    const QColor text = dark ? QColor(230, 230, 230) : QColor(40, 40, 40);
    const QColor soft = dark ? QColor(170, 170, 170) : QColor(96, 96, 96);
    const Track *t = Library::instance().track(m_track);
    if (m_importTotal > 0 || !t) {
        p.setFont(Theme::font(11));
        p.setPen(soft);
        if (m_importTotal > 0) {
            p.drawText(QRectF(0, 6, width(), 15), Qt::AlignCenter, tr("Importing “%1”").arg(QFileInfo(m_importFile).completeBaseName()));
            p.drawText(QRectF(0, 21, width(), 14), Qt::AlignCenter, tr("%1 of %2").arg(m_importDone).arg(m_importTotal));
        } else if (!m_message.isEmpty()) {
            p.drawText(r, Qt::AlignCenter, m_message);
        } else {
            p.setPen(Qt::NoPen);
            const bool v12 = Theme::mojave();
            const qreal u = v12 ? 0.95 : 0.85;
            const QPointF ac = r.center() + QPointF(0, (v12 ? 1.5 : 2) - 1.75 * u);
            if (v12) {
                const QString primary = dark ? QStringLiteral("moj-lcd-logo-dark") : QStringLiteral("moj-lcd-logo");
                const QString legacy = dark ? QStringLiteral("moj-lcd-apple-dark") : QStringLiteral("moj-lcd-apple");
                if (!drawAppleArt(p, primary, ac, 31.5 * u, true))
                    drawAppleArt(p, legacy, ac, 31.5 * u, true);
            } else if (!drawAppleArt(p, QStringLiteral("it11-apple"), ac, 31.5 * u, false, -1,
                                         dark ? QColor(150, 150, 152) : QColor())) {
                if (dark) {
                    drawAppleArt(p, QStringLiteral("panel-logo"), ac + QPointF(0, -0.8), 26.5 * u, false, -1,
                                 QColor(0, 0, 0, 110));
                    drawAppleArt(p, QStringLiteral("panel-logo"), ac, 26.5 * u, false, -1,
                                 QColor(152, 152, 155));
                } else {
                    drawAppleArt(p, QStringLiteral("panel-logo"), ac + QPointF(0, 0.8), 26.5 * u, false, -1,
                                 QColor(255, 255, 255, 175));
                    drawAppleArt(p, QStringLiteral("panel-logo"), ac, 26.5 * u, false, -1,
                                 QColor(72, 74, 78));
                }
            }
        }
        return;
    }
    const bool it11 = !Theme::mojave() && !dark;
    if (it11) {
        paintIt11Track(p, r, *t);
        return;
    }
    const qreal side = r.height() - 2;
    const QRectF art(r.left() + 1, r.top() + 1, side, side);
    p.drawPixmap(art.toRect(), Library::instance().artwork(*t, int(side * 2)));
    const qreal x0 = art.right() + 8, w = r.right() - x0 - 8;
    QFont bf = Theme::font(12);
    p.setFont(bf);
    p.setPen(text);
    p.drawText(QRectF(x0, 3, w, 15), Qt::AlignCenter, QFontMetrics(bf).elidedText(t->displayTitle(), Qt::ElideRight, int(w)));
    QString second = t->artist;
    if (!t->album.isEmpty())
        second += (second.isEmpty() ? QString() : QStringLiteral(" \u2014 ")) + t->album;
    p.setFont(Theme::font(11));
    p.setPen(soft);
    p.drawText(QRectF(x0, 17, w, 14), Qt::AlignCenter, QFontMetrics(Theme::font(11)).elidedText(second, Qt::ElideRight, int(w)));
    const qint64 dur = m_dur > 0 ? m_dur : t->duration;
    p.setFont(Theme::font(10));
    p.setPen(text);
    const QRectF b = bar();
    p.drawText(QRectF(b.left() - 44, b.top() - 4, 40, 16), Qt::AlignRight | Qt::AlignVCenter, time(m_pos));
    p.drawText(QRectF(b.right() + 4, b.top() - 4, 44, 16), Qt::AlignLeft | Qt::AlignVCenter,
               m_remaining ? QStringLiteral("-") + time(qMax<qint64>(0, dur - m_pos)) : time(dur));
    const QRectF line(b.left(), b.center().y() - 1.5, b.width(), 3);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(100, 100, 100) : QColor(206, 206, 206));
    p.drawRoundedRect(line, 1.5, 1.5);
    const qreal frac = dur > 0 ? qBound<qreal>(0, double(m_pos) / dur, 1) : 0;
    const qreal x = line.left() + frac * line.width();
    p.setBrush(dark ? QColor(200, 200, 200) : QColor(110, 110, 110));
    p.drawRoundedRect(QRectF(line.left(), line.top(), x - line.left(), line.height()), 1.5, 1.5);
    p.setBrush(dark ? QColor(220, 220, 220) : QColor(90, 90, 90));
    p.drawRect(QRectF(x - 1, line.top() - 2.5, 2, line.height() + 5));
}

static void repeatGlyph(QPainter &p, const QPointF &c, const QColor &col)
{
    p.save();
    p.translate(c);
    p.scale(0.85, 0.85);
    p.translate(-c);
    p.setPen(QPen(col, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath a;
    a.moveTo(c.x() - 6, c.y() + 1);
    a.lineTo(c.x() - 6, c.y() - 1);
    a.quadTo(c.x() - 6, c.y() - 4, c.x() - 3, c.y() - 4);
    a.lineTo(c.x() + 4, c.y() - 4);
    QPainterPath b;
    b.moveTo(c.x() + 6, c.y() - 1);
    b.lineTo(c.x() + 6, c.y() + 1);
    b.quadTo(c.x() + 6, c.y() + 4, c.x() + 3, c.y() + 4);
    b.lineTo(c.x() - 4, c.y() + 4);
    p.drawPath(a);
    p.drawPath(b);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    QPolygonF h1{{c.x() + 3, c.y() - 7.2}, {c.x() + 7.2, c.y() - 4}, {c.x() + 3, c.y() - 0.8}};
    QPolygonF h2{{c.x() - 3, c.y() + 0.8}, {c.x() - 7.2, c.y() + 4}, {c.x() - 3, c.y() + 7.2}};
    p.drawPolygon(h1);
    p.drawPolygon(h2);
    p.restore();
}

static void shuffleGlyph(QPainter &p, const QPointF &c, const QColor &col)
{
    p.save();
    p.translate(c);
    p.scale(0.85, 0.85);
    p.translate(-c);
    p.setPen(QPen(col, 1.7, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath a;
    a.moveTo(c.x() - 8, c.y() - 4);
    a.lineTo(c.x() - 4.5, c.y() - 4);
    a.cubicTo(c.x() - 1, c.y() - 4, c.x(), c.y() + 4, c.x() + 4, c.y() + 4);
    a.lineTo(c.x() + 5, c.y() + 4);
    QPainterPath b;
    b.moveTo(c.x() - 8, c.y() + 4);
    b.lineTo(c.x() - 4.5, c.y() + 4);
    b.cubicTo(c.x() - 1, c.y() + 4, c.x(), c.y() - 4, c.x() + 4, c.y() - 4);
    b.lineTo(c.x() + 5, c.y() - 4);
    p.drawPath(a);
    p.drawPath(b);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    for (qreal y : {c.y() - 4, c.y() + 4})
        p.drawPolygon(QPolygonF{{c.x() + 4.5, y - 3.4}, {c.x() + 8.5, y}, {c.x() + 4.5, y + 3.4}});
    p.restore();
}

static void upNextGlyph(QPainter &p, const QPointF &c, const QColor &col)
{
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    QFont f = Theme::font(5.5, true);
    for (int i = 0; i < 3; ++i) {
        const qreal y = c.y() - 6 + i * 6;
        p.drawRoundedRect(QRectF(c.x() - 4, y - 1.6, 13, 3.2), 1, 1);
        p.setFont(f);
        p.setPen(col);
        p.drawText(QRectF(c.x() - 10, y - 4, 5, 8), Qt::AlignCenter, QString::number(i + 1));
        p.setPen(Qt::NoPen);
    }
    p.restore();
}

void Lcd::paintIt11Track(QPainter &p, const QRectF &r, const Track &t)
{
    const qreal side = r.height() - 3;
    const QRectF art(r.left() + 10, r.top() + 3, side, side);
    p.drawPixmap(art.toRect(), Library::instance().artwork(t, int(side * 2)));
    const QRectF b = bar();
    const qreal x0 = art.right() + 8, x1 = r.right() - 52;
    const QColor ink(38, 38, 38), grey(74, 74, 76), glyph(58, 58, 60);
    auto hv = [](qreal px) { QFont f = Theme::font(px); f.setFamily(Theme::helveticaFamily()); return f; };
    QFont tf = hv(13);
    p.setFont(tf);
    p.setPen(ink);
    const QString title = QFontMetrics(tf).elidedText(t.displayTitle(), Qt::ElideRight, int(x1 - x0));
    p.drawText(QRectF(x0, 3, x1 - x0, 17), Qt::AlignCenter, title);
    p.drawText(QRectF(x0 + 0.35, 3, x1 - x0, 17), Qt::AlignCenter, title);
    QString second = t.artist;
    if (!t.album.isEmpty())
        second += (second.isEmpty() ? QString() : QStringLiteral(" \u2014 ")) + t.album;
    QFont sf = hv(12);
    p.setFont(sf);
    p.setPen(grey);
    p.drawText(QRectF(x0, 17.5, x1 - x0, 15), Qt::AlignCenter, QFontMetrics(sf).elidedText(second, Qt::ElideRight, int(x1 - x0)));
    const qint64 dur = m_dur > 0 ? m_dur : t.duration;
    QFont tm = hv(11);
    tm.setBold(true);
    p.setFont(tm);
    p.setPen(ink);
    p.drawText(QRectF(b.left() - 44, b.center().y() - 8, 40, 16), Qt::AlignRight | Qt::AlignVCenter, time(m_pos));
    p.drawText(QRectF(b.right() + 5, b.center().y() - 8, 44, 16), Qt::AlignLeft | Qt::AlignVCenter,
               m_remaining ? QStringLiteral("-") + time(qMax<qint64>(0, dur - m_pos)) : time(dur));
    repeatGlyph(p, QPointF(b.left() - 37, b.center().y()), glyph);
    shuffleGlyph(p, QPointF(b.right() + 43, b.center().y()), glyph);
    const QImage upNextImg = musicImage(QStringLiteral("up-next"));
    if (!upNextImg.isNull()) {
        const QSizeF sz = upNextImg.deviceIndependentSize();
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QPointF(qRound(r.right() - 30 - sz.width() / 2.0),
                            qRound(r.center().y() - sz.height() / 2.0)),
                    upNextImg);
        p.restore();
    } else {
        upNextGlyph(p, QPointF(r.right() - 30, r.center().y()), glyph);
    }
    m_upNextHit = QRectF(r.right() - 44, r.top(), 30, r.height());
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 230));
    p.drawRoundedRect(b.translated(0, 0.8), b.height() / 2, b.height() / 2);
    QLinearGradient rim(b.topLeft(), b.bottomLeft());
    rim.setColorAt(0, QColor(100, 100, 102));
    rim.setColorAt(1, QColor(160, 160, 162));
    p.setBrush(rim);
    p.drawRoundedRect(b, b.height() / 2, b.height() / 2);
    QLinearGradient in(b.topLeft(), b.bottomLeft());
    in.setColorAt(0, QColor(167, 169, 171));
    in.setColorAt(1, QColor(207, 209, 211));
    p.setBrush(in);
    p.drawRoundedRect(b.adjusted(0.6, 0.6, -0.6, -0.6), b.height() / 2 - 0.6, b.height() / 2 - 0.6);
    const qreal frac = dur > 0 ? qBound<qreal>(0, double(m_pos) / dur, 1) : 0;
    const qreal x = b.left() + 2.5 + frac * (b.width() - 5);
    const QRectF k(x - 2.5, b.center().y() - 6, 5, 12);
    QLinearGradient kg(k.topLeft(), k.bottomLeft());
    kg.setColorAt(0, QColor(255, 255, 255));
    kg.setColorAt(1, QColor(226, 226, 226));
    p.setPen(QPen(QColor(92, 92, 92), 0.7));
    p.setBrush(kg);
    p.drawRoundedRect(k, 2.5, 2.5);
}

void Lcd::mousePressEvent(QMouseEvent *e)
{
    if (!m_track)
        return;
    if (m_upNextHit.contains(e->position())) {
        emit upNextClicked(mapToGlobal(QPoint(int(m_upNextHit.center().x()), height())));
        return;
    }
    if (rightTime().contains(e->position())) {
        m_remaining = !m_remaining;
        update();
        return;
    }
    if (bar().adjusted(-4, -5, 4, 5).contains(e->position())) {
        m_dragging = true;
        mouseMoveEvent(e);
        return;
    }
    emit clicked();
}

void Lcd::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging)
        return;
    const QRectF b = bar();
    const qint64 dur = m_dur > 0 ? m_dur : (Library::instance().track(m_track) ? Library::instance().track(m_track)->duration : 0);
    m_pos = qint64(qBound<qreal>(0, (e->position().x() - b.left()) / b.width(), 1) * dur);
    update();
}

void Lcd::mouseReleaseEvent(QMouseEvent *)
{
    if (m_dragging) {
        m_dragging = false;
        emit seek(m_pos);
    }
}

void AirPlayButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF o(qRound((width() - 19) / 2.0), qRound(height() / 2.0 - 4.5));
    QPainterPath frame;
    frame.addRect(QRectF(o, QSizeF(19, 11.5)));
    QPainterPath inner;
    inner.addRect(QRectF(o + QPointF(2, 2), QSizeF(15, 7.5)));
    QPolygonF tri;
    tri << o + QPointF(9.5, 6) << o + QPointF(15.5, 13) << o + QPointF(3.5, 13);
    QPainterPath t;
    t.addPolygon(tri);
    t.closeSubpath();
    QPainterPath gap;
    QPolygonF wide;
    wide << o + QPointF(9.5, 4.3) << o + QPointF(17.6, 13.8) << o + QPointF(1.4, 13.8);
    gap.addPolygon(wide);
    frame = frame.subtracted(inner).subtracted(gap);
    const bool active = window()->isActiveWindow();
    const bool dark = Theme::dark();
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(0, 0, 0, 140) : QColor(255, 255, 255, 200));
    p.drawPath(frame.translated(0, 0.5));
    p.drawPath(t.translated(0, 0.5));
    const int top = dark
        ? (m_down ? 255 : active ? 215 : 135)
        : (m_down ? 20 : active ? 38 : 130);
    const int bottom = dark
        ? (m_down ? 225 : active ? 175 : 110)
        : (m_down ? 50 : active ? 85 : 160);
    QLinearGradient g(o, o + QPointF(0, 13));
    g.setColorAt(0, QColor(top, top, top));
    g.setColorAt(1, QColor(bottom, bottom, bottom));
    p.setBrush(g);
    p.drawPath(frame);
    p.drawPath(t);
}

void AirPlayButton::mouseReleaseEvent(QMouseEvent *e)
{
    m_down = false;
    update();
    if (rect().contains(e->position().toPoint()))
        emit clicked();
}
