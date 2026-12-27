#include "Store.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTimer>
#include <algorithm>

namespace {
QString str(const QJsonValue &v)
{
    if (v.isString())
        return v.toString();
    if (v.isDouble())
        return QString::number(qint64(v.toDouble()));
    return QString();
}
QDateTime isoTime(const QJsonValue &v)
{
    const QString s = v.toString();
    if (s.isEmpty())
        return QDateTime();
    QDateTime t = QDateTime::fromString(s, Qt::ISODateWithMs);
    if (!t.isValid())
        t = QDateTime::fromString(s, Qt::ISODate);
    return t.toLocalTime();
}
quint64 perms(const QJsonValue &v)
{
    return v.isString() ? v.toString().toULongLong() : quint64(v.toDouble());
}
QJsonArray entries(const QJsonValue &v)
{
    if (v.isArray())
        return v.toArray();
    return v.toObject().value(QLatin1String("entries")).toArray();
}
}

QString Snowflake::fromTime(const QDateTime &t)
{
    const quint64 ms = quint64(t.toMSecsSinceEpoch()) - 1420070400000ULL;
    return QString::number(ms << 22);
}

bool Attachment::isImage() const
{
    if (contentType.startsWith(QLatin1String("image/")))
        return true;
    const QString f = filename.toLower();
    return f.endsWith(QLatin1String(".png")) || f.endsWith(QLatin1String(".jpg")) || f.endsWith(QLatin1String(".jpeg"))
        || f.endsWith(QLatin1String(".gif")) || f.endsWith(QLatin1String(".webp"));
}

bool Attachment::isVideo() const
{
    return contentType.startsWith(QLatin1String("video/"));
}

Store &Store::instance()
{
    static Store s;
    return s;
}

Store::Store() = default;

void Store::clear()
{
    m_ready = false;
    m_me = User();
    m_users.clear();
    m_guilds.clear();
    m_channels.clear();
    m_private.clear();
    m_folders.clear();
    m_members.clear();
    m_memberList.clear();
    m_messages.clear();
    m_refs.clear();
    m_historyLoaded.clear();
    m_historyComplete.clear();
    m_readStates.clear();
    m_mutes.clear();
    m_presence.clear();
    m_activities.clear();
    m_relationships.clear();
    m_typing.clear();
}

void Store::upsertUser(const QJsonObject &u)
{
    const QString id = str(u.value(QLatin1String("id")));
    if (id.isEmpty())
        return;
    User &x = m_users[id];
    x.id = id;
    if (u.contains(QLatin1String("username")))
        x.username = u.value(QLatin1String("username")).toString();
    if (u.contains(QLatin1String("global_name")))
        x.globalName = u.value(QLatin1String("global_name")).toString();
    if (u.contains(QLatin1String("avatar")))
        x.avatar = u.value(QLatin1String("avatar")).toString();
    if (u.contains(QLatin1String("discriminator")))
        x.discriminator = u.value(QLatin1String("discriminator")).toString();
    if (u.contains(QLatin1String("bot")))
        x.bot = u.value(QLatin1String("bot")).toBool();
    if (id == m_me.id && !m_me.id.isEmpty())
        m_me = x;
}

Channel Store::parseChannel(const QJsonObject &o, const QString &guildId)
{
    Channel c;
    c.id = str(o.value(QLatin1String("id")));
    c.guildId = o.contains(QLatin1String("guild_id")) ? str(o.value(QLatin1String("guild_id"))) : guildId;
    c.type = o.value(QLatin1String("type")).toInt();
    c.name = o.value(QLatin1String("name")).toString();
    c.topic = o.value(QLatin1String("topic")).toString();
    c.parentId = str(o.value(QLatin1String("parent_id")));
    c.lastMessageId = str(o.value(QLatin1String("last_message_id")));
    c.position = o.value(QLatin1String("position")).toInt();
    c.rateLimit = o.value(QLatin1String("rate_limit_per_user")).toInt();
    c.nsfw = o.value(QLatin1String("nsfw")).toBool();
    c.icon = o.value(QLatin1String("icon")).toString();
    c.ownerId = str(o.value(QLatin1String("owner_id")));
    c.lastPinTimestamp = o.value(QLatin1String("last_pin_timestamp")).toString();
    c.archived = o.value(QLatin1String("thread_metadata")).toObject().value(QLatin1String("archived")).toBool();
    for (const QJsonValue &r : o.value(QLatin1String("recipients")).toArray()) {
        upsertUser(r.toObject());
        c.recipientIds << str(r.toObject().value(QLatin1String("id")));
    }
    for (const QJsonValue &r : o.value(QLatin1String("recipient_ids")).toArray())
        c.recipientIds << str(r);
    for (const QJsonValue &w : o.value(QLatin1String("permission_overwrites")).toArray()) {
        const QJsonObject wo = w.toObject();
        Overwrite ow;
        ow.id = str(wo.value(QLatin1String("id")));
        ow.type = wo.value(QLatin1String("type")).isString() ? (wo.value(QLatin1String("type")).toString() == QLatin1String("member") ? 1 : 0)
                                                             : wo.value(QLatin1String("type")).toInt();
        ow.allow = perms(wo.value(QLatin1String("allow")));
        ow.deny = perms(wo.value(QLatin1String("deny")));
        c.overwrites << ow;
    }
    return c;
}

void Store::putChannel(const Channel &c)
{
    const bool known = m_channels.contains(c.id);
    Channel merged = c;
    if (known) {
        const Channel &old = m_channels[c.id];
        if (merged.lastMessageId.isEmpty())
            merged.lastMessageId = old.lastMessageId;
        if (merged.recipientIds.isEmpty())
            merged.recipientIds = old.recipientIds;
    }
    m_channels.insert(c.id, merged);
    if (ChannelType::isPrivate(c.type)) {
        if (!m_private.contains(c.id))
            m_private << c.id;
    } else if (!c.guildId.isEmpty()) {
        if (Guild *g = guildPtr(c.guildId)) {
            if (!g->channelIds.contains(c.id))
                g->channelIds << c.id;
        }
    }
}

void Store::upsertMember(const QString &guildId, const QJsonObject &m)
{
    QJsonObject u = m.value(QLatin1String("user")).toObject();
    QString uid = str(u.value(QLatin1String("id")));
    if (uid.isEmpty())
        uid = str(m.value(QLatin1String("user_id")));
    if (uid.isEmpty())
        return;
    if (!u.isEmpty())
        upsertUser(u);
    Member &x = m_members[guildId][uid];
    x.userId = uid;
    if (m.contains(QLatin1String("nick")))
        x.nick = m.value(QLatin1String("nick")).toString();
    if (m.contains(QLatin1String("avatar")))
        x.avatar = m.value(QLatin1String("avatar")).toString();
    if (m.contains(QLatin1String("roles"))) {
        x.roles.clear();
        for (const QJsonValue &r : m.value(QLatin1String("roles")).toArray())
            x.roles << str(r);
    }
    if (m.contains(QLatin1String("presence")))
        parsePresence(m.value(QLatin1String("presence")).toObject());
}

static Embed parseEmbed(const QJsonObject &e)
{
    Embed x;
    x.type = e.value(QLatin1String("type")).toString();
    x.title = e.value(QLatin1String("title")).toString();
    x.description = e.value(QLatin1String("description")).toString();
    x.url = e.value(QLatin1String("url")).toString();
    x.color = e.contains(QLatin1String("color")) ? e.value(QLatin1String("color")).toInt() : -1;
    x.authorName = e.value(QLatin1String("author")).toObject().value(QLatin1String("name")).toString();
    x.authorUrl = e.value(QLatin1String("author")).toObject().value(QLatin1String("url")).toString();
    x.footer = e.value(QLatin1String("footer")).toObject().value(QLatin1String("text")).toString();
    x.providerName = e.value(QLatin1String("provider")).toObject().value(QLatin1String("name")).toString();
    const QJsonObject img = e.value(QLatin1String("image")).toObject();
    x.imageUrl = img.value(QLatin1String("proxy_url")).toString(img.value(QLatin1String("url")).toString());
    x.imageW = img.value(QLatin1String("width")).toInt();
    x.imageH = img.value(QLatin1String("height")).toInt();
    const QJsonObject th = e.value(QLatin1String("thumbnail")).toObject();
    x.thumbnailUrl = th.value(QLatin1String("proxy_url")).toString(th.value(QLatin1String("url")).toString());
    x.thumbW = th.value(QLatin1String("width")).toInt();
    x.thumbH = th.value(QLatin1String("height")).toInt();
    x.videoUrl = e.value(QLatin1String("video")).toObject().value(QLatin1String("url")).toString();
    for (const QJsonValue &f : e.value(QLatin1String("fields")).toArray()) {
        const QJsonObject fo = f.toObject();
        x.fields.append({fo.value(QLatin1String("name")).toString(), fo.value(QLatin1String("value")).toString(),
                         fo.value(QLatin1String("inline")).toBool()});
    }
    return x;
}

Message Store::parseMessage(const QJsonObject &o)
{
    Message m;
    m.id = str(o.value(QLatin1String("id")));
    m.channelId = str(o.value(QLatin1String("channel_id")));
    m.guildId = str(o.value(QLatin1String("guild_id")));
    if (m.guildId.isEmpty())
        m.guildId = m_channels.value(m.channelId).guildId;
    const QJsonObject author = o.value(QLatin1String("author")).toObject();
    upsertUser(author);
    m.authorId = str(author.value(QLatin1String("id")));
    if (o.contains(QLatin1String("member")) && !m.guildId.isEmpty()) {
        QJsonObject mem = o.value(QLatin1String("member")).toObject();
        mem.insert(QStringLiteral("user"), author);
        upsertMember(m.guildId, mem);
        m.memberNick = mem.value(QLatin1String("nick")).toString();
    }
    m.content = o.value(QLatin1String("content")).toString();
    m.nonce = str(o.value(QLatin1String("nonce")));
    m.timestamp = isoTime(o.value(QLatin1String("timestamp")));
    if (!m.timestamp.isValid() && !m.id.isEmpty())
        m.timestamp = Snowflake::time(m.id).toLocalTime();
    m.edited = isoTime(o.value(QLatin1String("edited_timestamp")));
    m.type = o.value(QLatin1String("type")).toInt();
    m.flags = o.value(QLatin1String("flags")).toInt();
    m.pinned = o.value(QLatin1String("pinned")).toBool();
    m.tts = o.value(QLatin1String("tts")).toBool();
    m.mentionEveryone = o.value(QLatin1String("mention_everyone")).toBool();
    for (const QJsonValue &u : o.value(QLatin1String("mentions")).toArray()) {
        upsertUser(u.toObject());
        m.mentions << str(u.toObject().value(QLatin1String("id")));
    }
    for (const QJsonValue &r : o.value(QLatin1String("mention_roles")).toArray())
        m.mentionRoles << str(r);
    for (const QJsonValue &a : o.value(QLatin1String("attachments")).toArray()) {
        const QJsonObject ao = a.toObject();
        Attachment x;
        x.id = str(ao.value(QLatin1String("id")));
        x.filename = ao.value(QLatin1String("filename")).toString();
        x.url = ao.value(QLatin1String("url")).toString();
        x.proxyUrl = ao.value(QLatin1String("proxy_url")).toString();
        x.contentType = ao.value(QLatin1String("content_type")).toString();
        x.description = ao.value(QLatin1String("description")).toString();
        x.width = ao.value(QLatin1String("width")).toInt();
        x.height = ao.value(QLatin1String("height")).toInt();
        x.size = qint64(ao.value(QLatin1String("size")).toDouble());
        x.spoiler = x.filename.startsWith(QLatin1String("SPOILER_"));
        m.attachments << x;
    }
    for (const QJsonValue &e : o.value(QLatin1String("embeds")).toArray())
        m.embeds << parseEmbed(e.toObject());
    for (const QJsonValue &r : o.value(QLatin1String("reactions")).toArray()) {
        const QJsonObject ro = r.toObject();
        const QJsonObject em = ro.value(QLatin1String("emoji")).toObject();
        Reaction x;
        x.emojiId = str(em.value(QLatin1String("id")));
        x.emojiName = em.value(QLatin1String("name")).toString();
        x.animated = em.value(QLatin1String("animated")).toBool();
        x.count = ro.value(QLatin1String("count")).toInt();
        x.me = ro.value(QLatin1String("me")).toBool();
        m.reactions << x;
    }
    for (const QJsonValue &s : o.value(QLatin1String("sticker_items")).toArray()) {
        const QJsonObject so = s.toObject();
        m.stickers.append({str(so.value(QLatin1String("id"))), so.value(QLatin1String("name")).toString(),
                           so.value(QLatin1String("format_type")).toInt()});
    }
    const QJsonObject ref = o.value(QLatin1String("message_reference")).toObject();
    m.refMessageId = str(ref.value(QLatin1String("message_id")));
    m.refChannelId = str(ref.value(QLatin1String("channel_id")));
    const QJsonValue refd = o.value(QLatin1String("referenced_message"));
    if (refd.isObject()) {
        Message r = parseMessage(refd.toObject());
        if (!r.id.isEmpty())
            m_refs.insert(r.id, r);
    }
    QJsonObject inter = o.value(QLatin1String("interaction_metadata")).toObject();
    if (inter.isEmpty())
        inter = o.value(QLatin1String("interaction")).toObject();
    if (!inter.isEmpty()) {
        const QJsonObject iu = inter.value(QLatin1String("user")).toObject();
        upsertUser(iu);
        m.interactionUser = str(iu.value(QLatin1String("id")));
        m.interactionName = inter.value(QLatin1String("name")).toString();
    }
    const QJsonObject th = o.value(QLatin1String("thread")).toObject();
    if (!th.isEmpty()) {
        m.threadId = str(th.value(QLatin1String("id")));
        m.threadName = th.value(QLatin1String("name")).toString();
        putChannel(parseChannel(th, m.guildId));
    }
    const QJsonObject poll = o.value(QLatin1String("poll")).toObject();
    if (!poll.isEmpty()) {
        m.pollQuestion = poll.value(QLatin1String("question")).toObject().value(QLatin1String("text")).toString();
        for (const QJsonValue &a : poll.value(QLatin1String("answers")).toArray())
            m.pollAnswers << a.toObject().value(QLatin1String("poll_media")).toObject().value(QLatin1String("text")).toString();
    }
    return m;
}

void Store::parsePresence(const QJsonObject &p)
{
    QString uid = str(p.value(QLatin1String("user_id")));
    if (uid.isEmpty())
        uid = str(p.value(QLatin1String("user")).toObject().value(QLatin1String("id")));
    if (uid.isEmpty())
        return;
    if (p.value(QLatin1String("user")).toObject().contains(QLatin1String("username")))
        upsertUser(p.value(QLatin1String("user")).toObject());
    m_presence.insert(uid, p.value(QLatin1String("status")).toString(QStringLiteral("offline")));
    QString act;
    for (const QJsonValue &a : p.value(QLatin1String("activities")).toArray()) {
        const QJsonObject ao = a.toObject();
        const int type = ao.value(QLatin1String("type")).toInt();
        if (type == 4) {
            act = ao.value(QLatin1String("state")).toString();
        } else {
            static const char *verbs[] = {"Playing", "Streaming", "Listening to", "Watching", "", "Competing in"};
            act = QString::fromLatin1(verbs[qBound(0, type, 5)]) + QLatin1Char(' ') + ao.value(QLatin1String("name")).toString();
        }
        if (!act.trimmed().isEmpty())
            break;
    }
    m_activities.insert(uid, act.trimmed());
}

void Store::parseGuild(const QJsonObject &g)
{
    Guild x;
    x.id = str(g.value(QLatin1String("id")));
    if (x.id.isEmpty())
        return;
    x.unavailable = g.value(QLatin1String("unavailable")).toBool();
    const QJsonObject props = g.contains(QLatin1String("properties")) ? g.value(QLatin1String("properties")).toObject() : g;
    x.name = props.value(QLatin1String("name")).toString();
    x.icon = props.value(QLatin1String("icon")).toString();
    x.ownerId = str(props.value(QLatin1String("owner_id")));
    for (const QJsonValue &r : g.value(QLatin1String("roles")).toArray()) {
        const QJsonObject ro = r.toObject();
        Role role;
        role.id = str(ro.value(QLatin1String("id")));
        role.name = ro.value(QLatin1String("name")).toString();
        role.color = ro.value(QLatin1String("color")).toInt();
        role.position = ro.value(QLatin1String("position")).toInt();
        role.permissions = perms(ro.value(QLatin1String("permissions")));
        role.hoist = ro.value(QLatin1String("hoist")).toBool();
        x.roles << role;
    }
    for (const QJsonValue &e : g.value(QLatin1String("emojis")).toArray()) {
        const QJsonObject eo = e.toObject();
        x.emojis.append({str(eo.value(QLatin1String("id"))), eo.value(QLatin1String("name")).toString(),
                         eo.value(QLatin1String("animated")).toBool()});
    }
    if (Guild *old = guildPtr(x.id)) {
        if (x.name.isEmpty())
            x.name = old->name;
        if (x.roles.isEmpty())
            x.roles = old->roles;
        if (x.emojis.isEmpty())
            x.emojis = old->emojis;
        x.channelIds = old->channelIds;
    }
    m_guilds.insert(x.id, x);
    for (const QJsonValue &c : g.value(QLatin1String("channels")).toArray())
        putChannel(parseChannel(c.toObject(), x.id));
    for (const QJsonValue &c : g.value(QLatin1String("threads")).toArray())
        putChannel(parseChannel(c.toObject(), x.id));
    for (const QJsonValue &m : g.value(QLatin1String("members")).toArray())
        upsertMember(x.id, m.toObject());
    for (const QJsonValue &p : g.value(QLatin1String("presences")).toArray())
        parsePresence(p.toObject());
}

void Store::parseReadStates(const QJsonValue &v)
{
    for (const QJsonValue &e : entries(v)) {
        const QJsonObject o = e.toObject();
        if (o.value(QLatin1String("read_state_type")).toInt() != 0)
            continue;
        ReadState r;
        r.lastMessageId = str(o.value(QLatin1String("last_message_id")));
        r.mentions = o.value(QLatin1String("mention_count")).toInt();
        m_readStates.insert(str(o.value(QLatin1String("id"))), r);
    }
}

void Store::parseGuildSettings(const QJsonValue &v)
{
    const QJsonArray arr = v.isObject() && !v.toObject().contains(QLatin1String("entries")) ? QJsonArray{v} : entries(v);
    for (const QJsonValue &e : arr) {
        const QJsonObject o = e.toObject();
        MuteState &m = m_mutes[str(o.value(QLatin1String("guild_id")))];
        m.guildMuted = o.value(QLatin1String("muted")).toBool();
        m.suppressEveryone = o.value(QLatin1String("suppress_everyone")).toBool();
        m.channelMuted.clear();
        for (const QJsonValue &c : o.value(QLatin1String("channel_overrides")).toArray()) {
            const QJsonObject co = c.toObject();
            m.channelMuted.insert(str(co.value(QLatin1String("channel_id"))), co.value(QLatin1String("muted")).toBool());
        }
    }
}

void Store::parseReady(const QJsonObject &d)
{
    clear();
    for (const QJsonValue &u : d.value(QLatin1String("users")).toArray())
        upsertUser(u.toObject());
    upsertUser(d.value(QLatin1String("user")).toObject());
    m_me = m_users.value(str(d.value(QLatin1String("user")).toObject().value(QLatin1String("id"))));

    const QJsonArray guilds = d.value(QLatin1String("guilds")).toArray();
    const QJsonArray merged = d.value(QLatin1String("merged_members")).toArray();
    for (int i = 0; i < guilds.size(); ++i) {
        parseGuild(guilds[i].toObject());
        const QString gid = str(guilds[i].toObject().value(QLatin1String("id")));
        for (const QJsonValue &m : merged.at(i).toArray())
            upsertMember(gid, m.toObject());
    }
    for (const QJsonValue &c : d.value(QLatin1String("private_channels")).toArray())
        putChannel(parseChannel(c.toObject(), QString()));
    parseReadStates(d.value(QLatin1String("read_state")));
    parseGuildSettings(d.value(QLatin1String("user_guild_settings")));
    for (const QJsonValue &r : d.value(QLatin1String("relationships")).toArray()) {
        const QJsonObject ro = r.toObject();
        if (ro.contains(QLatin1String("user")))
            upsertUser(ro.value(QLatin1String("user")).toObject());
        QString id = str(ro.value(QLatin1String("id")));
        if (id.isEmpty())
            id = str(ro.value(QLatin1String("user_id")));
        m_relationships.insert(id, ro.value(QLatin1String("type")).toInt());
    }
    for (const QJsonValue &p : d.value(QLatin1String("presences")).toArray())
        parsePresence(p.toObject());
    const QJsonObject mp = d.value(QLatin1String("merged_presences")).toObject();
    for (const QJsonValue &p : mp.value(QLatin1String("friends")).toArray())
        parsePresence(p.toObject());
    for (const QJsonValue &list : mp.value(QLatin1String("guilds")).toArray())
        for (const QJsonValue &p : list.toArray())
            parsePresence(p.toObject());

    const QJsonObject settings = d.value(QLatin1String("user_settings")).toObject();
    m_myStatus = settings.value(QLatin1String("status")).toString(QStringLiteral("online"));
    for (const QJsonValue &f : settings.value(QLatin1String("guild_folders")).toArray()) {
        const QJsonObject fo = f.toObject();
        Folder folder;
        folder.name = fo.value(QLatin1String("name")).toString();
        folder.color = fo.value(QLatin1String("color")).toInt();
        for (const QJsonValue &g : fo.value(QLatin1String("guild_ids")).toArray())
            folder.guildIds << str(g);
        m_folders << folder;
    }
    if (m_folders.isEmpty()) {
        Folder all;
        for (const QJsonValue &g : settings.value(QLatin1String("guild_positions")).toArray())
            all.guildIds << str(g);
        if (!all.guildIds.isEmpty())
            m_folders << all;
    }
    m_ready = true;
}

void Store::parseMemberListUpdate(const QJsonObject &d)
{
    const QString gid = str(d.value(QLatin1String("guild_id")));
    QVector<ListRow> &list = m_memberList[gid];
    auto rowFrom = [this, &gid](const QJsonObject &item) {
        ListRow row;
        if (item.contains(QLatin1String("group"))) {
            row.groupId = item.value(QLatin1String("group")).toObject().value(QLatin1String("id")).toString();
            row.count = item.value(QLatin1String("group")).toObject().value(QLatin1String("count")).toInt();
        } else {
            const QJsonObject m = item.value(QLatin1String("member")).toObject();
            upsertMember(gid, m);
            row.userId = str(m.value(QLatin1String("user")).toObject().value(QLatin1String("id")));
        }
        return row;
    };
    for (const QJsonValue &opv : d.value(QLatin1String("ops")).toArray()) {
        const QJsonObject op = opv.toObject();
        const QString kind = op.value(QLatin1String("op")).toString();
        if (kind == QLatin1String("SYNC")) {
            const int start = op.value(QLatin1String("range")).toArray().at(0).toInt();
            const QJsonArray items = op.value(QLatin1String("items")).toArray();
            if (list.size() < start + items.size())
                list.resize(start + items.size());
            for (int i = 0; i < items.size(); ++i)
                list[start + i] = rowFrom(items[i].toObject());
        } else if (kind == QLatin1String("INSERT")) {
            const int idx = op.value(QLatin1String("index")).toInt();
            list.insert(qBound(0, idx, int(list.size())), rowFrom(op.value(QLatin1String("item")).toObject()));
        } else if (kind == QLatin1String("UPDATE")) {
            const int idx = op.value(QLatin1String("index")).toInt();
            if (idx >= 0 && idx < list.size())
                list[idx] = rowFrom(op.value(QLatin1String("item")).toObject());
        } else if (kind == QLatin1String("DELETE")) {
            const int idx = op.value(QLatin1String("index")).toInt();
            if (idx >= 0 && idx < list.size())
                list.remove(idx);
        } else if (kind == QLatin1String("INVALIDATE")) {
            const QJsonArray r = op.value(QLatin1String("range")).toArray();
            for (int i = r.at(0).toInt(); i <= r.at(1).toInt() && i < list.size(); ++i)
                list[i] = ListRow();
        }
    }
    list.erase(std::remove_if(list.begin(), list.end(), [](const ListRow &r) { return r.groupId.isEmpty() && r.userId.isEmpty(); }),
               list.end());
    emit membersChanged(gid);
}

void Store::handleDispatch(const QString &t, const QJsonObject &d)
{
    if (t == QLatin1String("READY")) {
        parseReady(d);
        emit readyChanged();
        emit guildsChanged();
        emit channelsChanged(QString());
        emit relationshipsChanged();
        emit meChanged();
    } else if (t == QLatin1String("READY_SUPPLEMENTAL")) {
        const QJsonObject mp = d.value(QLatin1String("merged_presences")).toObject();
        for (const QJsonValue &p : mp.value(QLatin1String("friends")).toArray())
            parsePresence(p.toObject());
        for (const QJsonValue &list : mp.value(QLatin1String("guilds")).toArray())
            for (const QJsonValue &p : list.toArray())
                parsePresence(p.toObject());
        emit presenceChanged(QString());
    } else if (t == QLatin1String("MESSAGE_CREATE")) {
        Message m = parseMessage(d);
        if (Channel *c = m_channels.contains(m.channelId) ? &m_channels[m.channelId] : nullptr) {
            c->lastMessageId = m.id;
        }
        if (m_typing.contains(m.channelId) && m_typing[m.channelId].remove(m.authorId))
            emit typingChanged(m.channelId);
        insertMessage(m, true);
        if (m.authorId == m_me.id) {
            setRead(m.channelId, m.id);
        } else {
            const Channel c = m_channels.value(m.channelId);
            bool mentioned = ChannelType::isPrivate(c.type) || m.mentions.contains(m_me.id);
            if (!mentioned && m.mentionEveryone && !m_mutes.value(m.guildId).suppressEveryone)
                mentioned = true;
            if (!mentioned && !m.mentionRoles.isEmpty()) {
                const Member me = member(m.guildId, m_me.id);
                for (const QString &r : m.mentionRoles)
                    mentioned = mentioned || me.roles.contains(r);
            }
            if (mentioned)
                m_readStates[m.channelId].mentions++;
            emit readStateChanged(m.channelId);
            emit incoming(m.channelId, m.id, mentioned);
        }
        if (ChannelType::isPrivate(m_channels.value(m.channelId).type))
            emit channelsChanged(QString());
    } else if (t == QLatin1String("MESSAGE_UPDATE")) {
        updateMessage(d);
    } else if (t == QLatin1String("MESSAGE_DELETE")) {
        removeMessage(str(d.value(QLatin1String("channel_id"))), str(d.value(QLatin1String("id"))));
    } else if (t == QLatin1String("MESSAGE_DELETE_BULK")) {
        for (const QJsonValue &id : d.value(QLatin1String("ids")).toArray())
            removeMessage(str(d.value(QLatin1String("channel_id"))), str(id));
    } else if (t == QLatin1String("MESSAGE_REACTION_ADD")) {
        reaction(d, true);
    } else if (t == QLatin1String("MESSAGE_REACTION_REMOVE")) {
        reaction(d, false);
    } else if (t == QLatin1String("MESSAGE_REACTION_REMOVE_ALL") || t == QLatin1String("MESSAGE_REACTION_REMOVE_EMOJI")) {
        const QString cid = str(d.value(QLatin1String("channel_id")));
        const QString mid = str(d.value(QLatin1String("message_id")));
        if (Message *m = findMessage(cid, mid)) {
            if (t.endsWith(QLatin1String("ALL"))) {
                m->reactions.clear();
            } else {
                const QJsonObject em = d.value(QLatin1String("emoji")).toObject();
                const QString eid = str(em.value(QLatin1String("id"))), name = em.value(QLatin1String("name")).toString();
                m->reactions.erase(std::remove_if(m->reactions.begin(), m->reactions.end(),
                                                  [&](const Reaction &r) { return eid.isEmpty() ? r.emojiName == name : r.emojiId == eid; }),
                                   m->reactions.end());
            }
            emit messageUpdated(cid, mid);
        }
    } else if (t == QLatin1String("TYPING_START")) {
        const QString cid = str(d.value(QLatin1String("channel_id")));
        const QString uid = str(d.value(QLatin1String("user_id")));
        if (d.contains(QLatin1String("member")))
            upsertMember(str(d.value(QLatin1String("guild_id"))), d.value(QLatin1String("member")).toObject());
        if (uid != m_me.id)
            setTyping(cid, uid);
    } else if (t == QLatin1String("CHANNEL_CREATE") || t == QLatin1String("CHANNEL_UPDATE") || t == QLatin1String("THREAD_CREATE")
               || t == QLatin1String("THREAD_UPDATE")) {
        Channel c = parseChannel(d, QString());
        putChannel(c);
        emit channelsChanged(ChannelType::isPrivate(c.type) ? QString() : c.guildId);
    } else if (t == QLatin1String("CHANNEL_DELETE") || t == QLatin1String("THREAD_DELETE")) {
        const QString id = str(d.value(QLatin1String("id")));
        const Channel c = m_channels.take(id);
        m_private.removeAll(id);
        if (Guild *g = guildPtr(c.guildId))
            g->channelIds.removeAll(id);
        emit channelsChanged(ChannelType::isPrivate(c.type) ? QString() : c.guildId);
    } else if (t == QLatin1String("THREAD_LIST_SYNC")) {
        const QString gid = str(d.value(QLatin1String("guild_id")));
        for (const QJsonValue &c : d.value(QLatin1String("threads")).toArray())
            putChannel(parseChannel(c.toObject(), gid));
        emit channelsChanged(gid);
    } else if (t == QLatin1String("CHANNEL_PINS_UPDATE")) {
        emit pinsChanged(str(d.value(QLatin1String("channel_id"))));
    } else if (t == QLatin1String("GUILD_CREATE") || t == QLatin1String("GUILD_UPDATE")) {
        parseGuild(d);
        emit guildsChanged();
        emit channelsChanged(str(d.value(QLatin1String("id"))));
    } else if (t == QLatin1String("GUILD_DELETE")) {
        const QString id = str(d.value(QLatin1String("id")));
        if (d.value(QLatin1String("unavailable")).toBool()) {
            if (Guild *g = guildPtr(id))
                g->unavailable = true;
        } else {
            const Guild g = m_guilds.take(id);
            for (const QString &c : g.channelIds)
                m_channels.remove(c);
        }
        emit guildsChanged();
    } else if (t == QLatin1String("GUILD_ROLE_CREATE") || t == QLatin1String("GUILD_ROLE_UPDATE")) {
        if (Guild *g = guildPtr(str(d.value(QLatin1String("guild_id"))))) {
            const QJsonObject ro = d.value(QLatin1String("role")).toObject();
            Role role;
            role.id = str(ro.value(QLatin1String("id")));
            role.name = ro.value(QLatin1String("name")).toString();
            role.color = ro.value(QLatin1String("color")).toInt();
            role.position = ro.value(QLatin1String("position")).toInt();
            role.permissions = perms(ro.value(QLatin1String("permissions")));
            role.hoist = ro.value(QLatin1String("hoist")).toBool();
            bool found = false;
            for (Role &r : g->roles)
                if (r.id == role.id) {
                    r = role;
                    found = true;
                }
            if (!found)
                g->roles << role;
            emit membersChanged(g->id);
        }
    } else if (t == QLatin1String("GUILD_ROLE_DELETE")) {
        if (Guild *g = guildPtr(str(d.value(QLatin1String("guild_id"))))) {
            const QString rid = str(d.value(QLatin1String("role_id")));
            g->roles.erase(std::remove_if(g->roles.begin(), g->roles.end(), [&](const Role &r) { return r.id == rid; }), g->roles.end());
        }
    } else if (t == QLatin1String("GUILD_MEMBER_UPDATE") || t == QLatin1String("GUILD_MEMBER_ADD")) {
        const QString gid = str(d.value(QLatin1String("guild_id")));
        upsertMember(gid, d);
        emit membersChanged(gid);
        emit channelsChanged(gid);
    } else if (t == QLatin1String("GUILD_MEMBERS_CHUNK")) {
        const QString gid = str(d.value(QLatin1String("guild_id")));
        for (const QJsonValue &m : d.value(QLatin1String("members")).toArray())
            upsertMember(gid, m.toObject());
        for (const QJsonValue &p : d.value(QLatin1String("presences")).toArray())
            parsePresence(p.toObject());
        emit membersChanged(gid);
    } else if (t == QLatin1String("GUILD_MEMBER_LIST_UPDATE")) {
        parseMemberListUpdate(d);
    } else if (t == QLatin1String("PRESENCE_UPDATE")) {
        parsePresence(d);
        emit presenceChanged(str(d.value(QLatin1String("user")).toObject().value(QLatin1String("id"))));
    } else if (t == QLatin1String("SESSIONS_REPLACE")) {
        const QJsonArray arr = d.value(QLatin1String("d")).toArray();
        if (!arr.isEmpty())
            m_myStatus = arr.first().toObject().value(QLatin1String("status")).toString(m_myStatus);
        emit meChanged();
    } else if (t == QLatin1String("RELATIONSHIP_ADD") || t == QLatin1String("RELATIONSHIP_UPDATE")) {
        if (d.contains(QLatin1String("user")))
            upsertUser(d.value(QLatin1String("user")).toObject());
        m_relationships.insert(str(d.value(QLatin1String("id"))), d.value(QLatin1String("type")).toInt());
        emit relationshipsChanged();
    } else if (t == QLatin1String("RELATIONSHIP_REMOVE")) {
        m_relationships.remove(str(d.value(QLatin1String("id"))));
        emit relationshipsChanged();
    } else if (t == QLatin1String("MESSAGE_ACK")) {
        const QString cid = str(d.value(QLatin1String("channel_id")));
        ReadState &r = m_readStates[cid];
        r.lastMessageId = str(d.value(QLatin1String("message_id")));
        r.mentions = d.value(QLatin1String("mention_count")).toInt();
        emit readStateChanged(cid);
    } else if (t == QLatin1String("USER_UPDATE")) {
        upsertUser(d);
        emit meChanged();
    } else if (t == QLatin1String("USER_GUILD_SETTINGS_UPDATE")) {
        parseGuildSettings(d);
        emit guildsChanged();
        emit channelsChanged(str(d.value(QLatin1String("guild_id"))));
    } else if (t == QLatin1String("USER_SETTINGS_UPDATE")) {
        if (d.contains(QLatin1String("status"))) {
            m_myStatus = d.value(QLatin1String("status")).toString();
            emit meChanged();
        }
    }
}

const QVector<Message> &Store::messages(const QString &channelId) const
{
    static const QVector<Message> none;
    auto it = m_messages.find(channelId);
    return it == m_messages.end() ? none : *it;
}

Message *Store::findMessage(const QString &channelId, const QString &id)
{
    auto it = m_messages.find(channelId);
    if (it == m_messages.end())
        return nullptr;
    for (int i = it->size() - 1; i >= 0; --i)
        if ((*it)[i].id == id)
            return &(*it)[i];
    return nullptr;
}

const Message *Store::message(const QString &channelId, const QString &id) const
{
    const Message *m = const_cast<Store *>(this)->findMessage(channelId, id);
    if (m)
        return m;
    auto it = m_refs.find(id);
    return it == m_refs.end() ? nullptr : &*it;
}

void Store::setHistory(const QString &channelId, const QJsonArray &arr, bool older, bool around)
{
    QVector<Message> &list = m_messages[channelId];
    if (around)
        list.clear();
    for (const QJsonValue &v : arr) {
        Message m = parseMessage(v.toObject());
        if (m.id.isEmpty())
            continue;
        bool dupe = false;
        for (const Message &x : list)
            if (x.id == m.id) {
                dupe = true;
                break;
            }
        if (!dupe)
            list << m;
    }
    std::sort(list.begin(), list.end(), [](const Message &a, const Message &b) {
        if (a.pending != b.pending)
            return !a.pending;
        return Snowflake::less(a.id, b.id);
    });
    m_historyLoaded.insert(channelId);
    if ((older || !around) && arr.size() < 50)
        m_historyComplete.insert(channelId);
    if (around)
        m_historyComplete.remove(channelId);
    emit messagesReset(channelId);
}

void Store::insertMessage(const Message &m, bool notify)
{
    QVector<Message> &list = m_messages[m.channelId];
    if (!m.nonce.isEmpty()) {
        for (int i = 0; i < list.size(); ++i) {
            if (list[i].pending && list[i].nonce == m.nonce) {
                list.remove(i);
                break;
            }
        }
    }
    for (const Message &x : list)
        if (x.id == m.id)
            return;
    if (!m_historyLoaded.contains(m.channelId) && !m.pending) {
        list.clear();
    }
    int pos = list.size();
    while (pos > 0 && (list[pos - 1].pending || Snowflake::less(m.id, list[pos - 1].id)) && !m.pending)
        --pos;
    list.insert(pos, m);
    if (list.size() > 2000) {
        list.remove(0, list.size() - 1500);
        m_historyComplete.remove(m.channelId);
    }
    if (!m.pending && m_channels.contains(m.channelId)) {
        Channel &c = m_channels[m.channelId];
        if (c.lastMessageId.isEmpty() || Snowflake::less(c.lastMessageId, m.id)) {
            c.lastMessageId = m.id;
            if (ChannelType::isPrivate(c.type) && notify)
                emit channelsChanged(QString());
        }
    }
    if (notify)
        emit messageAdded(m.channelId, m.id);
}

void Store::addLocalMessage(const Message &m)
{
    insertMessage(m, true);
}

void Store::markFailed(const QString &channelId, const QString &nonce)
{
    for (Message &m : m_messages[channelId]) {
        if (m.pending && m.nonce == nonce) {
            m.failed = true;
            emit messageUpdated(channelId, m.id);
        }
    }
}

void Store::removeMessage(const QString &channelId, const QString &id)
{
    QVector<Message> &list = m_messages[channelId];
    for (int i = 0; i < list.size(); ++i) {
        if (list[i].id == id) {
            list.remove(i);
            emit messageRemoved(channelId, id);
            return;
        }
    }
}

void Store::updateMessage(const QJsonObject &o)
{
    const QString cid = str(o.value(QLatin1String("channel_id")));
    const QString id = str(o.value(QLatin1String("id")));
    Message *m = findMessage(cid, id);
    if (!m)
        return;
    const Message n = parseMessage(o);
    if (o.contains(QLatin1String("content")))
        m->content = n.content;
    if (o.contains(QLatin1String("edited_timestamp")))
        m->edited = n.edited;
    if (o.contains(QLatin1String("embeds")))
        m->embeds = n.embeds;
    if (o.contains(QLatin1String("attachments")))
        m->attachments = n.attachments;
    if (o.contains(QLatin1String("pinned")))
        m->pinned = n.pinned;
    if (o.contains(QLatin1String("mentions")))
        m->mentions = n.mentions;
    if (o.contains(QLatin1String("flags")))
        m->flags = n.flags;
    if (o.contains(QLatin1String("thread"))) {
        m->threadId = n.threadId;
        m->threadName = n.threadName;
    }
    emit messageUpdated(cid, id);
}

void Store::reaction(const QJsonObject &d, bool add)
{
    const QString cid = str(d.value(QLatin1String("channel_id")));
    const QString mid = str(d.value(QLatin1String("message_id")));
    const QJsonObject em = d.value(QLatin1String("emoji")).toObject();
    Reaction r;
    r.emojiId = str(em.value(QLatin1String("id")));
    r.emojiName = em.value(QLatin1String("name")).toString();
    r.animated = em.value(QLatin1String("animated")).toBool();
    toggleLocalReaction(cid, mid, r, add, str(d.value(QLatin1String("user_id"))));
}

void Store::toggleLocalReaction(const QString &cid, const QString &mid, const Reaction &r, bool add, const QString &userId)
{
    Message *m = findMessage(cid, mid);
    if (!m)
        return;
    const bool mine = userId == m_me.id;
    for (int i = 0; i < m->reactions.size(); ++i) {
        Reaction &x = m->reactions[i];
        if (x.key() != r.key())
            continue;
        if (mine && x.me == add)
            return;
        x.count += add ? 1 : -1;
        if (mine)
            x.me = add;
        if (x.count <= 0)
            m->reactions.remove(i);
        emit messageUpdated(cid, mid);
        return;
    }
    if (!add)
        return;
    Reaction n = r;
    n.count = 1;
    n.me = mine;
    m->reactions << n;
    emit messageUpdated(cid, mid);
}

QStringList Store::orderedGuilds() const
{
    QStringList out;
    for (const Folder &f : m_folders)
        for (const QString &g : f.guildIds)
            if (m_guilds.contains(g) && !out.contains(g))
                out << g;
    QStringList rest;
    for (auto it = m_guilds.begin(); it != m_guilds.end(); ++it)
        if (!out.contains(it.key()))
            rest << it.key();
    std::sort(rest.begin(), rest.end(), [](const QString &a, const QString &b) { return Snowflake::less(a, b); });
    return out + rest;
}

QVector<Store::Folder> Store::folders() const
{
    QVector<Folder> out;
    QStringList seen;
    for (const Folder &f : m_folders) {
        Folder x = f;
        x.guildIds.clear();
        for (const QString &g : f.guildIds)
            if (m_guilds.contains(g)) {
                x.guildIds << g;
                seen << g;
            }
        if (!x.guildIds.isEmpty())
            out << x;
    }
    Folder rest;
    for (const QString &g : orderedGuilds())
        if (!seen.contains(g))
            rest.guildIds << g;
    if (!rest.guildIds.isEmpty())
        out << rest;
    return out;
}

QStringList Store::privateChannels() const
{
    QStringList out = m_private;
    auto key = [this](const QString &id) {
        const Channel c = m_channels.value(id);
        return c.lastMessageId.isEmpty() ? c.id : c.lastMessageId;
    };
    std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return Snowflake::less(key(b), key(a)); });
    return out;
}

QStringList Store::guildChannels(const QString &guildId) const
{
    const Guild g = m_guilds.value(guildId);
    QVector<Channel> top, cats;
    QHash<QString, QVector<Channel>> children;
    for (const QString &id : g.channelIds) {
        const Channel c = m_channels.value(id);
        if (c.id.isEmpty() || ChannelType::isThread(c.type))
            continue;
        if (c.type == ChannelType::Category)
            cats << c;
        else if (!c.parentId.isEmpty())
            children[c.parentId] << c;
        else
            top << c;
    }
    auto order = [](const Channel &a, const Channel &b) {
        const bool av = a.type == 2 || a.type == 13, bv = b.type == 2 || b.type == 13;
        if (av != bv)
            return !av;
        if (a.position != b.position)
            return a.position < b.position;
        return Snowflake::less(a.id, b.id);
    };
    std::sort(top.begin(), top.end(), order);
    std::sort(cats.begin(), cats.end(), [](const Channel &a, const Channel &b) {
        return a.position != b.position ? a.position < b.position : Snowflake::less(a.id, b.id);
    });
    QStringList out;
    auto addVisible = [&](const QVector<Channel> &list) {
        for (const Channel &c : list) {
            if (!(permissions(c.id) & Perm::ViewChannel))
                continue;
            out << c.id;
            for (const QString &t : threadsOf(c.id))
                out << t;
        }
    };
    addVisible(top);
    for (const Channel &cat : cats) {
        QVector<Channel> kids = children.value(cat.id);
        std::sort(kids.begin(), kids.end(), order);
        const int before = out.size();
        out << cat.id;
        addVisible(kids);
        if (out.size() == before + 1)
            out.removeLast();
    }
    return out;
}

QStringList Store::threadsOf(const QString &channelId) const
{
    QStringList out;
    const Guild g = m_guilds.value(m_channels.value(channelId).guildId);
    for (const QString &id : g.channelIds) {
        const Channel c = m_channels.value(id);
        if (ChannelType::isThread(c.type) && c.parentId == channelId && !c.archived)
            out << id;
    }
    std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) { return Snowflake::less(b, a); });
    return out;
}

Member Store::member(const QString &guildId, const QString &userId) const
{
    return m_members.value(guildId).value(userId);
}

bool Store::hasMember(const QString &guildId, const QString &userId) const
{
    return m_members.value(guildId).contains(userId);
}

QString Store::displayName(const QString &userId, const QString &guildId) const
{
    if (!guildId.isEmpty()) {
        const QString nick = m_members.value(guildId).value(userId).nick;
        if (!nick.isEmpty())
            return nick;
    }
    const User u = m_users.value(userId);
    const QString n = u.displayName();
    return n.isEmpty() ? QStringLiteral("Unknown") : n;
}

int Store::roleColor(const QString &userId, const QString &guildId) const
{
    if (guildId.isEmpty())
        return 0;
    const Guild g = m_guilds.value(guildId);
    const Member m = member(guildId, userId);
    int best = -1, color = 0;
    for (const Role &r : g.roles) {
        if (r.color != 0 && m.roles.contains(r.id) && r.position > best) {
            best = r.position;
            color = r.color;
        }
    }
    return color;
}

QString Store::channelTitle(const QString &channelId) const
{
    const Channel c = m_channels.value(channelId);
    if (c.type == ChannelType::DM) {
        return displayName(c.recipientIds.value(0));
    }
    if (c.type == ChannelType::GroupDM) {
        if (!c.name.isEmpty())
            return c.name;
        QStringList names;
        for (const QString &r : c.recipientIds)
            names << displayName(r);
        return names.isEmpty() ? QStringLiteral("Unnamed Group") : names.join(QStringLiteral(", "));
    }
    return c.name;
}

quint64 Store::permissions(const QString &channelId) const
{
    Channel c = m_channels.value(channelId);
    if (c.guildId.isEmpty())
        return Perm::All;
    if (ChannelType::isThread(c.type)) {
        if (m_channels.contains(c.parentId))
            c = m_channels.value(c.parentId);
    }
    const Guild g = m_guilds.value(c.guildId);
    if (g.ownerId == m_me.id)
        return Perm::All;
    if (!m_members.value(g.id).contains(m_me.id))
        return Perm::All & ~Perm::Administrator;
    const Member me = member(g.id, m_me.id);
    quint64 p = 0;
    for (const Role &r : g.roles)
        if (r.id == g.id || me.roles.contains(r.id))
            p |= r.permissions;
    if (p & Perm::Administrator)
        return Perm::All;
    quint64 allow = 0, deny = 0;
    for (const Overwrite &o : c.overwrites)
        if (o.id == g.id) {
            p &= ~o.deny;
            p |= o.allow;
        }
    for (const Overwrite &o : c.overwrites)
        if (o.type == 0 && me.roles.contains(o.id)) {
            allow |= o.allow;
            deny |= o.deny;
        }
    p &= ~deny;
    p |= allow;
    for (const Overwrite &o : c.overwrites)
        if (o.type == 1 && o.id == m_me.id) {
            p &= ~o.deny;
            p |= o.allow;
        }
    return p;
}

bool Store::isMuted(const QString &channelId) const
{
    const Channel c = m_channels.value(channelId);
    const MuteState m = m_mutes.value(c.guildId);
    if (m.channelMuted.value(channelId))
        return true;
    if (!c.parentId.isEmpty() && m.channelMuted.value(c.parentId))
        return true;
    return false;
}

bool Store::guildMuted(const QString &guildId) const
{
    return m_mutes.value(guildId).guildMuted;
}

bool Store::isUnread(const QString &channelId) const
{
    const Channel c = m_channels.value(channelId);
    if (c.lastMessageId.isEmpty() || !m_readStates.contains(channelId))
        return false;
    if (c.type == ChannelType::Category || c.type == 2 || c.type == 13)
        return false;
    return Snowflake::less(m_readStates.value(channelId).lastMessageId, c.lastMessageId);
}

int Store::mentionCount(const QString &channelId) const
{
    return m_readStates.value(channelId).mentions;
}

bool Store::guildUnread(const QString &guildId) const
{
    if (guildMuted(guildId))
        return false;
    for (const QString &c : m_guilds.value(guildId).channelIds)
        if (!isMuted(c) && isUnread(c) && (permissions(c) & Perm::ViewChannel))
            return true;
    return false;
}

int Store::guildMentions(const QString &guildId) const
{
    int n = 0;
    for (const QString &c : m_guilds.value(guildId).channelIds)
        n += mentionCount(c);
    return n;
}

void Store::setRead(const QString &channelId, const QString &messageId)
{
    ReadState &r = m_readStates[channelId];
    if (!r.lastMessageId.isEmpty() && Snowflake::less(messageId, r.lastMessageId) && r.mentions == 0)
        return;
    r.lastMessageId = messageId;
    r.mentions = 0;
    emit readStateChanged(channelId);
}

int Store::totalUnreadDMs() const
{
    int n = 0;
    for (const QString &c : m_private)
        if (isUnread(c) && !isMuted(c))
            ++n;
    return n;
}

QString Store::status(const QString &userId) const
{
    if (userId == m_me.id)
        return m_myStatus;
    return m_presence.value(userId, QStringLiteral("offline"));
}

QStringList Store::typing(const QString &channelId) const
{
    QStringList out;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto t = m_typing.value(channelId);
    for (auto it = t.begin(); it != t.end(); ++it)
        if (it.value() > now)
            out << it.key();
    return out;
}

void Store::setTyping(const QString &channelId, const QString &userId)
{
    m_typing[channelId].insert(userId, QDateTime::currentMSecsSinceEpoch() + 10000);
    emit typingChanged(channelId);
    QTimer::singleShot(10200, this, [this, channelId] { emit typingChanged(channelId); });
}

void Store::setMyStatus(const QString &s)
{
    m_myStatus = s;
    emit meChanged();
}
