#include "Images.h"
#include "Gateway.h"
#include "Store.h"

#include <QDir>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QUrlQuery>

Images &Images::instance()
{
    static Images i;
    return i;
}

Images::Images()
    : m_net(new QNetworkAccessManager(this))
{
    auto *cache = new QNetworkDiskCache(this);
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/images"));
    cache->setMaximumCacheSize(256LL * 1024 * 1024);
    m_net->setCache(cache);
}

QImage Images::get(const QString &url)
{
    if (url.isEmpty())
        return QImage();
    auto it = m_images.find(url);
    if (it != m_images.end())
        return *it;
    if (m_inflight.contains(url) || m_failed.contains(url))
        return QImage();
    m_inflight.insert(url);
    const QUrl u(url);
    if (u.isLocalFile()) {
        QImageReader r(u.toLocalFile());
        r.setAutoTransform(true);
        QImage img = r.read();
        m_inflight.remove(url);
        if (img.isNull()) {
            m_failed.insert(url);
            return QImage();
        }
        m_images.insert(url, img);
        return img;
    }
    QNetworkRequest req(u);
    req.setHeader(QNetworkRequest::UserAgentHeader, Gateway::userAgent());
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    QNetworkReply *r = m_net->get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, url] {
        r->deleteLater();
        m_inflight.remove(url);
        QImageReader reader(r);
        reader.setAutoTransform(true);
        QImage img = reader.read();
        if (img.isNull()) {
            m_failed.insert(url);
            return;
        }
        if (img.width() > 1200 || img.height() > 1200)
            img = img.scaled(1200, 1200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_images.insert(url, img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
        emit loaded(url);
    });
    return QImage();
}

QString Images::avatarUrl(const QString &userId, const QString &guildId, int size)
{
    const Store &st = Store::instance();
    if (!guildId.isEmpty()) {
        const Member m = st.member(guildId, userId);
        if (!m.avatar.isEmpty())
            return QStringLiteral("https://cdn.discordapp.com/guilds/%1/users/%2/avatars/%3.png?size=%4")
                .arg(guildId, userId, m.avatar)
                .arg(size);
    }
    const User u = st.user(userId);
    if (u.avatar.isEmpty()) {
        const int idx = int((Snowflake::value(userId) >> 22) % 6);
        return QStringLiteral("https://cdn.discordapp.com/embed/avatars/%1.png").arg(idx);
    }
    if (u.avatar.startsWith(QLatin1String("demo:")))
        return u.avatar;
    return QStringLiteral("https://cdn.discordapp.com/avatars/%1/%2.png?size=%3").arg(userId, u.avatar).arg(size);
}

QString Images::guildIconUrl(const QString &guildId, int size)
{
    const Guild g = Store::instance().guild(guildId);
    if (g.icon.isEmpty() || g.icon.startsWith(QLatin1String("demo:")))
        return g.icon;
    return QStringLiteral("https://cdn.discordapp.com/icons/%1/%2.png?size=%3").arg(guildId, g.icon).arg(size);
}

QString Images::channelIconUrl(const QString &channelId, int size)
{
    const Channel c = Store::instance().channel(channelId);
    if (c.icon.isEmpty())
        return QString();
    return QStringLiteral("https://cdn.discordapp.com/channel-icons/%1/%2.png?size=%3").arg(channelId, c.icon).arg(size);
}

QString Images::emojiUrl(const QString &emojiId, bool animated, int size)
{
    Q_UNUSED(animated)
    return QStringLiteral("https://cdn.discordapp.com/emojis/%1.png?size=%2").arg(emojiId).arg(size);
}

QString Images::stickerUrl(const QString &id, int format)
{
    return QStringLiteral("https://media.discordapp.net/stickers/%1.%2?size=160").arg(id, format == 4 ? QStringLiteral("gif") : QStringLiteral("png"));
}

QString Images::thumbUrl(const QString &proxyUrl, int w, int h)
{
    if (proxyUrl.isEmpty() || !proxyUrl.startsWith(QLatin1String("https://media.discordapp.net")))
        return proxyUrl;
    QUrl u(proxyUrl);
    QUrlQuery q(u);
    q.removeQueryItem(QStringLiteral("width"));
    q.removeQueryItem(QStringLiteral("height"));
    q.addQueryItem(QStringLiteral("width"), QString::number(w));
    q.addQueryItem(QStringLiteral("height"), QString::number(h));
    u.setQuery(q);
    return u.toString();
}

static QColor colorFor(const QString &key)
{
    static const QColor palette[] = {QColor(0x8e, 0x9a, 0xaf), QColor(0x7c, 0xa3, 0xc8), QColor(0x9f, 0xb3, 0x8f),
                                     QColor(0xc4, 0x9a, 0x8a), QColor(0xa9, 0x95, 0xc0), QColor(0xc2, 0xa8, 0x6f)};
    return palette[qHash(key) % 6];
}

QImage Images::initials(const QString &text, int px, qreal dpr, const QColor &bg)
{
    QImage img(QSize(px, px) * dpr, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(dpr);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, 0, px);
    g.setColorAt(0, bg.lighter(118));
    g.setColorAt(1, bg.darker(108));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(QRectF(0, 0, px, px), px * 0.12, px * 0.12);
    QFont f = p.font();
    f.setPixelSize(int(px * 0.42));
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    QString letters;
    for (const QString &w : text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        letters += w.at(0).toUpper();
        if (letters.size() == 2)
            break;
    }
    p.drawText(QRectF(0, 0, px, px), Qt::AlignCenter, letters);
    return img;
}

QImage Images::avatar(const QString &userId, const QString &guildId, int px, qreal dpr)
{
    Images &self = instance();
    const QString url = avatarUrl(userId, guildId, px * dpr > 64 ? 128 : 64);
    const QString key = url + QLatin1Char('#') + userId + QLatin1Char('@') + QString::number(px) + QLatin1Char('x') + QString::number(dpr);
    auto it = self.m_rounded.find(key);
    if (it != self.m_rounded.end())
        return *it;
    QImage src = url.startsWith(QLatin1String("demo:")) ? QImage() : self.get(url);
    QImage out(QSize(px, px) * dpr, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF r(0.5, 0.5, px - 1, px - 1);
    const qreal radius = px * 0.12;
    if (src.isNull()) {
        if (url.startsWith(QLatin1String("demo:"))) {
            const QString name = Store::instance().displayName(userId);
            p.drawImage(QRectF(0, 0, px, px), initials(name, px, dpr, colorFor(userId)));
        } else {
            QLinearGradient g(0, 0, 0, px);
            g.setColorAt(0, QColor(0xf4, 0xf4, 0xf4));
            g.setColorAt(1, QColor(0xd9, 0xd9, 0xd9));
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawRoundedRect(r, radius, radius);
            p.setBrush(QColor(0xb4, 0xb4, 0xb4));
            p.drawEllipse(QPointF(px / 2.0, px * 0.40), px * 0.19, px * 0.21);
            QPainterPath body;
            body.addEllipse(QPointF(px / 2.0, px * 1.02), px * 0.36, px * 0.36);
            QPainterPath clip;
            clip.addRoundedRect(r, radius, radius);
            p.drawPath(body.intersected(clip));
            p.end();
            return out;
        }
    } else {
        QPainterPath clip;
        clip.addRoundedRect(r, radius, radius);
        p.setClipPath(clip);
        p.drawImage(QRectF(0, 0, px, px), src);
        p.setClipping(false);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 50), 1));
    p.drawRoundedRect(r, radius, radius);
    p.end();
    self.m_rounded.insert(key, out);
    return out;
}
