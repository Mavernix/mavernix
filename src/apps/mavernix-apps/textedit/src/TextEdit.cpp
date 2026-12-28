#include "TextEdit.h"
#include "AquaFileDialog.h"
#include "Panels.h"
#include "Ruler.h"
#include <QTextLayout>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QAbstractTextDocumentLayout>

#include "AquaApp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPrintDialog>
#include <QPageSetupDialog>
#include <QPrinter>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QVBoxLayout>
#include <QTimer>
#include <QTextFragment>
#include <cmath>
#include <QColorDialog>
#include <QProcess>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QTextTable>
#include <QTextTableFormat>

using namespace Aqua;

static QList<QPointer<DocWindow>> s_windows;
static QPointer<DocWindow> s_active;
static QPrinter *s_printer = nullptr;

static QPrinter *printer()
{
    if (!s_printer) {
        s_printer = new QPrinter(QPrinter::HighResolution);
        s_printer->setPageSize(QPageSize(QPageSize::Letter));
    }
    return s_printer;
}

Prefs &Prefs::get()
{
    static Prefs p = [] {
        Prefs x;
        x.load();
        return x;
    }();
    return p;
}

void Prefs::load()
{
    const QSettings s;
    richText = s.value(QStringLiteral("NewDoc/RichText"), true).toBool();
    wrapToPage = s.value(QStringLiteral("NewDoc/WrapToPage"), false).toBool();
    darkBackground = s.value(QStringLiteral("View/DarkBackground"), true).toBool();
    widthChars = s.value(QStringLiteral("NewDoc/Width"), 75).toInt();
    heightLines = s.value(QStringLiteral("NewDoc/Height"), 30).toInt();
    const QString helvetica = firstInstalled({QStringLiteral("Helvetica"), QStringLiteral("Nimbus Sans"), QStringLiteral("Nimbus Sans L"),
                                              QStringLiteral("Liberation Sans"), QStringLiteral("Arimo"), QStringLiteral("TeX Gyre Heros"),
                                              QStringLiteral("FreeSans")},
                                             QApplication::font().family());
    plainFamily = s.value(QStringLiteral("Fonts/Plain"), Theme::monoFamily()).toString();
    plainSize = s.value(QStringLiteral("Fonts/PlainSize"), 10).toReal();
    richFamily = s.value(QStringLiteral("Fonts/Rich"), helvetica).toString();
    richSize = s.value(QStringLiteral("Fonts/RichSize"), 12).toReal();
    showRuler = s.value(QStringLiteral("NewDoc/ShowRuler"), true).toBool();
    smartQuotes = s.value(QStringLiteral("Options/SmartQuotes"), true).toBool();
    smartDashes = s.value(QStringLiteral("Options/SmartDashes"), true).toBool();
    smartLinks = s.value(QStringLiteral("Options/SmartLinks"), false).toBool();
    ignoreRichCommands = s.value(QStringLiteral("Open/IgnoreRich"), false).toBool();
    addTxtExtension = s.value(QStringLiteral("Save/AddTxt"), true).toBool();
    author = s.value(QStringLiteral("Properties/Author"), qEnvironmentVariable("USER")).toString();
    company = s.value(QStringLiteral("Properties/Company")).toString();
    copyright = s.value(QStringLiteral("Properties/Copyright")).toString();
}

void Prefs::save() const
{
    QSettings s;
    s.setValue(QStringLiteral("NewDoc/RichText"), richText);
    s.setValue(QStringLiteral("NewDoc/WrapToPage"), wrapToPage);
    s.setValue(QStringLiteral("View/DarkBackground"), darkBackground);
    s.setValue(QStringLiteral("NewDoc/Width"), widthChars);
    s.setValue(QStringLiteral("NewDoc/Height"), heightLines);
    s.setValue(QStringLiteral("Fonts/Plain"), plainFamily);
    s.setValue(QStringLiteral("Fonts/PlainSize"), plainSize);
    s.setValue(QStringLiteral("Fonts/Rich"), richFamily);
    s.setValue(QStringLiteral("Fonts/RichSize"), richSize);
    s.setValue(QStringLiteral("NewDoc/ShowRuler"), showRuler);
    s.setValue(QStringLiteral("Options/SmartQuotes"), smartQuotes);
    s.setValue(QStringLiteral("Options/SmartDashes"), smartDashes);
    s.setValue(QStringLiteral("Options/SmartLinks"), smartLinks);
    s.setValue(QStringLiteral("Open/IgnoreRich"), ignoreRichCommands);
    s.setValue(QStringLiteral("Save/AddTxt"), addTxtExtension);
    s.setValue(QStringLiteral("Properties/Author"), author);
    s.setValue(QStringLiteral("Properties/Company"), company);
    s.setValue(QStringLiteral("Properties/Copyright"), copyright);
}

TextView::TextView(QWidget *parent)
    : QTextEdit(parent)
{
    setFrameShape(QFrame::NoFrame);
    setAcceptRichText(true);
    setTabChangesFocus(false);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    document()->setDocumentMargin(6);
    viewport()->setCursor(Qt::IBeamCursor);
    installEventFilter(this);
    applyAppearance();
    connect(&Aqua::Theme::instance(), &Aqua::Theme::changed, this, &TextView::applyAppearance);
    connect(document(), &QTextDocument::contentsChanged, this, [this] {
        if (m_adaptQueued)
            return;
        m_adaptQueued = true;
        QTimer::singleShot(150, this, [this] {
            m_adaptQueued = false;
            adaptColors();
        });
    });
}

class Gutter : public QWidget {
public:
    explicit Gutter(TextView *view)
        : QWidget(view)
        , m_view(view)
    {
    }

protected:
    void paintEvent(QPaintEvent *e) override
    {
        QPainter p(this);
        m_view->paintGutter(p, e->rect());
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const QPoint vp = m_view->viewport()->mapFrom(this, e->position().toPoint());
        QTextCursor c = m_view->cursorForPosition(QPoint(0, vp.y()));
        c.movePosition(QTextCursor::StartOfBlock);
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        m_view->setTextCursor(c);
    }

private:
    TextView *m_view;
};

int TextView::gutterWidth() const
{
    if (!m_lineNumbers)
        return 0;
    const int digits = qMax(2, int(QString::number(document()->blockCount()).size()));
    return QFontMetrics(Aqua::Theme::font(10)).horizontalAdvance(QLatin1Char('9')) * digits + 16;
}

void TextView::setLineNumbers(bool on)
{
    m_lineNumbers = on;
    if (on && !m_gutter) {
        m_gutter = new Gutter(this);
        connect(verticalScrollBar(), &QScrollBar::valueChanged, m_gutter, qOverload<>(&QWidget::update));
        connect(document(), &QTextDocument::blockCountChanged, this, [this] { placeGutter(); });
        connect(document()->documentLayout(), &QAbstractTextDocumentLayout::update, m_gutter, qOverload<>(&QWidget::update));
        connect(this, &QTextEdit::cursorPositionChanged, m_gutter, qOverload<>(&QWidget::update));
    }
    if (m_gutter)
        m_gutter->setVisible(on);
    if (m_page)
        layoutPage();
    else
        setViewportMargins(gutterWidth(), 0, 0, 0);
    placeGutter();
}

void TextView::placeGutter()
{
    if (!m_gutter || !m_lineNumbers)
        return;
    const int w = gutterWidth();
    if (!m_page && viewportMargins().left() != w)
        setViewportMargins(w, 0, 0, 0);
    const QRect vp = viewport()->geometry();
    m_gutter->setGeometry(vp.left() - w, vp.top(), w, vp.height());
    m_gutter->update();
}

void TextView::paintGutter(QPainter &p, const QRect &r)
{
    const bool dark = Aqua::Theme::dark();
    const QColor bg = m_page ? QColor(0, 0, 0, 0) : dark ? QColor(38, 38, 40) : QColor(242, 242, 242);
    p.fillRect(r, bg);
    if (!m_page)
        p.fillRect(QRect(m_gutter->width() - 1, r.top(), 1, r.height()), dark ? QColor(70, 70, 72) : QColor(212, 212, 212));
    p.setFont(Aqua::Theme::font(10));
    const int current = textCursor().blockNumber();
    const int dy = verticalScrollBar()->value();
    const int top = viewport()->geometry().top() - m_gutter->geometry().top();
    QAbstractTextDocumentLayout *layout = document()->documentLayout();
    for (QTextBlock b = cursorForPosition(QPoint(0, 0)).block(); b.isValid(); b = b.next()) {
        const QRectF br = layout->blockBoundingRect(b);
        const int y = int(br.top()) - dy + top;
        if (y > r.bottom())
            break;
        if (!b.isVisible())
            continue;
        const QTextLayout *tl = b.layout();
        const int lineH = tl && tl->lineCount() ? int(tl->lineAt(0).height()) : int(br.height());
        const QRect cell(0, y + (tl && tl->lineCount() ? int(tl->lineAt(0).y()) : 0), m_gutter->width() - 7, lineH);
        p.setPen(b.blockNumber() == current ? (dark ? QColor(230, 230, 230) : QColor(40, 40, 40))
                                            : (dark ? QColor(130, 130, 134) : QColor(150, 150, 150)));
        p.drawText(cell, Qt::AlignRight | Qt::AlignVCenter, QString::number(b.blockNumber() + 1));
    }
}

void TextView::applyAppearance()
{
    const bool dark = Aqua::Theme::instance().dark() && Prefs::get().darkBackground;
    QPalette pal = palette();
    pal.setColor(QPalette::Base, dark ? QColor(30, 30, 32) : QColor(Qt::white));
    pal.setColor(QPalette::Text, dark ? QColor(232, 232, 232) : QColor(Qt::black));
    pal.setColor(QPalette::Window, dark ? QColor(52, 52, 54) : QColor(165, 165, 165));
    setPalette(pal);
    adaptColors();
    viewport()->update();
}

static qreal luminance(const QColor &c)
{
    auto ch = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * ch(c.redF()) + 0.7152 * ch(c.greenF()) + 0.0722 * ch(c.blueF());
}

static qreal contrast(const QColor &a, const QColor &b)
{
    const qreal la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

void TextView::adaptColors()
{
    const QColor base = palette().color(QPalette::Base);
    const bool darkPage = luminance(base) < 0.2;
    QList<QTextEdit::ExtraSelection> extra;
    QHash<QRgb, QColor> cache;
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat cf = frag.charFormat();
            if (!cf.hasProperty(QTextFormat::ForegroundBrush) || cf.isAnchor())
                continue;
            const QColor fg = cf.foreground().color();
            const QColor bg = cf.hasProperty(QTextFormat::BackgroundBrush) ? cf.background().color() : base;
            if (contrast(fg, bg) >= 3.0)
                continue;
            QColor shown = cache.value(fg.rgb());
            if (!shown.isValid()) {
                float h, sat, l, alpha;
                fg.getHslF(&h, &sat, &l, &alpha);
                shown = fg;
                for (int step = 1; step <= 20 && contrast(shown, bg) < 4.5; ++step) {
                    const float nl = darkPage ? qMin(1.0f, l + step * 0.04f) : qMax(0.0f, l - step * 0.04f);
                    shown = QColor::fromHslF(h, sat, nl);
                }
                cache.insert(fg.rgb(), shown);
            }
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(document());
            sel.cursor.setPosition(frag.position());
            sel.cursor.setPosition(frag.position() + frag.length(), QTextCursor::KeepAnchor);
            sel.format.setForeground(shown);
            extra << sel;
        }
    setExtraSelections(extra);
}

void TextView::setRich(bool rich)
{
    m_rich = rich;
    setAcceptRichText(rich);
}

void TextView::setEditable(bool on)
{
    setReadOnly(!on);
    setTextInteractionFlags(on ? Qt::TextEditorInteraction : Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard |
                                                                 Qt::LinksAccessibleByMouse);
}

void TextView::setWrapToPage(bool page)
{
    m_page = page;
    const qreal px = Ruler::pxPerPt();
    if (page) {
        setLineWrapMode(QTextEdit::FixedPixelWidth);
        setLineWrapColumnOrWidth(int(612 * px));
        document()->setDocumentMargin(72 * px);
        setAutoFillBackground(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    } else {
        setLineWrapMode(QTextEdit::WidgetWidth);
        document()->setDocumentMargin(6);
        setAutoFillBackground(false);
        setViewportMargins(gutterWidth(), 0, 0, 0);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    layoutPage();
    placeGutter();
}

void TextView::layoutPage()
{
    if (!m_page)
        return;
    const int pageW = int(612 * Ruler::pxPerPt());
    const int avail = width() - verticalScrollBar()->sizeHint().width();
    const int m = qMax(12 + gutterWidth(), (avail - pageW) / 2);
    setViewportMargins(m, 12, qMax(12, avail - pageW - m), 0);
    placeGutter();
}

void TextView::resizeEvent(QResizeEvent *e)
{
    QTextEdit::resizeEvent(e);
    layoutPage();
    placeGutter();
}

void TextView::paintEvent(QPaintEvent *e)
{
    QTextEdit::paintEvent(e);
}

void TextView::keyPressEvent(QKeyEvent *e)
{
    const Prefs &p = Prefs::get();
    const QString t = e->text();
    if (!isReadOnly() && t.size() == 1 && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        QTextCursor c = textCursor();
        const QChar ch = t.at(0);
        const QString before = c.block().text().left(c.positionInBlock());
        const QChar prev = before.isEmpty() ? QChar(u' ') : before.back();
        const bool opening = prev.isSpace() || QStringLiteral("([{<—–").contains(prev);
        if (p.smartQuotes && ch == QLatin1Char('"')) {
            c.insertText(QString(QChar(opening ? 0x201C : 0x201D)));
            return;
        }
        if (p.smartQuotes && ch == QLatin1Char('\'')) {
            c.insertText(QString(QChar(opening ? 0x2018 : 0x2019)));
            return;
        }
        if (p.smartDashes && ch == QLatin1Char('-') && prev == QLatin1Char('-') && !c.hasSelection()) {
            c.deletePreviousChar();
            c.insertText(QString(QChar(0x2014)));
            return;
        }
    }
    QTextEdit::keyPressEvent(e);
}

bool TextView::canInsertFromMimeData(const QMimeData *source) const
{
    return source->hasFormat(QStringLiteral("text/rtf")) || source->hasFormat(QStringLiteral("application/rtf")) ||
           source->hasImage() || QTextEdit::canInsertFromMimeData(source);
}

void TextView::insertFromMimeData(const QMimeData *source)
{
    if (!m_rich) {
        insertPlainText(source->text());
        return;
    }
    for (const QString &fmt : {QStringLiteral("text/rtf"), QStringLiteral("application/rtf")}) {
        if (source->hasFormat(fmt)) {
            QTextDocument tmp;
            if (Formats::fromRtf(source->data(fmt), &tmp)) {
                textCursor().insertFragment(QTextDocumentFragment(&tmp));
                return;
            }
        }
    }
    if (source->hasImage() && !source->hasText()) {
        const QImage img = qvariant_cast<QImage>(source->imageData());
        if (!img.isNull()) {
            static int n = 0;
            const QString name = QStringLiteral("pasted-image-%1").arg(++n);
            document()->addResource(QTextDocument::ImageResource, QUrl(name), img);
            QTextImageFormat f;
            f.setName(name);
            const qreal maxW = document()->textWidth() > 0 ? document()->textWidth() - 2 * document()->documentMargin() : 500;
            if (img.width() > maxW) {
                f.setWidth(maxW);
                f.setHeight(img.height() * maxW / img.width());
            }
            textCursor().insertImage(f);
            return;
        }
    }
    QTextEdit::insertFromMimeData(source);
}

QMimeData *TextView::createMimeDataFromSelection() const
{
    QMimeData *m = QTextEdit::createMimeDataFromSelection();
    if (m_rich) {
        QTextDocument tmp;
        tmp.setDefaultFont(document()->defaultFont());
        QTextCursor(&tmp).insertFragment(textCursor().selection());
        m->setData(QStringLiteral("text/rtf"), Formats::toRtf(&tmp));
    }
    return m;
}

void TextView::pasteAndMatchStyle()
{
    const QString text = QApplication::clipboard()->text();
    if (!text.isEmpty())
        textCursor().insertText(text, currentCharFormat());
}

static int nextUntitled()
{
    QSet<int> used;
    for (const auto &w : std::as_const(s_windows))
        if (w && w->path().isEmpty())
            used.insert(w->property("untitledNo").toInt());
    int n = 1;
    while (used.contains(n))
        ++n;
    return n;
}

DocWindow::DocWindow(bool rich)
{
    setAttribute(Qt::WA_DeleteOnClose);
    s_windows.append(this);
    const Prefs &p = Prefs::get();

    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_view = new TextView(body);
    m_ruler = new Ruler(m_view, body);
    v->addWidget(m_ruler);
    v->addWidget(m_view, 1);
    setCentralWidget(body);
    connect(m_ruler, &Ruler::listRequested, this, &DocWindow::setList);
    connect(m_ruler, &Ruler::spacingOtherRequested, this, &DocWindow::showSpacingPanel);
    attachFormatBar();
    connect(&Theme::instance(), &Theme::designChanged, this, [this, v, body] {
        const bool visible = m_ruler->isVisible();
        auto *r = new Ruler(m_view, body);
        v->replaceWidget(m_ruler, r);
        m_ruler->deleteLater();
        m_ruler = r;
        connect(m_ruler, &Ruler::listRequested, this, &DocWindow::setList);
        connect(m_ruler, &Ruler::spacingOtherRequested, this, &DocWindow::showSpacingPanel);
        attachFormatBar();
        m_ruler->setVisible(visible);
        m_ruler->refresh();
    });

    m_untitledNo = nextUntitled();
    setProperty("untitledNo", m_untitledNo);
    setRichText(rich, false);
    m_view->setWrapToPage(p.wrapToPage);
    m_view->setLineNumbers(QSettings().value(QStringLiteral("ShowLineNumbers"), false).toBool());
    m_ruler->setVisible(rich && p.showRuler);
    connect(m_view->document(), &QTextDocument::modificationChanged, this, [this](bool m) {
        setDocumentEdited(m);
        updateMenus();
    });
    connect(m_view, &QTextEdit::selectionChanged, this, &DocWindow::updateMenus);
    connect(m_view, &QTextEdit::currentCharFormatChanged, this, [this] {
        if (FontPanel::instance()->isVisible() && s_active == this)
            FontPanel::instance()->syncFrom(m_view);
    });

    buildMenus();
    publishMenus();
    updateTitle();

    QFont f(p.richFamily);
    f.setPointSizeF(p.richSize);
    const QFontMetricsF fm(f);
    const int w = int(fm.averageCharWidth() * p.widthChars + 40);
    const int h = int(fm.lineSpacing() * p.heightLines + (m_ruler->isVisible() ? m_ruler->height() : 0) + 22);
    restoreFrame(QString(), QSize(qMax(420, w), qMax(300, h)));
    if (s_windows.size() > 1)
        move(pos() + QPoint(22, 22) * int((s_windows.size() - 1) % 10));
}

DocWindow::~DocWindow()
{
    s_windows.removeAll(this);
}

DocWindow *DocWindow::newDocument()
{
    auto *w = new DocWindow(Prefs::get().richText);
    w->show();
    return w;
}

DocWindow *DocWindow::active()
{
    if (s_active)
        return s_active;
    for (const auto &w : std::as_const(s_windows))
        if (w)
            return w;
    return nullptr;
}

QList<DocWindow *> DocWindow::all()
{
    QList<DocWindow *> l;
    for (const auto &w : std::as_const(s_windows))
        if (w)
            l << w;
    return l;
}

bool DocWindow::isUntouchedUntitled() const
{
    return m_path.isEmpty() && !m_view->document()->isModified() && m_view->document()->isEmpty();
}

static void addRecent(const QString &path)
{
    QSettings s;
    QStringList r = s.value(QStringLiteral("Recent")).toStringList();
    r.removeAll(path);
    r.prepend(path);
    while (r.size() > 10)
        r.removeLast();
    s.setValue(QStringLiteral("Recent"), r);
}

DocWindow *DocWindow::openFile(const QString &path, QWidget *alertParent)
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    for (DocWindow *w : all())
        if (w->m_path == abs) {
            w->show();
            w->raise();
            w->activateWindow();
            return w;
        }
    DocWindow *reuse = nullptr;
    const QList<DocWindow *> open = all();
    if (open.size() == 1 && open.first()->isUntouchedUntitled())
        reuse = open.first();
    auto *w = reuse ? reuse : new DocWindow(true);
    if (!w->load(abs)) {
        if (!reuse)
            w->deleteLater();
        return nullptr;
    }
    Q_UNUSED(alertParent);
    w->show();
    w->raise();
    w->activateWindow();
    addRecent(abs);
    return w;
}

void DocWindow::showOpenPanel(QWidget *parent)
{
    const QStringList files = Aqua::getOpenFileNames(parent, tr("Open"), QSettings().value(QStringLiteral("LastDir"), QDir::homePath()).toString(),
                                                            Formats::openFilter());
    for (const QString &f : files) {
        QSettings().setValue(QStringLiteral("LastDir"), QFileInfo(f).absolutePath());
        openFile(f, parent);
    }
}

bool DocWindow::load(const QString &path)
{
    const Prefs &p = Prefs::get();
    QTextDocument *doc = m_view->document();
    QFont rf(p.richFamily);
    rf.setPointSizeF(p.richSize);
    doc->setDefaultFont(rf);
    Formats::Kind kind = Formats::kindForPath(path);
    if (p.ignoreRichCommands && (kind == Formats::Kind::Html || kind == Formats::Kind::Rtf))
        kind = Formats::Kind::Plain;
    Formats::LoadResult r;
    if (kind == Formats::Kind::Plain && Formats::kindForPath(path) != Formats::Kind::Plain) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            doc->clear();
            QTextCharFormat cf;
            cf.setFontFamilies({p.plainFamily});
            cf.setFontPointSize(p.plainSize);
            QTextCursor(doc).insertText(QString::fromUtf8(f.readAll()), cf);
            r.ok = true;
            r.rich = false;
        }
    } else {
        r = Formats::load(path, doc, p.plainFamily, p.plainSize);
    }
    if (!r.ok) {
        alert(this->isVisible() ? this : nullptr,
              tr("The document “%1” could not be opened.").arg(QFileInfo(path).fileName()),
              r.error.isEmpty() ? tr("%1 cannot open files in this format.").arg(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-textedit"), QStringLiteral("Text Editor"))) : r.error, {tr("OK")});
        return false;
    }
    m_path = path;
    m_encoding = r.encoding;
    m_kind = r.rich ? (kind == Formats::Kind::Doc || kind == Formats::Kind::Pdf ? Formats::Kind::Rtf : kind) : Formats::Kind::Plain;
    if (kind == Formats::Kind::Doc)
        m_path.clear();
    setRichText(r.rich, false);
    m_ruler->setVisible(r.rich && Prefs::get().showRuler);
    doc->setModified(false);
    doc->clearUndoRedoStacks();
    m_view->moveCursor(QTextCursor::Start);
    updateTitle();
    return true;
}

void DocWindow::setRichText(bool rich, bool convert)
{
    const Prefs &p = Prefs::get();
    QTextDocument *doc = m_view->document();
    m_view->setRich(rich);
    if (rich) {
        QFont f(p.richFamily);
        f.setPointSizeF(p.richSize);
        doc->setDefaultFont(f);
        if (convert) {
            QTextCursor c(doc);
            c.select(QTextCursor::Document);
            QTextCharFormat cf;
            cf.setFontFamilies({p.richFamily});
            cf.setFontPointSize(p.richSize);
            c.mergeCharFormat(cf);
        }
        if (m_kind == Formats::Kind::Plain)
            m_kind = Formats::Kind::Rtf;
    } else {
        QFont f(p.plainFamily);
        f.setPointSizeF(p.plainSize);
        f.setStyleHint(QFont::Monospace);
        doc->setDefaultFont(f);
        if (convert) {
            const QString text = doc->toPlainText();
            doc->clear();
            QTextCharFormat cf;
            cf.setFontFamilies({p.plainFamily});
            cf.setFontPointSize(p.plainSize);
            QTextCursor(doc).insertText(text, cf);
            doc->setModified(true);
        }
        m_kind = Formats::Kind::Plain;
    }
    const qreal px = Ruler::pxPerPt();
    if (rich)
        doc->setDefaultTextOption([&] {
            QTextOption o = doc->defaultTextOption();
            o.setTabStopDistance(36 * px);
            return o;
        }());
    else
        doc->setDefaultTextOption([&] {
            QTextOption o = doc->defaultTextOption();
            o.setTabStopDistance(QFontMetricsF(doc->defaultFont()).horizontalAdvance(QLatin1Char(' ')) * 8);
            return o;
        }());
    m_ruler->setVisible(rich && Prefs::get().showRuler);
    m_ruler->refresh();
    if (m_act.contains(QStringLiteral("plain")))
        updateMenus();
}

void DocWindow::updateTitle()
{
    QString title;
    if (m_path.isEmpty()) {
        title = m_untitledNo <= 1 ? tr("Untitled") : tr("Untitled %1").arg(m_untitledNo);
        setProxyIcon(QIcon());
    } else {
        title = QFileInfo(m_path).fileName();
        QFileIconProvider prov;
        setProxyIcon(prov.icon(QFileInfo(m_path)));
    }
    setTitle(title);
}

void DocWindow::changeEvent(QEvent *e)
{
    Window::changeEvent(e);
    if (e->type() == QEvent::ActivationChange && isActiveWindow()) {
        s_active = this;
        if (FontPanel::instance()->isVisible())
            FontPanel::instance()->syncFrom(m_view);
    }
}

bool DocWindow::writeTo(const QString &path, Formats::Kind kind)
{
    QString err;
    QTextDocument *doc = m_view->document();
    doc->setMetaInformation(QTextDocument::DocumentTitle, QFileInfo(path).completeBaseName());
    if (!Formats::save(doc, path, kind, &err)) {
        alert(this, tr("The document “%1” could not be saved as “%2”.").arg(windowTitle(), QFileInfo(path).fileName()),
              err, {tr("OK")});
        return false;
    }
    return true;
}

bool DocWindow::save()
{
    if (m_path.isEmpty())
        return saveAs();
    if (!writeTo(m_path, m_kind))
        return false;
    m_view->document()->setModified(false);
    return true;
}

bool DocWindow::saveAs()
{
    const bool rich = m_view->isRich();
    const QList<Formats::Info> formats = Formats::writable(rich);
    QStringList filters;
    QString selected;
    for (const Formats::Info &f : formats) {
        const QString filter = QStringLiteral("%1 (*.%2)").arg(f.name, f.extension);
        filters << filter;
        if (f.kind == m_kind)
            selected = filter;
    }
    const QString dir = m_path.isEmpty() ? QSettings().value(QStringLiteral("LastDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString()
                                         : QFileInfo(m_path).absolutePath();
    const QString base = m_path.isEmpty() ? windowTitle() : QFileInfo(m_path).completeBaseName();
    QString path = Aqua::getSaveFileName(this, tr("Save As"), dir + QLatin1Char('/') + base, filters.join(QStringLiteral(";;")),
                                                &selected);
    if (path.isEmpty())
        return false;
    Formats::Kind kind = m_kind;
    for (const Formats::Info &f : formats)
        if (selected.startsWith(f.name))
            kind = f.kind;
    const QString ext = Formats::extension(kind);
    if (QFileInfo(path).suffix().isEmpty() && (kind != Formats::Kind::Plain || Prefs::get().addTxtExtension))
        path += QLatin1Char('.') + ext;
    if (!writeTo(path, kind))
        return false;
    QSettings().setValue(QStringLiteral("LastDir"), QFileInfo(path).absolutePath());
    m_path = path;
    m_kind = kind;
    m_view->document()->setModified(false);
    addRecent(path);
    updateTitle();
    return true;
}

void DocWindow::revert()
{
    if (m_path.isEmpty())
        return;
    const int r = alert(this, tr("Do you want to revert to the most recently saved version of the document “%1”?").arg(windowTitle()),
                        tr("Your current changes will be lost."), {tr("Revert"), tr("Cancel")}, 1);
    if (r == 0)
        load(m_path);
}

void DocWindow::closeEvent(QCloseEvent *e)
{
    if (m_view->document()->isModified()) {
        show();
        raise();
        const int r = alert(this, tr("Do you want to save the changes you made in the document “%1”?").arg(windowTitle()),
                            tr("Your changes will be lost if you don’t save them."),
                            {tr("Save…"), tr("Cancel"), tr("Don’t Save")}, 1);
        if (r == 1 || r < 0 || (r == 0 && !save())) {
            e->ignore();
            return;
        }
    }
    saveFrame(QString());
    Window::closeEvent(e);
    if (s_active == this)
        s_active = nullptr;
    e->accept();
}

void DocWindow::print()
{
    QPrintDialog dlg(printer(), this);
    dlg.setWindowTitle(tr("Print"));
    if (dlg.exec() == QDialog::Accepted)
        m_view->document()->print(printer());
}

void DocWindow::exportPdf()
{
    const QString dir = m_path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(m_path).absolutePath();
    QString path = Aqua::getSaveFileName(this, tr("Save as PDF"), dir + QLatin1Char('/') + QFileInfo(windowTitle()).completeBaseName() + QStringLiteral(".pdf"),
                                                tr("PDF (*.pdf)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive))
        path += QStringLiteral(".pdf");
    writeTo(path, Formats::Kind::Pdf);
}

void DocWindow::setList(int style)
{
    QTextCursor c = m_view->textCursor();
    c.beginEditBlock();
    if (style == 0) {
        QTextBlock b = m_view->document()->findBlock(c.selectionStart());
        const QTextBlock end = m_view->document()->findBlock(c.selectionEnd());
        while (b.isValid()) {
            if (QTextList *l = b.textList()) {
                l->remove(b);
                QTextCursor bc(b);
                QTextBlockFormat bf = b.blockFormat();
                bf.setIndent(0);
                bc.setBlockFormat(bf);
            }
            if (b == end)
                break;
            b = b.next();
        }
    } else {
        QTextListFormat lf;
        lf.setStyle(QTextListFormat::Style(style));
        lf.setIndent(1);
        if (QTextList *l = c.currentList())
            l->setFormat(lf);
        else
            c.createList(lf);
    }
    c.endEditBlock();
    m_ruler->refresh();
}

void DocWindow::attachFormatBar()
{
    QWidget *bar = m_ruler->formatBar();
    if (bar) {
        titleBar()->toolbarLayout()->setContentsMargins(0, 0, 0, 0);
        auto *clip = new QWidget;
        clip->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        clip->setFixedHeight(bar->height() > 0 ? bar->height() : 25);
        bar->setParent(clip);
        bar->setFixedWidth(bar->sizeHint().width());
        bar->move(0, 0);
        bar->show();
        titleBar()->toolbarLayout()->addWidget(clip, 1);
    }
    titleBar()->setToolbarVisible(bar && m_ruler->isVisibleTo(this));
    connect(m_ruler, &Ruler::shownChanged, this, [this](bool on) { titleBar()->setToolbarVisible(on && m_ruler->formatBar()); });
}

void DocWindow::toggleRuler()
{
    m_ruler->setVisible(!m_ruler->isVisible() && m_view->isRich());
    updateMenus();
}

void DocWindow::showSpacingPanel()
{
    auto *p = new SpacingPanel(m_view);
    p->show();
}

void DocWindow::changeFontSize(int delta)
{
    QTextCursor c = m_view->textCursor();
    if (!c.hasSelection()) {
        QTextCharFormat f = m_view->currentCharFormat();
        const qreal s = f.fontPointSize() > 0 ? f.fontPointSize() : m_view->document()->defaultFont().pointSizeF();
        f.setFontPointSize(qMax<qreal>(1, s + delta));
        m_view->mergeCurrentCharFormat(f);
        return;
    }
    c.beginEditBlock();
    const int start = c.selectionStart(), end = c.selectionEnd();
    for (QTextBlock b = m_view->document()->findBlock(start); b.isValid() && b.position() <= end; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int fs = qMax(start, fr.position()), fe = qMin(end, fr.position() + fr.length());
            if (fs >= fe)
                continue;
            QTextCursor fc(m_view->document());
            fc.setPosition(fs);
            fc.setPosition(fe, QTextCursor::KeepAnchor);
            QTextCharFormat f;
            const qreal s = fr.charFormat().fontPointSize() > 0 ? fr.charFormat().fontPointSize() : m_view->document()->defaultFont().pointSizeF();
            f.setFontPointSize(qMax<qreal>(1, s + delta));
            fc.mergeCharFormat(f);
        }
    }
    c.endEditBlock();
}

void DocWindow::transform(int how)
{
    QTextCursor c = m_view->textCursor();
    if (!c.hasSelection())
        c.select(QTextCursor::WordUnderCursor);
    const int start = c.selectionStart(), end = c.selectionEnd();
    c.beginEditBlock();
    QString all = m_view->document()->toPlainText().mid(start, end - start);
    QString out;
    bool atWord = true;
    for (QChar ch : all) {
        if (how == 0)
            out += ch.toUpper();
        else if (how == 1)
            out += ch.toLower();
        else {
            out += atWord ? ch.toUpper() : ch.toLower();
            atWord = !ch.isLetterOrNumber() && ch != QLatin1Char('\'');
        }
    }
    for (int i = 0; i < out.size(); ++i) {
        if (out[i] == all[i])
            continue;
        QTextCursor cc(m_view->document());
        cc.setPosition(start + i);
        cc.setPosition(start + i + 1, QTextCursor::KeepAnchor);
        const QTextCharFormat f = cc.charFormat();
        cc.insertText(QString(out[i]), f);
    }
    c.endEditBlock();
    c.setPosition(start);
    c.setPosition(end, QTextCursor::KeepAnchor);
    m_view->setTextCursor(c);
}

void DocWindow::showProperties()
{
    auto *p = new Panel(this);
    p->setAttribute(Qt::WA_DeleteOnClose);
    p->setTitle(tr("Document Properties"));
    auto *body = new QWidget;
    auto *form = new QFormLayout(body);
    form->setContentsMargins(20, 16, 20, 16);
    QTextDocument *doc = m_view->document();
    const QList<QPair<QString, QString>> fields = {{tr("Author:"), QStringLiteral("author")},     {tr("Organization:"), QStringLiteral("company")},
                                                   {tr("Copyright:"), QStringLiteral("copyright")}, {tr("Title:"), QStringLiteral("title")},
                                                   {tr("Subject:"), QStringLiteral("subject")},   {tr("Keywords:"), QStringLiteral("keywords")},
                                                   {tr("Comment:"), QStringLiteral("comment")}};
    for (const auto &f : fields) {
        auto *e = new QLineEdit(doc->property(f.second.toUtf8().constData()).toString());
        if (e->text().isEmpty() && f.second == QLatin1String("author"))
            e->setText(Prefs::get().author);
        e->setMinimumWidth(260);
        const QByteArray key = f.second.toUtf8();
        connect(e, &QLineEdit::textEdited, doc, [doc, key](const QString &t) {
            doc->setProperty(key.constData(), t);
            doc->setModified(true);
        });
        form->addRow(f.first, e);
    }
    p->setCentralWidget(body);
    p->resize(420, 300);
    p->show();
}

void DocWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = Aqua::Theme::appDisplayName(QStringLiteral("mavernix-textedit"), QStringLiteral("Text Editor"));
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix TextEdit\nDrawn after TextEdit 1.6 for Mac OS X 10.6");
    info.icon = QApplication::windowIcon();
    info.preferences = [] { PrefsWindow::showPrefs(); };
    addAppMenu(bar, this, info);

    auto act = [this](QMenu *m, const QString &id, const QString &text, const QKeySequence &key, auto fn) {
        QAction *a = m->addAction(text);
        if (!key.isEmpty())
            a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        m_act.insert(id, a);
        return a;
    };
    auto seq = [](const char *s) { return QKeySequence(QString::fromLatin1(s)); };

    QMenu *file = bar->addMenu(tr("File"));
    act(file, QStringLiteral("new"), tr("New"), QKeySequence::New, [] { DocWindow::newDocument(); });
    act(file, QStringLiteral("open"), tr("Open…"), QKeySequence::Open, [this] { showOpenPanel(this); });
    QMenu *recent = file->addMenu(tr("Open Recent"));
    connect(recent, &QMenu::aboutToShow, this, [this, recent] {
        recent->clear();
        const QStringList r = QSettings().value(QStringLiteral("Recent")).toStringList();
        for (const QString &p : r)
            recent->addAction(QFileInfo(p).fileName(), this, [this, p] { openFile(p, this); });
        recent->addSeparator();
        recent->addAction(tr("Clear Menu"), this, [] { QSettings().remove(QStringLiteral("Recent")); })->setEnabled(!r.isEmpty());
    });
    file->addSeparator();
    act(file, QStringLiteral("close"), tr("Close"), QKeySequence::Close, [this] { close(); });
    act(file, QStringLiteral("save"), tr("Save"), QKeySequence::Save, [this] { save(); });
    act(file, QStringLiteral("saveAs"), tr("Save As…"), seq("Ctrl+Shift+S"), [this] { saveAs(); });
    act(file, QStringLiteral("saveAll"), tr("Save All"), QKeySequence(), [] {
        for (DocWindow *w : DocWindow::all())
            if (w->m_view->document()->isModified())
                w->save();
    });
    act(file, QStringLiteral("revert"), tr("Revert to Saved"), QKeySequence(), [this] { revert(); });
    file->addSeparator();
    act(file, QStringLiteral("props"), tr("Show Properties"), seq("Ctrl+Alt+P"), [this] { showProperties(); });
    file->addSeparator();
    act(file, QStringLiteral("pageSetup"), tr("Page Setup…"), seq("Ctrl+Shift+P"), [this] {
        QPageSetupDialog d(printer(), this);
        d.exec();
    });
    act(file, QStringLiteral("print"), tr("Print…"), QKeySequence::Print, [this] { print(); });
    act(file, QStringLiteral("pdf"), tr("Save as PDF…"), QKeySequence(), [this] { exportPdf(); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, QStringLiteral("undo"), tr("Undo"), QKeySequence::Undo, [this] { m_view->undo(); });
    act(edit, QStringLiteral("redo"), tr("Redo"), seq("Ctrl+Shift+Z"), [this] { m_view->redo(); });
    edit->addSeparator();
    act(edit, QStringLiteral("cut"), tr("Cut"), QKeySequence::Cut, [this] { m_view->cut(); });
    act(edit, QStringLiteral("copy"), tr("Copy"), QKeySequence::Copy, [this] { m_view->copy(); });
    act(edit, QStringLiteral("paste"), tr("Paste"), QKeySequence::Paste, [this] { m_view->paste(); });
    act(edit, QStringLiteral("pasteMatch"), tr("Paste and Match Style"), seq("Ctrl+Alt+Shift+V"), [this] { m_view->pasteAndMatchStyle(); });
    act(edit, QStringLiteral("delete"), tr("Delete"), QKeySequence(), [this] { m_view->textCursor().removeSelectedText(); });
    act(edit, QStringLiteral("selectAll"), tr("Select All"), QKeySequence::SelectAll, [this] { m_view->selectAll(); });
    edit->addSeparator();
    QMenu *insert = edit->addMenu(tr("Insert"));
    act(insert, QStringLiteral("lineBreak"), tr("Line Break"), QKeySequence(), [this] { m_view->textCursor().insertText(QString(QChar(0x2028))); });
    act(insert, QStringLiteral("paraBreak"), tr("Paragraph Break"), QKeySequence(), [this] { m_view->textCursor().insertBlock(); });
    act(insert, QStringLiteral("pageBreak"), tr("Page Break"), QKeySequence(), [this] {
        QTextCursor c = m_view->textCursor();
        QTextBlockFormat bf = c.blockFormat();
        bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
        c.insertBlock(bf);
    });
    edit->addSeparator();
    QMenu *find = edit->addMenu(tr("Find"));
    act(find, QStringLiteral("find"), tr("Find…"), QKeySequence::Find, [] { FindPanel::instance()->showPanel(); });
    act(find, QStringLiteral("findNext"), tr("Find Next"), seq("Ctrl+G"), [] { FindPanel::instance()->findNext(false); });
    act(find, QStringLiteral("findPrev"), tr("Find Previous"), seq("Ctrl+Shift+G"), [] { FindPanel::instance()->findNext(true); });
    act(find, QStringLiteral("useSel"), tr("Use Selection for Find"), seq("Ctrl+E"), [] { FindPanel::instance()->useSelection(); });
    act(find, QStringLiteral("jump"), tr("Jump to Selection"), seq("Ctrl+J"), [this] { m_view->ensureCursorVisible(); });
    QMenu *subst = edit->addMenu(tr("Substitutions"));
    QAction *sq = act(subst, QStringLiteral("smartQuotes"), tr("Smart Quotes"), QKeySequence(), [] {
        Prefs::get().smartQuotes = !Prefs::get().smartQuotes;
        Prefs::get().save();
    });
    sq->setCheckable(true);
    QAction *sd = act(subst, QStringLiteral("smartDashes"), tr("Smart Dashes"), QKeySequence(), [] {
        Prefs::get().smartDashes = !Prefs::get().smartDashes;
        Prefs::get().save();
    });
    sd->setCheckable(true);
    QMenu *trans = edit->addMenu(tr("Transformations"));
    act(trans, QStringLiteral("upper"), tr("Make Upper Case"), QKeySequence(), [this] { transform(0); });
    act(trans, QStringLiteral("lower"), tr("Make Lower Case"), QKeySequence(), [this] { transform(1); });
    act(trans, QStringLiteral("capitalize"), tr("Capitalize"), QKeySequence(), [this] { transform(2); });
    act(edit, QStringLiteral("special"), tr("Special Characters…"), seq("Ctrl+Alt+T"), [] {
        QProcess::startDetached(QStringLiteral("gnome-characters"), {});
    });

    QMenu *format = bar->addMenu(tr("Format"));
    QMenu *font = format->addMenu(tr("Font"));
    act(font, QStringLiteral("showFonts"), tr("Show Fonts"), seq("Ctrl+T"), [this] {
        FontPanel::instance()->syncFrom(m_view);
        FontPanel::instance()->show();
        FontPanel::instance()->raise();
    });
    auto toggleFmt = [this](std::function<bool(const QTextCharFormat &)> get, std::function<void(QTextCharFormat &, bool)> set) {
        QTextCharFormat f;
        set(f, !get(m_view->currentCharFormat()));
        m_view->mergeCurrentCharFormat(f);
    };
    act(font, QStringLiteral("bold"), tr("Bold"), QKeySequence::Bold, [toggleFmt] {
        toggleFmt([](const QTextCharFormat &f) { return f.fontWeight() >= QFont::DemiBold; },
                  [](QTextCharFormat &f, bool on) { f.setFontWeight(on ? QFont::Bold : QFont::Normal); });
    });
    act(font, QStringLiteral("italic"), tr("Italic"), QKeySequence::Italic, [toggleFmt] {
        toggleFmt([](const QTextCharFormat &f) { return f.fontItalic(); }, [](QTextCharFormat &f, bool on) { f.setFontItalic(on); });
    });
    act(font, QStringLiteral("underline"), tr("Underline"), QKeySequence::Underline, [toggleFmt] {
        toggleFmt([](const QTextCharFormat &f) { return f.fontUnderline(); }, [](QTextCharFormat &f, bool on) { f.setFontUnderline(on); });
    });
    act(font, QStringLiteral("outline"), tr("Outline"), QKeySequence(), [toggleFmt] {
        toggleFmt([](const QTextCharFormat &f) { return f.textOutline().style() != Qt::NoPen; },
                  [](QTextCharFormat &f, bool on) { f.setTextOutline(on ? QPen(Qt::black, 0.5) : QPen(Qt::NoPen)); });
    });
    font->addSeparator();
    act(font, QStringLiteral("bigger"), tr("Bigger"), seq("Ctrl++"), [this] { changeFontSize(1); });
    act(font, QStringLiteral("smaller"), tr("Smaller"), seq("Ctrl+-"), [this] { changeFontSize(-1); });
    font->addSeparator();
    QMenu *baseline = font->addMenu(tr("Baseline"));
    auto valign = [this](QTextCharFormat::VerticalAlignment v) {
        QTextCharFormat f;
        f.setVerticalAlignment(v);
        m_view->mergeCurrentCharFormat(f);
    };
    act(baseline, QStringLiteral("baseDefault"), tr("Use Default"), QKeySequence(), [valign] { valign(QTextCharFormat::AlignNormal); });
    act(baseline, QStringLiteral("super"), tr("Superscript"), seq("Ctrl+Shift+="), [valign] { valign(QTextCharFormat::AlignSuperScript); });
    act(baseline, QStringLiteral("sub"), tr("Subscript"), seq("Ctrl+Alt+-"), [valign] { valign(QTextCharFormat::AlignSubScript); });
    QMenu *shape = font->addMenu(tr("Character Shape"));
    act(shape, QStringLiteral("allCaps"), tr("All Caps"), QKeySequence(), [this] {
        QTextCharFormat f;
        f.setFontCapitalization(m_view->currentCharFormat().fontCapitalization() == QFont::AllUppercase ? QFont::MixedCase : QFont::AllUppercase);
        m_view->mergeCurrentCharFormat(f);
    });
    act(shape, QStringLiteral("smallCaps"), tr("Small Caps"), QKeySequence(), [this] {
        QTextCharFormat f;
        f.setFontCapitalization(m_view->currentCharFormat().fontCapitalization() == QFont::SmallCaps ? QFont::MixedCase : QFont::SmallCaps);
        m_view->mergeCurrentCharFormat(f);
    });
    font->addSeparator();
    act(font, QStringLiteral("colors"), tr("Show Colors"), seq("Ctrl+Shift+C"), [this] {
        const QColor c = QColorDialog::getColor(m_view->textColor(), this, tr("Colors"));
        if (c.isValid())
            m_view->setTextColor(c);
    });
    font->addSeparator();
    act(font, QStringLiteral("copyStyle"), tr("Copy Style"), seq("Ctrl+Alt+C"), [this] { m_copiedStyle = m_view->currentCharFormat(); });
    act(font, QStringLiteral("pasteStyle"), tr("Paste Style"), seq("Ctrl+Alt+V"), [this] {
        if (m_copiedStyle.isValid())
            m_view->textCursor().setCharFormat(m_copiedStyle);
    });

    QMenu *text = format->addMenu(tr("Text"));
    act(text, QStringLiteral("alignLeft"), tr("Align Left"), seq("Ctrl+{"), [this] { m_view->setAlignment(Qt::AlignLeft | Qt::AlignAbsolute); m_ruler->refresh(); });
    act(text, QStringLiteral("center"), tr("Center"), seq("Ctrl+|"), [this] { m_view->setAlignment(Qt::AlignHCenter); m_ruler->refresh(); });
    act(text, QStringLiteral("justify"), tr("Justify"), QKeySequence(), [this] { m_view->setAlignment(Qt::AlignJustify); m_ruler->refresh(); });
    act(text, QStringLiteral("alignRight"), tr("Align Right"), seq("Ctrl+}"), [this] { m_view->setAlignment(Qt::AlignRight | Qt::AlignAbsolute); m_ruler->refresh(); });
    text->addSeparator();
    QMenu *dir = text->addMenu(tr("Writing Direction"));
    act(dir, QStringLiteral("ltr"), tr("Left to Right"), QKeySequence(), [this] {
        QTextBlockFormat f;
        f.setLayoutDirection(Qt::LeftToRight);
        m_view->textCursor().mergeBlockFormat(f);
    });
    act(dir, QStringLiteral("rtl"), tr("Right to Left"), QKeySequence(), [this] {
        QTextBlockFormat f;
        f.setLayoutDirection(Qt::RightToLeft);
        m_view->textCursor().mergeBlockFormat(f);
    });
    text->addSeparator();
    act(text, QStringLiteral("ruler"), tr("Show Ruler"), seq("Ctrl+R"), [this] { toggleRuler(); });
    act(text, QStringLiteral("copyRuler"), tr("Copy Ruler"), seq("Ctrl+Meta+C"), [this] { m_copiedRuler = m_ruler->currentRuler(); });
    act(text, QStringLiteral("pasteRuler"), tr("Paste Ruler"), seq("Ctrl+Meta+V"), [this] {
        if (m_copiedRuler.isValid())
            m_ruler->applyRuler(m_copiedRuler);
    });
    text->addSeparator();
    act(text, QStringLiteral("spacing"), tr("Spacing…"), QKeySequence(), [this] { showSpacingPanel(); });
    QMenu *lists = text->addMenu(tr("Lists"));
    act(lists, QStringLiteral("listNone"), tr("None"), QKeySequence(), [this] { setList(0); });
    act(lists, QStringLiteral("listBullet"), tr("Bulleted"), QKeySequence(), [this] { setList(QTextListFormat::ListDisc); });
    act(lists, QStringLiteral("listNumber"), tr("Numbered"), QKeySequence(), [this] { setList(QTextListFormat::ListDecimal); });
    act(text, QStringLiteral("table"), tr("Table…"), QKeySequence(), [this] {
        QTextTableFormat tf;
        tf.setCellPadding(4);
        tf.setBorder(1);
        tf.setBorderBrush(QColor(170, 170, 170));
        tf.setCellSpacing(0);
        m_view->textCursor().insertTable(2, 2, tf);
    });
    act(text, QStringLiteral("link"), tr("Link…"), seq("Ctrl+K"), [this] {
        QTextCursor c = m_view->textCursor();
        if (!c.hasSelection())
            return;
        auto *sheet = new Sheet(this);
        auto *label = new QLabel(tr("Link Destination:"));
        auto *field = new QLineEdit(QStringLiteral("http://"));
        field->setMinimumWidth(300);
        auto *row = new QHBoxLayout;
        auto *cancel = new QPushButton(tr("Cancel"));
        auto *ok = new QPushButton(tr("OK"));
        ok->setDefault(true);
        row->addStretch();
        row->addWidget(cancel);
        row->addWidget(ok);
        sheet->contentLayout()->addWidget(label);
        sheet->contentLayout()->addWidget(field);
        sheet->contentLayout()->addLayout(row);
        connect(ok, &QPushButton::clicked, sheet, [sheet] { sheet->done(1); });
        connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
        if (sheet->exec() == 1 && !field->text().isEmpty()) {
            QTextCharFormat f;
            f.setAnchor(true);
            f.setAnchorHref(field->text());
            f.setForeground(QColor(0, 0, 238));
            f.setFontUnderline(true);
            c.mergeCharFormat(f);
        }
        sheet->deleteLater();
    });
    format->addSeparator();
    act(format, QStringLiteral("plain"), tr("Make Plain Text"), seq("Ctrl+Shift+T"), [this] {
        if (m_view->isRich()) {
            const int r = alert(this, tr("Convert this document to plain text?"),
                                tr("Making a rich text document plain will lose all text styles (such as fonts and colors) and attachments."),
                                {tr("OK"), tr("Cancel")}, 1);
            if (r != 0)
                return;
            setRichText(false, true);
            if (!m_path.isEmpty() && Formats::kindForPath(m_path) != Formats::Kind::Plain)
                m_path.clear(), updateTitle();
        } else {
            setRichText(true, true);
        }
        m_view->document()->setModified(true);
    });
    QAction *prevent = act(format, QStringLiteral("prevent"), tr("Prevent Editing"), QKeySequence(), [this] {
        m_view->setEditable(m_view->isReadOnly());
        updateMenus();
    });
    Q_UNUSED(prevent);
    QAction *numbers = act(format, QStringLiteral("lineNumbers"), tr("Show Line Numbers"), seq("Ctrl+Alt+N"), [this] {
        m_view->setLineNumbers(!m_view->lineNumbers());
        QSettings().setValue(QStringLiteral("ShowLineNumbers"), m_view->lineNumbers());
        updateMenus();
    });
    numbers->setCheckable(true);
    act(format, QStringLiteral("wrap"), tr("Wrap to Page"), seq("Ctrl+Shift+W"), [this] {
        m_view->setWrapToPage(!m_view->wrapToPage());
        if (m_view->wrapToPage()) {
            const int need = int(612 * Ruler::pxPerPt()) + 24 + m_view->verticalScrollBar()->sizeHint().width() + (width() - m_view->width());
            const int avail = screen() ? screen()->availableGeometry().width() : need;
            if (width() < need)
                resize(qMin(need, avail), height());
        }
        m_ruler->update();
        updateMenus();
    });
    QAction *darkBg = act(format, QStringLiteral("darkBg"), tr("Use Dark Background for Windows"), QKeySequence(), [] {
        Prefs::get().darkBackground = !Prefs::get().darkBackground;
        Prefs::get().save();
        for (DocWindow *w : DocWindow::all())
            w->view()->applyAppearance();
    });
    darkBg->setCheckable(true);
    QAction *hyph = act(format, QStringLiteral("hyphen"), tr("Allow Hyphenation"), QKeySequence(), [] {});
    hyph->setCheckable(true);

    addWindowMenu(bar, this);
    addHelpMenu(bar, Aqua::Theme::appDisplayName(QStringLiteral("mavernix-textedit"), QStringLiteral("Text Editor")),
                tr("<h2>TextEdit Help</h2>"
                   "<p>TextEdit writes and opens rich text (RTF and RTFD), Word (.docx), OpenDocument (.odt), web pages (.html), "
                   "Markdown and plain text. Old Word (.doc) files open when LibreOffice is installed.</p>"
                   "<p><b>Ruler</b>: Format &gt; Text &gt; Show Ruler. Drag the triangles to set the left and right indents and the "
                   "bar above the left triangle to set the first line's indent. Click the ruler to add a tab stop; drag it off to remove it.</p>"
                   "<p><b>Plain text</b>: Format &gt; Make Plain Text. Plain text has no fonts or styles.</p>"
                   "<p><b>Wrap to Page</b> shows the text as it will print, on a page.</p>"
                   "<p><b>Converting from the command line</b>: <tt>mavernix-textedit --convert in.docx out.rtf</tt></p>"));
    connect(edit, &QMenu::aboutToShow, this, &DocWindow::updateMenus);
    connect(format, &QMenu::aboutToShow, this, &DocWindow::updateMenus);
    connect(file, &QMenu::aboutToShow, this, &DocWindow::updateMenus);
    updateMenus();
}

void DocWindow::updateMenus()
{
    if (m_act.isEmpty())
        return;
    const bool rich = m_view->isRich();
    const bool sel = m_view->textCursor().hasSelection();
    const bool editable = !m_view->isReadOnly();
    m_act.value(QStringLiteral("undo"))->setEnabled(m_view->document()->isUndoAvailable());
    m_act.value(QStringLiteral("redo"))->setEnabled(m_view->document()->isRedoAvailable());
    m_act.value(QStringLiteral("cut"))->setEnabled(sel && editable);
    m_act.value(QStringLiteral("copy"))->setEnabled(sel);
    m_act.value(QStringLiteral("delete"))->setEnabled(sel && editable);
    m_act.value(QStringLiteral("revert"))->setEnabled(!m_path.isEmpty() && m_view->document()->isModified());
    m_act.value(QStringLiteral("plain"))->setText(rich ? tr("Make Plain Text") : tr("Make Rich Text"));
    m_act.value(QStringLiteral("prevent"))->setText(editable ? tr("Prevent Editing") : tr("Allow Editing"));
    m_act.value(QStringLiteral("darkBg"))->setVisible(Aqua::Theme::instance().dark());
    m_act.value(QStringLiteral("darkBg"))->setChecked(Prefs::get().darkBackground);
    m_act.value(QStringLiteral("wrap"))->setText(m_view->wrapToPage() ? tr("Wrap to Window") : tr("Wrap to Page"));
    m_act.value(QStringLiteral("lineNumbers"))->setChecked(m_view->lineNumbers());
    m_act.value(QStringLiteral("ruler"))->setText(m_ruler->isVisible() ? tr("Hide Ruler") : tr("Show Ruler"));
    m_act.value(QStringLiteral("smartQuotes"))->setChecked(Prefs::get().smartQuotes);
    m_act.value(QStringLiteral("smartDashes"))->setChecked(Prefs::get().smartDashes);
    for (const char *id : {"showFonts", "bold", "italic", "underline", "outline", "bigger", "smaller", "colors", "copyStyle",
                           "pasteStyle", "alignLeft", "center", "justify", "alignRight", "ruler", "copyRuler", "pasteRuler", "spacing",
                           "listNone", "listBullet", "listNumber", "table", "link", "super", "sub", "baseDefault", "allCaps", "smallCaps"})
        if (QAction *a = m_act.value(QString::fromLatin1(id)))
            a->setEnabled(rich);
}
