#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Snowflake {
inline quint64 value(const QString &id) { return id.toULongLong(); }
inline bool less(const QString &a, const QString &b)
{
    if (a.size() != b.size())
        return a.size() < b.size();
    return a < b;
}
inline QDateTime time(const QString &id)
{
    return QDateTime::fromMSecsSinceEpoch(qint64((value(id) >> 22) + 1420070400000ULL));
}
QString fromTime(const QDateTime &t);
}

namespace ChannelType {
enum {
    GuildText = 0,
    DM = 1,
    GuildVoice = 2,
    GroupDM = 3,
    Category = 4,
    Announcement = 5,
    AnnouncementThread = 10,
    PublicThread = 11,
    PrivateThread = 12,
    Stage = 13,
    Directory = 14,
    Forum = 15,
    Media = 16,
};
inline bool isThread(int t) { return t == 10 || t == 11 || t == 12; }
inline bool isPrivate(int t) { return t == DM || t == GroupDM; }
inline bool isTextLike(int t) { return t == 0 || t == 1 || t == 3 || t == 5 || isThread(t) || t == 2 || t == 13; }
}

namespace Perm {
constexpr quint64 CreateInvite = 1ULL << 0;
constexpr quint64 Administrator = 1ULL << 3;
constexpr quint64 ManageChannels = 1ULL << 4;
constexpr quint64 AddReactions = 1ULL << 6;
constexpr quint64 ViewChannel = 1ULL << 10;
constexpr quint64 SendMessages = 1ULL << 11;
constexpr quint64 ManageMessages = 1ULL << 13;
constexpr quint64 AttachFiles = 1ULL << 15;
constexpr quint64 ReadHistory = 1ULL << 16;
constexpr quint64 Connect = 1ULL << 20;
constexpr quint64 SendInThreads = 1ULL << 38;
constexpr quint64 All = ~0ULL;
}

struct User {
    QString id, username, globalName, avatar, discriminator;
    bool bot = false;
    QString displayName() const { return globalName.isEmpty() ? username : globalName; }
    QString tag() const
    {
        return discriminator.isEmpty() || discriminator == QLatin1String("0") ? username
                                                                               : username + QLatin1Char('#') + discriminator;
    }
};

struct Role {
    QString id, name;
    int color = 0;
    int position = 0;
    quint64 permissions = 0;
    bool hoist = false;
};

struct Overwrite {
    QString id;
    int type = 0;
    quint64 allow = 0, deny = 0;
};

struct Member {
    QString userId, nick, avatar;
    QStringList roles;
};

struct Emoji {
    QString id, name;
    bool animated = false;
};

struct Guild {
    QString id, name, icon, ownerId;
    QVector<Role> roles;
    QStringList channelIds;
    QVector<Emoji> emojis;
    bool unavailable = false;
};

struct Channel {
    QString id, guildId, name, topic, parentId, lastMessageId, icon, ownerId;
    int type = 0;
    int position = 0;
    int rateLimit = 0;
    bool nsfw = false;
    bool archived = false;
    QStringList recipientIds;
    QVector<Overwrite> overwrites;
    QString lastPinTimestamp;
};

struct Attachment {
    QString id, filename, url, proxyUrl, contentType, description;
    int width = 0, height = 0;
    qint64 size = 0;
    bool spoiler = false;
    bool isImage() const;
    bool isVideo() const;
};

struct Embed {
    QString type, title, description, url, authorName, authorUrl, footer, providerName;
    QString imageUrl, thumbnailUrl, videoUrl;
    int imageW = 0, imageH = 0, thumbW = 0, thumbH = 0;
    int color = -1;
    struct Field {
        QString name, value;
        bool inlineField = false;
    };
    QVector<Field> fields;
};

struct Reaction {
    QString emojiId, emojiName;
    bool animated = false;
    int count = 0;
    bool me = false;
    QString key() const { return emojiId.isEmpty() ? emojiName : emojiName + QLatin1Char(':') + emojiId; }
};

struct Sticker {
    QString id, name;
    int format = 1;
};

struct Message {
    QString id, channelId, guildId, authorId, content, nonce;
    QString refMessageId, refChannelId;
    QString interactionUser, interactionName;
    QString threadId, threadName;
    QDateTime timestamp, edited;
    int type = 0;
    int flags = 0;
    bool pinned = false;
    bool mentionEveryone = false;
    bool tts = false;
    QStringList mentions, mentionRoles;
    QVector<Attachment> attachments;
    QVector<Embed> embeds;
    QVector<Reaction> reactions;
    QVector<Sticker> stickers;
    QString pollQuestion;
    QStringList pollAnswers;
    bool pending = false;
    bool failed = false;
    QString memberNick;
    bool isSystem() const { return !(type == 0 || type == 19 || type == 20 || type == 23 || type == 21); }
};

struct ReadState {
    QString lastMessageId;
    int mentions = 0;
};

struct MuteState {
    bool guildMuted = false;
    bool suppressEveryone = false;
    QHash<QString, bool> channelMuted;
};

namespace Relationship {
enum { None = 0, Friend = 1, Blocked = 2, Incoming = 3, Outgoing = 4 };
}
