#include "Client.h"
#include "Gateway.h"
#include "Store.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QTimer>
#include <QUrlQuery>

static const char *kApi = "https://discord.com/api/v9";

Client &Client::instance()
{
    static Client c;
    return c;
}

Client::Client()
    : m_net(new QNetworkAccessManager(this))
    , m_gateway(new Gateway(this))
{
    connect(m_gateway, &Gateway::dispatch, &Store::instance(), &Store::handleDispatch);
    connect(m_gateway, &Gateway::stateChanged, this, [this](const QString &s) {
        m_state = s;
        emit connectionStateChanged(s);
    });
    connect(m_gateway, &Gateway::authenticationFailed, this, [this] {
        signOut();
        emit error(tr("Discord didn't accept the token. Sign in again."));
    });
    connect(&Store::instance(), &Store::readyChanged, this, [this] {
        m_subscribedGuild.clear();
    });
}

QString Client::savedToken() const
{
    return QSettings().value(QStringLiteral("Account/Token")).toString();
}

void Client::signIn(const QString &token, bool remember)
{
    m_token = token.trimmed();
    if (m_token.startsWith(QLatin1Char('"')) && m_token.endsWith(QLatin1Char('"')))
        m_token = m_token.mid(1, m_token.size() - 2);
    if (remember) {
        QSettings s;
        s.setValue(QStringLiteral("Account/Token"), m_token);
        s.sync();
        QFile::setPermissions(s.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    if (m_demo)
        return;
    m_gateway->start(m_token);
}

void Client::signOut()
{
    m_gateway->stop();
    m_token.clear();
    QSettings().remove(QStringLiteral("Account/Token"));
    Store::instance().clear();
    emit signedOut();
    emit needsSignIn();
}

static QNetworkRequest apiRequest(const QString &path, const QString &token)
{
    QNetworkRequest req(QUrl(QString::fromLatin1(kApi) + path));
    if (!token.isEmpty())
        req.setRawHeader("Authorization", token.toUtf8());
    req.setHeader(QNetworkRequest::UserAgentHeader, Gateway::userAgent());
    req.setRawHeader("X-Super-Properties", QJsonDocument(Gateway::clientProperties()).toJson(QJsonDocument::Compact).toBase64());
    req.setRawHeader("X-Discord-Locale", "en-US");
    req.setRawHeader("Origin", "https://discord.com");
    return req;
}

void Client::finish(QNetworkReply *r, std::function<void()> again, Reply done)
{
    connect(r, &QNetworkReply::finished, this, [this, r, again, done] {
        r->deleteLater();
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = r->readAll();
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (status == 429) {
            const double wait = doc.object().value(QLatin1String("retry_after")).toDouble(1.0);
            QTimer::singleShot(int(wait * 1000) + 50, this, again);
            return;
        }
        if (status == 401) {
            signOut();
            emit error(tr("Discord signed this session out."));
            return;
        }
        if (done)
            done(status, doc);
        else if (status >= 400 || status == 0)
            emit error(errorText(status, doc));
    });
}

void Client::request(const QByteArray &verb, const QString &path, const QJsonValue &body, Reply done)
{
    if (m_demo) {
        if (done)
            done(204, QJsonDocument());
        return;
    }
    auto send = std::make_shared<std::function<void()>>();
    *send = [this, verb, path, body, done, send] {
        QNetworkRequest req = apiRequest(path, m_token);
        QByteArray payload;
        if (!body.isUndefined()) {
            req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            payload = body.isObject() ? QJsonDocument(body.toObject()).toJson(QJsonDocument::Compact)
                                      : QJsonDocument(body.toArray()).toJson(QJsonDocument::Compact);
        }
        QNetworkReply *r = m_net->sendCustomRequest(req, verb, payload);
        finish(r, *send, done);
    };
    (*send)();
}

void Client::requestMultipart(const QString &path, const QJsonObject &payload, const QStringList &files, Reply done)
{
    auto send = std::make_shared<std::function<void()>>();
    *send = [this, path, payload, files, done, send] {
        auto *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
        QHttpPart json;
        json.setHeader(QNetworkRequest::ContentDispositionHeader, QStringLiteral("form-data; name=\"payload_json\""));
        json.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        json.setBody(QJsonDocument(payload).toJson(QJsonDocument::Compact));
        multi->append(json);
        for (int i = 0; i < files.size(); ++i) {
            auto *f = new QFile(files[i], multi);
            if (!f->open(QIODevice::ReadOnly))
                continue;
            QHttpPart part;
            part.setHeader(QNetworkRequest::ContentDispositionHeader,
                           QStringLiteral("form-data; name=\"files[%1]\"; filename=\"%2\"").arg(i).arg(QFileInfo(files[i]).fileName()));
            part.setHeader(QNetworkRequest::ContentTypeHeader, QMimeDatabase().mimeTypeForFile(files[i]).name());
            part.setBodyDevice(f);
            multi->append(part);
        }
        QNetworkReply *r = m_net->post(apiRequest(path, m_token), multi);
        multi->setParent(r);
        finish(r, *send, done);
    };
    (*send)();
}

QString Client::errorText(int status, const QJsonDocument &body)
{
    const QJsonObject o = body.object();
    if (o.contains(QLatin1String("captcha_key")))
        return tr("Discord wants a captcha for this, which Messages can't show. Sign in with your token instead (Use Token).");
    QString msg = o.value(QLatin1String("message")).toString();
    std::function<void(const QJsonObject &)> walk = [&](const QJsonObject &e) {
        for (auto it = e.begin(); it != e.end(); ++it) {
            if (it.key() == QLatin1String("_errors")) {
                for (const QJsonValue &x : it.value().toArray())
                    msg = x.toObject().value(QLatin1String("message")).toString(msg);
            } else if (it.value().isObject()) {
                walk(it.value().toObject());
            }
        }
    };
    walk(o.value(QLatin1String("errors")).toObject());
    if (status == 0)
        return tr("Couldn't reach Discord. Check your connection.");
    if (msg.isEmpty())
        msg = tr("Discord answered with error %1.").arg(status);
    return msg;
}

void Client::passwordLogin(const QString &login, const QString &password,
                           std::function<void(const QString &, const QString &, const QString &)> done)
{
    QJsonObject body;
    body.insert(QStringLiteral("login"), login);
    body.insert(QStringLiteral("password"), password);
    body.insert(QStringLiteral("undelete"), false);
    const QString saved = m_token;
    m_token.clear();
    request("POST", QStringLiteral("/auth/login"), body, [done](int status, const QJsonDocument &doc) {
        const QJsonObject o = doc.object();
        if (status == 200 && o.value(QLatin1String("mfa")).toBool())
            done(QString(), o.value(QLatin1String("ticket")).toString(), QString());
        else if (status == 200 && o.contains(QLatin1String("token")))
            done(o.value(QLatin1String("token")).toString(), QString(), QString());
        else
            done(QString(), QString(), errorText(status, doc));
    });
    m_token = saved;
}

void Client::mfaLogin(const QString &ticket, const QString &code, std::function<void(const QString &, const QString &)> done)
{
    QJsonObject body;
    body.insert(QStringLiteral("ticket"), ticket);
    body.insert(QStringLiteral("code"), code);
    request("POST", QStringLiteral("/auth/mfa/totp"), body, [done](int status, const QJsonDocument &doc) {
        if (status == 200 && doc.object().contains(QLatin1String("token")))
            done(doc.object().value(QLatin1String("token")).toString(), QString());
        else
            done(QString(), errorText(status, doc));
    });
}

void Client::loadHistory(const QString &channelId, const QString &before)
{
    if (m_demo) {
        if (!Store::instance().historyLoaded(channelId))
            Store::instance().setHistory(channelId, QJsonArray(), false);
        return;
    }
    QString path = QStringLiteral("/channels/%1/messages?limit=50").arg(channelId);
    if (!before.isEmpty())
        path += QStringLiteral("&before=") + before;
    request("GET", path, QJsonValue::Undefined, [channelId, before](int status, const QJsonDocument &doc) {
        if (status == 200)
            Store::instance().setHistory(channelId, doc.array(), !before.isEmpty());
        else
            Store::instance().setHistory(channelId, QJsonArray(), true);
    });
}

void Client::loadAround(const QString &channelId, const QString &messageId)
{
    if (m_demo)
        return;
    request("GET", QStringLiteral("/channels/%1/messages?limit=50&around=%2").arg(channelId, messageId), QJsonValue::Undefined,
            [channelId](int status, const QJsonDocument &doc) {
                if (status == 200)
                    Store::instance().setHistory(channelId, doc.array(), false, true);
            });
}

void Client::sendMessage(const QString &channelId, const QString &text, const QString &replyTo, bool mentionReply,
                         const QStringList &files)
{
    Store &st = Store::instance();
    const QString nonce = Snowflake::fromTime(QDateTime::currentDateTimeUtc());
    m_outgoing.insert(nonce, {text, replyTo, mentionReply, files});

    Message local;
    local.id = nonce;
    local.nonce = nonce;
    local.channelId = channelId;
    local.guildId = st.channel(channelId).guildId;
    local.authorId = st.me().id;
    local.content = text;
    local.timestamp = QDateTime::currentDateTime();
    local.pending = !m_demo;
    local.refMessageId = replyTo;
    local.type = replyTo.isEmpty() ? 0 : 19;
    for (const QString &f : files) {
        Attachment a;
        a.filename = QFileInfo(f).fileName();
        a.url = QUrl::fromLocalFile(f).toString();
        a.size = QFileInfo(f).size();
        a.contentType = QMimeDatabase().mimeTypeForFile(f).name();
        local.attachments << a;
    }
    st.addLocalMessage(local);
    if (m_demo) {
        st.setRead(channelId, local.id);
        return;
    }

    QJsonObject body;
    body.insert(QStringLiteral("content"), text);
    body.insert(QStringLiteral("nonce"), nonce);
    body.insert(QStringLiteral("tts"), false);
    if (!replyTo.isEmpty()) {
        QJsonObject ref;
        ref.insert(QStringLiteral("message_id"), replyTo);
        ref.insert(QStringLiteral("channel_id"), channelId);
        body.insert(QStringLiteral("message_reference"), ref);
        if (!mentionReply) {
            QJsonObject am;
            am.insert(QStringLiteral("parse"), QJsonArray{QStringLiteral("users"), QStringLiteral("roles"), QStringLiteral("everyone")});
            am.insert(QStringLiteral("replied_user"), false);
            body.insert(QStringLiteral("allowed_mentions"), am);
        }
    }
    auto done = [this, channelId, nonce](int status, const QJsonDocument &doc) {
        if (status >= 200 && status < 300) {
            m_outgoing.remove(nonce);
            Message m = Store::instance().parseMessage(doc.object());
            m.nonce = nonce;
            Store::instance().insertMessage(m, true);
            Store::instance().setRead(channelId, m.id);
        } else {
            Store::instance().markFailed(channelId, nonce);
            emit error(errorText(status, doc));
        }
    };
    if (files.isEmpty()) {
        request("POST", QStringLiteral("/channels/%1/messages").arg(channelId), body, done);
    } else {
        QJsonArray atts;
        for (int i = 0; i < files.size(); ++i) {
            QJsonObject a;
            a.insert(QStringLiteral("id"), i);
            a.insert(QStringLiteral("filename"), QFileInfo(files[i]).fileName());
            atts << a;
        }
        body.insert(QStringLiteral("attachments"), atts);
        requestMultipart(QStringLiteral("/channels/%1/messages").arg(channelId), body, files, done);
    }
}

void Client::retry(const QString &channelId, const QString &nonce)
{
    const Outgoing o = m_outgoing.take(nonce);
    Store::instance().removeMessage(channelId, nonce);
    if (!o.text.isEmpty() || !o.files.isEmpty())
        sendMessage(channelId, o.text, o.replyTo, o.mention, o.files);
}

void Client::editMessage(const QString &channelId, const QString &messageId, const QString &text)
{
    if (m_demo) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), messageId);
        o.insert(QStringLiteral("channel_id"), channelId);
        o.insert(QStringLiteral("content"), text);
        o.insert(QStringLiteral("edited_timestamp"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
        Store::instance().handleDispatch(QStringLiteral("MESSAGE_UPDATE"), o);
        return;
    }
    QJsonObject body;
    body.insert(QStringLiteral("content"), text);
    request("PATCH", QStringLiteral("/channels/%1/messages/%2").arg(channelId, messageId), body);
}

void Client::deleteMessage(const QString &channelId, const QString &messageId)
{
    if (m_demo) {
        Store::instance().removeMessage(channelId, messageId);
        return;
    }
    request("DELETE", QStringLiteral("/channels/%1/messages/%2").arg(channelId, messageId), QJsonValue::Undefined);
}

QString Client::emojiPath(const Reaction &r) const
{
    const QString e = r.emojiId.isEmpty() ? r.emojiName : r.emojiName + QLatin1Char(':') + r.emojiId;
    return QString::fromLatin1(QUrl::toPercentEncoding(e));
}

void Client::react(const QString &channelId, const QString &messageId, const Reaction &emoji, bool add)
{
    Store::instance().toggleLocalReaction(channelId, messageId, emoji, add, Store::instance().me().id);
    if (m_demo)
        return;
    request(add ? "PUT" : "DELETE",
            QStringLiteral("/channels/%1/messages/%2/reactions/%3/@me?location=Message").arg(channelId, messageId, emojiPath(emoji)),
            QJsonValue::Undefined);
}

void Client::setPinned(const QString &channelId, const QString &messageId, bool pinned)
{
    if (m_demo) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), messageId);
        o.insert(QStringLiteral("channel_id"), channelId);
        o.insert(QStringLiteral("pinned"), pinned);
        Store::instance().handleDispatch(QStringLiteral("MESSAGE_UPDATE"), o);
        emit Store::instance().pinsChanged(channelId);
        return;
    }
    request(pinned ? "PUT" : "DELETE", QStringLiteral("/channels/%1/pins/%2").arg(channelId, messageId), QJsonValue::Undefined);
}

void Client::pins(const QString &channelId, std::function<void(const QVector<Message> &)> done)
{
    if (m_demo) {
        QVector<Message> out;
        for (const Message &m : Store::instance().messages(channelId))
            if (m.pinned)
                out.prepend(m);
        done(out);
        return;
    }
    request("GET", QStringLiteral("/channels/%1/pins").arg(channelId), QJsonValue::Undefined,
            [done](int status, const QJsonDocument &doc) {
                QVector<Message> out;
                if (status == 200)
                    for (const QJsonValue &v : doc.array())
                        out << Store::instance().parseMessage(v.toObject());
                done(out);
            });
}

void Client::search(const QString &guildId, const QString &channelId, const QString &query,
                    std::function<void(const QVector<Message> &, int)> done)
{
    if (m_demo) {
        QVector<Message> out;
        const QStringList ids = guildId.isEmpty() ? QStringList{channelId} : Store::instance().guild(guildId).channelIds;
        for (const QString &c : ids)
            for (const Message &m : Store::instance().messages(c))
                if (m.content.contains(query, Qt::CaseInsensitive))
                    out.prepend(m);
        done(out, out.size());
        return;
    }
    const QString path = guildId.isEmpty() ? QStringLiteral("/channels/%1/messages/search").arg(channelId)
                                           : QStringLiteral("/guilds/%1/messages/search").arg(guildId);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("content"), query);
    request("GET", path + QLatin1Char('?') + q.toString(QUrl::FullyEncoded), QJsonValue::Undefined,
            [done](int status, const QJsonDocument &doc) {
                QVector<Message> out;
                if (status == 200) {
                    for (const QJsonValue &group : doc.object().value(QLatin1String("messages")).toArray()) {
                        for (const QJsonValue &v : group.toArray()) {
                            const QJsonObject o = v.toObject();
                            if (o.value(QLatin1String("hit")).toBool() || group.toArray().size() == 1)
                                out << Store::instance().parseMessage(o);
                        }
                    }
                }
                done(out, doc.object().value(QLatin1String("total_results")).toInt(out.size()));
            });
}

void Client::createThread(const QString &channelId, const QString &messageId, const QString &name)
{
    QJsonObject body;
    body.insert(QStringLiteral("name"), name);
    body.insert(QStringLiteral("auto_archive_duration"), 1440);
    if (messageId.isEmpty()) {
        body.insert(QStringLiteral("type"), 11);
        request("POST", QStringLiteral("/channels/%1/threads").arg(channelId), body);
    } else {
        request("POST", QStringLiteral("/channels/%1/messages/%2/threads").arg(channelId, messageId), body);
    }
}

void Client::typing(const QString &channelId)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (channelId == m_lastTypingChannel && now - m_lastTyping < 8000)
        return;
    m_lastTyping = now;
    m_lastTypingChannel = channelId;
    request("POST", QStringLiteral("/channels/%1/typing").arg(channelId), QJsonValue::Undefined, [](int, const QJsonDocument &) {});
}

void Client::ack(const QString &channelId, const QString &messageId)
{
    Store &st = Store::instance();
    const bool hadMentions = st.mentionCount(channelId) > 0;
    if (!st.isUnread(channelId) && !hadMentions && st.readMarker(channelId) == messageId)
        return;
    st.setRead(channelId, messageId);
    QJsonObject body;
    body.insert(QStringLiteral("token"), QJsonValue::Null);
    request("POST", QStringLiteral("/channels/%1/messages/%2/ack").arg(channelId, messageId), body, [](int, const QJsonDocument &) {});
}

void Client::markUnread(const QString &channelId, const QString &beforeMessageId)
{
    const QString marker = QString::number(Snowflake::value(beforeMessageId) - 1);
    ReadState r;
    r.lastMessageId = marker;
    Store::instance().putReadState(channelId, r);
    emit Store::instance().readStateChanged(channelId);
    QJsonObject body;
    body.insert(QStringLiteral("manual"), true);
    body.insert(QStringLiteral("mention_count"), 0);
    request("POST", QStringLiteral("/channels/%1/messages/%2/ack").arg(channelId, marker), body, [](int, const QJsonDocument &) {});
}

void Client::viewChannel(const QString &channelId)
{
    const Channel c = Store::instance().channel(channelId);
    if (m_demo || c.guildId.isEmpty() || !m_gateway->connected())
        return;
    m_gateway->subscribeGuild(c.guildId, ChannelType::isThread(c.type) ? c.parentId : channelId);
    m_subscribedGuild = c.guildId;
}

void Client::openDM(const QString &userId, std::function<void(const QString &)> done)
{
    Store &st = Store::instance();
    for (const QString &id : st.privateChannels()) {
        const Channel c = st.channel(id);
        if (c.type == ChannelType::DM && c.recipientIds == QStringList{userId}) {
            done(id);
            return;
        }
    }
    if (m_demo) {
        Channel c;
        c.id = Snowflake::fromTime(QDateTime::currentDateTimeUtc());
        c.type = ChannelType::DM;
        c.recipientIds << userId;
        st.putChannel(c);
        emit st.channelsChanged(QString());
        done(c.id);
        return;
    }
    QJsonObject body;
    body.insert(QStringLiteral("recipients"), QJsonArray{userId});
    request("POST", QStringLiteral("/users/@me/channels"), body, [this, done](int status, const QJsonDocument &doc) {
        if (status != 200) {
            emit error(errorText(status, doc));
            return;
        }
        Store &st = Store::instance();
        const Channel c = st.parseChannel(doc.object(), QString());
        st.putChannel(c);
        emit st.channelsChanged(QString());
        done(c.id);
    });
}

void Client::closeDM(const QString &channelId)
{
    request("DELETE", QStringLiteral("/channels/%1?silent=false").arg(channelId), QJsonValue::Undefined, [channelId](int, const QJsonDocument &) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), channelId);
        o.insert(QStringLiteral("type"), 1);
        Store::instance().handleDispatch(QStringLiteral("CHANNEL_DELETE"), o);
    });
}

void Client::setStatus(const QString &status)
{
    Store::instance().setMyStatus(status);
    if (m_demo)
        return;
    m_gateway->updatePresence(status);
    QJsonObject body;
    body.insert(QStringLiteral("status"), status);
    request("PATCH", QStringLiteral("/users/@me/settings"), body, [](int, const QJsonDocument &) {});
}

void Client::setMuted(const QString &guildId, const QString &channelId, bool muted)
{
    QJsonObject body;
    if (channelId.isEmpty()) {
        body.insert(QStringLiteral("muted"), muted);
    } else {
        QJsonObject ov, inner;
        inner.insert(QStringLiteral("muted"), muted);
        ov.insert(channelId, inner);
        body.insert(QStringLiteral("channel_overrides"), ov);
    }
    const QString gid = guildId.isEmpty() ? QStringLiteral("@me") : guildId;
    if (m_demo) {
        QJsonObject s;
        s.insert(QStringLiteral("guild_id"), guildId);
        s.insert(QStringLiteral("muted"), channelId.isEmpty() && muted);
        if (!channelId.isEmpty()) {
            QJsonObject co;
            co.insert(QStringLiteral("channel_id"), channelId);
            co.insert(QStringLiteral("muted"), muted);
            s.insert(QStringLiteral("channel_overrides"), QJsonArray{co});
        }
        Store::instance().handleDispatch(QStringLiteral("USER_GUILD_SETTINGS_UPDATE"), s);
        return;
    }
    request("PATCH", QStringLiteral("/users/@me/guilds/%1/settings").arg(gid), body, [](int status, const QJsonDocument &doc) {
        if (status == 200)
            Store::instance().handleDispatch(QStringLiteral("USER_GUILD_SETTINGS_UPDATE"), doc.object());
    });
}

void Client::addFriend(const QString &username, std::function<void(const QString &)> done)
{
    if (m_demo) {
        done(QString());
        return;
    }
    QJsonObject body;
    body.insert(QStringLiteral("username"), username.trimmed());
    body.insert(QStringLiteral("discriminator"), QJsonValue::Null);
    request("POST", QStringLiteral("/users/@me/relationships"), body, [done](int status, const QJsonDocument &doc) {
        done(status >= 200 && status < 300 ? QString() : errorText(status, doc));
    });
}

void Client::acceptFriend(const QString &userId)
{
    if (m_demo) {
        Store::instance().putRelationship(userId, Relationship::Friend);
        emit Store::instance().relationshipsChanged();
        return;
    }
    request("PUT", QStringLiteral("/users/@me/relationships/%1").arg(userId), QJsonObject());
}

void Client::removeRelationship(const QString &userId)
{
    if (m_demo) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), userId);
        Store::instance().handleDispatch(QStringLiteral("RELATIONSHIP_REMOVE"), o);
        return;
    }
    request("DELETE", QStringLiteral("/users/@me/relationships/%1").arg(userId), QJsonValue::Undefined);
}

void Client::block(const QString &userId)
{
    QJsonObject body;
    body.insert(QStringLiteral("type"), 2);
    request("PUT", QStringLiteral("/users/@me/relationships/%1").arg(userId), body);
}

void Client::joinInvite(const QString &code, std::function<void(const QString &)> done)
{
    QString c = code.trimmed();
    c = c.section(QLatin1Char('/'), -1);
    request("POST", QStringLiteral("/invites/%1").arg(c), QJsonObject(), [done](int status, const QJsonDocument &doc) {
        done(status >= 200 && status < 300 ? QString() : errorText(status, doc));
    });
}

void Client::leaveGuild(const QString &guildId)
{
    QJsonObject body;
    body.insert(QStringLiteral("lurking"), false);
    request("DELETE", QStringLiteral("/users/@me/guilds/%1").arg(guildId), body);
}

void Client::profile(const QString &userId, const QString &guildId, std::function<void(const QJsonObject &)> done)
{
    if (m_demo) {
        done(QJsonObject());
        return;
    }
    QString path = QStringLiteral("/users/%1/profile?with_mutual_guilds=true").arg(userId);
    if (!guildId.isEmpty())
        path += QStringLiteral("&guild_id=") + guildId;
    request("GET", path, QJsonValue::Undefined, [done](int status, const QJsonDocument &doc) {
        done(status == 200 ? doc.object() : QJsonObject());
    });
}
