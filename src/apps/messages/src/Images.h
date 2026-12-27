#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>

class QNetworkAccessManager;

class Images : public QObject {
    Q_OBJECT
public:
    static Images &instance();

    QImage get(const QString &url);
    bool has(const QString &url) const { return m_images.contains(url); }

    static QString avatarUrl(const QString &userId, const QString &guildId = QString(), int size = 64);
    static QString guildIconUrl(const QString &guildId, int size = 64);
    static QString channelIconUrl(const QString &channelId, int size = 64);
    static QString emojiUrl(const QString &emojiId, bool animated = false, int size = 48);
    static QString stickerUrl(const QString &id, int format);
    static QString thumbUrl(const QString &proxyUrl, int w, int h);

    static QImage avatar(const QString &userId, const QString &guildId, int px, qreal dpr);
    static QImage initials(const QString &text, int px, qreal dpr, const QColor &bg);

signals:
    void loaded(const QString &url);

private:
    Images();
    QNetworkAccessManager *m_net;
    QHash<QString, QImage> m_images;
    QSet<QString> m_inflight, m_failed;
    QHash<QString, QImage> m_rounded;
};
