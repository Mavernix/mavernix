#include "AquaArt.h"
#include "AquaTheme.h"

#include <QPainter>
#include <QPixmap>

#include <algorithm>

namespace Aqua {
static QImage load(const QString &file)
{
    if (file.isEmpty())
        return {};
    QImage image(file);
    if (image.isNull())
        return image;
    image.setDevicePixelRatio(1);
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

static QString file(const QString &name, bool twice)
{
    return Theme::assetPath(QStringLiteral("aqua/art/%1%2.png").arg(name, twice ? QStringLiteral("@2x") : QString()));
}

QImage artImage(const QString &name)
{
    const QImage big = load(file(name, true));
    return big.isNull() ? load(file(name, false)) : big;
}

QIcon artIcon(const QString &name)
{
    QIcon icon;
    for (bool twice : {false, true}) {
        const QImage image = load(file(name, twice));
        if (!image.isNull())
            icon.addPixmap(QPixmap::fromImage(image));
    }
    return icon;
}

static QImage filled(const QImage &art, const QBrush &brush)
{
    QImage out = art;
    QPainter q(&out);
    q.setCompositionMode(QPainter::CompositionMode_SourceIn);
    q.fillRect(out.rect(), brush);
    return out;
}

Segmented::Glyph artGlyph(const QString &name, const Segmented::Glyph &fallback)
{
    const QImage big = load(file(name, true));
    const QImage art = big.isNull() ? load(file(name, false)) : big;
    if (art.isNull())
        return fallback;
    const qreal scale = big.isNull() ? 1 : 2;
    return [art, scale](QPainter &p, const QRectF &r, const QColor &c) {
        QSizeF size(art.width() / scale, art.height() / scale);
        const qreal fit = std::min({1.0, (r.width() - 2) / size.width(), (r.height() - 2) / size.height()});
        size *= fit;
        const QRectF target(qRound(r.center().x() - size.width() / 2), qRound(r.center().y() - size.height() / 2),
                            size.width(), size.height());
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(target, filled(art, c));
        p.restore();
    };
}

QIcon artTemplateIcon(const QString &name, const QColor &color, bool engraved)
{
    QIcon icon;
    for (bool twice : {false, true}) {
        const QImage art = load(file(name, twice));
        if (art.isNull())
            continue;
        const int step = twice ? 2 : 1;
        for (bool selected : {false, true}) {
            QImage out(art.size(), QImage::Format_ARGB32_Premultiplied);
            out.fill(Qt::transparent);
            QPainter q(&out);
            if (engraved || selected)
                q.drawImage(QPoint(0, step), filled(art, selected ? QColor(0, 0, 0, 90) : QColor(255, 255, 255, 170)));
            q.drawImage(QPoint(0, 0), filled(art, selected ? QColor(Qt::white) : color));
            q.end();
            icon.addPixmap(QPixmap::fromImage(out), selected ? QIcon::Selected : QIcon::Normal);
        }
    }
    return icon;
}
}
