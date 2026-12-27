#pragma once

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

namespace Converter {
struct Format {
    QString name;
    QString extension;
    QByteArray qtName;
    bool quality = false;
    bool alpha = false;
};

QList<Format> writableFormats();
Format formatForPath(const QString &path);
bool isPdf(const QString &path);
bool isImage(const QString &path);

struct Options {
    int quality = 85;
    qreal dpi = 150;
    int page = -1;
};

QImage renderPdfPage(const QString &pdf, int index, qreal dpi, QString *error = nullptr);
int pdfPageCount(const QString &pdf);

bool writeImages(const QList<QImage> &images, const QString &out, const Options &opt, QString *error, QStringList *written = nullptr);

bool convert(const QStringList &inputs, const QString &out, const Options &opt, QString *error, QStringList *written = nullptr);

int runCli(const QStringList &args);
}
