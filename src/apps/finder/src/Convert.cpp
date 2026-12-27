#include "Convert.h"

#include "Alert.h"
#include "FileUtil.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QMenu>
#include <QMimeDatabase>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTextDocumentWriter>

namespace {
QString tr(const char *s)
{
    return QApplication::translate("Finder", s);
}

enum class Kind { None, Image, Pdf, Text, Document, Sheet, Slides, Audio, Video };

Kind kindOf(const QString &path)
{
    static QMimeDatabase db;
    const QFileInfo fi(path);
    if (!fi.isFile())
        return Kind::None;
    const QString mime = db.mimeTypeForFile(path).name();
    const QString ext = fi.suffix().toLower();
    if (mime == QLatin1String("application/pdf"))
        return Kind::Pdf;
    if (mime.startsWith(QLatin1String("image/")))
        return Kind::Image;
    if (mime.startsWith(QLatin1String("audio/")))
        return Kind::Audio;
    if (mime.startsWith(QLatin1String("video/")))
        return Kind::Video;
    static const QStringList text = {QStringLiteral("txt"), QStringLiteral("text"), QStringLiteral("md"),
                                     QStringLiteral("markdown"), QStringLiteral("html"), QStringLiteral("htm")};
    if (text.contains(ext))
        return Kind::Text;
    static const QStringList doc = {QStringLiteral("docx"), QStringLiteral("doc"), QStringLiteral("odt"), QStringLiteral("rtf"),
                                    QStringLiteral("pages"), QStringLiteral("wpd")};
    if (doc.contains(ext))
        return Kind::Document;
    static const QStringList sheet = {QStringLiteral("xlsx"), QStringLiteral("xls"), QStringLiteral("ods"), QStringLiteral("csv")};
    if (sheet.contains(ext))
        return Kind::Sheet;
    static const QStringList slides = {QStringLiteral("pptx"), QStringLiteral("ppt"), QStringLiteral("odp")};
    if (slides.contains(ext))
        return Kind::Slides;
    if (mime.startsWith(QLatin1String("text/")))
        return Kind::Text;
    return Kind::None;
}

QString tool(const QStringList &names)
{
    for (const QString &n : names) {
        const QString p = QStandardPaths::findExecutable(n);
        if (!p.isEmpty())
            return p;
    }
    return QString();
}

QString office()
{
    return tool({QStringLiteral("soffice"), QStringLiteral("libreoffice")});
}

QString ffmpeg()
{
    return tool({QStringLiteral("ffmpeg")});
}

QList<Convert::Target> targetsOfKind(Kind k)
{
    using T = Convert::Target;
    QList<T> out;
    auto add = [&](const QString &id, const QString &label, const QString &ext, const QString &missing = QString()) {
        out << T{id, label, ext, missing};
    };
    switch (k) {
    case Kind::Image: {
        const QList<QByteArray> can = QImageWriter::supportedImageFormats();
        const struct {
            const char *fmt, *label, *ext;
        } images[] = {{"png", "PNG Image", "png"},   {"jpeg", "JPEG Image", "jpg"}, {"heic", "HEIC Image", "heic"},
                      {"tiff", "TIFF Image", "tiff"}, {"gif", "GIF Image", "gif"},  {"bmp", "BMP Image", "bmp"},
                      {"webp", "WebP Image", "webp"}, {"ico", "Windows Icon", "ico"}};
        for (const auto &i : images)
            if (can.contains(i.fmt))
                add(QStringLiteral("img:") + QLatin1String(i.fmt), tr(i.label), QLatin1String(i.ext));
        add(QStringLiteral("img:pdf"), tr("PDF Document"), QStringLiteral("pdf"));
        break;
    }
    case Kind::Pdf: {
        const bool poppler = !tool({QStringLiteral("pdftoppm")}).isEmpty();
        const QString need = poppler ? QString() : QStringLiteral("poppler-utils");
        add(QStringLiteral("pdf:png"), tr("PNG Images (a page each)"), QStringLiteral("png"), need);
        add(QStringLiteral("pdf:jpeg"), tr("JPEG Images (a page each)"), QStringLiteral("jpg"), need);
        add(QStringLiteral("pdf:txt"), tr("Plain Text"), QStringLiteral("txt"), tool({QStringLiteral("pdftotext")}).isEmpty() ? QStringLiteral("poppler-utils") : QString());
        add(QStringLiteral("office:docx"), tr("Word Document"), QStringLiteral("docx"), office().isEmpty() ? QStringLiteral("LibreOffice") : QString());
        break;
    }
    case Kind::Text:
        add(QStringLiteral("text:pdf"), tr("PDF Document"), QStringLiteral("pdf"));
        add(QStringLiteral("text:txt"), tr("Plain Text"), QStringLiteral("txt"));
        add(QStringLiteral("text:html"), tr("Web Page (HTML)"), QStringLiteral("html"));
        add(QStringLiteral("text:md"), tr("Markdown"), QStringLiteral("md"));
        add(QStringLiteral("text:odt"), tr("OpenDocument Text"), QStringLiteral("odt"));
        add(QStringLiteral("office:docx"), tr("Word Document"), QStringLiteral("docx"), office().isEmpty() ? QStringLiteral("LibreOffice") : QString());
        break;
    case Kind::Document: {
        const QString need = office().isEmpty() ? QStringLiteral("LibreOffice") : QString();
        add(QStringLiteral("office:pdf"), tr("PDF Document"), QStringLiteral("pdf"), need);
        add(QStringLiteral("office:docx"), tr("Word Document"), QStringLiteral("docx"), need);
        add(QStringLiteral("office:odt"), tr("OpenDocument Text"), QStringLiteral("odt"), need);
        add(QStringLiteral("office:rtf"), tr("Rich Text (RTF)"), QStringLiteral("rtf"), need);
        add(QStringLiteral("office:html"), tr("Web Page (HTML)"), QStringLiteral("html"), need);
        add(QStringLiteral("office:txt"), tr("Plain Text"), QStringLiteral("txt"), need);
        break;
    }
    case Kind::Sheet: {
        const QString need = office().isEmpty() ? QStringLiteral("LibreOffice") : QString();
        add(QStringLiteral("office:pdf"), tr("PDF Document"), QStringLiteral("pdf"), need);
        add(QStringLiteral("office:xlsx"), tr("Excel Workbook"), QStringLiteral("xlsx"), need);
        add(QStringLiteral("office:ods"), tr("OpenDocument Spreadsheet"), QStringLiteral("ods"), need);
        add(QStringLiteral("office:csv"), tr("CSV (first sheet)"), QStringLiteral("csv"), need);
        break;
    }
    case Kind::Slides: {
        const QString need = office().isEmpty() ? QStringLiteral("LibreOffice") : QString();
        add(QStringLiteral("office:pdf"), tr("PDF Document"), QStringLiteral("pdf"), need);
        add(QStringLiteral("office:pptx"), tr("PowerPoint Presentation"), QStringLiteral("pptx"), need);
        add(QStringLiteral("office:odp"), tr("OpenDocument Presentation"), QStringLiteral("odp"), need);
        break;
    }
    case Kind::Audio: {
        const QString need = ffmpeg().isEmpty() ? QStringLiteral("FFmpeg") : QString();
        add(QStringLiteral("av:mp3"), tr("MP3 Audio"), QStringLiteral("mp3"), need);
        add(QStringLiteral("av:m4a"), tr("AAC Audio (M4A)"), QStringLiteral("m4a"), need);
        add(QStringLiteral("av:aiff"), tr("AIFF Audio"), QStringLiteral("aiff"), need);
        add(QStringLiteral("av:wav"), tr("WAVE Audio"), QStringLiteral("wav"), need);
        add(QStringLiteral("av:flac"), tr("FLAC Audio"), QStringLiteral("flac"), need);
        add(QStringLiteral("av:ogg"), tr("Ogg Vorbis Audio"), QStringLiteral("ogg"), need);
        break;
    }
    case Kind::Video: {
        const QString need = ffmpeg().isEmpty() ? QStringLiteral("FFmpeg") : QString();
        add(QStringLiteral("av:mp4"), tr("MPEG-4 Movie (H.264)"), QStringLiteral("mp4"), need);
        add(QStringLiteral("av:mov"), tr("QuickTime Movie"), QStringLiteral("mov"), need);
        add(QStringLiteral("av:webm"), tr("WebM Movie"), QStringLiteral("webm"), need);
        add(QStringLiteral("av:gif"), tr("Animated GIF"), QStringLiteral("gif"), need);
        add(QStringLiteral("av:m4a"), tr("Audio Only (M4A)"), QStringLiteral("m4a"), need);
        add(QStringLiteral("av:mp3"), tr("Audio Only (MP3)"), QStringLiteral("mp3"), need);
        break;
    }
    case Kind::None:
        break;
    }
    return out;
}
}

QList<Convert::Target> Convert::targetsFor(const QStringList &paths)
{
    if (paths.isEmpty())
        return {};
    const Kind k = kindOf(paths.first());
    for (const QString &p : paths)
        if (kindOf(p) != k)
            return {};
    QList<Target> out = targetsOfKind(k);
    if (paths.size() == 1) {
        QString ext = QFileInfo(paths.first()).suffix().toLower();
        if (ext == QLatin1String("jpeg"))
            ext = QStringLiteral("jpg");
        if (ext == QLatin1String("tif"))
            ext = QStringLiteral("tiff");
        if (ext == QLatin1String("htm"))
            ext = QStringLiteral("html");
        out.erase(std::remove_if(out.begin(), out.end(), [&](const Target &t) { return t.ext == ext; }), out.end());
    }
    return out;
}

void Convert::populate(QMenu *menu, QWidget *parent, const QStringList &paths)
{
    const QList<Target> targets = targetsFor(paths);
    if (targets.isEmpty()) {
        menu->addAction(tr("No Conversions"))->setEnabled(false);
        return;
    }
    for (const Target &t : targets) {
        QAction *a = menu->addAction(t.missing.isEmpty() ? t.label : tr("%1 (needs %2)").arg(t.label, t.missing));
        a->setEnabled(t.missing.isEmpty());
        QObject::connect(a, &QAction::triggered, parent, [parent, paths, t] { run(parent, paths, t); });
    }
}

void Convert::run(QWidget *parent, const QStringList &paths, const Target &target)
{
    QVector<FileJob::Item> items;
    QSet<QString> claimed;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        QString name = fi.completeBaseName() + QLatin1Char('.') + target.ext;
        if (target.id == QLatin1String("pdf:png") || target.id == QLatin1String("pdf:jpeg"))
            name = fi.completeBaseName() + tr(" (Pages)");
        name = FileUtil::uniqueName(fi.absolutePath(), name, false);
        QString dest = fi.absoluteDir().filePath(name);
        for (int i = 2; claimed.contains(dest); ++i)
            dest = fi.absoluteDir().filePath(QStringLiteral("%1 %2.%3").arg(fi.completeBaseName()).arg(i).arg(target.ext));
        claimed.insert(dest);
        items.append({p, dest});
    }
    auto *job = new ConvertJob(items, target);
    const QString first = QFileInfo(paths.first()).fileName();
    job->setTitle(paths.size() == 1 ? tr("Converting “%1” to %2").arg(first, target.label)
                                    : tr("Converting %1 items to %2").arg(paths.size()).arg(target.label));
    FileOps::startJob(parent, job, tr("Converting"));
}

ConvertJob::ConvertJob(const QVector<Item> &items, const Convert::Target &target, QObject *parent)
    : FileJob(false, items, parent)
    , m_target(target)
{
}

void ConvertJob::run()
{
    const QVector<Item> list = items();
    qint64 total = 0;
    QVector<qint64> sizes;
    for (const Item &i : list) {
        sizes << qMax<qint64>(1, QFileInfo(i.src).size());
        total += sizes.last();
    }
    m_bytesTotal.storeRelaxed(total);
    m_filesTotal.storeRelaxed(int(list.size()));
    m_preparing.storeRelaxed(0);
    qint64 done = 0;
    for (int n = 0; n < list.size(); ++n) {
        if (cancelled())
            break;
        const Item &i = list[n];
        setCurrent(i.src);
        QString error;
        if (convert(i, &error, sizes[n])) {
            QString made = i.dest;
            const QFileInfoList pages = QDir(made).entryInfoList(QDir::Files);
            if (QFileInfo(made).isDir() && pages.size() == 1) {
                const QFileInfo src(i.src);
                const QString single = src.absoluteDir().filePath(
                    FileUtil::uniqueName(src.absolutePath(), src.completeBaseName() + QLatin1Char('.') + pages.first().suffix(), false));
                if (QFile::rename(pages.first().absoluteFilePath(), single)) {
                    QDir().rmdir(made);
                    made = single;
                }
            }
            m_made << made;
        } else if (!cancelled()) {
            QFile::remove(i.dest);
            m_failed << QStringLiteral("%1: %2").arg(QFileInfo(i.src).fileName(), error.isEmpty() ? tr("it couldn’t be read") : error);
        }
        done += sizes[n];
        m_bytesDone.storeRelaxed(done);
        m_filesDone.storeRelaxed(n + 1);
        m_itemsDone.storeRelaxed(n + 1);
        emit progress(n + 1, int(list.size()));
    }
}

static bool writeImagePdf(const QImage &img, const QString &dest)
{
    QPdfWriter pdf(dest);
    pdf.setResolution(72);
    const qreal dpm = img.dotsPerMeterX() > 0 ? img.dotsPerMeterX() : 2834.6;
    const QSizeF points(img.width() * 2834.6 / dpm, img.height() * 2834.6 / dpm);
    pdf.setPageSize(QPageSize(points, QPageSize::Point));
    pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
    QPainter p(&pdf);
    if (!p.isActive())
        return false;
    p.drawImage(QRectF(QPointF(0, 0), points), img);
    return p.end();
}

bool ConvertJob::convert(const Item &item, QString *error, qint64 size)
{
    const QString id = m_target.id;
    const QString kind = id.section(QLatin1Char(':'), 0, 0);
    const QString fmt = id.section(QLatin1Char(':'), 1);

    if (kind == QLatin1String("img")) {
        QImageReader reader(item.src);
        reader.setAutoTransform(true);
        QImage img = reader.read();
        if (img.isNull()) {
            *error = reader.errorString();
            return false;
        }
        if (fmt == QLatin1String("pdf"))
            return writeImagePdf(img, item.dest);
        if ((fmt == QLatin1String("jpeg") || fmt == QLatin1String("bmp")) && img.hasAlphaChannel()) {
            QImage flat(img.size(), QImage::Format_RGB32);
            flat.fill(Qt::white);
            QPainter p(&flat);
            p.drawImage(0, 0, img);
            p.end();
            img = flat;
        }
        QImageWriter writer(item.dest, fmt.toLatin1());
        writer.setQuality(92);
        if (!writer.write(img)) {
            *error = writer.errorString();
            return false;
        }
        return true;
    }

    if (kind == QLatin1String("text")) {
        QFile f(item.src);
        if (!f.open(QIODevice::ReadOnly)) {
            *error = f.errorString();
            return false;
        }
        const QString data = QString::fromUtf8(f.readAll());
        const QString ext = QFileInfo(item.src).suffix().toLower();
        QTextDocument doc;
        if (ext == QLatin1String("html") || ext == QLatin1String("htm"))
            doc.setHtml(data);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        else if (ext == QLatin1String("md") || ext == QLatin1String("markdown"))
            doc.setMarkdown(data);
#endif
        else
            doc.setPlainText(data);
        if (fmt == QLatin1String("pdf")) {
            QPdfWriter pdf(item.dest);
            pdf.setPageSize(QPageSize(QPageSize::A4));
            pdf.setPageMargins(QMarginsF(20, 20, 20, 20), QPageLayout::Millimeter);
            doc.print(&pdf);
            return QFileInfo(item.dest).size() > 0;
        }
        if (fmt == QLatin1String("odt")) {
            QTextDocumentWriter w(item.dest, "odf");
            if (!w.write(&doc)) {
                *error = tr("it couldn’t be written");
                return false;
            }
            return true;
        }
        QString out;
        if (fmt == QLatin1String("html"))
            out = doc.toHtml();
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        else if (fmt == QLatin1String("md"))
            out = doc.toMarkdown();
#endif
        else
            out = doc.toPlainText();
        QFile o(item.dest);
        if (!o.open(QIODevice::WriteOnly)) {
            *error = o.errorString();
            return false;
        }
        o.write(out.toUtf8());
        return true;
    }

    if (kind == QLatin1String("pdf")) {
        if (fmt == QLatin1String("txt"))
            return runTool(tool({QStringLiteral("pdftotext")}), {QStringLiteral("-layout"), item.src, item.dest}, error, size);
        if (!QDir().mkpath(item.dest)) {
            *error = tr("the folder couldn’t be made");
            return false;
        }
        const QString prefix = QDir(item.dest).filePath(QFileInfo(item.src).completeBaseName());
        return runTool(tool({QStringLiteral("pdftoppm")}),
                       {fmt == QLatin1String("png") ? QStringLiteral("-png") : QStringLiteral("-jpeg"), QStringLiteral("-r"),
                        QStringLiteral("150"), item.src, prefix},
                       error, size);
    }

    if (kind == QLatin1String("office")) {
        QTemporaryDir tmp;
        if (!tmp.isValid()) {
            *error = tr("no room for a temporary file");
            return false;
        }
        QString filter = fmt;
        if (fmt == QLatin1String("txt"))
            filter = QStringLiteral("txt:Text (encoded):UTF8");
        else if (fmt == QLatin1String("html"))
            filter = QStringLiteral("html:XHTML Writer File:UTF8");
        if (!runTool(office(), {QStringLiteral("--headless"), QStringLiteral("--norestore"), QStringLiteral("--convert-to"), filter,
                                QStringLiteral("--outdir"), tmp.path(), item.src},
                     error, size))
            return false;
        const QString made = QDir(tmp.path()).filePath(QFileInfo(item.src).completeBaseName() + QLatin1Char('.') + fmt);
        if (!QFile::exists(made)) {
            *error = tr("LibreOffice couldn’t convert it");
            return false;
        }
        if (!QFile::copy(made, item.dest)) {
            *error = tr("the result couldn’t be saved");
            return false;
        }
        return true;
    }

    if (kind == QLatin1String("av")) {
        QStringList args = {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-y"), QStringLiteral("-i"), item.src};
        const auto list = [](const char *s) { return QString::fromLatin1(s).split(QLatin1Char(' ')); };
        if (fmt == QLatin1String("mp3"))
            args << list("-vn -c:a libmp3lame -q:a 2");
        else if (fmt == QLatin1String("m4a"))
            args << list("-vn -c:a aac -b:a 256k");
        else if (fmt == QLatin1String("aiff") || fmt == QLatin1String("wav"))
            args << list("-vn");
        else if (fmt == QLatin1String("flac"))
            args << list("-vn -c:a flac");
        else if (fmt == QLatin1String("ogg"))
            args << list("-vn -c:a libvorbis -q:a 6");
        else if (fmt == QLatin1String("mp4") || fmt == QLatin1String("mov"))
            args << list("-c:v libx264 -preset medium -crf 20 -pix_fmt yuv420p -c:a aac -b:a 192k -movflags +faststart");
        else if (fmt == QLatin1String("webm"))
            args << list("-c:v libvpx-vp9 -crf 32 -b:v 0 -c:a libopus");
        else if (fmt == QLatin1String("gif"))
            args << QStringLiteral("-vf") << QStringLiteral("fps=12,scale='min(480,iw)':-2:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse")
                 << QStringLiteral("-loop") << QStringLiteral("0");
        args << item.dest;
        return runTool(ffmpeg(), args, error, size, -1);
    }
    *error = tr("this conversion isn’t available");
    return false;
}

bool ConvertJob::runTool(const QString &program, const QStringList &args, QString *error, qint64 size, double durationSec)
{
    if (program.isEmpty()) {
        *error = tr("the program it needs isn’t installed");
        return false;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForStarted(10000)) {
        *error = tr("%1 couldn’t be started").arg(QFileInfo(program).fileName());
        return false;
    }
    const qint64 base = m_bytesDone.loadRelaxed();
    QString output;
    static const QRegularExpression durationRe(QStringLiteral("Duration: (\\d+):(\\d+):(\\d+\\.?\\d*)"));
    static const QRegularExpression timeRe(QStringLiteral("time=(\\d+):(\\d+):(\\d+\\.?\\d*)"));
    auto seconds = [](const QRegularExpressionMatch &m) {
        return m.captured(1).toDouble() * 3600 + m.captured(2).toDouble() * 60 + m.captured(3).toDouble();
    };
    while (!p.waitForFinished(200)) {
        if (cancelled()) {
            p.kill();
            p.waitForFinished(3000);
            return false;
        }
        const QString chunk = QString::fromUtf8(p.readAll());
        output += chunk;
        if (output.size() > 20000)
            output = output.right(8000);
        if (durationSec < 0) {
            const auto d = durationRe.match(output);
            if (d.hasMatch())
                durationSec = seconds(d);
        }
        if (durationSec > 0) {
            QRegularExpressionMatchIterator it = timeRe.globalMatch(chunk);
            double t = -1;
            while (it.hasNext())
                t = seconds(it.next());
            if (t >= 0)
                m_bytesDone.storeRelaxed(base + qint64(qMin(1.0, t / durationSec) * double(size)));
        }
        if (p.state() == QProcess::NotRunning)
            break;
    }
    output += QString::fromUtf8(p.readAll());
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        const QStringList lines = output.trimmed().split(QLatin1Char('\n'));
        *error = lines.isEmpty() ? tr("the converter failed") : lines.last().trimmed();
        return false;
    }
    return true;
}

QStringList ConvertJob::complete(QWidget *owner)
{
    if (!m_failed.isEmpty() && owner)
        Alerts::warning(owner, m_failed.size() == 1 ? tr("The item couldn’t be converted.") : tr("Some items couldn’t be converted."),
                        m_failed.join(QLatin1Char('\n')));
    FileOps::UndoStep step{FileOps::UndoStep::Created, {}};
    for (const QString &m : m_made)
        step.pairs.append({m, QString()});
    if (!step.pairs.isEmpty())
        FileOps::recordUndo(step);
    return m_made;
}
