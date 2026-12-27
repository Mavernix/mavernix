#pragma once

#include "Types.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>

class Store : public QObject {
    Q_OBJECT
public:
    static Store &instance();

    struct Folder {
        QString name;
        int color = 0;
        QStringList guildIds;
    };
    struct ListRow {
        QString groupId;
        int count = 0;
        QString userId;
    };

    void clear();
    void handleDispatch(const QString &type, const QJsonObject &d);

    void upsertUser(const QJsonObject &u);
    Channel parseChannel(const QJsonObject &o, const QString &guildId);
    Message parseMessage(const QJsonObject &o);
    void upsertMember(const QString &guildId, const QJsonObject &m);

    const QVector<Message> &messages(const QString &channelId) const;
    const Message *message(const QString &channelId, const QString &id) const;
    void setHistory(const QString &channelId, const QJsonArray &arr, bool older, bool around = false);
    bool historyLoaded(const QString &channelId) const { return m_historyLoaded.contains(channelId); }
    bool historyComplete(const QString &channelId) const { return m_historyComplete.contains(channelId); }
    void addLocalMessage(const Message &m);
    void insertMessage(const Message &m, bool notify);
    void markFailed(const QString &channelId, const QString &nonce);
    void removeMessage(const QString &channelId, const QString &id);
    void toggleLocalReaction(const QString &channelId, const QString &messageId, const Reaction &r, bool add, const QString &userId);

    User user(const QString &id) const { return m_users.value(id); }
    bool hasUser(const QString &id) const { return m_users.contains(id); }
    const QHash<QString, User> &users() const { return m_users; }
    Guild guild(const QString &id) const { return m_guilds.value(id); }
    Guild *guildPtr(const QString &id) { auto it = m_guilds.find(id); return it == m_guilds.end() ? nullptr : &*it; }
    const QHash<QString, Guild> &guilds() const { return m_guilds; }
    Channel channel(const QString &id) const { return m_channels.value(id); }
    bool hasChannel(const QString &id) const { return m_channels.contains(id); }
    QStringList orderedGuilds() const;
    QVector<Folder> folders() const;
    QStringList privateChannels() const;
    QStringList guildChannels(const QString &guildId) const;
    QStringList threadsOf(const QString &channelId) const;
    Member member(const QString &guildId, const QString &userId) const;
    bool hasMember(const QString &guildId, const QString &userId) const;
    const QHash<QString, Member> members(const QString &guildId) const { return m_members.value(guildId); }
    const QVector<ListRow> memberList(const QString &guildId) const { return m_memberList.value(guildId); }

    QString displayName(const QString &userId, const QString &guildId = QString()) const;
    int roleColor(const QString &userId, const QString &guildId) const;
    QString channelTitle(const QString &channelId) const;
    quint64 permissions(const QString &channelId) const;
    bool can(const QString &channelId, quint64 perm) const { return (permissions(channelId) & perm) == perm; }

    bool isUnread(const QString &channelId) const;
    int mentionCount(const QString &channelId) const;
    bool guildUnread(const QString &guildId) const;
    int guildMentions(const QString &guildId) const;
    bool isMuted(const QString &channelId) const;
    bool guildMuted(const QString &guildId) const;
    void setRead(const QString &channelId, const QString &messageId);
    QString readMarker(const QString &channelId) const { return m_readStates.value(channelId).lastMessageId; }
    int totalUnreadDMs() const;

    QString status(const QString &userId) const;
    QString activity(const QString &userId) const { return m_activities.value(userId); }
    QStringList typing(const QString &channelId) const;
    void setTyping(const QString &channelId, const QString &userId);
    const QHash<QString, int> &relationships() const { return m_relationships; }
    int relationship(const QString &userId) const { return m_relationships.value(userId); }

    User me() const { return m_me; }
    QString myStatus() const { return m_myStatus; }
    void setMyStatus(const QString &s);
    QString sessionUserId() const { return m_me.id; }
    bool ready() const { return m_ready; }

    void putGuild(const Guild &g) { m_guilds.insert(g.id, g); }
    void putChannel(const Channel &c);
    void putMember(const QString &guildId, const Member &m) { m_members[guildId].insert(m.userId, m); }
    void putUser(const User &u) { m_users.insert(u.id, u); }
    void putPresence(const QString &id, const QString &s) { m_presence.insert(id, s); }
    void putRelationship(const QString &id, int type) { m_relationships.insert(id, type); }
    void putReadState(const QString &channelId, const ReadState &r) { m_readStates.insert(channelId, r); }
    void setMe(const User &u) { m_me = u; m_users.insert(u.id, u); }
    void setReady() { m_ready = true; emit readyChanged(); }
    void setGuildOrder(const QVector<Folder> &f) { m_folders = f; }
    void setActivity(const QString &id, const QString &a) { m_activities.insert(id, a); }

signals:
    void readyChanged();
    void guildsChanged();
    void channelsChanged(const QString &guildId);
    void messagesReset(const QString &channelId);
    void messageAdded(const QString &channelId, const QString &messageId);
    void messageUpdated(const QString &channelId, const QString &messageId);
    void messageRemoved(const QString &channelId, const QString &messageId);
    void typingChanged(const QString &channelId);
    void presenceChanged(const QString &userId);
    void readStateChanged(const QString &channelId);
    void membersChanged(const QString &guildId);
    void relationshipsChanged();
    void meChanged();
    void pinsChanged(const QString &channelId);
    void incoming(const QString &channelId, const QString &messageId, bool mentioned);

private:
    Store();
    void parseReady(const QJsonObject &d);
    void parseGuild(const QJsonObject &g);
    void parseReadStates(const QJsonValue &v);
    void parseGuildSettings(const QJsonValue &v);
    void parseMemberListUpdate(const QJsonObject &d);
    void parsePresence(const QJsonObject &p);
    void updateMessage(const QJsonObject &o);
    void reaction(const QJsonObject &d, bool add);
    Message *findMessage(const QString &channelId, const QString &id);

    bool m_ready = false;
    User m_me;
    QString m_myStatus = QStringLiteral("online");
    QHash<QString, User> m_users;
    QHash<QString, Guild> m_guilds;
    QHash<QString, Channel> m_channels;
    QStringList m_private;
    QVector<Folder> m_folders;
    QHash<QString, QHash<QString, Member>> m_members;
    QHash<QString, QVector<ListRow>> m_memberList;
    QHash<QString, QVector<Message>> m_messages;
    QHash<QString, Message> m_refs;
    QSet<QString> m_historyLoaded, m_historyComplete;
    QHash<QString, ReadState> m_readStates;
    QHash<QString, MuteState> m_mutes;
    QHash<QString, QString> m_presence, m_activities;
    QHash<QString, int> m_relationships;
    QHash<QString, QHash<QString, qint64>> m_typing;
};
