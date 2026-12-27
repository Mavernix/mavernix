#pragma once

#include "Types.h"

#include <QJsonDocument>
#include <QObject>
#include <functional>

class Gateway;
class QNetworkAccessManager;
class QNetworkReply;

class Client : public QObject {
    Q_OBJECT
public:
    using Reply = std::function<void(int status, const QJsonDocument &body)>;

    static Client &instance();

    void setDemo(bool on) { m_demo = on; }
    bool demo() const { return m_demo; }

    QString savedToken() const;
    void signIn(const QString &token, bool remember);
    void signOut();
    bool signedIn() const { return !m_token.isEmpty() || m_demo; }
    QString connectionState() const { return m_state; }

    void passwordLogin(const QString &login, const QString &password,
                       std::function<void(const QString &token, const QString &mfaTicket, const QString &error)> done);
    void mfaLogin(const QString &ticket, const QString &code, std::function<void(const QString &token, const QString &error)> done);

    void loadHistory(const QString &channelId, const QString &before = QString());
    void loadAround(const QString &channelId, const QString &messageId);
    void sendMessage(const QString &channelId, const QString &text, const QString &replyTo, bool mentionReply,
                     const QStringList &files);
    void retry(const QString &channelId, const QString &nonce);
    void editMessage(const QString &channelId, const QString &messageId, const QString &text);
    void deleteMessage(const QString &channelId, const QString &messageId);
    void react(const QString &channelId, const QString &messageId, const Reaction &emoji, bool add);
    void setPinned(const QString &channelId, const QString &messageId, bool pinned);
    void pins(const QString &channelId, std::function<void(const QVector<Message> &)> done);
    void search(const QString &guildId, const QString &channelId, const QString &query,
                std::function<void(const QVector<Message> &, int total)> done);
    void createThread(const QString &channelId, const QString &messageId, const QString &name);
    void typing(const QString &channelId);
    void ack(const QString &channelId, const QString &messageId);
    void markUnread(const QString &channelId, const QString &beforeMessageId);

    void viewChannel(const QString &channelId);
    void openDM(const QString &userId, std::function<void(const QString &channelId)> done);
    void closeDM(const QString &channelId);
    void setStatus(const QString &status);
    void setMuted(const QString &guildId, const QString &channelId, bool muted);
    void addFriend(const QString &username, std::function<void(const QString &error)> done);
    void acceptFriend(const QString &userId);
    void removeRelationship(const QString &userId);
    void block(const QString &userId);
    void joinInvite(const QString &code, std::function<void(const QString &error)> done);
    void leaveGuild(const QString &guildId);
    void profile(const QString &userId, const QString &guildId, std::function<void(const QJsonObject &)> done);

    static QString errorText(int status, const QJsonDocument &body);

signals:
    void connectionStateChanged(const QString &text);
    void signedOut();
    void needsSignIn();
    void error(const QString &text);

private:
    Client();
    void request(const QByteArray &verb, const QString &path, const QJsonValue &body, Reply done = Reply());
    void requestMultipart(const QString &path, const QJsonObject &payload, const QStringList &files, Reply done);
    void finish(QNetworkReply *r, std::function<void()> again, Reply done);
    QString emojiPath(const Reaction &r) const;

    QNetworkAccessManager *m_net;
    Gateway *m_gateway;
    QString m_token;
    QString m_state;
    QString m_subscribedGuild;
    qint64 m_lastTyping = 0;
    QString m_lastTypingChannel;
    bool m_demo = false;
    struct Outgoing {
        QString text, replyTo;
        bool mention = true;
        QStringList files;
    };
    QHash<QString, Outgoing> m_outgoing;
};
