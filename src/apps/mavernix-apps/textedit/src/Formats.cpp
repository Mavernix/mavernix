#include "Formats.h"
#include "AquaTheme.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QPdfWriter>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QTextFragment>
#include <QTextImageFormat>
#include <QTextList>
#include <QUrl>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#ifdef HAVE_QZIP
#if __has_include(<QtCore/private/qzipreader_p.h>)
#include <QtCore/private/qzipreader_p.h>
#include <QtCore/private/qzipwriter_p.h>
#elif __has_include(<QtGui/private/qzipreader_p.h>)
#include <QtGui/private/qzipreader_p.h>
#include <QtGui/private/qzipwriter_p.h>
#else
#undef HAVE_QZIP
#endif
#endif

namespace Formats {
static qreal pxPerPt()
{
    static const qreal f = [] {
        if (QScreen *s = QGuiApplication::primaryScreen())
            return s->logicalDotsPerInchY() / 72.0;
        return 96.0 / 72.0;
    }();
    return f;
}
static qreal twipsToPx(int tw) { return tw / 20.0 * pxPerPt(); }
static int pxToTwips(qreal px) { return qRound(px / pxPerPt() * 20.0); }

QList<Info> writable(bool rich)
{
    if (!rich)
        return {{Kind::Plain, QStringLiteral("Plain Text"), QStringLiteral("txt"), true}};
    QList<Info> l = {
        {Kind::Rtf, QStringLiteral("Rich Text Format (RTF)"), QStringLiteral("rtf"), true},
        {Kind::Rtfd, QStringLiteral("Rich Text Format with Attachments (RTFD)"), QStringLiteral("rtfd"), true},
        {Kind::Html, QStringLiteral("Web Page (.html)"), QStringLiteral("html"), true},
        {Kind::Odt, QStringLiteral("OpenDocument Text (.odt)"), QStringLiteral("odt"), true},
    };
#ifdef HAVE_QZIP
    l.append({Kind::Docx, QStringLiteral("Word 2007 Format (.docx)"), QStringLiteral("docx"), true});
#endif
    l.append({Kind::Markdown, QStringLiteral("Markdown (.md)"), QStringLiteral("md"), true});
    l.append({Kind::Plain, QStringLiteral("Plain Text (.txt)"), QStringLiteral("txt"), true});
    return l;
}

QString openFilter()
{
    return QStringLiteral("Documents (*.rtf *.rtfd *.txt *.text *.html *.htm *.odt *.docx *.doc *.md *.markdown *.xml *.wpd *.pages *.log *.conf *.ini *.csv *.json *.sh *.py *.c *.cpp *.h);;"
                          "All Files (*)");
}

Kind kindForPath(const QString &path)
{
    const QFileInfo fi(path);
    const QString ext = fi.suffix().toLower();
    if (ext == QLatin1String("rtf"))
        return Kind::Rtf;
    if (ext == QLatin1String("rtfd"))
        return Kind::Rtfd;
    if (ext == QLatin1String("html") || ext == QLatin1String("htm") || ext == QLatin1String("xhtml"))
        return Kind::Html;
    if (ext == QLatin1String("webarchive"))
        return Kind::WebArchive;
    if (ext == QLatin1String("odt"))
        return Kind::Odt;
    if (ext == QLatin1String("docx"))
        return Kind::Docx;
    if (ext == QLatin1String("doc") || ext == QLatin1String("wpd") || ext == QLatin1String("pages"))
        return Kind::Doc;
    if (ext == QLatin1String("md") || ext == QLatin1String("markdown"))
        return Kind::Markdown;
    if (ext == QLatin1String("pdf"))
        return Kind::Pdf;
    return Kind::Plain;
}

bool isRich(Kind k)
{
    return k != Kind::Plain && k != Kind::Unknown;
}

QString name(Kind k)
{
    for (const Info &i : writable(true))
        if (i.kind == k)
            return i.name;
    return k == Kind::Doc ? QStringLiteral("Word 97 Format (.doc)") : QStringLiteral("Plain Text");
}

QString extension(Kind k)
{
    for (const Info &i : writable(true))
        if (i.kind == k)
            return i.extension;
    return k == Kind::Pdf ? QStringLiteral("pdf") : QStringLiteral("txt");
}

namespace {
struct RtfTables {
    QStringList fonts;
    QList<QColor> colors;
    int font(const QString &f)
    {
        int i = fonts.indexOf(f);
        if (i < 0) {
            fonts << f;
            i = fonts.size() - 1;
        }
        return i;
    }
    int color(const QColor &c)
    {
        for (int i = 0; i < colors.size(); ++i)
            if (colors[i].rgb() == c.rgb())
                return i + 1;
        colors << c;
        return colors.size();
    }
};

QByteArray rtfEscape(const QString &s)
{
    static QStringEncoder enc("windows-1252");
    QByteArray out;
    out.reserve(s.size() + 8);
    for (const QChar ch : s) {
        const ushort u = ch.unicode();
        if (u == '\\' || u == '{' || u == '}') {
            out += '\\';
            out += char(u);
        } else if (u == '\t') {
            out += "\\tab ";
        } else if (u == 0x2028 || u == '\n') {
            out += "\\line ";
        } else if (u == 0x00A0) {
            out += "\\~";
        } else if (u >= 0x20 && u < 0x80) {
            out += char(u);
        } else if (u < 0x20) {
            continue;
        } else {
            const QByteArray b = enc.encode(QString(ch));
            if (b.size() == 1 && b != "?" && !enc.hasError()) {
                out += "\\'" + QByteArray::number(uchar(b[0]), 16).rightJustified(2, '0');
            } else {
                out += "\\uc0\\u" + QByteArray::number(short(u)) + ' ';
            }
            enc.resetState();
        }
    }
    return out;
}

QString fontFamily(const QTextCharFormat &cf, const QTextDocument *doc)
{
    QStringList fams = cf.fontFamilies().toStringList();
    if (!fams.isEmpty() && !fams.first().isEmpty())
        return fams.first();
    return doc->defaultFont().family();
}

qreal pointSize(const QTextCharFormat &cf, const QTextDocument *doc)
{
    qreal s = cf.fontPointSize();
    if (s <= 0)
        s = doc->defaultFont().pointSizeF();
    return s > 0 ? s : 12;
}
}

QByteArray toRtf(const QTextDocument *doc, const QString &attachmentDir)
{
    RtfTables t;
    t.font(doc->defaultFont().family());
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat cf = it.fragment().charFormat();
            t.font(fontFamily(cf, doc));
            if (cf.hasProperty(QTextFormat::ForegroundBrush))
                t.color(cf.foreground().color());
            if (cf.hasProperty(QTextFormat::BackgroundBrush))
                t.color(cf.background().color());
        }

    QByteArray body;
    int imageNo = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat bf = b.blockFormat();
        body += "\\pard";
        if (bf.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore && b != doc->begin())
            body += "\\pagebb";
        const QList<QTextOption::Tab> tabs = bf.tabPositions();
        for (const QTextOption::Tab &tab : tabs) {
            if (tab.type == QTextOption::RightTab)
                body += "\\tqr";
            else if (tab.type == QTextOption::CenterTab)
                body += "\\tqc";
            else if (tab.type == QTextOption::DelimiterTab)
                body += "\\tqdec";
            body += "\\tx" + QByteArray::number(pxToTwips(tab.position));
        }
        QTextList *list = b.textList();
        qreal left = bf.leftMargin();
        qreal indent = bf.textIndent();
        if (list) {
            left += list->format().indent() * 36 * pxPerPt();
            indent = -18 * pxPerPt();
        }
        if (left)
            body += "\\li" + QByteArray::number(pxToTwips(left));
        if (indent)
            body += "\\fi" + QByteArray::number(pxToTwips(indent));
        if (bf.rightMargin())
            body += "\\ri" + QByteArray::number(pxToTwips(bf.rightMargin()));
        if (bf.topMargin())
            body += "\\sb" + QByteArray::number(pxToTwips(bf.topMargin()));
        if (bf.bottomMargin())
            body += "\\sa" + QByteArray::number(pxToTwips(bf.bottomMargin()));
        if (bf.lineHeightType() == QTextBlockFormat::ProportionalHeight && bf.lineHeight() != 100)
            body += "\\sl" + QByteArray::number(qRound(240 * bf.lineHeight() / 100.0)) + "\\slmult1";
        else if (bf.lineHeightType() == QTextBlockFormat::FixedHeight)
            body += "\\sl-" + QByteArray::number(pxToTwips(bf.lineHeight())) + "\\slmult0";
        else if (bf.lineHeightType() == QTextBlockFormat::MinimumHeight)
            body += "\\sl" + QByteArray::number(pxToTwips(bf.lineHeight())) + "\\slmult0";
        const Qt::Alignment al = bf.alignment();
        if (al & Qt::AlignHCenter)
            body += "\\qc";
        else if (al & Qt::AlignRight)
            body += "\\qr";
        else if (al & Qt::AlignJustify)
            body += "\\qj";
        else
            body += "\\ql\\qnatural";
        body += "\\pardirnatural\n";
        if (list) {
            QString marker;
            const QTextListFormat::Style st = list->format().style();
            if (st == QTextListFormat::ListDecimal)
                marker = QString::number(list->itemNumber(b) + 1) + QLatin1Char('.');
            else if (st == QTextListFormat::ListLowerAlpha)
                marker = QString(QChar('a' + list->itemNumber(b) % 26)) + QLatin1Char('.');
            else if (st == QTextListFormat::ListUpperAlpha)
                marker = QString(QChar('A' + list->itemNumber(b) % 26)) + QLatin1Char('.');
            else if (st == QTextListFormat::ListSquare)
                marker = QString(QChar(0x25AA));
            else if (st == QTextListFormat::ListCircle)
                marker = QString(QChar(0x25E6));
            else
                marker = QString(QChar(0x2022));
            body += "{\\listtext\t" + rtfEscape(marker) + "\t}";
        }
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat cf = frag.charFormat();
            if (cf.isImageFormat()) {
                const QTextImageFormat imf = cf.toImageFormat();
                const QVariant res = doc->resource(QTextDocument::ImageResource, QUrl(imf.name()));
                QImage img = res.value<QImage>();
                if (img.isNull())
                    img = QImage(imf.name());
                if (img.isNull())
                    continue;
                const qreal w = imf.width() > 0 ? imf.width() : img.width();
                const qreal h = imf.height() > 0 ? imf.height() : img.height();
                if (!attachmentDir.isEmpty()) {
                    const QString file = QStringLiteral("Pasted Graphic %1.png").arg(++imageNo);
                    img.save(attachmentDir + QLatin1Char('/') + file, "PNG");
                    body += "{{\\NeXTGraphic " + rtfEscape(file) + " \\width" + QByteArray::number(pxToTwips(w)) +
                            " \\height" + QByteArray::number(pxToTwips(h)) + "\n}\\uc0\\u-4 }";
                } else {
                    QByteArray png;
                    QBuffer buf(&png);
                    buf.open(QIODevice::WriteOnly);
                    img.save(&buf, "PNG");
                    body += "{\\pict\\pngblip\\picw" + QByteArray::number(img.width()) + "\\pich" + QByteArray::number(img.height()) +
                            "\\picwgoal" + QByteArray::number(pxToTwips(w)) + "\\pichgoal" + QByteArray::number(pxToTwips(h)) + "\n";
                    const QByteArray hex = png.toHex();
                    for (int i = 0; i < hex.size(); i += 128)
                        body += hex.mid(i, 128) + '\n';
                    body += "}";
                }
                continue;
            }
            QByteArray run = "\\f" + QByteArray::number(t.font(fontFamily(cf, doc)));
            run += "\\fs" + QByteArray::number(qRound(pointSize(cf, doc) * 2));
            run += cf.fontWeight() >= QFont::DemiBold ? "\\b" : "\\b0";
            run += cf.fontItalic() ? "\\i" : "\\i0";
            run += cf.fontUnderline() ? "\\ul" : "\\ulnone";
            run += cf.fontStrikeOut() ? "\\strike\\strikec0" : "\\strike0\\striked0";
            run += cf.hasProperty(QTextFormat::ForegroundBrush) ? "\\cf" + QByteArray::number(t.color(cf.foreground().color())) : "\\cf0";
            if (cf.hasProperty(QTextFormat::BackgroundBrush) && cf.background().style() != Qt::NoBrush)
                run += "\\cb" + QByteArray::number(t.color(cf.background().color()));
            if (cf.verticalAlignment() == QTextCharFormat::AlignSuperScript)
                run += "\\super";
            else if (cf.verticalAlignment() == QTextCharFormat::AlignSubScript)
                run += "\\sub";
            if (cf.fontCapitalization() == QFont::AllUppercase)
                run += "\\caps";
            if (cf.textOutline().style() != Qt::NoPen)
                run += "\\outl";
            QString text = frag.text();
            text.replace(QChar(0xFFFC), QString());
            if (cf.isAnchor() && !cf.anchorHref().isEmpty()) {
                body += "{\\field{\\*\\fldinst{HYPERLINK \"" + rtfEscape(cf.anchorHref()) + "\"}}{\\fldrslt " + run + ' ' +
                        rtfEscape(text) + "}}";
            } else {
                body += "{" + run + ' ' + rtfEscape(text) + "}";
            }
        }
        if (b.next().isValid())
            body += "\\\n";
    }

    QByteArray out = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf1038\\cocoasubrtf360\n{\\fonttbl";
    for (int i = 0; i < t.fonts.size(); ++i)
        out += "\\f" + QByteArray::number(i) + "\\fnil\\fcharset0 " + rtfEscape(t.fonts[i]) + ";";
    out += "}\n{\\colortbl;";
    for (const QColor &c : t.colors)
        out += "\\red" + QByteArray::number(c.red()) + "\\green" + QByteArray::number(c.green()) + "\\blue" +
               QByteArray::number(c.blue()) + ";";
    out += "}\n\\margl1440\\margr1440\\vieww9000\\viewh8400\\viewkind0\n";
    out += body;
    out += "}";
    return out;
}

namespace {
class RtfReader {
public:
    RtfReader(QTextDocument *doc, const QString &attachDir)
        : m_doc(doc)
        , m_cursor(doc)
        , m_dir(attachDir)
    {
    }

    bool parse(const QByteArray &data);

private:
    enum Dest { Text, FontTable, ColorTable, Skip, Pict, FldInst, NeXTGraphic };
    struct State {
        QTextCharFormat cf;
        QTextBlockFormat bf;
        int uc = 1;
        Dest dest = Text;
        bool pictRoot = false;
        bool fldInstRoot = false;
        bool graphicRoot = false;
        bool fontEntry = false;
    };

    void text(const QString &s);
    void flush();
    void control(const QByteArray &word, bool hasParam, int param);
    void endGroup(const State &popped);
    void paragraph();
    QColor color(int i) const { return i > 0 && i <= m_colors.size() ? m_colors[i - 1] : QColor(); }

    QTextDocument *m_doc;
    QTextCursor m_cursor;
    QString m_dir;
    QVector<State> m_stack;
    State m_s;
    QHash<int, QString> m_fonts;
    int m_fontDef = -1;
    QString m_fontName;
    QList<QColor> m_colors;
    int m_r = -1, m_g = -1, m_b = -1;
    bool m_colorStarted = false;
    QString m_buf;
    QTextCharFormat m_bufFmt;
    int m_skip = 0;
    QStringDecoder m_dec{"windows-1252"};
    QByteArray m_pictHex;
    QByteArray m_pictType;
    int m_picwGoal = 0, m_pichGoal = 0;
    QString m_fldInst, m_fieldUrl;
    QString m_graphicName;
    int m_graphicW = 0, m_graphicH = 0;
    bool m_dropPlaceholder = false;
    int m_imageNo = 0;
    QTextOption::TabType m_nextTab = QTextOption::LeftTab;
};

void RtfReader::flush()
{
    if (m_buf.isEmpty())
        return;
    m_cursor.insertText(m_buf, m_bufFmt);
    m_buf.clear();
}

void RtfReader::text(const QString &s)
{
    if (m_s.dest == FontTable) {
        for (QChar c : s) {
            if (c == QLatin1Char(';')) {
                if (m_fontDef >= 0)
                    m_fonts.insert(m_fontDef, m_fontName.trimmed());
                m_fontName.clear();
            } else {
                m_fontName += c;
            }
        }
        return;
    }
    if (m_s.dest == ColorTable) {
        for (QChar c : s)
            if (c == QLatin1Char(';')) {
                if (m_colorStarted)
                    m_colors << QColor(qMax(0, m_r), qMax(0, m_g), qMax(0, m_b));
                else if (!m_colors.isEmpty() || m_r >= 0)
                    m_colors << QColor();
                m_r = m_g = m_b = -1;
                m_colorStarted = false;
            }
        return;
    }
    if (m_s.dest == FldInst) {
        m_fldInst += s;
        return;
    }
    if (m_s.dest == Pict) {
        for (QChar c : s)
            if (QStringLiteral("0123456789abcdefABCDEF").contains(c))
                m_pictHex += char(c.unicode());
        return;
    }
    if (m_s.dest == NeXTGraphic) {
        m_graphicName += s;
        return;
    }
    if (m_s.dest == Skip)
        return;
    QString t = s;
    if (m_dropPlaceholder && !t.isEmpty()) {
        if (t.at(0) == QChar(0x00AC) || t.at(0) == QChar(0xFFFC))
            t.remove(0, 1);
        m_dropPlaceholder = false;
    }
    if (t.isEmpty())
        return;
    if (!(m_s.cf == m_bufFmt)) {
        flush();
        m_bufFmt = m_s.cf;
    }
    m_buf += t;
}

void RtfReader::paragraph()
{
    flush();
    m_cursor.setBlockFormat(m_s.bf);
    m_cursor.insertBlock(m_s.bf, m_s.cf);
}

void RtfReader::endGroup(const State &popped)
{
    if (popped.pictRoot) {
        flush();
        const QImage img = QImage::fromData(QByteArray::fromHex(m_pictHex));
        if (!img.isNull()) {
            const QString name = QStringLiteral("rtf-image-%1").arg(++m_imageNo);
            m_doc->addResource(QTextDocument::ImageResource, QUrl(name), img);
            QTextImageFormat f;
            f.setName(name);
            if (m_picwGoal > 0 && m_pichGoal > 0) {
                f.setWidth(twipsToPx(m_picwGoal));
                f.setHeight(twipsToPx(m_pichGoal));
            }
            m_cursor.insertImage(f);
        }
        m_pictHex.clear();
        m_picwGoal = m_pichGoal = 0;
    }
    if (popped.fldInstRoot) {
        static const QRegularExpression re(QStringLiteral("HYPERLINK\\s+\"([^\"]*)\""));
        const auto m = re.match(m_fldInst);
        m_fieldUrl = m.hasMatch() ? m.captured(1) : QString();
        m_fldInst.clear();
    }
    if (popped.graphicRoot) {
        flush();
        const QString file = m_graphicName.trimmed();
        m_graphicName.clear();
        const QImage img(m_dir + QLatin1Char('/') + file);
        if (!img.isNull()) {
            const QString name = QStringLiteral("rtfd-%1").arg(file);
            m_doc->addResource(QTextDocument::ImageResource, QUrl(name), img);
            QTextImageFormat f;
            f.setName(name);
            if (m_graphicW > 0 && m_graphicH > 0) {
                f.setWidth(twipsToPx(m_graphicW));
                f.setHeight(twipsToPx(m_graphicH));
            }
            m_cursor.insertImage(f);
        }
        m_dropPlaceholder = true;
        m_graphicW = m_graphicH = 0;
    }
    if (popped.fontEntry && m_fontDef >= 0 && !m_fontName.trimmed().isEmpty()) {
        m_fonts.insert(m_fontDef, m_fontName.trimmed());
        m_fontName.clear();
    }
}

void RtfReader::control(const QByteArray &w, bool hasParam, int param)
{
    State &s = m_s;
    if (w == "fonttbl") {
        s.dest = FontTable;
        return;
    }
    if (w == "colortbl") {
        s.dest = ColorTable;
        return;
    }
    if (w == "pict") {
        flush();
        s.dest = Pict;
        s.pictRoot = true;
        m_pictType.clear();
        return;
    }
    if (w == "fldinst") {
        s.dest = FldInst;
        s.fldInstRoot = true;
        return;
    }
    if (w == "fldrslt") {
        if (!m_fieldUrl.isEmpty()) {
            s.cf.setAnchor(true);
            s.cf.setAnchorHref(m_fieldUrl);
        }
        return;
    }
    if (w == "NeXTGraphic") {
        s.dest = NeXTGraphic;
        s.graphicRoot = true;
        return;
    }
    if (s.dest == NeXTGraphic) {
        if (w == "width")
            m_graphicW = param;
        else if (w == "height")
            m_graphicH = param;
        return;
    }
    static const QSet<QByteArray> skipDests = {"info", "stylesheet", "listtable", "listoverridetable", "header", "footer",
                                               "headerl", "headerr", "footerl", "footerr", "object", "themedata",
                                               "colorschememapping", "latentstyles", "rsidtbl", "generator", "xmlnstbl",
                                               "mmathPr", "datastore", "filetbl", "revtbl", "pgdsctbl", "footnote",
                                               "annotation", "bkmkstart", "bkmkend", "nonshppict", "expandedcolortbl"};
    if (skipDests.contains(w)) {
        s.dest = Skip;
        return;
    }
    if (s.dest == FontTable) {
        if (w == "f") {
            m_fontDef = param;
            m_fontName.clear();
        }
        return;
    }
    if (s.dest == ColorTable) {
        if (w == "red")
            m_r = param, m_colorStarted = true;
        else if (w == "green")
            m_g = param, m_colorStarted = true;
        else if (w == "blue")
            m_b = param, m_colorStarted = true;
        return;
    }
    if (s.dest == Pict) {
        if (w == "picwgoal")
            m_picwGoal = param;
        else if (w == "pichgoal")
            m_pichGoal = param;
        return;
    }
    if (s.dest == Skip || s.dest == FldInst)
        return;

    if (w == "par" || w == "sect") {
        paragraph();
        return;
    }
    if (w == "page") {
        paragraph();
        QTextBlockFormat bf = m_cursor.blockFormat();
        bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        m_cursor.setBlockFormat(bf);
        return;
    }
    static const QHash<QByteArray, ushort> chars = {
        {"line", 0x2028},     {"tab", '\t'},        {"emdash", 0x2014},   {"endash", 0x2013},
        {"bullet", 0x2022},   {"lquote", 0x2018},   {"rquote", 0x2019},   {"ldblquote", 0x201C},
        {"rdblquote", 0x201D}, {"emspace", 0x2003}, {"enspace", 0x2002},  {"qmspace", 0x2005},
    };
    if (chars.contains(w)) {
        text(QString(QChar(chars.value(w))));
        return;
    }
    if (w == "u") {
        int v = param;
        if (v < 0)
            v += 65536;
        text(QString(QChar(ushort(v))));
        m_skip = s.uc;
        return;
    }
    if (w == "uc") {
        s.uc = param;
        return;
    }
    if (w == "plain") {
        s.cf = QTextCharFormat();
        if (m_fonts.contains(0))
            s.cf.setFontFamilies({m_fonts.value(0)});
        s.cf.setFontPointSize(12);
        return;
    }
    if (w == "f") {
        if (m_fonts.contains(param))
            s.cf.setFontFamilies({m_fonts.value(param)});
        return;
    }
    if (w == "fs") {
        s.cf.setFontPointSize(param / 2.0);
        return;
    }
    const bool on = !hasParam || param != 0;
    if (w == "b") {
        s.cf.setFontWeight(on ? QFont::Bold : QFont::Normal);
        return;
    }
    if (w == "i") {
        s.cf.setFontItalic(on);
        return;
    }
    if (w == "ul" || w == "uld" || w == "uldb" || w == "ulth" || w == "ulw" || w == "uldash") {
        s.cf.setFontUnderline(on);
        return;
    }
    if (w == "ulnone") {
        s.cf.setFontUnderline(false);
        return;
    }
    if (w == "strike" || w == "striked") {
        s.cf.setFontStrikeOut(on);
        return;
    }
    if (w == "cf") {
        const QColor c = color(param);
        if (c.isValid())
            s.cf.setForeground(c);
        else
            s.cf.clearForeground();
        return;
    }
    if (w == "cb" || w == "highlight" || w == "chcbpat") {
        const QColor c = color(param);
        if (c.isValid())
            s.cf.setBackground(c);
        else
            s.cf.clearBackground();
        return;
    }
    if (w == "super") {
        s.cf.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        return;
    }
    if (w == "sub") {
        s.cf.setVerticalAlignment(QTextCharFormat::AlignSubScript);
        return;
    }
    if (w == "nosupersub") {
        s.cf.setVerticalAlignment(QTextCharFormat::AlignNormal);
        return;
    }
    if (w == "up" || w == "dn") {
        s.cf.setVerticalAlignment(param == 0 ? QTextCharFormat::AlignNormal
                                  : w == "up" ? QTextCharFormat::AlignSuperScript
                                              : QTextCharFormat::AlignSubScript);
        return;
    }
    if (w == "caps") {
        s.cf.setFontCapitalization(on ? QFont::AllUppercase : QFont::MixedCase);
        return;
    }
    if (w == "outl") {
        s.cf.setTextOutline(on ? QPen(Qt::black, 0.5) : QPen(Qt::NoPen));
        return;
    }
    if (w == "pard") {
        s.bf = QTextBlockFormat();
        return;
    }
    if (w == "ql" || w == "qnatural") {
        s.bf.setAlignment(Qt::AlignLeft | Qt::AlignAbsolute);
        return;
    }
    if (w == "qc") {
        s.bf.setAlignment(Qt::AlignHCenter);
        return;
    }
    if (w == "qr") {
        s.bf.setAlignment(Qt::AlignRight | Qt::AlignAbsolute);
        return;
    }
    if (w == "qj") {
        s.bf.setAlignment(Qt::AlignJustify);
        return;
    }
    if (w == "li") {
        s.bf.setLeftMargin(twipsToPx(param));
        return;
    }
    if (w == "ri") {
        s.bf.setRightMargin(twipsToPx(param));
        return;
    }
    if (w == "fi") {
        s.bf.setTextIndent(twipsToPx(param));
        return;
    }
    if (w == "sb") {
        s.bf.setTopMargin(twipsToPx(param));
        return;
    }
    if (w == "sa") {
        s.bf.setBottomMargin(twipsToPx(param));
        return;
    }
    if (w == "sl") {
        if (param == 0)
            s.bf.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
        else if (param < 0)
            s.bf.setLineHeight(twipsToPx(-param), QTextBlockFormat::FixedHeight);
        else
            s.bf.setLineHeight(twipsToPx(param), QTextBlockFormat::MinimumHeight);
        return;
    }
    if (w == "slmult") {
        if (param == 1 && s.bf.lineHeightType() == QTextBlockFormat::MinimumHeight) {
            const qreal twips = s.bf.lineHeight() / pxPerPt() * 20.0;
            s.bf.setLineHeight(qRound(twips / 240.0 * 100), QTextBlockFormat::ProportionalHeight);
        }
        return;
    }
    if (w == "tqr" || w == "tqc" || w == "tqdec") {
        m_nextTab = w == "tqr" ? QTextOption::RightTab : w == "tqc" ? QTextOption::CenterTab : QTextOption::DelimiterTab;
        return;
    }
    if (w == "tx") {
        QList<QTextOption::Tab> tabs = s.bf.tabPositions();
        tabs << QTextOption::Tab(twipsToPx(param), m_nextTab);
        s.bf.setTabPositions(tabs);
        m_nextTab = QTextOption::LeftTab;
        return;
    }
    if (w == "pagebb") {
        s.bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        return;
    }
}

bool RtfReader::parse(const QByteArray &data)
{
    if (!data.startsWith("{\\rtf"))
        return false;
    m_s.cf.setFontPointSize(12);
    const int n = data.size();
    int i = 0;
    bool starPending = false;
    while (i < n) {
        const char ch = data[i];
        if (ch == '{') {
            m_stack.push_back(m_s);
            m_s.pictRoot = m_s.fldInstRoot = m_s.graphicRoot = false;
            m_s.fontEntry = m_s.dest == FontTable;
            ++i;
            continue;
        }
        if (ch == '}') {
            flush();
            const State popped = m_s;
            if (!m_stack.isEmpty()) {
                m_s = m_stack.takeLast();
            }
            endGroup(popped);
            starPending = false;
            ++i;
            continue;
        }
        if (ch == '\\') {
            ++i;
            if (i >= n)
                break;
            const char c = data[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
                int start = i;
                while (i < n && ((data[i] >= 'a' && data[i] <= 'z') || (data[i] >= 'A' && data[i] <= 'Z')))
                    ++i;
                const QByteArray word = data.mid(start, i - start);
                bool hasParam = false;
                int param = 0;
                if (i < n && (data[i] == '-' || (data[i] >= '0' && data[i] <= '9'))) {
                    int ps = i;
                    if (data[i] == '-')
                        ++i;
                    while (i < n && data[i] >= '0' && data[i] <= '9')
                        ++i;
                    param = data.mid(ps, i - ps).toInt();
                    hasParam = true;
                }
                if (i < n && data[i] == ' ')
                    ++i;
                if (starPending) {
                    starPending = false;
                    static const QSet<QByteArray> known = {"fldinst", "NeXTGraphic"};
                    if (!known.contains(word)) {
                        m_s.dest = Skip;
                        continue;
                    }
                }
                if (m_skip > 0 && word != "u") {
                }
                control(word, hasParam, param);
                continue;
            }
            ++i;
            switch (c) {
            case '\'': {
                if (i + 1 < n) {
                    const QByteArray hex = data.mid(i, 2);
                    i += 2;
                    if (m_skip > 0) {
                        --m_skip;
                        break;
                    }
                    const char b = char(hex.toInt(nullptr, 16));
                    text(m_dec.decode(QByteArray(1, b)));
                }
                break;
            }
            case '*':
                starPending = true;
                break;
            case '~':
                text(QString(QChar(0x00A0)));
                break;
            case '_':
                text(QString(QChar(0x2011)));
                break;
            case '-':
                break;
            case '\n':
            case '\r':
                control("par", false, 0);
                break;
            default:
                if (m_skip > 0) {
                    --m_skip;
                    break;
                }
                text(QString(QChar::fromLatin1(char(c))));
                break;
            }
            continue;
        }
        if (ch == '\r' || ch == '\n') {
            ++i;
            continue;
        }
        int start = i;
        while (i < n && data[i] != '{' && data[i] != '}' && data[i] != '\\' && data[i] != '\r' && data[i] != '\n')
            ++i;
        QByteArray chunk = data.mid(start, i - start);
        while (m_skip > 0 && !chunk.isEmpty()) {
            chunk.remove(0, 1);
            --m_skip;
        }
        if (!chunk.isEmpty())
            text(m_dec.decode(chunk));
    }
    flush();
    m_cursor.setBlockFormat(m_s.bf);
    return true;
}
}

bool fromRtf(const QByteArray &rtf, QTextDocument *doc, const QString &attachmentDir)
{
    doc->clear();
    RtfReader r(doc, attachmentDir);
    return r.parse(rtf);
}

#ifdef HAVE_QZIP
namespace {
const char *W = "http://schemas.openxmlformats.org/wordprocessingml/2006/main";

QString hexColor(const QColor &c)
{
    return c.name().mid(1).toUpper();
}

static const struct {
    QTextListFormat::Style style;
    const char *fmt;
    const char *text;
} kDocxLists[] = {
    {QTextListFormat::ListDisc, "bullet", "\u2022"},
    {QTextListFormat::ListCircle, "bullet", "\u25E6"},
    {QTextListFormat::ListSquare, "bullet", "\u25AA"},
    {QTextListFormat::ListDecimal, "decimal", "%1."},
    {QTextListFormat::ListLowerAlpha, "lowerLetter", "%1."},
    {QTextListFormat::ListUpperAlpha, "upperLetter", "%1."},
    {QTextListFormat::ListLowerRoman, "lowerRoman", "%1."},
    {QTextListFormat::ListUpperRoman, "upperRoman", "%1."},
};

static int docxNumId(QTextListFormat::Style st)
{
    for (int i = 0; i < int(std::size(kDocxLists)); ++i)
        if (kDocxLists[i].style == st)
            return i + 1;
    return 1;
}

static QByteArray docxNumbering()
{
    QString out = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                                 "<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">");
    for (int i = 0; i < int(std::size(kDocxLists)); ++i) {
        out += QStringLiteral("<w:abstractNum w:abstractNumId=\"%1\"><w:multiLevelType w:val=\"hybridMultilevel\"/>").arg(i);
        for (int lvl = 0; lvl < 9; ++lvl) {
            QString text = QString::fromUtf8(kDocxLists[i].text);
            text.replace(QLatin1String("%1"), QStringLiteral("%%1").arg(lvl + 1));
            out += QStringLiteral("<w:lvl w:ilvl=\"%1\"><w:start w:val=\"1\"/><w:numFmt w:val=\"%2\"/><w:lvlText w:val=\"%3\"/>"
                                  "<w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"%4\" w:hanging=\"360\"/></w:pPr></w:lvl>")
                       .arg(lvl)
                       .arg(QLatin1String(kDocxLists[i].fmt), text.toHtmlEscaped())
                       .arg(720 * (lvl + 1));
        }
        out += QStringLiteral("</w:abstractNum>");
    }
    for (int i = 0; i < int(std::size(kDocxLists)); ++i)
        out += QStringLiteral("<w:num w:numId=\"%1\"><w:abstractNumId w:val=\"%2\"/></w:num>").arg(i + 1).arg(i);
    out += QStringLiteral("</w:numbering>");
    return out.toUtf8();
}

QByteArray docxDocument(const QTextDocument *doc, QList<QPair<QString, QByteArray>> &media, QStringList &rels)
{
    QByteArray out;
    QXmlStreamWriter x(&out);
    x.writeStartDocument(QStringLiteral("1.0"), true);
    x.writeStartElement(QStringLiteral("w:document"));
    x.writeAttribute(QStringLiteral("xmlns:w"), QString::fromLatin1(W));
    x.writeAttribute(QStringLiteral("xmlns:r"), QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships"));
    x.writeAttribute(QStringLiteral("xmlns:wp"), QStringLiteral("http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing"));
    x.writeAttribute(QStringLiteral("xmlns:a"), QStringLiteral("http://schemas.openxmlformats.org/drawingml/2006/main"));
    x.writeAttribute(QStringLiteral("xmlns:pic"), QStringLiteral("http://schemas.openxmlformats.org/drawingml/2006/picture"));
    x.writeStartElement(QStringLiteral("w:body"));
    int rid = 10;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat bf = b.blockFormat();
        x.writeStartElement(QStringLiteral("w:p"));
        x.writeStartElement(QStringLiteral("w:pPr"));
        if (b.textList()) {
            x.writeEmptyElement(QStringLiteral("w:pStyle"));
            x.writeAttribute(QStringLiteral("w:val"), QStringLiteral("ListParagraph"));
        }
        if (bf.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) {
            x.writeEmptyElement(QStringLiteral("w:pageBreakBefore"));
        }
        if (QTextList *list = b.textList()) {
            x.writeStartElement(QStringLiteral("w:numPr"));
            x.writeEmptyElement(QStringLiteral("w:ilvl"));
            x.writeAttribute(QStringLiteral("w:val"), QString::number(qBound(0, list->format().indent() - 1, 8)));
            x.writeEmptyElement(QStringLiteral("w:numId"));
            x.writeAttribute(QStringLiteral("w:val"), QString::number(docxNumId(list->format().style())));
            x.writeEndElement();
        }
        if (!bf.tabPositions().isEmpty()) {
            x.writeStartElement(QStringLiteral("w:tabs"));
            for (const QTextOption::Tab &t : bf.tabPositions()) {
                x.writeEmptyElement(QStringLiteral("w:tab"));
                x.writeAttribute(QStringLiteral("w:val"), t.type == QTextOption::RightTab ? QStringLiteral("right")
                                                          : t.type == QTextOption::CenterTab ? QStringLiteral("center")
                                                          : t.type == QTextOption::DelimiterTab ? QStringLiteral("decimal")
                                                                                                : QStringLiteral("left"));
                x.writeAttribute(QStringLiteral("w:pos"), QString::number(pxToTwips(t.position)));
            }
            x.writeEndElement();
        }
        x.writeEmptyElement(QStringLiteral("w:spacing"));
        x.writeAttribute(QStringLiteral("w:before"), QString::number(pxToTwips(bf.topMargin())));
        x.writeAttribute(QStringLiteral("w:after"), QString::number(pxToTwips(bf.bottomMargin())));
        if (bf.lineHeightType() == QTextBlockFormat::ProportionalHeight) {
            x.writeAttribute(QStringLiteral("w:line"), QString::number(qRound(240 * bf.lineHeight() / 100.0)));
            x.writeAttribute(QStringLiteral("w:lineRule"), QStringLiteral("auto"));
        } else if (bf.lineHeightType() != QTextBlockFormat::SingleHeight) {
            x.writeAttribute(QStringLiteral("w:line"), QString::number(pxToTwips(bf.lineHeight())));
            x.writeAttribute(QStringLiteral("w:lineRule"),
                             bf.lineHeightType() == QTextBlockFormat::FixedHeight ? QStringLiteral("exact") : QStringLiteral("atLeast"));
        }
        if (bf.leftMargin() || bf.rightMargin() || bf.textIndent()) {
            x.writeEmptyElement(QStringLiteral("w:ind"));
            x.writeAttribute(QStringLiteral("w:left"), QString::number(pxToTwips(bf.leftMargin())));
            x.writeAttribute(QStringLiteral("w:right"), QString::number(pxToTwips(bf.rightMargin())));
            if (bf.textIndent() > 0)
                x.writeAttribute(QStringLiteral("w:firstLine"), QString::number(pxToTwips(bf.textIndent())));
            else if (bf.textIndent() < 0)
                x.writeAttribute(QStringLiteral("w:hanging"), QString::number(pxToTwips(-bf.textIndent())));
        }
        const Qt::Alignment al = bf.alignment();
        x.writeEmptyElement(QStringLiteral("w:jc"));
        x.writeAttribute(QStringLiteral("w:val"), al & Qt::AlignHCenter ? QStringLiteral("center")
                                                  : al & Qt::AlignRight ? QStringLiteral("right")
                                                  : al & Qt::AlignJustify ? QStringLiteral("both")
                                                                          : QStringLiteral("left"));
        x.writeEndElement();
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat cf = frag.charFormat();
            if (cf.isImageFormat()) {
                const QTextImageFormat imf = cf.toImageFormat();
                QImage img = doc->resource(QTextDocument::ImageResource, QUrl(imf.name())).value<QImage>();
                if (img.isNull())
                    img = QImage(imf.name());
                if (img.isNull())
                    continue;
                QByteArray png;
                QBuffer buf(&png);
                buf.open(QIODevice::WriteOnly);
                img.save(&buf, "PNG");
                const QString file = QStringLiteral("image%1.png").arg(media.size() + 1);
                media.append({file, png});
                const QString id = QStringLiteral("rId%1").arg(++rid);
                rels << QStringLiteral("<Relationship Id=\"%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" Target=\"media/%2\"/>")
                            .arg(id, file);
                const qreal w = imf.width() > 0 ? imf.width() : img.width();
                const qreal h = imf.height() > 0 ? imf.height() : img.height();
                const qint64 cx = qint64(w / pxPerPt() * 12700), cy = qint64(h / pxPerPt() * 12700);
                x.writeStartElement(QStringLiteral("w:r"));
                x.writeStartElement(QStringLiteral("w:drawing"));
                x.writeStartElement(QStringLiteral("wp:inline"));
                x.writeEmptyElement(QStringLiteral("wp:extent"));
                x.writeAttribute(QStringLiteral("cx"), QString::number(cx));
                x.writeAttribute(QStringLiteral("cy"), QString::number(cy));
                x.writeEmptyElement(QStringLiteral("wp:docPr"));
                x.writeAttribute(QStringLiteral("id"), QString::number(media.size()));
                x.writeAttribute(QStringLiteral("name"), file);
                x.writeStartElement(QStringLiteral("a:graphic"));
                x.writeStartElement(QStringLiteral("a:graphicData"));
                x.writeAttribute(QStringLiteral("uri"), QStringLiteral("http://schemas.openxmlformats.org/drawingml/2006/picture"));
                x.writeStartElement(QStringLiteral("pic:pic"));
                x.writeStartElement(QStringLiteral("pic:nvPicPr"));
                x.writeEmptyElement(QStringLiteral("pic:cNvPr"));
                x.writeAttribute(QStringLiteral("id"), QString::number(media.size()));
                x.writeAttribute(QStringLiteral("name"), file);
                x.writeEmptyElement(QStringLiteral("pic:cNvPicPr"));
                x.writeEndElement();
                x.writeStartElement(QStringLiteral("pic:blipFill"));
                x.writeEmptyElement(QStringLiteral("a:blip"));
                x.writeAttribute(QStringLiteral("r:embed"), id);
                x.writeStartElement(QStringLiteral("a:stretch"));
                x.writeEmptyElement(QStringLiteral("a:fillRect"));
                x.writeEndElement();
                x.writeEndElement();
                x.writeStartElement(QStringLiteral("pic:spPr"));
                x.writeStartElement(QStringLiteral("a:xfrm"));
                x.writeEmptyElement(QStringLiteral("a:off"));
                x.writeAttribute(QStringLiteral("x"), QStringLiteral("0"));
                x.writeAttribute(QStringLiteral("y"), QStringLiteral("0"));
                x.writeEmptyElement(QStringLiteral("a:ext"));
                x.writeAttribute(QStringLiteral("cx"), QString::number(cx));
                x.writeAttribute(QStringLiteral("cy"), QString::number(cy));
                x.writeEndElement();
                x.writeStartElement(QStringLiteral("a:prstGeom"));
                x.writeAttribute(QStringLiteral("prst"), QStringLiteral("rect"));
                x.writeEndElement();
                x.writeEndElement();
                x.writeEndElement();
                x.writeEndElement();
                x.writeEndElement();
                x.writeEndElement();
                x.writeEndElement();
                x.writeEndElement();
                continue;
            }
            const bool link = cf.isAnchor() && !cf.anchorHref().isEmpty();
            if (link) {
                const QString id = QStringLiteral("rId%1").arg(++rid);
                QString href = cf.anchorHref().toHtmlEscaped();
                rels << QStringLiteral("<Relationship Id=\"%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink\" Target=\"%2\" TargetMode=\"External\"/>")
                            .arg(id, href);
                x.writeStartElement(QStringLiteral("w:hyperlink"));
                x.writeAttribute(QStringLiteral("r:id"), id);
            }
            const QStringList pieces = frag.text().split(QRegularExpression(QStringLiteral("([\\t\\x{2028}])")), Qt::KeepEmptyParts);
            const QString text = frag.text();
            int pos = 0;
            auto writeRun = [&](const QString &t, int special) {
                x.writeStartElement(QStringLiteral("w:r"));
                x.writeStartElement(QStringLiteral("w:rPr"));
                const QString fam = fontFamily(cf, doc);
                x.writeEmptyElement(QStringLiteral("w:rFonts"));
                x.writeAttribute(QStringLiteral("w:ascii"), fam);
                x.writeAttribute(QStringLiteral("w:hAnsi"), fam);
                x.writeAttribute(QStringLiteral("w:cs"), fam);
                if (cf.fontWeight() >= QFont::DemiBold)
                    x.writeEmptyElement(QStringLiteral("w:b"));
                if (cf.fontItalic())
                    x.writeEmptyElement(QStringLiteral("w:i"));
                if (cf.fontStrikeOut())
                    x.writeEmptyElement(QStringLiteral("w:strike"));
                if (cf.textOutline().style() != Qt::NoPen)
                    x.writeEmptyElement(QStringLiteral("w:outline"));
                if (cf.fontCapitalization() == QFont::AllUppercase)
                    x.writeEmptyElement(QStringLiteral("w:caps"));
                if (cf.hasProperty(QTextFormat::ForegroundBrush)) {
                    x.writeEmptyElement(QStringLiteral("w:color"));
                    x.writeAttribute(QStringLiteral("w:val"), hexColor(cf.foreground().color()));
                }
                x.writeEmptyElement(QStringLiteral("w:sz"));
                x.writeAttribute(QStringLiteral("w:val"), QString::number(qRound(pointSize(cf, doc) * 2)));
                if (cf.fontUnderline()) {
                    x.writeEmptyElement(QStringLiteral("w:u"));
                    x.writeAttribute(QStringLiteral("w:val"), QStringLiteral("single"));
                }
                if (cf.hasProperty(QTextFormat::BackgroundBrush) && cf.background().style() != Qt::NoBrush) {
                    x.writeEmptyElement(QStringLiteral("w:shd"));
                    x.writeAttribute(QStringLiteral("w:val"), QStringLiteral("clear"));
                    x.writeAttribute(QStringLiteral("w:color"), QStringLiteral("auto"));
                    x.writeAttribute(QStringLiteral("w:fill"), hexColor(cf.background().color()));
                }
                if (cf.verticalAlignment() == QTextCharFormat::AlignSuperScript || cf.verticalAlignment() == QTextCharFormat::AlignSubScript) {
                    x.writeEmptyElement(QStringLiteral("w:vertAlign"));
                    x.writeAttribute(QStringLiteral("w:val"), cf.verticalAlignment() == QTextCharFormat::AlignSuperScript
                                                                  ? QStringLiteral("superscript")
                                                                  : QStringLiteral("subscript"));
                }
                x.writeEndElement();
                if (special == '\t')
                    x.writeEmptyElement(QStringLiteral("w:tab"));
                else if (special == 0x2028)
                    x.writeEmptyElement(QStringLiteral("w:br"));
                else {
                    x.writeStartElement(QStringLiteral("w:t"));
                    x.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
                    x.writeCharacters(t);
                    x.writeEndElement();
                }
                x.writeEndElement();
            };
            Q_UNUSED(pieces);
            QString cur;
            for (; pos < text.size(); ++pos) {
                const QChar ch = text.at(pos);
                if (ch == QLatin1Char('\t') || ch == QChar(0x2028)) {
                    if (!cur.isEmpty())
                        writeRun(cur, 0);
                    cur.clear();
                    writeRun(QString(), ch.unicode());
                } else if (ch != QChar(0xFFFC)) {
                    cur += ch;
                }
            }
            if (!cur.isEmpty())
                writeRun(cur, 0);
            if (link)
                x.writeEndElement();
        }
        x.writeEndElement();
    }
    x.writeStartElement(QStringLiteral("w:sectPr"));
    x.writeEmptyElement(QStringLiteral("w:pgSz"));
    x.writeAttribute(QStringLiteral("w:w"), QStringLiteral("12240"));
    x.writeAttribute(QStringLiteral("w:h"), QStringLiteral("15840"));
    x.writeEmptyElement(QStringLiteral("w:pgMar"));
    for (const char *side : {"w:top", "w:right", "w:bottom", "w:left"})
        x.writeAttribute(QString::fromLatin1(side), QStringLiteral("1440"));
    x.writeEndElement();
    x.writeEndElement();
    x.writeEndElement();
    x.writeEndDocument();
    return out;
}

bool writeDocx(const QTextDocument *doc, const QString &path, QString *error)
{
    QList<QPair<QString, QByteArray>> media;
    QStringList rels;
    const QByteArray body = docxDocument(doc, media, rels);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    QZipWriter z(&f);
    z.setCompressionPolicy(QZipWriter::AutoCompress);
    z.addFile(QStringLiteral("[Content_Types].xml"),
              "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
              "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
              "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
              "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
              "<Default Extension=\"png\" ContentType=\"image/png\"/>"
              "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
              "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
              "<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>"
              "</Types>");
    z.addFile(QStringLiteral("_rels/.rels"),
              "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
              "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
              "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
              "</Relationships>");
    QByteArray docRels = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                         "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
                         "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
                         "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" Target=\"numbering.xml\"/>";
    for (const QString &r : rels)
        docRels += r.toUtf8();
    docRels += "</Relationships>";
    z.addFile(QStringLiteral("word/_rels/document.xml.rels"), docRels);
    const QString fam = doc->defaultFont().family().toHtmlEscaped();
    z.addFile(QStringLiteral("word/styles.xml"),
              QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                             "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
                             "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"%1\" w:hAnsi=\"%1\"/><w:sz w:val=\"24\"/></w:rPr></w:rPrDefault>"
                             "<w:pPrDefault><w:pPr><w:spacing w:after=\"0\" w:line=\"240\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>"
                             "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/></w:style>"
                             "<w:style w:type=\"paragraph\" w:styleId=\"ListParagraph\"><w:name w:val=\"List Paragraph\"/><w:basedOn w:val=\"Normal\"/></w:style>"
                             "</w:styles>")
                  .arg(fam)
                  .toUtf8());
    z.addFile(QStringLiteral("word/numbering.xml"), docxNumbering());
    z.addFile(QStringLiteral("word/document.xml"), body);
    for (const auto &m : media)
        z.addFile(QStringLiteral("word/media/") + m.first, m.second);
    z.close();
    return z.status() == QZipWriter::NoError;
}

bool readDocx(const QString &path, QTextDocument *doc, QString *error)
{
    QZipReader z(path);
    if (!z.isReadable()) {
        if (error)
            *error = QStringLiteral("The file isn't a Word document.");
        return false;
    }
    const QByteArray xml = z.fileData(QStringLiteral("word/document.xml"));
    if (xml.isEmpty()) {
        if (error)
            *error = QStringLiteral("The file isn't a Word document.");
        return false;
    }
    QHash<QString, QString> rels;
    {
        QXmlStreamReader r(z.fileData(QStringLiteral("word/_rels/document.xml.rels")));
        while (!r.atEnd())
            if (r.readNext() == QXmlStreamReader::StartElement && r.name() == QLatin1String("Relationship"))
                rels.insert(r.attributes().value(QLatin1String("Id")).toString(), r.attributes().value(QLatin1String("Target")).toString());
    }
    QString defFont;
    qreal defSize = 11;
    QHash<QString, qreal> styleSize;
    QHash<QString, bool> styleBold;
    {
        QXmlStreamReader r(z.fileData(QStringLiteral("word/styles.xml")));
        bool inDefaults = false;
        QString styleId;
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement()) {
                const auto n = r.name();
                if (n == QLatin1String("docDefaults"))
                    inDefaults = true;
                else if (n == QLatin1String("style"))
                    styleId = r.attributes().value(QLatin1String("w:styleId")).toString();
                else if (n == QLatin1String("rFonts") && inDefaults && defFont.isEmpty())
                    defFont = r.attributes().value(QLatin1String("w:ascii")).toString();
                else if (n == QLatin1String("sz")) {
                    const qreal sz = r.attributes().value(QLatin1String("w:val")).toDouble() / 2;
                    if (inDefaults)
                        defSize = sz;
                    else if (!styleId.isEmpty())
                        styleSize.insert(styleId, sz);
                } else if (n == QLatin1String("b") && !styleId.isEmpty()) {
                    styleBold.insert(styleId, r.attributes().value(QLatin1String("w:val")) != QLatin1String("0"));
                }
            } else if (r.isEndElement()) {
                if (r.name() == QLatin1String("docDefaults"))
                    inDefaults = false;
                else if (r.name() == QLatin1String("style"))
                    styleId.clear();
            }
        }
    }
    QHash<QString, QString> numToAbstract;
    QHash<QString, QStringList> abstractFormats;
    {
        QXmlStreamReader nr(z.fileData(QStringLiteral("word/numbering.xml")));
        QString absId, numId;
        int lvl = -1;
        while (!nr.atEnd()) {
            if (nr.readNext() != QXmlStreamReader::StartElement)
                continue;
            const auto n = nr.name();
            const QXmlStreamAttributes na = nr.attributes();
            if (n == QLatin1String("abstractNum")) {
                absId = na.value(QLatin1String("w:abstractNumId")).toString();
                numId.clear();
            } else if (n == QLatin1String("lvl")) {
                lvl = na.value(QLatin1String("w:ilvl")).toInt();
            } else if (n == QLatin1String("numFmt") && !absId.isEmpty() && numId.isEmpty()) {
                QStringList &l = abstractFormats[absId];
                while (l.size() <= lvl)
                    l << QString();
                if (lvl >= 0)
                    l[lvl] = na.value(QLatin1String("w:val")).toString();
            } else if (n == QLatin1String("lvlText") && !absId.isEmpty() && numId.isEmpty() && lvl >= 0) {
                const QString t = na.value(QLatin1String("w:val")).toString();
                QStringList &l = abstractFormats[absId];
                if (lvl < l.size() && l[lvl] == QLatin1String("bullet") && (t == QStringLiteral("\u25E6") || t == QLatin1String("o")))
                    l[lvl] = QStringLiteral("circle");
                else if (lvl < l.size() && l[lvl] == QLatin1String("bullet") && (t == QStringLiteral("\u25AA") || t == QStringLiteral("\uF0A7")))
                    l[lvl] = QStringLiteral("square");
            } else if (n == QLatin1String("num")) {
                numId = na.value(QLatin1String("w:numId")).toString();
            } else if (n == QLatin1String("abstractNumId") && !numId.isEmpty()) {
                numToAbstract.insert(numId, na.value(QLatin1String("w:val")).toString());
            }
        }
    }
    auto listStyle = [&](const QString &numId, int lvl) {
        const QStringList l = abstractFormats.value(numToAbstract.value(numId));
        const QString f = lvl < l.size() ? l.at(lvl) : QString();
        if (f == QLatin1String("decimal") || f == QLatin1String("decimalZero"))
            return QTextListFormat::ListDecimal;
        if (f == QLatin1String("lowerLetter"))
            return QTextListFormat::ListLowerAlpha;
        if (f == QLatin1String("upperLetter"))
            return QTextListFormat::ListUpperAlpha;
        if (f == QLatin1String("lowerRoman"))
            return QTextListFormat::ListLowerRoman;
        if (f == QLatin1String("upperRoman"))
            return QTextListFormat::ListUpperRoman;
        if (f == QLatin1String("circle"))
            return QTextListFormat::ListCircle;
        if (f == QLatin1String("square"))
            return QTextListFormat::ListSquare;
        return QTextListFormat::ListDisc;
    };
    QHash<QString, QTextList *> lists;
    QString paraNumId;
    int paraLevel = 0;

    doc->clear();
    QTextCursor cur(doc);
    QXmlStreamReader r(xml);
    QTextBlockFormat bf;
    QTextCharFormat cf, pStyleCf;
    bool firstPara = true;
    bool inRunPr = false, inParaPr = false;
    int tableDepth = 0;
    bool firstCellInRow = true;
    QString linkHref;
    auto baseCf = [&] {
        QTextCharFormat f;
        if (!defFont.isEmpty())
            f.setFontFamilies({defFont});
        f.setFontPointSize(defSize);
        return f;
    };
    auto onOff = [&](const QXmlStreamAttributes &a) {
        const auto v = a.value(QLatin1String("w:val"));
        return v.isEmpty() || (v != QLatin1String("0") && v != QLatin1String("false") && v != QLatin1String("none"));
    };
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto n = r.name();
            const QXmlStreamAttributes a = r.attributes();
            if (n == QLatin1String("p")) {
                if (tableDepth > 0 && !firstCellInRow) {
                    continue;
                }
                bf = QTextBlockFormat();
                pStyleCf = baseCf();
                if (!firstPara)
                    cur.insertBlock(bf, pStyleCf);
                firstPara = false;
            } else if (n == QLatin1String("tc")) {
                if (!firstCellInRow)
                    cur.insertText(QStringLiteral("\t"), cf);
            } else if (n == QLatin1String("tr")) {
                firstCellInRow = true;
            } else if (n == QLatin1String("tbl")) {
                ++tableDepth;
            } else if (n == QLatin1String("pPr")) {
                inParaPr = true;
                paraNumId.clear();
                paraLevel = 0;
            } else if (inParaPr && n == QLatin1String("ilvl")) {
                paraLevel = qBound(0, a.value(QLatin1String("w:val")).toInt(), 8);
            } else if (inParaPr && n == QLatin1String("numId")) {
                paraNumId = a.value(QLatin1String("w:val")).toString();
            } else if (n == QLatin1String("rPr")) {
                inRunPr = true;
            } else if (n == QLatin1String("r")) {
                cf = pStyleCf;
                if (!linkHref.isEmpty()) {
                    cf.setAnchor(true);
                    cf.setAnchorHref(linkHref);
                    cf.setForeground(QColor(0, 0, 238));
                    cf.setFontUnderline(true);
                }
            } else if (n == QLatin1String("hyperlink")) {
                linkHref = rels.value(a.value(QLatin1String("r:id")).toString());
            } else if (inParaPr && n == QLatin1String("pStyle")) {
                const QString id = a.value(QLatin1String("w:val")).toString();
                if (styleSize.contains(id))
                    pStyleCf.setFontPointSize(styleSize.value(id));
                else if (id.startsWith(QLatin1String("Heading")))
                    pStyleCf.setFontPointSize(qMax(defSize, 20 - id.mid(7).toInt() * 2.0));
                else if (id == QLatin1String("Title"))
                    pStyleCf.setFontPointSize(26);
                if (styleBold.value(id) || id.startsWith(QLatin1String("Heading")))
                    pStyleCf.setFontWeight(QFont::Bold);
                cur.setBlockCharFormat(pStyleCf);
            } else if (inParaPr && n == QLatin1String("jc")) {
                const auto v = a.value(QLatin1String("w:val"));
                bf.setAlignment(v == QLatin1String("center") ? Qt::AlignHCenter
                                : v == QLatin1String("right") || v == QLatin1String("end") ? Qt::Alignment(Qt::AlignRight | Qt::AlignAbsolute)
                                : v == QLatin1String("both") ? Qt::AlignJustify
                                                             : Qt::Alignment(Qt::AlignLeft | Qt::AlignAbsolute));
                cur.setBlockFormat(bf);
            } else if (inParaPr && n == QLatin1String("ind")) {
                bf.setLeftMargin(twipsToPx(a.value(QLatin1String("w:left")).toInt() + a.value(QLatin1String("w:start")).toInt()));
                bf.setRightMargin(twipsToPx(a.value(QLatin1String("w:right")).toInt()));
                if (a.hasAttribute(QLatin1String("w:firstLine")))
                    bf.setTextIndent(twipsToPx(a.value(QLatin1String("w:firstLine")).toInt()));
                if (a.hasAttribute(QLatin1String("w:hanging")))
                    bf.setTextIndent(-twipsToPx(a.value(QLatin1String("w:hanging")).toInt()));
                cur.setBlockFormat(bf);
            } else if (inParaPr && n == QLatin1String("spacing")) {
                bf.setTopMargin(twipsToPx(a.value(QLatin1String("w:before")).toInt()));
                bf.setBottomMargin(twipsToPx(a.value(QLatin1String("w:after")).toInt()));
                const int line = a.value(QLatin1String("w:line")).toInt();
                const auto rule = a.value(QLatin1String("w:lineRule"));
                if (line > 0) {
                    if (rule == QLatin1String("exact"))
                        bf.setLineHeight(twipsToPx(line), QTextBlockFormat::FixedHeight);
                    else if (rule == QLatin1String("atLeast"))
                        bf.setLineHeight(twipsToPx(line), QTextBlockFormat::MinimumHeight);
                    else if (line != 240)
                        bf.setLineHeight(qRound(line / 2.4), QTextBlockFormat::ProportionalHeight);
                }
                cur.setBlockFormat(bf);
            } else if (inParaPr && n == QLatin1String("pageBreakBefore")) {
                bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
                cur.setBlockFormat(bf);
            } else if (inRunPr) {
                if (n == QLatin1String("b"))
                    cf.setFontWeight(onOff(a) ? QFont::Bold : QFont::Normal);
                else if (n == QLatin1String("i"))
                    cf.setFontItalic(onOff(a));
                else if (n == QLatin1String("u"))
                    cf.setFontUnderline(onOff(a));
                else if (n == QLatin1String("strike") || n == QLatin1String("dstrike"))
                    cf.setFontStrikeOut(onOff(a));
                else if (n == QLatin1String("caps"))
                    cf.setFontCapitalization(onOff(a) ? QFont::AllUppercase : QFont::MixedCase);
                else if (n == QLatin1String("sz"))
                    cf.setFontPointSize(a.value(QLatin1String("w:val")).toDouble() / 2);
                else if (n == QLatin1String("rFonts") && a.hasAttribute(QLatin1String("w:ascii")))
                    cf.setFontFamilies({a.value(QLatin1String("w:ascii")).toString()});
                else if (n == QLatin1String("color")) {
                    const QString v = a.value(QLatin1String("w:val")).toString();
                    if (v != QLatin1String("auto"))
                        cf.setForeground(QColor(QLatin1Char('#') + v));
                } else if (n == QLatin1String("shd")) {
                    const QString v = a.value(QLatin1String("w:fill")).toString();
                    if (!v.isEmpty() && v != QLatin1String("auto"))
                        cf.setBackground(QColor(QLatin1Char('#') + v));
                } else if (n == QLatin1String("highlight")) {
                    const QColor c(a.value(QLatin1String("w:val")).toString());
                    if (c.isValid())
                        cf.setBackground(c);
                } else if (n == QLatin1String("vertAlign")) {
                    const auto v = a.value(QLatin1String("w:val"));
                    cf.setVerticalAlignment(v == QLatin1String("superscript") ? QTextCharFormat::AlignSuperScript
                                            : v == QLatin1String("subscript") ? QTextCharFormat::AlignSubScript
                                                                              : QTextCharFormat::AlignNormal);
                }
            } else if (n == QLatin1String("t")) {
                cur.insertText(r.readElementText(), cf);
            } else if (n == QLatin1String("tab") && !inParaPr) {
                cur.insertText(QStringLiteral("\t"), cf);
            } else if (n == QLatin1String("br")) {
                if (a.value(QLatin1String("w:type")) == QLatin1String("page")) {
                    QTextBlockFormat pb = bf;
                    pb.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
                    cur.insertBlock(pb, cf);
                } else {
                    cur.insertText(QString(QChar(0x2028)), cf);
                }
            } else if (n == QLatin1String("blip")) {
                const QString target = rels.value(a.value(QLatin1String("r:embed")).toString());
                const QImage img = QImage::fromData(z.fileData(QStringLiteral("word/") + target));
                if (!img.isNull()) {
                    const QString name = QStringLiteral("docx-%1").arg(target);
                    doc->addResource(QTextDocument::ImageResource, QUrl(name), img);
                    QTextImageFormat f;
                    f.setName(name);
                    const qreal maxW = 468 * pxPerPt();
                    if (img.width() > maxW) {
                        f.setWidth(maxW);
                        f.setHeight(img.height() * maxW / img.width());
                    }
                    cur.insertImage(f);
                }
            }
        } else if (r.isEndElement()) {
            const auto n = r.name();
            if (n == QLatin1String("pPr")) {
                inParaPr = false;
                if (!paraNumId.isEmpty() && paraNumId != QLatin1String("0") && tableDepth == 0) {
                    bf.setLeftMargin(0);
                    bf.setTextIndent(0);
                    cur.setBlockFormat(bf);
                    const QString key = paraNumId + QLatin1Char('/') + QString::number(paraLevel);
                    if (QTextList *l = lists.value(key)) {
                        l->add(cur.block());
                    } else {
                        QTextListFormat lf;
                        lf.setStyle(listStyle(paraNumId, paraLevel));
                        lf.setIndent(paraLevel + 1);
                        lists.insert(key, cur.createList(lf));
                    }
                }
            }
            else if (n == QLatin1String("rPr"))
                inRunPr = false;
            else if (n == QLatin1String("hyperlink"))
                linkHref.clear();
            else if (n == QLatin1String("tc"))
                firstCellInRow = false;
            else if (n == QLatin1String("tr"))
                firstCellInRow = true;
            else if (n == QLatin1String("tbl"))
                --tableDepth;
        }
    }
    return !r.hasError();
}

bool readOdt(const QString &path, QTextDocument *doc, QString *error)
{
    QZipReader z(path);
    const QByteArray xml = z.fileData(QStringLiteral("content.xml"));
    if (xml.isEmpty()) {
        if (error)
            *error = QStringLiteral("The file isn't an OpenDocument text.");
        return false;
    }
    struct Style {
        QTextCharFormat cf;
        QTextBlockFormat bf;
        QString parent;
    };
    QHash<QString, Style> styles;
    auto readStyles = [&](const QByteArray &data) {
        QXmlStreamReader r(data);
        QString cur;
        while (!r.atEnd()) {
            r.readNext();
            if (!r.isStartElement())
                continue;
            const QXmlStreamAttributes a = r.attributes();
            if (r.name() == QLatin1String("style")) {
                cur = a.value(QLatin1String("style:name")).toString();
                styles[cur].parent = a.value(QLatin1String("style:parent-style-name")).toString();
            } else if (r.name() == QLatin1String("text-properties") && !cur.isEmpty()) {
                QTextCharFormat &f = styles[cur].cf;
                if (a.value(QLatin1String("fo:font-weight")) == QLatin1String("bold"))
                    f.setFontWeight(QFont::Bold);
                if (a.value(QLatin1String("fo:font-style")) == QLatin1String("italic"))
                    f.setFontItalic(true);
                if (a.hasAttribute(QLatin1String("style:text-underline-style")) &&
                    a.value(QLatin1String("style:text-underline-style")) != QLatin1String("none"))
                    f.setFontUnderline(true);
                if (a.hasAttribute(QLatin1String("style:text-line-through-style")) &&
                    a.value(QLatin1String("style:text-line-through-style")) != QLatin1String("none"))
                    f.setFontStrikeOut(true);
                const QString size = a.value(QLatin1String("fo:font-size")).toString();
                if (size.endsWith(QLatin1String("pt")))
                    f.setFontPointSize(size.chopped(2).toDouble());
                if (a.hasAttribute(QLatin1String("fo:color")))
                    f.setForeground(QColor(a.value(QLatin1String("fo:color")).toString()));
                if (a.hasAttribute(QLatin1String("fo:background-color")) && a.value(QLatin1String("fo:background-color")) != QLatin1String("transparent"))
                    f.setBackground(QColor(a.value(QLatin1String("fo:background-color")).toString()));
                const QString fam = a.hasAttribute(QLatin1String("fo:font-family")) ? a.value(QLatin1String("fo:font-family")).toString()
                                                                                     : a.value(QLatin1String("style:font-name")).toString();
                if (!fam.isEmpty())
                    f.setFontFamilies({QString(fam).remove(QLatin1Char('\''))});
            } else if (r.name() == QLatin1String("paragraph-properties") && !cur.isEmpty()) {
                QTextBlockFormat &b = styles[cur].bf;
                const auto al = a.value(QLatin1String("fo:text-align"));
                if (al == QLatin1String("center"))
                    b.setAlignment(Qt::AlignHCenter);
                else if (al == QLatin1String("end") || al == QLatin1String("right"))
                    b.setAlignment(Qt::AlignRight | Qt::AlignAbsolute);
                else if (al == QLatin1String("justify"))
                    b.setAlignment(Qt::AlignJustify);
            }
        }
    };
    readStyles(z.fileData(QStringLiteral("styles.xml")));
    readStyles(xml);
    auto resolve = [&](const QString &name) {
        QTextCharFormat cf;
        QTextBlockFormat bf;
        QStringList chain;
        for (QString n = name; !n.isEmpty() && !chain.contains(n); n = styles.value(n).parent)
            chain.prepend(n);
        for (const QString &n : chain) {
            cf.merge(styles.value(n).cf);
            bf.merge(styles.value(n).bf);
        }
        return qMakePair(cf, bf);
    };
    doc->clear();
    QTextCursor cur(doc);
    QXmlStreamReader r(xml);
    bool first = true;
    bool inBody = false;
    QVector<QTextCharFormat> spanStack;
    int listDepth = 0;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto n = r.name();
            const QXmlStreamAttributes a = r.attributes();
            if (n == QLatin1String("text") && r.namespaceUri().contains(QLatin1String("office")))
                inBody = true;
            if (!inBody)
                continue;
            if (n == QLatin1String("p") || n == QLatin1String("h")) {
                auto st = resolve(a.value(QLatin1String("text:style-name")).toString());
                if (n == QLatin1String("h")) {
                    const int level = qMax(1, a.value(QLatin1String("text:outline-level")).toInt());
                    if (!st.first.hasProperty(QTextFormat::FontPointSize))
                        st.first.setFontPointSize(qMax(13, 22 - level * 2));
                    st.first.setFontWeight(QFont::Bold);
                }
                if (listDepth > 0) {
                    st.second.setLeftMargin(listDepth * 36 * pxPerPt());
                    st.second.setTextIndent(-18 * pxPerPt());
                }
                if (first)
                    cur.setBlockFormat(st.second), cur.setBlockCharFormat(st.first);
                else
                    cur.insertBlock(st.second, st.first);
                first = false;
                spanStack = {st.first};
                if (listDepth > 0)
                    cur.insertText(QString(QChar(0x2022)) + QLatin1Char('\t'), st.first);
            } else if (n == QLatin1String("span")) {
                QTextCharFormat f = spanStack.isEmpty() ? QTextCharFormat() : spanStack.last();
                f.merge(resolve(a.value(QLatin1String("text:style-name")).toString()).first);
                spanStack << f;
            } else if (n == QLatin1String("list")) {
                ++listDepth;
            } else if (n == QLatin1String("tab")) {
                cur.insertText(QStringLiteral("\t"), spanStack.isEmpty() ? QTextCharFormat() : spanStack.last());
            } else if (n == QLatin1String("line-break")) {
                cur.insertText(QString(QChar(0x2028)), spanStack.isEmpty() ? QTextCharFormat() : spanStack.last());
            } else if (n == QLatin1String("s")) {
                const int c = qMax(1, a.value(QLatin1String("text:c")).toInt());
                cur.insertText(QString(c, QLatin1Char(' ')), spanStack.isEmpty() ? QTextCharFormat() : spanStack.last());
            } else if (n == QLatin1String("image")) {
                const QString href = a.value(QLatin1String("xlink:href")).toString();
                const QImage img = QImage::fromData(z.fileData(href));
                if (!img.isNull()) {
                    doc->addResource(QTextDocument::ImageResource, QUrl(href), img);
                    QTextImageFormat f;
                    f.setName(href);
                    cur.insertImage(f);
                }
            }
        } else if (r.isCharacters() && inBody && !r.isWhitespace() && !spanStack.isEmpty()) {
            cur.insertText(r.text().toString(), spanStack.last());
        } else if (r.isCharacters() && inBody && r.isWhitespace() && !spanStack.isEmpty()) {
            cur.insertText(QStringLiteral(" "), spanStack.last());
        } else if (r.isEndElement()) {
            const auto n = r.name();
            if (n == QLatin1String("span") && spanStack.size() > 1)
                spanStack.removeLast();
            else if (n == QLatin1String("list"))
                --listDepth;
            else if (n == QLatin1String("p") || n == QLatin1String("h"))
                spanStack.clear();
        }
    }
    return true;
}
}
#endif

static QString soffice()
{
    for (const char *n : {"soffice", "libreoffice", "lowriter"}) {
        const QString p = QStandardPaths::findExecutable(QString::fromLatin1(n));
        if (!p.isEmpty())
            return p;
    }
    return QString();
}

static QString decodeText(const QByteArray &data, QString *encoding)
{
    if (data.startsWith("\xEF\xBB\xBF")) {
        *encoding = QStringLiteral("UTF-8");
        return QString::fromUtf8(data.mid(3));
    }
    if (data.startsWith("\xFF\xFE") || data.startsWith("\xFE\xFF")) {
        auto dec = QStringDecoder(QStringDecoder::Utf16);
        *encoding = QStringLiteral("UTF-16");
        return dec.decode(data);
    }
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString s = utf8.decode(data);
    if (!utf8.hasError()) {
        *encoding = QStringLiteral("UTF-8");
        return s;
    }
    *encoding = QStringLiteral("Western (Windows Latin 1)");
    QStringDecoder latin("windows-1252");
    return latin.decode(data);
}

static void bakeSizeAdjustments(QTextDocument *doc)
{
    static const qreal scale[7] = {0.7, 0.8, 1.0, 1.2, 1.5, 2.0, 2.4};
    const qreal base = doc->defaultFont().pointSizeF() > 0 ? doc->defaultFont().pointSizeF() : 12;
    QList<QPair<QTextCursor, QTextCharFormat>> changes;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            QTextCharFormat f = frag.charFormat();
            if (!f.hasProperty(QTextFormat::FontSizeAdjustment))
                continue;
            const int adj = qBound(-2, f.intProperty(QTextFormat::FontSizeAdjustment), 4);
            const qreal pt = f.fontPointSize() > 0 ? f.fontPointSize() : base;
            f.clearProperty(QTextFormat::FontSizeAdjustment);
            f.setFontPointSize(pt * scale[adj + 2]);
            QTextCursor c(doc);
            c.setPosition(frag.position());
            c.setPosition(frag.position() + frag.length(), QTextCursor::KeepAnchor);
            changes.append({c, f});
        }
    for (auto &ch : changes)
        ch.first.setCharFormat(ch.second);
}

LoadResult load(const QString &path, QTextDocument *doc, const QString &plainFamily, qreal plainSize)
{
    LoadResult res;
    Kind kind = kindForPath(path);
    const QFileInfo fi(path);
    if (kind == Kind::Rtfd || (fi.isDir() && QFileInfo::exists(path + QStringLiteral("/TXT.rtf")))) {
        QFile f(path + QStringLiteral("/TXT.rtf"));
        if (!f.open(QIODevice::ReadOnly)) {
            res.error = f.errorString();
            return res;
        }
        res.ok = fromRtf(f.readAll(), doc, path);
        return res;
    }
    if (kind == Kind::Doc) {
        const QString so = soffice();
        if (so.isEmpty()) {
            res.error = QStringLiteral("To open this kind of document, install LibreOffice.");
            return res;
        }
        QTemporaryDir tmp;
        QProcess p;
        p.start(so, {QStringLiteral("--headless"), QStringLiteral("--convert-to"), QStringLiteral("docx"), QStringLiteral("--outdir"),
                     tmp.path(), path});
        p.waitForFinished(120000);
        const QString out = tmp.path() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".docx");
#ifdef HAVE_QZIP
        res.ok = readDocx(out, doc, &res.error);
#else
        res.error = QStringLiteral("Word documents need Qt's private headers at build time.");
#endif
        return res;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        res.error = f.errorString();
        return res;
    }
    const QByteArray data = f.readAll();
    f.close();
    if (kind == Kind::Rtf || data.startsWith("{\\rtf")) {
        res.ok = fromRtf(data, doc, fi.absolutePath());
        return res;
    }
#ifdef HAVE_QZIP
    if (kind == Kind::Docx) {
        res.ok = readDocx(path, doc, &res.error);
        return res;
    }
    if (kind == Kind::Odt) {
        res.ok = readOdt(path, doc, &res.error);
        return res;
    }
#endif
    QString enc;
    const QString text = decodeText(data, &enc);
    if (kind == Kind::Html) {
        doc->setBaseUrl(QUrl::fromLocalFile(fi.absolutePath() + QLatin1Char('/')));
        doc->setHtml(text);
        bakeSizeAdjustments(doc);
        res.ok = true;
        res.encoding = enc;
        return res;
    }
    doc->clear();
    QTextCharFormat cf;
    cf.setFontFamilies({plainFamily});
    cf.setFontPointSize(plainSize);
    QTextCursor cur(doc);
    cur.setBlockCharFormat(cf);
    QString t = text;
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    cur.insertText(t, cf);
    res.ok = true;
    res.rich = false;
    res.encoding = enc;
    return res;
}

bool save(const QTextDocument *doc, const QString &path, Kind kind, QString *error)
{
    auto writeFile = [&](const QString &p, const QByteArray &data) {
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = f.errorString();
            return false;
        }
        if (f.write(data) != data.size()) {
            if (error)
                *error = f.errorString();
            return false;
        }
        return true;
    };
    switch (kind) {
    case Kind::Rtf:
        return writeFile(path, toRtf(doc));
    case Kind::Rtfd: {
        QDir().mkpath(path);
        for (const QString &old : QDir(path).entryList(QDir::Files))
            QFile::remove(path + QLatin1Char('/') + old);
        return writeFile(path + QStringLiteral("/TXT.rtf"), toRtf(doc, path));
    }
    case Kind::Html: {
        QString html = doc->toHtml();
        return writeFile(path, html.toUtf8());
    }
    case Kind::Markdown:
        return writeFile(path, doc->toMarkdown().toUtf8());
    case Kind::Odt: {
        QTextDocumentWriter w(path, "odf");
        if (!w.write(doc)) {
            if (error)
                *error = QStringLiteral("The document couldn't be saved as OpenDocument.");
            return false;
        }
        return true;
    }
    case Kind::Docx:
#ifdef HAVE_QZIP
        return writeDocx(doc, path, error);
#else
        if (error)
            *error = QStringLiteral("Word documents need Qt's private headers at build time.");
        return false;
#endif
    case Kind::Pdf: {
        QPdfWriter pdf(path);
        pdf.setPageSize(QPageSize(QPageSize::Letter));
        pdf.setPageMargins(QMarginsF(72, 72, 72, 72), QPageLayout::Point);
        pdf.setCreator(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-textedit"), QStringLiteral("Text Editor")));
        QTextDocument *copy = doc->clone();
        const QScreen *scr = QGuiApplication::primaryScreen();
        const qreal pxPerPt = (scr ? scr->logicalDotsPerInchY() : 96.0) / 72.0;
        copy->setDocumentMargin(0);
        copy->setPageSize(QSizeF(468 * pxPerPt, 648 * pxPerPt));
        copy->print(&pdf);
        delete copy;
        return true;
    }
    default: {
        QString text = doc->toPlainText();
        text.replace(QChar(0x2028), QLatin1Char('\n'));
        text.replace(QChar(0x2029), QLatin1Char('\n'));
        return writeFile(path, text.toUtf8());
    }
    }
}

int convert(const QString &in, const QString &out)
{
    QTextDocument doc;
    QFont f(QStringLiteral("Helvetica"));
    f.setPointSizeF(12);
    doc.setDefaultFont(f);
    const LoadResult r = load(in, &doc, QStringLiteral("Monaco"), 10);
    if (!r.ok) {
        fprintf(stderr, "%s\n", qPrintable(r.error.isEmpty() ? QStringLiteral("Couldn't read the file.") : r.error));
        return 1;
    }
    QString err;
    if (!save(&doc, out, kindForPath(out), &err)) {
        fprintf(stderr, "%s\n", qPrintable(err));
        return 1;
    }
    return 0;
}
}
