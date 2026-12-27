#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>

namespace Mime {
struct Address {
    QString name;
    QString email;
    QString display() const;
    QString shortName() const;
};

struct Part {
    QByteArray type = "text/plain";
    QMap<QByteArray, QString> params;
    QByteArray disposition;
    QString filename;
    QByteArray contentId;
    QByteArray body;
    QList<Part> children;
};

struct Attachment {
    QString filename;
    QByteArray type;
    QByteArray contentId;
    QByteArray data;
    bool inlineImage = false;
};

struct Message {
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray header(const QByteArray &name) const;
    QString subject;
    Address from;
    QList<Address> to, cc, replyTo;
    QDateTime date;
    QByteArray messageId, inReplyTo, references;
    Part root;
    QString text;
    QString html;
    QList<Attachment> attachments;
};

Message parse(const QByteArray &raw);
Message parseHeaders(const QByteArray &raw);

QString decodeHeader(const QByteArray &value);
QString decodeText(const QByteArray &bytes, const QByteArray &charset);
QList<Address> parseAddresses(const QString &list);
QDateTime parseDate(const QByteArray &value);
QByteArray formatDate(const QDateTime &d);
QString htmlToText(const QString &html);

struct Outgoing {
    Address from;
    QList<Address> to, cc, bcc;
    QString subject;
    QString text;
    QString html;
    QList<Attachment> attachments;
    QByteArray inReplyTo, references;
    QByteArray messageId;
};
QByteArray build(Outgoing &m);
QByteArray encodeHeader(const QString &text);
QByteArray encodeAddresses(const QList<Address> &list);
QByteArray guessType(const QString &filename);
}
