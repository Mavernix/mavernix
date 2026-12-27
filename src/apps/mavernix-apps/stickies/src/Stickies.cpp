#include "Stickies.h"
#include "AquaFileDialog.h"

#include "AquaApp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QClipboard>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocumentWriter>
#include <QTextEdit>
#include <QTextList>
#include <QUuid>
#include <QVBoxLayout>
#include <QWindow>

using namespace Aqua;

static bool flatNote() { return Theme::mountainLion() || Theme::mavericks(); }
static int barHeight() { return flatNote() ? 13 : 14; }

struct NoteColor {
    const char *name;
    QRgb body;
    QRgb bar;
};
static const NoteColor kColors[] = {
    {QT_TRANSLATE_NOOP("Sticky", "Yellow"), qRgb(254, 244, 156), qRgb(246, 228, 104)},
    {QT_TRANSLATE_NOOP("Sticky", "Blue"), qRgb(173, 217, 250), qRgb(140, 194, 240)},
    {QT_TRANSLATE_NOOP("Sticky", "Green"), qRgb(178, 255, 161), qRgb(146, 236, 126)},
    {QT_TRANSLATE_NOOP("Sticky", "Pink"), qRgb(255, 199, 199), qRgb(250, 168, 170)},
    {QT_TRANSLATE_NOOP("Sticky", "Purple"), qRgb(214, 202, 255), qRgb(190, 176, 248)},
    {QT_TRANSLATE_NOOP("Sticky", "Gray"), qRgb(238, 238, 238), qRgb(214, 214, 214)},
};

int Sticky::colorCount()
{
    return int(sizeof(kColors) / sizeof(kColors[0]));
}

QString Sticky::colorName(int i)
{
    return tr(kColors[qBound(0, i, colorCount() - 1)].name);
}

static QColor mlBody(int i)
{
    if (i == 0)
        return QColor(254, 243, 161);
    if (i == 1)
        return QColor(175, 244, 254);
    return QColor(kColors[i].body);
}

QColor Sticky::bodyColor(int i)
{
    i = qBound(0, i, colorCount() - 1);
    return flatNote() ? mlBody(i) : QColor(kColors[i].body);
}

QColor Sticky::barColor(int i)
{
    i = qBound(0, i, colorCount() - 1);
    if (flatNote()) {
        if (i == 0)
            return QColor(253, 232, 79);
        const QColor b = mlBody(i).toHsv();
        return QColor::fromHsvF(b.hsvHueF(), qMin(1.0, b.hsvSaturationF() * 1.85), b.valueF());
    }
    return QColor(kColors[i].bar);
}

QIcon Sticky::colorIcon(int i, int size)
{
    QPixmap pm(size * 2, size * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    const qreal u = size / 16.0;
    const QRectF r(1.5 * u, 2 * u, 13 * u, 12 * u);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 40));
    p.drawRect(r.translated(0, 0.8 * u));
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, bodyColor(i).lighter(104));
    g.setColorAt(1, bodyColor(i));
    p.setBrush(g);
    p.setPen(QPen(barColor(i).darker(150), 0.6 * u));
    p.drawRect(r);
    p.setPen(Qt::NoPen);
    p.setBrush(barColor(i));
    p.drawRect(QRectF(r.left(), r.top(), r.width(), 2.4 * u));
    if (size >= 32) {
        p.setPen(QPen(barColor(i).darker(130), 0.5 * u));
        for (qreal y = r.top() + 5 * u; y < r.bottom() - u; y += 2 * u)
            p.drawLine(QPointF(r.left() + 1.5 * u, y), QPointF(r.right() - 1.5 * u, y));
    }
    p.end();
    pm.setDevicePixelRatio(2);
    return QIcon(pm);
}

static QFont noteFont()
{
    const QStringList families = QFontDatabase::families();
    QString family = Theme::family();
    const bool lucida = flatNote() && !Theme::mojave();
    if (!lucida)
        for (const char *f : {"Helvetica", "Helvetica Neue", "Nimbus Sans", "Liberation Sans", "Arial"})
            if (families.contains(QLatin1String(f))) {
                family = QLatin1String(f);
                break;
            }
    QFont font(family);
    font.setPixelSize(QSettings().value(QStringLiteral("FontSize"), Theme::mojave() ? 12 : 13).toInt());
    return font;
}

class StickyBody : public QWidget {
public:
    explicit StickyBody(Sticky *note)
        : m_note(note)
    {
        setMouseTracking(true);
        auto *v = new QVBoxLayout(this);
        if (flatNote())
            v->setContentsMargins(7, barHeight() + 2, 2, 2);
        else
            v->setContentsMargins(2, barHeight() + 1, 2, 2);
        v->setSpacing(0);
    }

    QRect closeBox() const { return Theme::mojave() ? QRect(11, 2, 9, 9) : QRect(4, 3, 9, 9); }
    QRect collapseBox() const { return Theme::mojave() ? QRect(width() - 31, 2, 9, 9) : QRect(width() - 13, 3, 9, 9); }
    QRect zoomBox() const { return Theme::mojave() ? QRect(width() - 20, 2, 9, 9) : QRect(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QColor body = Sticky::bodyColor(m_note->color());
        const QColor bar = Sticky::barColor(m_note->color());
        if (flatNote()) {
            paintMountainLion(p, body, bar);
            return;
        }
        QLinearGradient g(0, barHeight(), 0, height());
        g.setColorAt(0, body.lighter(104));
        g.setColorAt(1, body);
        p.fillRect(rect(), g);
        QLinearGradient bg(0, 0, 0, barHeight());
        bg.setColorAt(0, bar.lighter(108));
        bg.setColorAt(1, bar);
        p.fillRect(QRect(0, 0, width(), barHeight()), bg);
        p.setPen(bar.darker(118));
        p.drawLine(0, barHeight() - 1, width(), barHeight() - 1);
        p.setPen(QColor(0, 0, 0, 60));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        const bool active = m_note->isActiveWindow();
        if (active) {
            p.setRenderHint(QPainter::Antialiasing);
            const QColor edge = bar.darker(165);
            auto box = [&](const QRect &r, bool hover) {
                const QRectF f = QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5);
                QLinearGradient bx(f.topLeft(), f.bottomLeft());
                bx.setColorAt(0, hover ? bar.lighter(125) : bar.lighter(112));
                bx.setColorAt(1, hover ? bar.lighter(108) : bar);
                p.setPen(QPen(edge, 1));
                p.setBrush(bx);
                p.drawRect(f);
            };
            box(closeBox(), m_hover == 1);
            box(collapseBox(), m_hover == 2);
            if (m_hover == 1) {
                p.setPen(QPen(edge, 1.1));
                const QRectF c = QRectF(closeBox()).adjusted(2.5, 2.5, -2.5, -2.5);
                p.drawLine(c.topLeft(), c.bottomRight());
                p.drawLine(c.topRight(), c.bottomLeft());
            }
            const QRectF in = QRectF(collapseBox()).adjusted(2.5, 2.5, -2.5, -5.5);
            p.setPen(QPen(edge, 0.9));
            p.setBrush(Qt::NoBrush);
            p.drawRect(in);
        }
        if (m_note->collapsed()) {
            QFont f = noteFont();
            f.setPixelSize(10);
            p.setFont(f);
            p.setPen(QColor(0, 0, 0, 200));
            const QRect tr = QRect(18, 0, width() - 36, barHeight() - 1);
            p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(m_note->firstLine(), Qt::ElideRight, tr.width()));
        }
    }

    void paintMountainLion(QPainter &p, const QColor &body, const QColor &bar)
    {
        if (Theme::mojave()) {
            paintMojave(p, body, bar);
            return;
        }
        p.fillRect(rect(), body);
        const bool active = m_note->isActiveWindow();
        const QColor glyph = bar.darker(116), edge = bar.darker(135);
        const qreal w = width(), bh = barHeight();
        if (active || m_note->collapsed()) {
            p.fillRect(QRectF(0, 0, w, bh), bar);
            p.fillRect(QRectF(0, bh - 1, w, 1), edge);
        }
        p.setPen(Qt::NoPen);
        if (active) {
            p.fillRect(QRectF(0, 0, w, 1), edge);
            p.fillRect(QRectF(0, 0, 1, height()), edge);
            p.fillRect(QRectF(w - 1, 0, 1, height()), edge);
            p.fillRect(QRectF(0, height() - 1, w, 1), edge);
            const QColor cc = m_hover == 1 ? edge : glyph;
            p.fillRect(QRectF(5.5, 4.5, 3.5, 1), cc);
            p.fillRect(QRectF(5.5, 4.5, 1, 3.5), cc);
            p.fillRect(QRectF(10.5, 4, 1, 6.5), cc);
            p.fillRect(QRectF(5, 9.5, 6.5, 1), cc);
            const QColor zc = m_hover == 2 ? edge : glyph;
            p.fillRect(QRectF(w - 5, 4, 1, 6.5), zc);
            p.fillRect(QRectF(w - 10.5, 9.5, 6.5, 1), zc);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(zc, 1.1));
            p.drawLine(QPointF(w - 9.6, 8.8), QPointF(w - 5.6, 4.9));
            p.setRenderHint(QPainter::Antialiasing, false);
        } else {
            p.setPen(QColor(255, 255, 255, 200));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(0.25, 0.25, w - 0.5, height() - 0.5));
        }
        if (m_note->collapsed()) {
            QFont f = noteFont();
            f.setPixelSize(10);
            p.setFont(f);
            p.setPen(QColor(0, 0, 0, 200));
            const QRect tr = QRect(18, 0, width() - 36, barHeight() - 1);
            p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(m_note->firstLine(), Qt::ElideRight, tr.width()));
        }
    }

    void paintMojave(QPainter &p, const QColor &body, const QColor &bar)
    {
        p.fillRect(rect(), body);
        const bool active = m_note->isActiveWindow();
        const qreal w = width(), bh = barHeight();
        if (active || m_note->collapsed())
            p.fillRect(QRectF(0, 0, w, bh), bar);
        if (active) {
            const QColor glyph = bar.darker(116), hot = bar.darker(140);
            auto box = [&](qreal x, bool hover) {
                const QColor c = hover ? hot : glyph;
                p.fillRect(QRectF(x, 3, 7, 6.5), c);
                p.fillRect(QRectF(x + 1, 4, 5, 4.5), body);
            };
            box(12, m_hover == 1);
            {
                const QColor c = m_hover == 2 ? hot : glyph;
                p.setRenderHint(QPainter::Antialiasing);
                QPolygonF t{QPointF(w - 30, 9.5), QPointF(w - 23, 3), QPointF(w - 23, 9.5)};
                p.setPen(Qt::NoPen);
                p.setBrush(c);
                p.drawPolygon(t);
                p.setBrush(body);
                p.drawPolygon(QPolygonF{QPointF(w - 27.4, 8.5), QPointF(w - 24, 5.3), QPointF(w - 24, 8.5)});
                p.setRenderHint(QPainter::Antialiasing, false);
            }
            box(w - 19, m_hover == 3);
            p.fillRect(QRectF(w - 18, 5, 5, 1), m_hover == 3 ? hot : glyph);
        }
        if (m_note->collapsed()) {
            QFont f = noteFont();
            f.setPixelSize(10);
            p.setFont(f);
            p.setPen(QColor(0, 0, 0, 200));
            const QRect tr = QRect(22, 0, width() - 56, barHeight() - 1);
            p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(m_note->firstLine(), Qt::ElideRight, tr.width()));
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        const QPoint pos = e->position().toPoint();
        if (e->button() != Qt::LeftButton || pos.y() >= barHeight()) {
            QWidget::mousePressEvent(e);
            return;
        }
        if (m_note->isActiveWindow() && closeBox().adjusted(-2, -2, 2, 2).contains(pos)) {
            m_pressed = 1;
            return;
        }
        if (m_note->isActiveWindow() && collapseBox().adjusted(-2, -2, 2, 2).contains(pos)) {
            m_pressed = 2;
            return;
        }
        if (m_note->isActiveWindow() && zoomBox().adjusted(-2, -2, 2, 2).contains(pos)) {
            m_pressed = 3;
            return;
        }
        m_note->activateWindow();
        if (QWindow *w = m_note->windowHandle())
            w->startSystemMove();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        const QPoint pos = e->position().toPoint();
        const int pressed = m_pressed;
        m_pressed = 0;
        if (pressed == 1 && closeBox().adjusted(-2, -2, 2, 2).contains(pos))
            m_note->closeNote();
        else if (pressed == 2 && collapseBox().adjusted(-2, -2, 2, 2).contains(pos))
            m_note->setCollapsed(!m_note->collapsed());
        else if (pressed == 3 && zoomBox().adjusted(-2, -2, 2, 2).contains(pos))
            m_note->zoom();
    }

    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->position().y() < barHeight() && !closeBox().contains(e->position().toPoint()))
            m_note->setCollapsed(!m_note->collapsed());
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        const QPoint pos = e->position().toPoint();
        const int hover = closeBox().adjusted(-2, -2, 2, 2).contains(pos) ? 1 : collapseBox().adjusted(-2, -2, 2, 2).contains(pos) ? 2
                        : zoomBox().adjusted(-2, -2, 2, 2).contains(pos)                     ? 3
                                                                                              : 0;
        if (hover != m_hover) {
            m_hover = hover;
            update(QRect(0, 0, width(), barHeight()));
        }
        QWidget::mouseMoveEvent(e);
    }

    void leaveEvent(QEvent *) override
    {
        if (m_hover) {
            m_hover = 0;
            update(QRect(0, 0, width(), barHeight()));
        }
    }

private:
    Sticky *m_note;
    int m_hover = 0;
    int m_pressed = 0;
};

Sticky::Sticky(const QString &id)
    : m_id(id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : id)
{
    setAttribute(Qt::WA_DeleteOnClose);
    titleBar()->hide();
    m_body = new StickyBody(this);
    m_edit = new QTextEdit;
    m_edit->setFrameShape(QFrame::NoFrame);
    m_edit->setAcceptRichText(true);
    m_edit->viewport()->setAutoFillBackground(false);
    m_edit->setAutoFillBackground(false);
    m_edit->setStyleSheet(QStringLiteral("QTextEdit { background: transparent; }"));
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Text, Qt::black);
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Highlight, QColor(181, 213, 255));
    pal.setColor(QPalette::HighlightedText, Qt::black);
    m_edit->setPalette(pal);
    m_edit->document()->setDefaultFont(noteFont());
    m_edit->document()->setDocumentMargin(4);
    m_edit->setContextMenuPolicy(Qt::CustomContextMenu);
    m_body->layout()->addWidget(m_edit);
    m_body->setMinimumSize(80, barHeight());
    setCentralWidget(m_body);
    m_color = Stickies::instance().defaultColor();
    setTitle(tr("Stickies"));

    connect(m_edit, &QTextEdit::textChanged, this, [this] {
        setTitle(firstLine().isEmpty() ? tr("Stickies") : firstLine());
        Stickies::instance().scheduleSave();
    });
    connect(m_edit, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QMenu *m = contextMenu();
        m->exec(m_edit->viewport()->mapToGlobal(pos));
        m->deleteLater();
    });
    buildMenus();
    publishMenus();
    menuBar()->hide();
    resize(260, 240);
}

void Sticky::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = tr("Stickies");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix Stickies\nDrawn after Stickies for Mac OS X 10.6");
    info.icon = QApplication::windowIcon();
    addAppMenu(bar, this, info);
    auto act = [this](QMenu *m, const QString &text, const QKeySequence &key, const std::function<void()> &fn) {
        QAction *a = m->addAction(text);
        if (!key.isEmpty())
            a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        return a;
    };
    auto seq = [](const char *s) { return QKeySequence(QString::fromLatin1(s)); };

    QMenu *file = bar->addMenu(tr("File"));
    act(file, tr("New Note"), QKeySequence::New, [] {
        Sticky *s = Stickies::instance().newNote();
        s->m_edit->setFocus();
    });
    act(file, tr("Close"), QKeySequence::Close, [this] { closeNote(); });
    act(file, tr("Save All"), QKeySequence::Save, [] { Stickies::instance().save(); });
    file->addSeparator();
    act(file, tr("Import Text…"), seq("Ctrl+Shift+I"), [this] {
        const QStringList files = Aqua::getOpenFileNames(this, tr("Import Text"), QDir::homePath(),
                                                                tr("Text (*.txt *.text *.md *.html *.htm *.rtf);;All Files (*)"));
        for (const QString &f : files)
            Stickies::instance().importFile(f);
    });
    act(file, tr("Export Text…"), seq("Ctrl+Shift+E"), [this] {
        QString name = firstLine().left(40).trimmed();
        name.replace(QLatin1Char('/'), QLatin1Char('-'));
        if (name.isEmpty())
            name = tr("Sticky");
        const QString path = Aqua::getSaveFileName(this, tr("Export Text"), QDir::homePath() + QLatin1Char('/') + name + QStringLiteral(".txt"),
                                                          tr("Plain Text (*.txt);;Web Page (*.html);;OpenDocument Text (*.odt)"));
        if (path.isEmpty())
            return;
        if (path.endsWith(QLatin1String(".odt"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)) {
            QTextDocumentWriter w(path);
            w.write(m_edit->document());
        } else {
            QFile f(path);
            if (f.open(QIODevice::WriteOnly))
                f.write(m_edit->toPlainText().toUtf8());
        }
    });
    file->addSeparator();
    act(file, tr("Print…"), QKeySequence::Print, [this] {
        QPrinter printer(QPrinter::HighResolution);
        QPrintDialog dlg(&printer, this);
        if (dlg.exec() == QDialog::Accepted)
            m_edit->document()->print(&printer);
    });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, tr("Undo"), QKeySequence::Undo, [this] { m_edit->undo(); });
    act(edit, tr("Redo"), QKeySequence::Redo, [this] { m_edit->redo(); });
    edit->addSeparator();
    act(edit, tr("Cut"), QKeySequence::Cut, [this] { m_edit->cut(); });
    act(edit, tr("Copy"), QKeySequence::Copy, [this] { m_edit->copy(); });
    act(edit, tr("Paste"), QKeySequence::Paste, [this] { m_edit->paste(); });
    act(edit, tr("Paste as Plain Text"), seq("Ctrl+Alt+Shift+V"), [this] { m_edit->insertPlainText(QApplication::clipboard()->text()); });
    act(edit, tr("Select All"), QKeySequence::SelectAll, [this] { m_edit->selectAll(); });
    edit->addSeparator();
    act(edit, tr("Find…"), QKeySequence::Find, [this] {
        bool ok = false;
        const QString q = QInputDialog::getText(this, tr("Find"), tr("Find:"), QLineEdit::Normal, m_edit->textCursor().selectedText(), &ok);
        if (ok && !q.isEmpty() && !m_edit->find(q)) {
            m_edit->moveCursor(QTextCursor::Start);
            m_edit->find(q);
        }
    });

    QMenu *font = bar->addMenu(tr("Font"));
    act(font, tr("Show Fonts"), seq("Ctrl+T"), [this] {
        bool ok = false;
        const QFont f = QFontDialog::getFont(&ok, m_edit->currentFont(), this, tr("Fonts"));
        if (ok)
            m_edit->setCurrentFont(f);
    });
    act(font, tr("Bold"), QKeySequence::Bold, [this] { m_edit->setFontWeight(m_edit->fontWeight() > QFont::Normal ? QFont::Normal : QFont::Bold); });
    act(font, tr("Italic"), QKeySequence::Italic, [this] { m_edit->setFontItalic(!m_edit->fontItalic()); });
    act(font, tr("Underline"), QKeySequence::Underline, [this] { m_edit->setFontUnderline(!m_edit->fontUnderline()); });
    font->addSeparator();
    auto grow = [this](int by) {
        QTextCursor c = m_edit->textCursor();
        const qreal size = qMax<qreal>(6, (m_edit->currentFont().pixelSize() > 0 ? m_edit->currentFont().pixelSize() : m_edit->currentFont().pointSizeF()) + by);
        QTextCharFormat f;
        QFont fo = m_edit->currentFont();
        fo.setPixelSize(int(size));
        f.setFont(fo, QTextCharFormat::FontPropertiesSpecifiedOnly);
        c.mergeCharFormat(f);
        m_edit->mergeCurrentCharFormat(f);
    };
    act(font, tr("Bigger"), seq("Ctrl++"), [grow] { grow(2); });
    act(font, tr("Smaller"), seq("Ctrl+-"), [grow] { grow(-2); });
    font->addSeparator();
    act(font, tr("Show Colors"), seq("Ctrl+Shift+C"), [this] {
        const QColor c = QColorDialog::getColor(m_edit->textColor(), this, tr("Colors"));
        if (c.isValid())
            m_edit->setTextColor(c);
    });

    QMenu *note = bar->addMenu(tr("Note"));
    m_floatAction = act(note, tr("Floating Window"), seq("Ctrl+Alt+F"), [this] { setFloating(!m_floating); });
    m_floatAction->setCheckable(true);
    m_translucentAction = act(note, tr("Translucent Window"), seq("Ctrl+Alt+T"), [this] { setTranslucent(!m_translucent); });
    m_translucentAction->setCheckable(true);
    note->addSeparator();
    act(note, tr("Use as Default"), QKeySequence(), [this] { Stickies::instance().useAsDefault(this); });
    act(note, tr("Collapse"), seq("Ctrl+M"), [this] { setCollapsed(!m_collapsed); });

    QMenu *color = bar->addMenu(tr("Color"));
    auto *group = new QActionGroup(this);
    for (int i = 0; i < colorCount(); ++i) {
        QAction *a = act(color, colorName(i), QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)), [this, i] { setColor(i); });
        a->setIcon(colorIcon(i));
        a->setCheckable(true);
        group->addAction(a);
        m_colorActions << a;
    }
    addWindowMenu(bar, this);
    addHelpMenu(bar, tr("Stickies"),
                tr("<h3>Stickies</h3><p>Stickies keeps short notes on your desktop. What you type is saved as you go.</p>"
                   "<ul><li>Choose File › New Note to make a note.</li>"
                   "<li>Drag a note by its bar; drag its bottom-right corner to resize it.</li>"
                   "<li>Double-click the bar, or click the box at its right, to roll a note up to one line.</li>"
                   "<li>Choose a colour from the Color menu; Note › Use as Default makes it the colour of new notes.</li>"
                   "<li>Note › Floating Window keeps a note above other windows.</li>"
                   "<li>Click the box at the left of the bar to close a note.</li></ul>"));
    updateMenus();
}

void Sticky::updateMenus()
{
    for (int i = 0; i < m_colorActions.size(); ++i)
        m_colorActions[i]->setChecked(i == m_color);
    if (m_floatAction)
        m_floatAction->setChecked(m_floating);
    if (m_translucentAction)
        m_translucentAction->setChecked(m_translucent);
}

QMenu *Sticky::contextMenu()
{
    auto *m = new QMenu(this);
    m->addAction(tr("Cut"), m_edit, &QTextEdit::cut)->setEnabled(m_edit->textCursor().hasSelection());
    m->addAction(tr("Copy"), m_edit, &QTextEdit::copy)->setEnabled(m_edit->textCursor().hasSelection());
    m->addAction(tr("Paste"), m_edit, &QTextEdit::paste)->setEnabled(m_edit->canPaste());
    m->addSeparator();
    QMenu *color = m->addMenu(tr("Color"));
    for (int i = 0; i < colorCount(); ++i) {
        QAction *a = color->addAction(colorIcon(i), colorName(i), this, [this, i] { setColor(i); });
        a->setCheckable(true);
        a->setChecked(i == m_color);
    }
    QAction *f = m->addAction(tr("Floating Window"), this, [this] { setFloating(!m_floating); });
    f->setCheckable(true);
    f->setChecked(m_floating);
    QAction *t = m->addAction(tr("Translucent Window"), this, [this] { setTranslucent(!m_translucent); });
    t->setCheckable(true);
    t->setChecked(m_translucent);
    m->addAction(m_collapsed ? tr("Expand") : tr("Collapse"), this, [this] { setCollapsed(!m_collapsed); });
    m->addSeparator();
    if (!menuBar()->isNativeMenuBar()) {
        for (QAction *top : menuBar()->actions())
            if (top->menu() && top->text() != tr("Color"))
                m->addMenu(top->menu());
        m->addSeparator();
    }
    m->addAction(tr("New Note"), this, [] { Stickies::instance().newNote()->editor()->setFocus(); });
    m->addAction(tr("Close Note"), this, &Sticky::closeNote);
    return m;
}

void Sticky::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu *m = contextMenu();
    m->exec(e->globalPos());
    m->deleteLater();
}

void Sticky::setColor(int c)
{
    m_color = qBound(0, c, colorCount() - 1);
    m_body->update();
    updateMenus();
    Stickies::instance().scheduleSave();
}

void Sticky::setFloating(bool on)
{
    m_floating = on;
    const bool visible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (visible)
        show();
    updateMenus();
    Stickies::instance().scheduleSave();
}

void Sticky::setTranslucent(bool on)
{
    m_translucent = on;
    setWindowOpacity(on ? 0.72 : 1.0);
    updateMenus();
    Stickies::instance().scheduleSave();
}

void Sticky::setCollapsed(bool on)
{
    if (on == m_collapsed)
        return;
    m_collapsed = on;
    const int chrome = height() - m_body->height();
    if (on) {
        m_expandedHeight = height();
        m_edit->hide();
        resize(width(), chrome + barHeight());
    } else {
        m_edit->show();
        resize(width(), qMax(m_expandedHeight, chrome + 80));
        m_edit->setFocus();
    }
    m_body->update();
    Stickies::instance().scheduleSave();
}

void Sticky::zoom()
{
    if (m_collapsed)
        setCollapsed(false);
    if (m_unzoomed.isValid()) {
        setNoteGeometry(m_unzoomed);
        m_unzoomed = QRect();
    } else {
        m_unzoomed = noteGeometry();
        QRect r = m_unzoomed;
        const int text = int(m_edit->document()->size().height()) + barHeight() + 12;
        r.setHeight(qMax(80, text));
        setNoteGeometry(r);
    }
    Stickies::instance().scheduleSave();
}

QString Sticky::firstLine() const
{
    const QString text = m_edit->toPlainText().trimmed();
    return text.section(QLatin1Char('\n'), 0, 0).trimmed();
}

void Sticky::closeNote()
{
    if (!m_edit->toPlainText().trimmed().isEmpty()) {
        const int r = alert(this, tr("Do you want to save the contents of this note before closing it?"),
                            tr("If you don’t, the note and its contents are deleted."), {tr("Save…"), tr("Cancel"), tr("Don’t Save")}, 1);
        if (r == 1)
            return;
        if (r == 0) {
            const QString path = Aqua::getSaveFileName(this, tr("Save"), QDir::homePath() + QLatin1Char('/') + firstLine().left(40) + QStringLiteral(".txt"),
                                                              tr("Plain Text (*.txt);;Web Page (*.html)"));
            if (path.isEmpty())
                return;
            if (path.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)) {
                QTextDocumentWriter w(path);
                w.write(m_edit->document());
            } else {
                QFile f(path);
                if (f.open(QIODevice::WriteOnly))
                    f.write(m_edit->toPlainText().toUtf8());
            }
        }
    }
    m_closing = true;
    Stickies::instance().remove(this);
    close();
}

void Sticky::closeEvent(QCloseEvent *e)
{
    if (!m_closing && !QApplication::closingDown()) {
        Stickies::instance().save();
    }
    Window::closeEvent(e);
}

void Sticky::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::ActivationChange)
        m_body->update();
    Window::changeEvent(e);
}

QRect Sticky::noteGeometry() const
{
    return geometry().marginsRemoved(layout()->contentsMargins());
}

void Sticky::setNoteGeometry(const QRect &r)
{
    setGeometry(r.marginsAdded(layout()->contentsMargins()));
}

Stickies &Stickies::instance()
{
    static Stickies s;
    return s;
}

Stickies::Stickies()
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(800);
    connect(&m_saveTimer, &QTimer::timeout, this, &Stickies::save);
}

static QString storePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/Stickies");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/Stickies.json");
}

QList<Sticky *> Stickies::notes() const
{
    QList<Sticky *> out;
    for (const QPointer<Sticky> &s : m_notes)
        if (s)
            out << s;
    return out;
}

int Stickies::defaultColor() const
{
    return QSettings().value(QStringLiteral("DefaultColor"), 0).toInt();
}

void Stickies::useAsDefault(Sticky *s)
{
    QSettings().setValue(QStringLiteral("DefaultColor"), s->color());
}

void Stickies::scheduleSave()
{
    if (!m_loading)
        m_saveTimer.start();
}

void Stickies::save()
{
    m_saveTimer.stop();
    QJsonArray arr;
    for (Sticky *s : notes()) {
        QJsonObject o;
        o[QStringLiteral("id")] = s->id();
        o[QStringLiteral("html")] = s->editor()->toHtml();
        o[QStringLiteral("color")] = s->color();
        const QRect g = s->noteGeometry();
        o[QStringLiteral("geometry")] = QJsonArray{g.x(), g.y(), g.width(), g.height()};
        o[QStringLiteral("floating")] = s->floating();
        o[QStringLiteral("translucent")] = s->translucent();
        o[QStringLiteral("collapsed")] = s->collapsed();
        arr << o;
    }
    QSaveFile f(storePath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(arr).toJson());
        f.commit();
    }
}

void Stickies::remove(Sticky *s)
{
    m_notes.removeAll(QPointer<Sticky>(s));
    save();
    if (notes().isEmpty())
        QTimer::singleShot(0, qApp, [] {
            if (Stickies::instance().notes().isEmpty())
                Stickies::instance().newNote()->editor()->setFocus();
        });
}

Sticky *Stickies::newNote(const QString &html, const QString &plain)
{
    auto *s = new Sticky;
    if (!html.isEmpty())
        s->editor()->setHtml(html);
    else if (!plain.isEmpty())
        s->editor()->setPlainText(plain);
    const QList<Sticky *> all = notes();
    if (!all.isEmpty())
        s->move(all.last()->pos() + QPoint(22, 22));
    m_notes << s;
    s->show();
    s->raise();
    s->activateWindow();
    scheduleSave();
    return s;
}

void Stickies::importFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray data = f.readAll();
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("html") || suffix == QLatin1String("htm"))
        newNote(QString::fromUtf8(data));
    else
        newNote(QString(), QString::fromUtf8(data));
}

void Stickies::bringAllForward()
{
    for (Sticky *s : notes()) {
        s->show();
        s->raise();
    }
    if (!notes().isEmpty())
        notes().last()->activateWindow();
}

void Stickies::load()
{
    m_loading = true;
    QFile f(storePath());
    const bool first = !f.exists();
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            auto *s = new Sticky(o[QStringLiteral("id")].toString());
            s->editor()->setHtml(o[QStringLiteral("html")].toString());
            s->setColor(o[QStringLiteral("color")].toInt());
            s->setFloating(o[QStringLiteral("floating")].toBool());
            s->setTranslucent(o[QStringLiteral("translucent")].toBool());
            m_notes << s;
            s->show();
            const QJsonArray g = o[QStringLiteral("geometry")].toArray();
            if (g.size() == 4)
                s->setNoteGeometry(QRect(g[0].toInt(), g[1].toInt(), g[2].toInt(), g[3].toInt()));
            if (o[QStringLiteral("collapsed")].toBool())
                s->setCollapsed(true);
        }
    }
    if (first) {
        struct Welcome {
            int color;
            QPoint pos;
            QSize size;
            const char *text;
        };
        const Welcome welcome[] = {
            {0, QPoint(60, 60), QSize(300, 220),
             QT_TRANSLATE_NOOP("Stickies", "Welcome to Stickies\n\nStickies are notes you keep on your desktop, like the paper ones on your desk. "
                                           "What you type is saved as you go.\n\nTo make a note, choose File › New Note (Ctrl+N).")},
            {1, QPoint(390, 90), QSize(260, 190),
             QT_TRANSLATE_NOOP("Stickies", "Colours and type\n\nPick a colour for a note from the Color menu (Ctrl+1 to Ctrl+6). "
                                           "Change the type from the Font menu; paste pictures and styled text straight in.")},
            {2, QPoint(150, 320), QSize(280, 170),
             QT_TRANSLATE_NOOP("Stickies", "Roll it up\n\nDouble-click a note’s bar to roll it up to its first line, and again to open it. "
                                           "Note › Floating Window keeps a note above other windows.")},
        };
        for (const Welcome &w : welcome) {
            auto *s = new Sticky;
            QTextDocument *doc = s->editor()->document();
            s->editor()->setPlainText(tr(w.text));
            QTextCursor c(doc->firstBlock());
            c.select(QTextCursor::BlockUnderCursor);
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            c.mergeCharFormat(bold);
            s->setColor(w.color);
            m_notes << s;
            s->show();
            s->setNoteGeometry(QRect(w.pos, w.size));
        }
    }
    m_loading = false;
    if (first)
        save();
    if (notes().isEmpty())
        newNote();
}
