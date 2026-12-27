#include "Smtp.h"
#include "OAuth.h"

#include <QPointer>

#include <QHostInfo>

void Smtp::send(const ServerConfig &cfg, const QByteArray &from, const QList<QByteArray> &recipients, const QByteArray &message,
                const Done &done)
{
    auto *s = new Smtp(cfg);
    s->m_from = from;
    s->m_rcpt = recipients;
    QByteArray m = message;
    if (!m.contains("\r\n"))
        m.replace("\n", "\r\n");
    if (m.startsWith('.'))
        m.prepend('.');
    m.replace("\r\n.", "\r\n..");
    if (!m.endsWith("\r\n"))
        m += "\r\n";
    s->m_message = m;
    s->m_done = done;
    s->m_timeout.start();
    if (cfg.security == Security::Ssl)
        s->m_sock->connectToHostEncrypted(cfg.host, quint16(cfg.port ? cfg.port : 465));
    else
        s->m_sock->connectToHost(cfg.host, quint16(cfg.port ? cfg.port : 587));
}

Smtp::Smtp(const ServerConfig &cfg, QObject *parent)
    : QObject(parent)
    , m_cfg(cfg)
    , m_sock(new QSslSocket(this))
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(120000);
    connect(&m_timeout, &QTimer::timeout, this, [this] { finish(false, tr("The server “%1” didn't respond.").arg(m_cfg.host)); });
    connect(m_sock, &QSslSocket::readyRead, this, &Smtp::onReadyRead);
    connect(m_sock, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
        if (e != QAbstractSocket::SslHandshakeFailedError)
            finish(false, m_sock->errorString());
    });
    connect(m_sock, &QSslSocket::sslErrors, this, [this](const QList<QSslError> &errors) {
        QStringList msgs;
        for (const QSslError &e : errors)
            msgs << e.errorString();
        finish(false, tr("The identity of “%1” can't be verified: %2").arg(m_cfg.host, msgs.join(QStringLiteral("; "))));
    });
    connect(m_sock, &QSslSocket::encrypted, this, [this] {
        if (m_step == StartTls) {
            m_step = Ehlo2;
            command("EHLO " + QHostInfo::localHostName().toUtf8());
        }
    });
}

void Smtp::command(const QByteArray &line)
{
    m_timeout.start();
    m_sock->write(line + "\r\n");
}

void Smtp::onReadyRead()
{
    m_buf += m_sock->readAll();
    m_timeout.start();
    while (true) {
        const int nl = m_buf.indexOf("\r\n");
        if (nl < 0)
            break;
        const QByteArray line = m_buf.left(nl);
        m_buf.remove(0, nl + 2);
        m_lines << QString::fromUtf8(line.mid(4));
        if (line.size() >= 4 && line[3] == '-')
            continue;
        const int code = line.left(3).toInt();
        const QStringList lines = m_lines;
        m_lines.clear();
        reply(code, lines);
        if (m_finished)
            return;
    }
}

void Smtp::reply(int code, const QStringList &lines)
{
    const QString text = lines.join(QLatin1Char(' '));
    auto bad = [&](const QString &what) { finish(false, QStringLiteral("%1 (%2 %3)").arg(what).arg(code).arg(text)); };
    auto authenticate = [&] {
        const QString auth = m_ehlo.filter(QStringLiteral("AUTH"), Qt::CaseInsensitive).join(QLatin1Char(' ')).toUpper();
        if (m_cfg.user.isEmpty() || auth.isEmpty()) {
            m_step = MailFrom;
            command("MAIL FROM:<" + m_from + ">" + (m_ehlo.join(QLatin1Char(' ')).contains(QLatin1String("8BITMIME"), Qt::CaseInsensitive) ? " BODY=8BITMIME" : ""));
            return;
        }
        if (!m_cfg.oauth.isEmpty()) {
            m_step = AuthXoauth;
            m_timeout.stop();
            QPointer<Smtp> self = this;
            OAuth::token(m_cfg.oauth, [self](const QString &tok, const QString &error) {
                if (!self)
                    return;
                if (tok.isEmpty())
                    self->finish(false, error);
                else
                    self->command("AUTH XOAUTH2 " + OAuth::xoauth2(self->m_cfg.user, tok));
            });
            return;
        }
        if (auth.contains(QLatin1String("PLAIN"))) {
            m_step = AuthPlain;
            command("AUTH PLAIN " + (QByteArray(1, '\0') + m_cfg.user.toUtf8() + '\0' + m_cfg.password.toUtf8()).toBase64());
        } else {
            m_step = AuthLogin;
            command("AUTH LOGIN");
        }
    };
    switch (m_step) {
    case Greeting:
        if (code != 220)
            return bad(tr("The server refused the connection."));
        m_step = Ehlo;
        command("EHLO " + QHostInfo::localHostName().toUtf8());
        break;
    case Ehlo:
    case Ehlo2:
        if (code != 250)
            return bad(tr("The server didn't accept the greeting."));
        m_ehlo = lines;
        if (m_step == Ehlo && m_cfg.security == Security::StartTls) {
            m_step = StartTls;
            command("STARTTLS");
            return;
        }
        authenticate();
        break;
    case StartTls:
        if (code != 220)
            return bad(tr("The server doesn't support a secure connection (STARTTLS)."));
        m_sock->startClientEncryption();
        break;
    case AuthXoauth:
        if (code == 334) {
            command(QByteArray());
            return;
        }
        if (code != 235)
            return bad(tr("“%1” didn't accept the sign-in. Open Online Accounts and sign in again.").arg(m_cfg.host));
        m_step = MailFrom;
        command("MAIL FROM:<" + m_from + ">");
        break;
    case AuthPlain:
    case AuthPass:
        if (code != 235)
            return bad(tr("The user name or password for “%1” is incorrect.").arg(m_cfg.host));
        m_step = MailFrom;
        command("MAIL FROM:<" + m_from + ">");
        break;
    case AuthLogin:
        if (code != 334)
            return bad(tr("The server refused to log in."));
        m_step = AuthUser;
        command(m_cfg.user.toUtf8().toBase64());
        break;
    case AuthUser:
        if (code != 334)
            return bad(tr("The server refused the user name."));
        m_step = AuthPass;
        command(m_cfg.password.toUtf8().toBase64());
        break;
    case MailFrom:
        if (code != 250)
            return bad(tr("The server refused the sender “%1”.").arg(QString::fromUtf8(m_from)));
        m_step = RcptTo;
        m_rcptNo = 0;
        command("RCPT TO:<" + m_rcpt.value(0) + ">");
        break;
    case RcptTo:
        if (code != 250 && code != 251)
            return bad(tr("The server refused the recipient “%1”.").arg(QString::fromUtf8(m_rcpt.value(m_rcptNo))));
        if (++m_rcptNo < m_rcpt.size()) {
            command("RCPT TO:<" + m_rcpt[m_rcptNo] + ">");
            return;
        }
        m_step = Data;
        command("DATA");
        break;
    case Data:
        if (code != 354)
            return bad(tr("The server refused the message."));
        m_step = Body;
        m_timeout.start();
        m_sock->write(m_message);
        m_sock->write(".\r\n");
        break;
    case Body:
        if (code != 250)
            return bad(tr("The server refused the message."));
        m_step = Quit;
        command("QUIT");
        finish(true, QString());
        break;
    case Quit:
        break;
    }
}

void Smtp::finish(bool ok, const QString &error)
{
    if (m_finished)
        return;
    m_finished = true;
    m_timeout.stop();
    if (!ok)
        m_sock->abort();
    else
        m_sock->disconnectFromHost();
    Done d = m_done;
    deleteLater();
    if (d)
        d(ok, error);
}
