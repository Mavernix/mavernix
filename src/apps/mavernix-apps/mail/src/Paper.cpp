#include "Paper.h"
#include "Notes.h"
#include "Store.h"

#include "AquaTheme.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QBuffer>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QLocale>
#include <QMimeData>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyleOptionButton>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextFrame>
#include <QTextLayout>
#include <QUrl>

#include <cmath>

using namespace Aqua;

static const int LineHeight = 22;
static const int HeaderHeight = 12;
static const int BoxRole = QTextFormat::UserProperty + 1;

static QPointer<Paper> s_active;

Paper *Paper::active()
{
    return s_active;
}

QString Paper::handFamily()
{
    static const QString f = firstInstalled({QStringLiteral("Marker Felt"), QStringLiteral("Noteworthy"), QStringLiteral("Chalkboard"),
                                             QStringLiteral("Comic Neue"), QStringLiteral("Patrick Hand"), QStringLiteral("Kalam"),
                                             QStringLiteral("Architects Daughter"), QStringLiteral("Comic Sans MS"), QStringLiteral("Comic Relief")},
                                            Theme::family());
    return f;
}

QColor Paper::paperColor()
{
    return Theme::dark() ? QColor(50, 47, 32) : QColor(254, 248, 188);
}

QColor Paper::paperBottomColor()
{
    return Theme::dark() ? QColor(44, 40, 24) : QColor(252, 241, 133);
}

QColor Paper::ruleColor()
{
    return Theme::dark() ? QColor(78, 74, 50) : QColor(232, 234, 182);
}

QColor Paper::marginColor()
{
    return Theme::dark() ? QColor(120, 72, 52) : QColor(240, 203, 134);
}

QColor Paper::inkColor()
{
    return Theme::dark() ? QColor(238, 230, 200) : QColor(Qt::black);
}

Paper::Paper(QWidget *parent)
    : QTextEdit(parent)
{
    setFrameShape(QFrame::NoFrame);
    setAcceptRichText(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setAutoFillBackground(false);
    viewport()->setMouseTracking(true);
    applyTheme();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(700);
    connect(&m_saveTimer, &QTimer::timeout, this, &Paper::save);
    connect(&Theme::instance(), &Theme::changed, this, &Paper::applyTheme);
    connect(&Store::instance(), &Store::noteChanged, this, [this](const QString &id) {
        if (id == m_id && !m_saveTimer.isActive() && !m_saving) {
            const int pos = textCursor().position();
            const int scroll = verticalScrollBar()->value();
            setNote(id);
            QTextCursor c = textCursor();
            c.setPosition(qMin(pos, document()->characterCount() - 1));
            setTextCursor(c);
            verticalScrollBar()->setValue(scroll);
        }
    });
    connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
        QTextCursor c = textCursor();
        if (!c.hasSelection() && c.positionInBlock() == 0 && isToDo(c.block()) && !m_loading) {
            c.setPosition(c.block().position() + qMin(2, c.block().length() - 1));
            setTextCursor(c);
        }
        emit formatChanged();
    });
    setNote(QString());
}

Paper::~Paper()
{
    if (m_saveTimer.isActive())
        save();
}

void Paper::applyTheme()
{
    QPalette pal = palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, inkColor());
    pal.setColor(QPalette::Highlight, Theme::dark() ? QColor(90, 110, 150) : QColor(181, 213, 255));
    pal.setColor(QPalette::HighlightedText, inkColor());
    setPalette(pal);
    viewport()->update();
}

void Paper::setNote(const QString &id)
{
    if (m_saveTimer.isActive())
        save();
    m_loading = true;
    m_id = id;
    document()->setUndoRedoEnabled(false);
    QFont f(handFamily());
    f.setPixelSize(16);
    document()->setDefaultFont(f);
    document()->setBaseUrl(id.isEmpty() ? QUrl() : QUrl::fromLocalFile(Store::instance().attachmentDir(id) + QLatin1Char('/')));
    if (id.isEmpty())
        clear();
    else
        setHtml(Store::instance().html(id));
    QTextFrameFormat ff = document()->rootFrame()->frameFormat();
    ff.setTopMargin(HeaderHeight + 4);
    ff.setLeftMargin(34);
    ff.setRightMargin(18);
    ff.setBottomMargin(24);
    document()->rootFrame()->setFrameFormat(ff);
    normalize();
    document()->setUndoRedoEnabled(true);
    document()->setModified(false);
    setReadOnly(id.isEmpty());
    viewport()->setCursor(id.isEmpty() ? Qt::ArrowCursor : Qt::IBeamCursor);
    m_loading = false;
    disconnect(document(), &QTextDocument::contentsChange, this, nullptr);
    connect(document(), &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        if (m_loading || m_normalizing || (removed == 0 && added == 0))
            return;
        m_saveTimer.start();
        QTimer::singleShot(0, this, [this] { normalize(); });
    });
    viewport()->update();
}

void Paper::save()
{
    m_saveTimer.stop();
    if (m_id.isEmpty() || !Store::instance().note(m_id))
        return;
    bool attachments = false;
    const QString attachUrl = document()->baseUrl().toString();
    for (QTextBlock b = document()->begin(); b.isValid() && !attachments; b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat cf = it.fragment().charFormat();
            if (cf.isImageFormat() || (cf.isAnchor() && cf.anchorHref().startsWith(attachUrl))) {
                attachments = true;
                break;
            }
        }
    m_saving = true;
    Store::instance().saveNote(m_id, toHtml(), toPlainText(), attachments);
    m_saving = false;
}

bool Paper::isToDo(const QTextBlock &b) const
{
    const QString t = b.text();
    return !t.isEmpty() && (t.at(0) == Store::Box || t.at(0) == Store::Checked);
}

void Paper::normalize()
{
    if (m_normalizing)
        return;
    m_normalizing = true;
    QTextCursor c(document());
    bool began = false;
    auto edit = [&] {
        if (!began) {
            if (m_loading)
                c.beginEditBlock();
            else
                c.joinPreviousEditBlock();
            began = true;
        }
    };
    QFont boxFont(Theme::family());
    boxFont.setPixelSize(15);
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat bf = b.blockFormat();
        if (bf.lineHeightType() != QTextBlockFormat::MinimumHeight || bf.lineHeight() != LineHeight || bf.topMargin() != 0
            || bf.bottomMargin() != 0) {
            QTextCursor bc(b);
            QTextBlockFormat nf;
            nf.setLineHeight(LineHeight, QTextBlockFormat::MinimumHeight);
            nf.setTopMargin(0);
            nf.setBottomMargin(0);
            edit();
            bc.mergeBlockFormat(nf);
        }
        const QString t = b.text();
        for (int i = 0; i < t.size(); ++i) {
            if (t.at(i) != Store::Box && t.at(i) != Store::Checked)
                continue;
            QTextCursor bc(b);
            bc.setPosition(b.position() + i);
            bc.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            QTextCharFormat cf = bc.charFormat();
            if (i == 0) {
                if (!cf.boolProperty(BoxRole) || cf.foreground().color().alpha() != 0 || cf.font().pixelSize() != 15
                    || cf.fontFamilies().toStringList().value(0) != Theme::family() || cf.fontStrikeOut()) {
                    QTextCharFormat nf;
                    nf.setForeground(Qt::transparent);
                    nf.setFont(boxFont);
                    nf.setFontStrikeOut(false);
                    nf.setProperty(BoxRole, true);
                    edit();
                    bc.mergeCharFormat(nf);
                }
            } else if (cf.foreground().color().alpha() == 0) {
                cf.clearForeground();
                cf.clearProperty(BoxRole);
                edit();
                bc.setCharFormat(cf);
            }
        }
    }
    if (began)
        c.endEditBlock();
    m_normalizing = false;
    viewport()->update();
}

void Paper::setDone(const QTextBlock &b, bool done)
{
    if (!isToDo(b))
        return;
    QTextCursor c(b);
    c.beginEditBlock();
    c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    QTextCharFormat boxFmt = c.charFormat();
    c.insertText(QString(done ? Store::Checked : Store::Box), boxFmt);
    QTextCursor rest(b);
    rest.setPosition(b.position() + 1);
    rest.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
    QTextCharFormat f;
    f.setFontStrikeOut(done);
    rest.mergeCharFormat(f);
    c.endEditBlock();
}

void Paper::setToDo(const QTextBlock &b, bool on)
{
    if (on == isToDo(b))
        return;
    QTextCursor c(b);
    if (on) {
        QTextCharFormat text = c.charFormat();
        text.setFontStrikeOut(false);
        QTextCharFormat box;
        QFont bf(Theme::family());
        bf.setPixelSize(15);
        box.setFont(bf);
        box.setForeground(Qt::transparent);
        box.setProperty(BoxRole, true);
        c.insertText(QString(Store::Box), box);
        c.insertText(QStringLiteral(" "), text);
    } else {
        c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
        if (b.text().size() > 1 && b.text().at(1) == QLatin1Char(' '))
            c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        QTextCursor rest(b);
        rest.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QTextCharFormat f;
        f.setFontStrikeOut(false);
        rest.mergeCharFormat(f);
    }
}

void Paper::toggleToDo()
{
    if (isReadOnly())
        return;
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    const QTextBlock last = document()->findBlock(c.selectionEnd());
    const bool on = !isToDo(first);
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        setToDo(b, on);
        if (b == last)
            break;
    }
    c.endEditBlock();
    if (on && first == last) {
        QTextCursor e(first);
        e.movePosition(QTextCursor::EndOfBlock);
        setTextCursor(e);
    }
}

QRectF Paper::boxRect(const QTextBlock &b) const
{
    QTextLayout *l = b.layout();
    if (!l || l->lineCount() == 0)
        return QRectF();
    const QTextLine line = l->lineAt(0);
    const qreal x0 = line.cursorToX(0), x1 = line.cursorToX(1);
    const QPointF origin = l->position() - QPointF(horizontalScrollBar()->value(), verticalScrollBar()->value());
    const qreal cx = origin.x() + (x0 + x1) / 2;
    const qreal baseline = origin.y() + line.y() + line.ascent();
    return QRectF(cx - 7, baseline - 12, 14, 14);
}

void Paper::paintEvent(QPaintEvent *e)
{
    {
        QPainter p(viewport());
        const int dy = verticalScrollBar()->value();
        const QRect r = viewport()->rect();
        QLinearGradient bg(0, 0, 0, qMax(r.height(), 400));
        bg.setColorAt(0, paperColor());
        bg.setColorAt(1, paperBottomColor());
        p.fillRect(r, bg);
        p.setPen(Qt::NoPen);
        qreal y = HeaderHeight;
        for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
            QTextLayout *l = b.layout();
            if (!l)
                continue;
            const QPointF pos = document()->documentLayout()->blockBoundingRect(b).topLeft();
            for (int i = 0; i < l->lineCount(); ++i) {
                const QTextLine line = l->lineAt(i);
                y = pos.y() + line.y() + line.height();
                if (y - dy > r.top() - 2 && y - dy < r.bottom() + 2)
                    p.fillRect(QRectF(0, std::floor(y - dy) - 1, r.width(), 1), ruleColor());
            }
        }
        for (y += LineHeight; y - dy < r.bottom() + LineHeight; y += LineHeight)
            if (y - dy > r.top() - 2)
                p.fillRect(QRectF(0, std::floor(y - dy) - 1, r.width(), 1), ruleColor());
        p.fillRect(QRectF(22, r.top(), 1, r.height()), marginColor());
        p.fillRect(QRectF(26, r.top(), 1, r.height()), marginColor());
        if (dy == 0) {
            const QColor hole = Theme::dark() ? QColor(20, 18, 12) : QColor(130, 129, 121);
            const QColor edge = Theme::dark() ? QColor(36, 33, 22) : QColor(169, 165, 126);
            p.fillRect(QRectF(0, 0, r.width(), 2), edge);
            for (int x = 0; x < r.width(); x += 3)
                p.fillRect(QRectF(x, 0, 2, 1), hole);
        }
    }
    QTextEdit::paintEvent(e);
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        if (!isToDo(b))
            continue;
        const QRectF br = boxRect(b);
        if (!br.intersects(e->rect()))
            continue;
        QStyleOptionButton opt;
        opt.initFrom(viewport());
        opt.rect = br.toRect();
        opt.state = QStyle::State_Enabled | (b.text().at(0) == Store::Checked ? QStyle::State_On : QStyle::State_Off);
        if (isActiveWindow())
            opt.state |= QStyle::State_Active;
        style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &opt, &p, viewport());
    }
}

void Paper::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && !isReadOnly()) {
        for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
            if (isToDo(b) && boxRect(b).adjusted(-3, -3, 3, 3).contains(e->position())) {
                setDone(b, b.text().at(0) == Store::Box);
                return;
            }
    }
    m_pressAnchor = e->button() == Qt::LeftButton ? anchorAt(e->position().toPoint()) : QString();
    QTextEdit::mousePressEvent(e);
}

void Paper::mouseReleaseEvent(QMouseEvent *e)
{
    const QString anchor = anchorAt(e->position().toPoint());
    QTextEdit::mouseReleaseEvent(e);
    if (!m_pressAnchor.isEmpty() && anchor == m_pressAnchor && !textCursor().hasSelection())
        QDesktopServices::openUrl(document()->baseUrl().resolved(QUrl(anchor)));
    m_pressAnchor.clear();
}

void Paper::mouseMoveEvent(QMouseEvent *e)
{
    QTextEdit::mouseMoveEvent(e);
    if (isReadOnly())
        return;
    bool hand = !anchorAt(e->position().toPoint()).isEmpty();
    for (QTextBlock b = document()->begin(); b.isValid() && !hand; b = b.next())
        if (isToDo(b) && boxRect(b).adjusted(-3, -3, 3, 3).contains(e->position()))
            hand = true;
    viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::IBeamCursor);
}

void Paper::keyPressEvent(QKeyEvent *e)
{
    QTextCursor c = textCursor();
    const QTextBlock b = c.block();
    if (!isReadOnly() && isToDo(b) && !c.hasSelection()) {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
            c.beginEditBlock();
            if (b.text().mid(1).trimmed().isEmpty()) {
                setToDo(b, false);
            } else {
                c.insertBlock();
                setToDo(c.block(), true);
                QTextCursor e2(c.block());
                e2.movePosition(QTextCursor::EndOfBlock);
                setTextCursor(e2);
            }
            c.endEditBlock();
            return;
        }
        if (e->key() == Qt::Key_Backspace && c.positionInBlock() <= 2) {
            setToDo(b, false);
            return;
        }
    }
    QTextEdit::keyPressEvent(e);
}

void Paper::focusInEvent(QFocusEvent *e)
{
    s_active = this;
    emit activated(this);
    QTextEdit::focusInEvent(e);
}

void Paper::resizeEvent(QResizeEvent *e)
{
    QTextEdit::resizeEvent(e);
    viewport()->update();
}

bool Paper::canInsertFromMimeData(const QMimeData *source) const
{
    return source->hasImage() || source->hasUrls() || QTextEdit::canInsertFromMimeData(source);
}

void Paper::insertFromMimeData(const QMimeData *source)
{
    if (m_id.isEmpty())
        return;
    if (source->hasUrls()) {
        QStringList files;
        for (const QUrl &u : source->urls())
            if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile())
                files << u.toLocalFile();
        if (!files.isEmpty()) {
            attachFiles(files);
            return;
        }
    }
    if (source->hasImage() && !source->hasHtml()) {
        const QImage img = qvariant_cast<QImage>(source->imageData());
        if (!img.isNull()) {
            QDir().mkpath(Store::instance().attachmentDir(m_id));
            QString name;
            for (int i = 1;; ++i) {
                name = i == 1 ? tr("Pasted Graphic.png") : tr("Pasted Graphic %1.png").arg(i);
                if (!QFile::exists(Store::instance().attachmentDir(m_id) + QLatin1Char('/') + name))
                    break;
            }
            img.save(Store::instance().attachmentDir(m_id) + QLatin1Char('/') + name);
            insertImage(img, name);
            return;
        }
    }
    QTextEdit::insertFromMimeData(source);
}

QVariant Paper::loadResource(int type, const QUrl &name)
{
    if (type == QTextDocument::ImageResource && !m_id.isEmpty()) {
        const QUrl u = document()->baseUrl().resolved(name);
        if (u.isLocalFile()) {
            const QImage img(u.toLocalFile());
            if (!img.isNull())
                return img;
        }
    }
    return QTextEdit::loadResource(type, name);
}

QString Paper::addAttachment(const QString &file, bool *isImage)
{
    const QString dir = Store::instance().attachmentDir(m_id);
    QDir().mkpath(dir);
    const QFileInfo fi(file);
    QString name = fi.fileName();
    for (int i = 2; QFile::exists(dir + QLatin1Char('/') + name); ++i)
        name = QStringLiteral("%1 %2%3").arg(fi.completeBaseName()).arg(i).arg(fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix());
    if (fi.absolutePath() == QFileInfo(dir).absoluteFilePath())
        name = fi.fileName();
    else if (!QFile::copy(file, dir + QLatin1Char('/') + name))
        return QString();
    *isImage = !QImageReader::imageFormat(dir + QLatin1Char('/') + name).isEmpty();
    return name;
}

void Paper::insertImage(const QImage &img, const QString &name)
{
    QTextImageFormat f;
    f.setName(QString::fromUtf8(QUrl::toPercentEncoding(name)));
    const qreal avail = viewport()->width() - 48;
    if (img.width() > avail && avail > 50) {
        f.setWidth(avail);
        f.setHeight(img.height() * avail / img.width());
    }
    document()->addResource(QTextDocument::ImageResource, document()->baseUrl().resolved(QUrl(f.name())), img);
    textCursor().insertImage(f);
}

void Paper::attachFiles(const QStringList &files)
{
    if (m_id.isEmpty())
        return;
    QTextCursor c = textCursor();
    c.beginEditBlock();
    for (const QString &file : files) {
        bool image = false;
        const QString name = addAttachment(file, &image);
        if (name.isEmpty())
            continue;
        if (image) {
            insertImage(QImage(Store::instance().attachmentDir(m_id) + QLatin1Char('/') + name), name);
        } else {
            QTextCharFormat link = c.charFormat();
            link.setAnchor(true);
            link.setAnchorHref(QString::fromUtf8(QUrl::toPercentEncoding(name)));
            link.setForeground(Theme::dark() ? QColor(140, 180, 255) : QColor(20, 70, 190));
            link.setFontUnderline(true);
            QTextCharFormat plainFmt = c.charFormat();
            plainFmt.setAnchor(false);
            plainFmt.setAnchorHref(QString());
            plainFmt.clearForeground();
            plainFmt.setFontUnderline(false);
            textCursor().insertText(QString(QChar(0x1F4CE)) + QLatin1Char(' ') + name, link);
            textCursor().insertText(QStringLiteral(" "), plainFmt);
        }
    }
    c.endEditBlock();
    save();
}

void Paper::changeSize(int delta)
{
    QTextCursor c = textCursor();
    if (!c.hasSelection()) {
        QTextCharFormat f = currentCharFormat();
        const int px = f.font().pixelSize() > 0 ? f.font().pixelSize() : 16;
        f.setFontPointSize(0);
        QFont font = f.font();
        font.setPixelSize(qBound(8, px + delta, 144));
        QTextCharFormat nf;
        nf.setFont(font, QTextCharFormat::FontPropertiesSpecifiedOnly);
        mergeCurrentCharFormat(nf);
        return;
    }
    c.beginEditBlock();
    const int start = c.selectionStart(), end = c.selectionEnd();
    for (QTextBlock b = document()->findBlock(start); b.isValid() && b.position() < end; b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int s = qMax(start, fr.position()), t = qMin(end, fr.position() + fr.length());
            if (s >= t || fr.charFormat().boolProperty(BoxRole))
                continue;
            QTextCursor rc(document());
            rc.setPosition(s);
            rc.setPosition(t, QTextCursor::KeepAnchor);
            QFont font = fr.charFormat().font();
            const int px = font.pixelSize() > 0 ? font.pixelSize() : qRound(font.pointSizeF() * 4 / 3);
            QTextCharFormat nf;
            QFont sized;
            sized.setPixelSize(qBound(8, px + delta, 144));
            nf.setFont(sized, QTextCharFormat::FontPropertiesSpecifiedOnly);
            rc.mergeCharFormat(nf);
        }
    c.endEditBlock();
}

void Paper::setTextColor(const QColor &col)
{
    QTextCharFormat f;
    f.setForeground(col);
    mergeCurrentCharFormat(f);
}

void Paper::setFamily(const QString &family, const QString &style)
{
    QTextCharFormat f;
    f.setFontFamilies({family});
    if (!style.isEmpty()) {
        const QString s = style.toLower();
        f.setFontWeight(s.contains(QLatin1String("bold")) || s.contains(QLatin1String("black")) || s.contains(QLatin1String("heavy"))
                            ? QFont::Bold
                        : s.contains(QLatin1String("light")) || s.contains(QLatin1String("thin")) ? QFont::Light
                                                                                                   : QFont::Normal);
        f.setFontItalic(s.contains(QLatin1String("italic")) || s.contains(QLatin1String("oblique")));
    }
    mergeCurrentCharFormat(f);
}

void Paper::setPointSize(qreal px)
{
    QTextCharFormat f;
    QFont sized;
    sized.setPixelSize(qRound(px));
    f.setFont(sized, QTextCharFormat::FontPropertiesSpecifiedOnly);
    mergeCurrentCharFormat(f);
}

QString Paper::mailText() const
{
    QStringList lines;
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        QString t = b.text();
        t.remove(QChar::ObjectReplacementCharacter);
        if (t.startsWith(Store::Box))
            t = QStringLiteral("[ ]") + t.mid(1);
        else if (t.startsWith(Store::Checked))
            t = QStringLiteral("[x]") + t.mid(1);
        lines << t;
    }
    return lines.join(QLatin1Char('\n'));
}
