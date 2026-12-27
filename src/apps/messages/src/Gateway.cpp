#include "Gateway.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QDebug>

static const bool kDebug = qEnvironmentVariableIsSet("MESSAGES_DEBUG");

static const char *kGateway = "wss://gateway.discord.gg/?v=9&encoding=json";

static const int kCapabilities = (1 << 2) | (1 << 3) | (1 << 4);

Gateway::Gateway(QObject *parent)
    : QObject(parent)
{
    m_heart.setSingleShot(false);
    connect(&m_heart, &QTimer::timeout, this, &Gateway::heartbeat);
    connect(&m_ws, &QWebSocket::textMessageReceived, this, &Gateway::onText);
    connect(&m_ws, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray &b) { onText(QString::fromUtf8(b)); });
    connect(&m_ws, &QWebSocket::disconnected, this, &Gateway::onClosed);
    connect(&m_ws, &QWebSocket::connected, this, [] {
        if (kDebug)
            qInfo() << "gateway connected";
    });
    connect(&m_ws, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this, [this](QAbstractSocket::SocketError) {
        if (kDebug)
            qInfo().noquote() << "gateway error" << m_ws.errorString();
    });
    connect(&m_ws, &QWebSocket::sslErrors, this, [](const QList<QSslError> &errors) {
        if (kDebug)
            for (const QSslError &e : errors)
                qInfo().noquote() << "gateway ssl" << e.errorString();
    });
    m_ws.setMaxAllowedIncomingMessageSize(256 * 1024 * 1024);
    m_ws.setMaxAllowedIncomingFrameSize(256 * 1024 * 1024);
}

QString Gateway::userAgent()
{
    return QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36");
}

QJsonObject Gateway::clientProperties()
{
    QJsonObject p;
    p.insert(QStringLiteral("os"), QStringLiteral("Linux"));
    p.insert(QStringLiteral("browser"), QStringLiteral("Chrome"));
    p.insert(QStringLiteral("device"), QString());
    p.insert(QStringLiteral("system_locale"), QLocale().name().replace(QLatin1Char('_'), QLatin1Char('-')));
    p.insert(QStringLiteral("browser_user_agent"), userAgent());
    p.insert(QStringLiteral("browser_version"), QStringLiteral("130.0.0.0"));
    p.insert(QStringLiteral("os_version"), QString());
    p.insert(QStringLiteral("referrer"), QString());
    p.insert(QStringLiteral("referring_domain"), QString());
    p.insert(QStringLiteral("release_channel"), QStringLiteral("stable"));
    p.insert(QStringLiteral("client_build_number"), 0);
    return p;
}

void Gateway::start(const QString &token)
{
    m_token = token;
    m_session.clear();
    m_seq = -1;
    m_stopping = false;
    m_backoff = 1;
    open();
}

void Gateway::stop()
{
    m_stopping = true;
    m_heart.stop();
    m_connected = false;
    m_ws.close();
}

void Gateway::open()
{
    emit stateChanged(tr("Connecting…"));
    const QUrl url = (!m_session.isEmpty() && m_resumeUrl.isValid())
        ? QUrl(m_resumeUrl.toString() + QStringLiteral("/?v=9&encoding=json"))
        : QUrl(QString::fromLatin1(kGateway));
    if (kDebug)
        qInfo().noquote() << "gateway open" << url.toString();
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setRawHeader("Origin", "https://discord.com");
    m_ws.open(req);
}

void Gateway::send(int op, const QJsonValue &d)
{
    QJsonObject o;
    o.insert(QStringLiteral("op"), op);
    o.insert(QStringLiteral("d"), d);
    m_ws.sendTextMessage(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void Gateway::heartbeat()
{
    if (!m_acked) {
        m_ws.abort();
        return;
    }
    m_acked = false;
    send(1, m_seq < 0 ? QJsonValue() : QJsonValue(double(m_seq)));
}

void Gateway::identify()
{
    if (!m_session.isEmpty() && m_seq >= 0) {
        QJsonObject d;
        d.insert(QStringLiteral("token"), m_token);
        d.insert(QStringLiteral("session_id"), m_session);
        d.insert(QStringLiteral("seq"), double(m_seq));
        send(6, d);
        return;
    }
    QJsonObject presence;
    presence.insert(QStringLiteral("status"), QStringLiteral("unknown"));
    presence.insert(QStringLiteral("since"), 0);
    presence.insert(QStringLiteral("activities"), QJsonArray());
    presence.insert(QStringLiteral("afk"), false);
    QJsonObject d;
    d.insert(QStringLiteral("token"), m_token);
    d.insert(QStringLiteral("capabilities"), kCapabilities);
    d.insert(QStringLiteral("properties"), clientProperties());
    d.insert(QStringLiteral("presence"), presence);
    d.insert(QStringLiteral("compress"), false);
    QJsonObject state;
    state.insert(QStringLiteral("guild_versions"), QJsonObject());
    d.insert(QStringLiteral("client_state"), state);
    send(2, d);
}

void Gateway::onText(const QString &text)
{
    const QJsonObject o = QJsonDocument::fromJson(text.toUtf8()).object();
    const int op = o.value(QLatin1String("op")).toInt();
    if (kDebug)
        qInfo().noquote() << "gateway op" << op << o.value(QLatin1String("t")).toString() << text.size() << "bytes";
    if (!o.value(QLatin1String("s")).isNull() && o.contains(QLatin1String("s")))
        m_seq = qint64(o.value(QLatin1String("s")).toDouble());
    switch (op) {
    case 10: {
        const int interval = o.value(QLatin1String("d")).toObject().value(QLatin1String("heartbeat_interval")).toInt(41250);
        m_acked = true;
        m_heart.start(interval);
        QTimer::singleShot(int(interval * QRandomGenerator::global()->generateDouble()), this, [this] {
            if (m_ws.state() == QAbstractSocket::ConnectedState)
                heartbeat();
        });
        identify();
        break;
    }
    case 11:
        m_acked = true;
        break;
    case 1:
        send(1, m_seq < 0 ? QJsonValue() : QJsonValue(double(m_seq)));
        break;
    case 7:
        m_ws.close();
        break;
    case 9:
        if (!o.value(QLatin1String("d")).toBool()) {
            m_session.clear();
            m_seq = -1;
        }
        QTimer::singleShot(1000 + QRandomGenerator::global()->bounded(4000), this, [this] { identify(); });
        break;
    case 0: {
        const QString t = o.value(QLatin1String("t")).toString();
        const QJsonObject d = o.value(QLatin1String("d")).toObject();
        if (t == QLatin1String("READY")) {
            m_session = d.value(QLatin1String("session_id")).toString();
            m_resumeUrl = QUrl(d.value(QLatin1String("resume_gateway_url")).toString());
            m_connected = true;
            m_backoff = 1;
            emit stateChanged(QString());
        } else if (t == QLatin1String("RESUMED")) {
            m_connected = true;
            m_backoff = 1;
            emit stateChanged(QString());
        }
        emit dispatch(t, d);
        break;
    }
    default:
        break;
    }
}

void Gateway::onClosed()
{
    m_heart.stop();
    m_connected = false;
    if (m_stopping)
        return;
    const int code = int(m_ws.closeCode());
    if (kDebug)
        qInfo().noquote() << "gateway closed" << code << m_ws.closeReason() << m_ws.errorString();
    if (code == 4004) {
        emit stateChanged(tr("Signed out"));
        emit authenticationFailed();
        return;
    }
    if (code == 4007 || code == 4009 || code == 4003) {
        m_session.clear();
        m_seq = -1;
    }
    scheduleReconnect();
}

void Gateway::scheduleReconnect()
{
    emit stateChanged(tr("Reconnecting…"));
    QTimer::singleShot(m_backoff * 1000, this, [this] {
        if (!m_stopping)
            open();
    });
    m_backoff = qMin(m_backoff * 2, 60);
}

void Gateway::updatePresence(const QString &status)
{
    QJsonObject d;
    d.insert(QStringLiteral("status"), status);
    d.insert(QStringLiteral("since"), 0);
    d.insert(QStringLiteral("activities"), QJsonArray());
    d.insert(QStringLiteral("afk"), false);
    send(3, d);
}

void Gateway::subscribeGuild(const QString &guildId, const QString &channelId)
{
    QJsonObject d;
    d.insert(QStringLiteral("guild_id"), guildId);
    d.insert(QStringLiteral("typing"), true);
    d.insert(QStringLiteral("threads"), true);
    d.insert(QStringLiteral("activities"), true);
    if (!channelId.isEmpty()) {
        QJsonObject chans;
        chans.insert(channelId, QJsonArray{QJsonArray{0, 99}});
        d.insert(QStringLiteral("channels"), chans);
    }
    send(14, d);
}
