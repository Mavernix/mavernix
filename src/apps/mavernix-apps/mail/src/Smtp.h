#pragma once

#include "Imap.h"

#include <QObject>
#include <QSslSocket>
#include <QStringList>
#include <QTimer>
#include <functional>

class Smtp : public QObject {
    Q_OBJECT
public:
    using Done = std::function<void(bool ok, const QString &error)>;
    static void send(const ServerConfig &cfg, const QByteArray &from, const QList<QByteArray> &recipients, const QByteArray &message,
                     const Done &done);

private:
    Smtp(const ServerConfig &cfg, QObject *parent = nullptr);
    void onReadyRead();
    void reply(int code, const QStringList &lines);
    void command(const QByteArray &line);
    void finish(bool ok, const QString &error);

    enum Step { Greeting, Ehlo, StartTls, Ehlo2, AuthPlain, AuthXoauth, AuthLogin, AuthUser, AuthPass, MailFrom, RcptTo, Data, Body, Quit };
    ServerConfig m_cfg;
    QSslSocket *m_sock;
    QTimer m_timeout;
    Step m_step = Greeting;
    QByteArray m_buf;
    QStringList m_lines;
    QStringList m_ehlo;
    QByteArray m_from;
    QList<QByteArray> m_rcpt;
    int m_rcptNo = 0;
    QByteArray m_message;
    Done m_done;
    bool m_finished = false;
};
