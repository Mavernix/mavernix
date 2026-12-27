#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

class Gateway : public QObject {
    Q_OBJECT
public:
    explicit Gateway(QObject *parent = nullptr);
    void start(const QString &token);
    void stop();
    bool connected() const { return m_connected; }

    void send(int op, const QJsonValue &d);
    void updatePresence(const QString &status);
    void subscribeGuild(const QString &guildId, const QString &channelId);

    static QJsonObject clientProperties();
    static QString userAgent();

signals:
    void dispatch(const QString &type, const QJsonObject &d);
    void stateChanged(const QString &text);
    void authenticationFailed();

private:
    void open();
    void onText(const QString &text);
    void onClosed();
    void heartbeat();
    void identify();
    void scheduleReconnect();

    QWebSocket m_ws;
    QTimer m_heart;
    QString m_token, m_session;
    QUrl m_resumeUrl;
    qint64 m_seq = -1;
    bool m_acked = true;
    bool m_connected = false;
    bool m_stopping = false;
    int m_backoff = 1;
};
