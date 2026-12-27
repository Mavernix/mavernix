#pragma once

#include <QString>
#include <QStringList>

class QTextDocument;

namespace Formats {
enum class Kind { Unknown, Plain, Rtf, Rtfd, Html, WebArchive, Odt, Docx, WordXml, Doc, Markdown, Pdf };

struct Info {
    Kind kind;
    QString name;
    QString extension;
    bool canWrite;
};

QList<Info> writable(bool richText);
QString openFilter();
Kind kindForPath(const QString &path);
bool isRich(Kind k);
QString name(Kind k);
QString extension(Kind k);

struct LoadResult {
    bool ok = false;
    bool rich = true;
    QString error;
    QString encoding;
};

LoadResult load(const QString &path, QTextDocument *doc, const QString &plainFamily, qreal plainSize);
bool save(const QTextDocument *doc, const QString &path, Kind kind, QString *error);

QByteArray toRtf(const QTextDocument *doc, const QString &attachmentDir = QString());
bool fromRtf(const QByteArray &rtf, QTextDocument *doc, const QString &attachmentDir = QString());

int convert(const QString &in, const QString &out);
}
