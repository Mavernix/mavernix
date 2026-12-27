#include "Converter.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QPdfWriter>

#include <poppler-qt6.h>

#include <cstdio>
#include <memory>

namespace Converter {
QList<Format> writableFormats()
{
    const struct {
        const char *name, *ext, *qt;
        bool quality, alpha;
    } all[] = {
        {"GIF", "gif", "gif", false, true},          {"ICNS", "icns", "icns", false, true},
        {"JPEG", "jpg", "jpeg", true, false},        {"JPEG-2000", "jp2", "jp2", true, true},
        {"Microsoft BMP", "bmp", "bmp", false, false}, {"Microsoft Icon", "ico", "ico", false, true},
        {"PDF", "pdf", "pdf", false, true},          {"PNG", "png", "png", false, true},
        {"TGA", "tga", "tga", false, true},          {"TIFF", "tiff", "tiff", false, true},
        {"WebP", "webp", "webp", true, true},
    };
    const QList<QByteArray> supported = QImageWriter::supportedImageFormats();
    QList<Format> out;
    for (const auto &f : all) {
        if (qstrcmp(f.qt, "pdf") != 0 && !supported.contains(QByteArray(f.qt)))
            continue;
        out << Format{QString::fromLatin1(f.name), QString::fromLatin1(f.ext), QByteArray(f.qt), f.quality, f.alpha};
    }
    return out;
}

Format formatForPath(const QString &path)
{
    QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("jpeg") || ext == QLatin1String("jpe"))
        ext = QStringLiteral("jpg");
    if (ext == QLatin1String("tif"))
        ext = QStringLiteral("tiff");
    if (ext == QLatin1String("j2k") || ext == QLatin1String("jpf"))
        ext = QStringLiteral("jp2");
    for (const Format &f : writableFormats())
        if (f.extension == ext)
            return f;
    return {};
}

bool isPdf(const QString &path)
{
    QFile f(path);
    if (f.open(QIODevice::ReadOnly) && f.read(5) == "%PDF-")
        return true;
    return QFileInfo(path).suffix().compare(QLatin1String("pdf"), Qt::CaseInsensitive) == 0;
}

bool isImage(const QString &path)
{
    return !QImageReader::imageFormat(path).isEmpty();
}

static std::unique_ptr<Poppler::Document> openPdf(const QString &path, QString *error)
{
    auto doc = Poppler::Document::load(path);
    if (!doc || doc->isLocked()) {
        if (error)
            *error = doc ? QStringLiteral("The document is locked with a password.") : QStringLiteral("The file isn't a PDF document, or it is damaged.");
        return nullptr;
    }
    doc->setRenderHint(Poppler::Document::Antialiasing);
    doc->setRenderHint(Poppler::Document::TextAntialiasing);
    doc->setRenderHint(Poppler::Document::TextHinting);
    return doc;
}

int pdfPageCount(const QString &pdf)
{
    auto doc = openPdf(pdf, nullptr);
    return doc ? doc->numPages() : 0;
}

QImage renderPdfPage(const QString &pdf, int index, qreal dpi, QString *error)
{
    auto doc = openPdf(pdf, error);
    if (!doc)
        return {};
    std::unique_ptr<Poppler::Page> page(doc->page(index));
    if (!page) {
        if (error)
            *error = QStringLiteral("There is no page %1.").arg(index + 1);
        return {};
    }
    return page->renderToImage(dpi, dpi);
}

static QString numbered(const QString &out, int i, int count)
{
    if (count <= 1)
        return out;
    const QFileInfo fi(out);
    return fi.path() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral("-%1.").arg(i + 1) + fi.suffix();
}

bool writeImages(const QList<QImage> &images, const QString &out, const Options &opt, QString *error, QStringList *written)
{
    const Format f = formatForPath(out);
    if (f.name.isEmpty()) {
        if (error)
            *error = QStringLiteral("Preview can't save files of type “%1”.").arg(QFileInfo(out).suffix());
        return false;
    }
    if (images.isEmpty()) {
        if (error)
            *error = QStringLiteral("There is nothing to save.");
        return false;
    }
    if (f.qtName == "pdf") {
        QPdfWriter pdf(out);
        pdf.setCreator(QStringLiteral("Preview"));
        pdf.setResolution(300);
        QPainter *p = nullptr;
        for (int i = 0; i < images.size(); ++i) {
            const QImage &img = images[i];
            const qreal dpmX = img.dotsPerMeterX() > 100 ? img.dotsPerMeterX() : 72 / 0.0254;
            const qreal dpmY = img.dotsPerMeterY() > 100 ? img.dotsPerMeterY() : 72 / 0.0254;
            const QSizeF pts(img.width() / dpmX / 0.0254 * 72, img.height() / dpmY / 0.0254 * 72);
            pdf.setPageSize(QPageSize(pts, QPageSize::Point, QString(), QPageSize::ExactMatch));
            pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
            if (i == 0)
                p = new QPainter(&pdf);
            else
                pdf.newPage();
            const QRect target(0, 0, pdf.width(), pdf.height());
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawImage(target, img);
        }
        delete p;
        if (written)
            *written << out;
        return true;
    }
    for (int i = 0; i < images.size(); ++i) {
        const QString path = numbered(out, i, int(images.size()));
        QImage img = images[i];
        if (!f.alpha && img.hasAlphaChannel()) {
            QImage flat(img.size(), QImage::Format_RGB32);
            flat.setDotsPerMeterX(img.dotsPerMeterX());
            flat.setDotsPerMeterY(img.dotsPerMeterY());
            flat.fill(Qt::white);
            QPainter p(&flat);
            p.drawImage(0, 0, img);
            p.end();
            img = flat;
        }
        if (f.qtName == "icns" || f.qtName == "ico") {
            const int side = qMin(f.qtName == "ico" ? 256 : 1024, qMax(img.width(), img.height()));
            img = img.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        QImageWriter w(path, f.qtName);
        if (f.quality)
            w.setQuality(opt.quality);
        if (f.qtName == "tiff")
            w.setCompression(1);
        if (!w.write(img)) {
            if (error)
                *error = w.errorString();
            return false;
        }
        if (written)
            *written << path;
    }
    return true;
}

bool convert(const QStringList &inputs, const QString &out, const Options &opt, QString *error, QStringList *written)
{
    QList<QImage> images;
    const bool toPdf = formatForPath(out).qtName == "pdf";
    if (toPdf && inputs.size() == 1 && isPdf(inputs.first())) {
        if (QFileInfo(inputs.first()).absoluteFilePath() == QFileInfo(out).absoluteFilePath())
            return true;
        QFile::remove(out);
        if (!QFile::copy(inputs.first(), out)) {
            if (error)
                *error = QStringLiteral("The file couldn't be written.");
            return false;
        }
        if (written)
            *written << out;
        return true;
    }
    for (const QString &in : inputs) {
        if (!QFileInfo::exists(in)) {
            if (error)
                *error = QStringLiteral("The file “%1” doesn't exist.").arg(in);
            return false;
        }
        if (isPdf(in)) {
            auto doc = openPdf(in, error);
            if (!doc)
                return false;
            const int n = doc->numPages();
            for (int i = 0; i < n; ++i) {
                if (opt.page >= 0 && i != opt.page)
                    continue;
                std::unique_ptr<Poppler::Page> page(doc->page(i));
                QImage img = page->renderToImage(opt.dpi, opt.dpi);
                img.setDotsPerMeterX(qRound(opt.dpi / 0.0254));
                img.setDotsPerMeterY(qRound(opt.dpi / 0.0254));
                images << img;
            }
        } else {
            QImageReader r(in);
            r.setAutoTransform(true);
            do {
                const QImage img = r.read();
                if (img.isNull()) {
                    if (images.isEmpty() || r.currentImageNumber() <= 0) {
                        if (error)
                            *error = QStringLiteral("“%1” couldn't be opened: %2").arg(QFileInfo(in).fileName(), r.errorString());
                        return false;
                    }
                    break;
                }
                images << img;
                if (!toPdf)
                    break;
            } while (r.jumpToNextImage());
        }
    }
    return writeImages(images, out, opt, error, written);
}

int runCli(const QStringList &args)
{
    Options opt;
    QStringList files;
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args[i];
        if (a == QLatin1String("--quality") && i + 1 < args.size())
            opt.quality = args[++i].toInt();
        else if (a == QLatin1String("--dpi") && i + 1 < args.size())
            opt.dpi = args[++i].toDouble();
        else if (a == QLatin1String("--page") && i + 1 < args.size())
            opt.page = args[++i].toInt() - 1;
        else if (a == QLatin1String("--formats")) {
            for (const Format &f : writableFormats())
                std::printf("%s\t%s\n", qPrintable(f.extension), qPrintable(f.name));
            return 0;
        } else if (!a.startsWith(QLatin1String("--")))
            files << a;
    }
    if (files.size() < 2) {
        std::fprintf(stderr, "usage: mavernix-preview --convert <in>... <out> [--quality 0-100] [--dpi n] [--page n]\n"
                             "       mavernix-preview --convert --formats\n");
        return 2;
    }
    const QString out = files.takeLast();
    QString error;
    QStringList written;
    if (!convert(files, out, opt, &error, &written)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    for (const QString &w : written)
        std::printf("%s\n", qPrintable(w));
    return 0;
}
}
