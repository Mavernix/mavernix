#include "Notes.h"
#include "AquaFileDialog.h"
#include "Account.h"
#include "Compose.h"
#include "Panels.h"
#include "Paper.h"
#include "Store.h"

#include "AquaApp.h"
#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <algorithm>

#include <QAction>
#include <QProcess>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QPainterPath>

using namespace Aqua;

static const int IdRole = Qt::UserRole;
static const int SortRole = Qt::UserRole + 1;
static const int LineRole = Qt::UserRole + 2;

static QIcon drawn(int size, const std::function<void(QPainter &)> &draw)
{
    QPixmap pm(size * 2, size * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    draw(p);
    p.end();
    pm.setDevicePixelRatio(2);
    return QIcon(pm);
}

static void notePad(QPainter &p, const QRectF &r, bool pencil)
{
    const qreal u = r.width() / 32;
    QRectF sheet = r.adjusted(3 * u, 4 * u, -5 * u, -2 * u);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 50));
    p.drawRoundedRect(sheet.translated(0, u), 1.5 * u, 1.5 * u);
    QLinearGradient g(sheet.topLeft(), sheet.bottomLeft());
    g.setColorAt(0, QColor(255, 248, 170));
    g.setColorAt(1, QColor(250, 232, 110));
    p.setPen(QPen(QColor(190, 160, 50), 0.8 * u));
    p.setBrush(g);
    p.drawRoundedRect(sheet, 1.5 * u, 1.5 * u);
    p.setPen(QPen(QColor(215, 190, 100), 0.7 * u));
    for (qreal y = sheet.top() + 8 * u; y < sheet.bottom() - 2 * u; y += 3.4 * u)
        p.drawLine(QPointF(sheet.left() + 2 * u, y), QPointF(sheet.right() - 2 * u, y));
    QLinearGradient band(sheet.topLeft(), QPointF(sheet.left(), sheet.top() + 4 * u));
    band.setColorAt(0, QColor(150, 105, 50));
    band.setColorAt(1, QColor(105, 70, 30));
    p.setPen(Qt::NoPen);
    p.setBrush(band);
    p.drawRoundedRect(QRectF(sheet.left(), sheet.top(), sheet.width(), 4.5 * u), 1.5 * u, 1.5 * u);
    if (!pencil)
        return;
    p.save();
    p.translate(r.left() + 22 * u, r.top() + 18 * u);
    p.rotate(45);
    const qreal w = 4 * u;
    QLinearGradient pg(0, -w / 2, 0, w / 2);
    pg.setColorAt(0, QColor(255, 210, 60));
    pg.setColorAt(1, QColor(220, 150, 20));
    p.setPen(QPen(QColor(150, 100, 10), 0.6 * u));
    p.setBrush(pg);
    p.drawRect(QRectF(-12 * u, -w / 2, 16 * u, w));
    p.setBrush(QColor(240, 160, 170));
    p.drawRect(QRectF(-14.5 * u, -w / 2, 2.5 * u, w));
    QPainterPath tip;
    tip.moveTo(4 * u, -w / 2);
    tip.lineTo(9 * u, 0);
    tip.lineTo(4 * u, w / 2);
    tip.closeSubpath();
    p.setBrush(QColor(235, 205, 160));
    p.drawPath(tip);
    p.setBrush(QColor(50, 50, 50));
    p.setPen(Qt::NoPen);
    QPainterPath lead;
    lead.moveTo(7.3 * u, -0.7 * u);
    lead.lineTo(9 * u, 0);
    lead.lineTo(7.3 * u, 0.7 * u);
    lead.closeSubpath();
    p.drawPath(lead);
    p.restore();
}

static void checkGlyph(QPainter &p, const QRectF &r, const QColor &c, qreal width)
{
    QPainterPath ck;
    ck.moveTo(r.left() + r.width() * 0.15, r.top() + r.height() * 0.55);
    ck.lineTo(r.left() + r.width() * 0.42, r.top() + r.height() * 0.85);
    ck.lineTo(r.left() + r.width() * 0.9, r.top() + r.height() * 0.1);
    p.setPen(QPen(c, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(ck);
}

ToolItem *NotesUi::toolButton(const QIcon &icon, const QString &label, QObject *context, const std::function<void()> &fn)
{
    auto *b = new Segmented(Segmented::Momentary, Segmented::Capsule);
    b->addSegment(icon, 44);
    QObject::connect(b, &Segmented::clicked, context, [fn](int) { fn(); });
    return new ToolItem(b, label);
}

ToolItem *NotesUi::toolGroup(const QStringList &icons, const QStringList &labels, QObject *context,
                             const QList<std::function<void()>> &fns)
{
    auto *b = new Segmented(Segmented::Momentary, Segmented::Capsule);
    for (const QString &i : icons)
        b->addSegment(icon(i), 52);
    QObject::connect(b, &Segmented::clicked, context, [fns](int seg) {
        if (seg >= 0 && seg < fns.size())
            fns[seg]();
    });
    auto *t = new ToolItem(b, QString());
    t->setSegmentLabels(labels);
    return t;
}

QIcon NotesUi::icon(const QString &name)
{
    static QHash<QString, QIcon> cache;
    const QString key = name + (Theme::dark() ? QStringLiteral("-dark") : QString()) + (Theme::mojave() ? QStringLiteral("-mojave") : QString());
    if (cache.contains(key))
        return cache.value(key);
    QIcon ic;
    if (name == QLatin1String("app")) {
        ic = drawn(64, [](QPainter &p) { notePad(p, QRectF(0, 0, 64, 64), true); });
    } else if (name == QLatin1String("new")) {
        ic = drawn(32, [](QPainter &p) { notePad(p, QRectF(0, 0, 32, 32), true); });
    } else if (name == QLatin1String("delete")) {
        ic = drawn(32, [](QPainter &p) {
            QPainterPath can;
            can.moveTo(7, 9);
            can.lineTo(25, 9);
            can.lineTo(23, 29);
            can.lineTo(9, 29);
            can.closeSubpath();
            QLinearGradient g(7, 0, 25, 0);
            g.setColorAt(0, QColor(140, 145, 150));
            g.setColorAt(0.4, QColor(235, 238, 240));
            g.setColorAt(1, QColor(120, 125, 130));
            p.setPen(QPen(QColor(80, 85, 90), 0.8));
            p.setBrush(g);
            p.drawPath(can);
            p.setPen(QPen(QColor(90, 95, 100, 160), 0.8));
            for (int i = 0; i < 5; ++i) {
                const qreal x = 10.5 + i * 2.75;
                p.drawLine(QPointF(x, 11), QPointF(x - (x - 16) * 0.1, 27.5));
            }
            QLinearGradient rim(0, 6, 0, 10);
            rim.setColorAt(0, QColor(240, 240, 240));
            rim.setColorAt(1, QColor(140, 145, 150));
            p.setPen(QPen(QColor(80, 85, 90), 0.8));
            p.setBrush(rim);
            p.drawEllipse(QRectF(6, 6.5, 20, 5));
            p.setBrush(QColor(60, 62, 66));
            p.drawEllipse(QRectF(8, 7.6, 16, 2.8));
        });
    } else if (name == QLatin1String("todo")) {
        ic = drawn(32, [](QPainter &p) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 50));
            p.drawRoundedRect(QRectF(5, 6, 22, 23), 2, 2);
            QLinearGradient g(0, 4, 0, 28);
            g.setColorAt(0, Qt::white);
            g.setColorAt(1, QColor(225, 228, 235));
            p.setPen(QPen(QColor(140, 145, 155), 0.8));
            p.setBrush(g);
            p.drawRoundedRect(QRectF(5, 4.5, 22, 23), 2, 2);
            p.setPen(QPen(QColor(160, 175, 200), 0.8));
            for (int i = 0; i < 3; ++i)
                p.drawLine(QPointF(15, 11 + i * 6), QPointF(24, 11 + i * 6));
            for (int i = 0; i < 3; ++i) {
                const QRectF b(8, 8 + i * 6, 5, 5);
                p.setPen(QPen(QColor(110, 115, 125), 0.7));
                p.setBrush(Qt::white);
                p.drawRoundedRect(b, 1, 1);
            }
            checkGlyph(p, QRectF(7.5, 2, 9, 11), QColor(200, 30, 30), 2.2);
        });
    } else if (name == QLatin1String("attach")) {
        ic = drawn(32, [](QPainter &p) {
            QPainterPath clip;
            clip.moveTo(19, 9);
            clip.lineTo(19, 23);
            clip.arcTo(QRectF(12, 19, 7, 8), 0, -180);
            clip.lineTo(12, 7);
            clip.arcTo(QRectF(12, 2, 10, 10), 180, -180);
            clip.lineTo(22, 25);
            clip.arcTo(QRectF(9, 20, 13, 10), 0, -180);
            clip.lineTo(9, 11);
            p.save();
            p.translate(16, 16);
            p.rotate(30);
            p.translate(-16, -16);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(70, 75, 85), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(clip);
            p.setPen(QPen(QColor(215, 220, 228), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(clip);
            p.restore();
        });
    } else if (name == QLatin1String("fonts")) {
        ic = drawn(32, [](QPainter &p) {
            QFont f(firstInstalled({QStringLiteral("Times"), QStringLiteral("Times New Roman"), QStringLiteral("Liberation Serif"),
                                    QStringLiteral("DejaVu Serif")},
                                   QStringLiteral("serif")));
            f.setPixelSize(26);
            p.setFont(f);
            p.setPen(Theme::dark() ? QColor(235, 235, 235) : QColor(20, 20, 20));
            p.drawText(QRectF(1, 2, 22, 28), Qt::AlignCenter, QStringLiteral("A"));
            f.setPixelSize(17);
            p.setFont(f);
            p.setPen(Theme::dark() ? QColor(160, 160, 160) : QColor(110, 110, 110));
            p.drawText(QRectF(16, 9, 14, 21), Qt::AlignCenter, QStringLiteral("a"));
        });
    } else if (name == QLatin1String("colors")) {
        ic = drawn(32, [](QPainter &p) {
            const QRectF d(4, 4, 24, 24);
            QConicalGradient g(d.center(), 0);
            for (int i = 0; i <= 6; ++i)
                g.setColorAt(i / 6.0, QColor::fromHsvF(float(i % 6) / 6.f, 1, 1));
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawEllipse(d);
            QRadialGradient w(d.center(), 12);
            w.setColorAt(0, Qt::white);
            w.setColorAt(1, QColor(255, 255, 255, 0));
            p.setBrush(w);
            p.drawEllipse(d);
            QLinearGradient gloss(0, 4, 0, 16);
            gloss.setColorAt(0, QColor(255, 255, 255, 140));
            gloss.setColorAt(1, QColor(255, 255, 255, 0));
            p.setBrush(gloss);
            p.drawEllipse(QRectF(8, 5, 16, 10));
            p.setPen(QPen(QColor(0, 0, 0, 110), 0.8));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(d);
        });
    } else if (name == QLatin1String("send")) {
        ic = drawn(32, [](QPainter &p) {
            QPainterPath top;
            top.moveTo(3, 15);
            top.lineTo(29, 5);
            top.lineTo(13, 18);
            top.closeSubpath();
            QPainterPath wing;
            wing.moveTo(13, 18);
            wing.lineTo(29, 5);
            wing.lineTo(22, 27);
            wing.closeSubpath();
            QPainterPath keel;
            keel.moveTo(13, 18);
            keel.lineTo(15, 26);
            keel.lineTo(18, 21);
            keel.closeSubpath();
            p.setPen(QPen(QColor(110, 120, 135), 0.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(QColor(170, 180, 195));
            p.drawPath(keel);
            QLinearGradient g(3, 5, 29, 27);
            g.setColorAt(0, Qt::white);
            g.setColorAt(1, QColor(215, 222, 232));
            p.setBrush(g);
            p.drawPath(top);
            p.setBrush(QColor(235, 239, 245));
            p.drawPath(wing);
        });
    } else if (name == QLatin1String("folder")) {
        ic = drawn(16, [](QPainter &p) {
            QLinearGradient g(0, 3, 0, 14);
            g.setColorAt(0, QColor(150, 190, 235));
            g.setColorAt(1, QColor(85, 140, 205));
            p.setPen(QPen(QColor(60, 105, 170), 0.7));
            p.setBrush(QColor(110, 155, 215));
            QPainterPath tab;
            tab.moveTo(1.5, 4);
            tab.lineTo(1.5, 2.8);
            tab.lineTo(6, 2.8);
            tab.lineTo(7, 4);
            p.drawPath(tab);
            p.setBrush(g);
            p.drawRoundedRect(QRectF(1.5, 4, 13, 9.5), 1, 1);
            p.setPen(QPen(QColor(255, 255, 255, 120), 0.7));
            p.drawLine(QPointF(2.2, 5.2), QPointF(13.8, 5.2));
        });
    } else if (name == QLatin1String("notes")) {
        ic = drawn(16, [](QPainter &p) { notePad(p, QRectF(0, 0, 16, 16), false); });
    } else if (name == QLatin1String("todo-small")) {
        ic = drawn(16, [](QPainter &p) {
            QLinearGradient g(0, 2, 0, 14);
            g.setColorAt(0, Qt::white);
            g.setColorAt(1, QColor(220, 224, 232));
            p.setPen(QPen(QColor(120, 125, 135), 0.7));
            p.setBrush(g);
            p.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 2, 2);
            checkGlyph(p, QRectF(3.5, 2, 10, 10), QColor(200, 30, 30), 1.8);
        });
    } else if (name == QLatin1String("clip-small")) {
        ic = drawn(16, [](QPainter &p) {
            QPainterPath clip;
            clip.moveTo(9.5, 4.5);
            clip.lineTo(9.5, 11.5);
            clip.arcTo(QRectF(6, 9.5, 3.5, 4), 0, -180);
            clip.lineTo(6, 3.5);
            clip.arcTo(QRectF(6, 1, 5, 5), 180, -180);
            clip.lineTo(11, 12.5);
            clip.arcTo(QRectF(4.5, 10, 6.5, 5), 0, -180);
            clip.lineTo(4.5, 5.5);
            p.setPen(QPen(Theme::c().secondaryText, 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(clip);
        });
    } else {
        ic = mailIcon(name);
    }
    cache.insert(key, ic);
    return ic;
}

void NotesUi::showFonts()
{
    FontsPanel::instance()->sync();
    FontsPanel::instance()->show();
    FontsPanel::instance()->raise();
}

void NotesUi::showColors()
{
    if (Paper *p = Paper::active())
        ColorsPanel::instance()->setColor(p->currentCharFormat().foreground().color());
    ColorsPanel::instance()->show();
    ColorsPanel::instance()->raise();
}

void NotesUi::sendByMail(Paper *paper, QWidget *)
{
    if (!paper || paper->noteId().isEmpty())
        return;
    paper->save();
    const Note *n = Store::instance().note(paper->noteId());
    ComposeWindow::Draft d;
    d.subject = n ? n->title : QString();
    d.body = paper->mailText();
    ComposeWindow::open(d);
}

void NotesUi::print(Paper *paper, QWidget *window)
{
    if (!paper || paper->noteId().isEmpty())
        return;
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dlg(&printer, window);
    if (dlg.exec() != QDialog::Accepted)
        return;
    std::unique_ptr<QTextDocument> doc(paper->document()->clone());
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (!b.text().isEmpty() && (b.text().at(0) == Store::Box || b.text().at(0) == Store::Checked)) {
            QTextCursor c(b);
            c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            QTextCharFormat f;
            f.setForeground(Qt::black);
            c.mergeCharFormat(f);
        }
    doc->print(&printer);
}

void NotesUi::exportNote(Paper *paper, QWidget *window)
{
    if (!paper || paper->noteId().isEmpty())
        return;
    const Note *n = Store::instance().note(paper->noteId());
    QString name = n ? n->title : QObject::tr("Note");
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    QString filter;
    const QString file = Aqua::getSaveFileName(window, QObject::tr("Export"), QDir::homePath() + QLatin1Char('/') + name + QStringLiteral(".html"),
                                                      QObject::tr("Web Page (*.html);;Plain Text (*.txt);;OpenDocument Text (*.odt)"), &filter);
    if (file.isEmpty())
        return;
    if (file.endsWith(QLatin1String(".txt"), Qt::CaseInsensitive)) {
        QFile f(file);
        if (f.open(QIODevice::WriteOnly))
            f.write(paper->mailText().toUtf8());
        return;
    }
    QTextDocumentWriter w(file);
    if (file.endsWith(QLatin1String(".odt"), Qt::CaseInsensitive))
        w.setFormat("odf");
    else
        w.setFormat("html");
    if (!w.write(paper->document()))
        alert(window, QObject::tr("The note couldn't be exported."), w.device() ? w.device()->errorString() : QString(), {QObject::tr("OK")});
}

void NotesUi::addEditFormatMenus(QMenuBar *bar, QWidget *window, const std::function<Paper *()> &paper)
{
    auto act = [window](QMenu *m, const QString &text, const QKeySequence &key, const std::function<void()> &fn) {
        QAction *a = m->addAction(text);
        if (!key.isEmpty())
            a->setShortcut(key);
        QObject::connect(a, &QAction::triggered, window, fn);
        window->addAction(a);
        return a;
    };
    auto withPaper = [paper](const std::function<void(Paper *)> &fn) {
        return [paper, fn] {
            if (Paper *p = paper())
                fn(p);
        };
    };
    auto seq = [](const char *s) { return QKeySequence(QString::fromLatin1(s)); };

    QMenu *edit = bar->addMenu(QObject::tr("Edit"));
    act(edit, QObject::tr("Undo"), QKeySequence::Undo, withPaper([](Paper *p) { p->undo(); }));
    act(edit, QObject::tr("Redo"), QKeySequence::Redo, withPaper([](Paper *p) { p->redo(); }));
    edit->addSeparator();
    act(edit, QObject::tr("Cut"), QKeySequence::Cut, withPaper([](Paper *p) { p->cut(); }));
    act(edit, QObject::tr("Copy"), QKeySequence::Copy, withPaper([](Paper *p) { p->copy(); }));
    act(edit, QObject::tr("Paste"), QKeySequence::Paste, withPaper([](Paper *p) { p->paste(); }));
    act(edit, QObject::tr("Paste and Match Style"), seq("Ctrl+Alt+Shift+V"), withPaper([](Paper *p) {
            if (const QMimeData *md = QApplication::clipboard()->mimeData())
                p->insertPlainText(md->text());
        }));
    act(edit, QObject::tr("Select All"), QKeySequence::SelectAll, withPaper([](Paper *p) { p->selectAll(); }));
    edit->addSeparator();
    act(edit, QObject::tr("Attach File…"), seq("Ctrl+Shift+A"), [window, paper] {
        Paper *p = paper();
        if (!p || p->noteId().isEmpty())
            return;
        const QStringList files = Aqua::getOpenFileNames(window, QObject::tr("Attach File"), QDir::homePath());
        if (!files.isEmpty())
            p->attachFiles(files);
    });
    act(edit, QObject::tr("New To Do"), seq("Ctrl+Alt+Y"), withPaper([](Paper *p) { p->toggleToDo(); }));

    QMenu *format = bar->addMenu(QObject::tr("Format"));
    QMenu *font = format->addMenu(QObject::tr("Font"));
    act(font, QObject::tr("Show Fonts"), seq("Ctrl+T"), [] { showFonts(); });
    act(font, QObject::tr("Bold"), seq("Ctrl+B"), withPaper([](Paper *p) {
            p->setFontWeight(p->fontWeight() >= QFont::Bold ? QFont::Normal : QFont::Bold);
        }));
    act(font, QObject::tr("Italic"), seq("Ctrl+I"), withPaper([](Paper *p) { p->setFontItalic(!p->fontItalic()); }));
    act(font, QObject::tr("Underline"), seq("Ctrl+U"), withPaper([](Paper *p) { p->setFontUnderline(!p->fontUnderline()); }));
    act(font, QObject::tr("Strikethrough"), QKeySequence(), withPaper([](Paper *p) {
            QTextCharFormat f;
            f.setFontStrikeOut(!p->currentCharFormat().fontStrikeOut());
            p->mergeCurrentCharFormat(f);
        }));
    font->addSeparator();
    act(font, QObject::tr("Bigger"), seq("Ctrl++"), withPaper([](Paper *p) { p->changeSize(2); }));
    act(font, QObject::tr("Smaller"), seq("Ctrl+-"), withPaper([](Paper *p) { p->changeSize(-2); }));
    act(format, QObject::tr("Show Colors"), seq("Ctrl+Shift+C"), [] { showColors(); });
    format->addSeparator();
    QMenu *align = format->addMenu(QObject::tr("Alignment"));
    act(align, QObject::tr("Align Left"), seq("Ctrl+{"), withPaper([](Paper *p) { p->setAlignment(Qt::AlignLeft); }));
    act(align, QObject::tr("Center"), seq("Ctrl+|"), withPaper([](Paper *p) { p->setAlignment(Qt::AlignHCenter); }));
    act(align, QObject::tr("Align Right"), seq("Ctrl+}"), withPaper([](Paper *p) { p->setAlignment(Qt::AlignRight); }));
    QMenu *lists = format->addMenu(QObject::tr("Lists"));
    act(lists, QObject::tr("Insert Bulleted List"), QKeySequence(), withPaper([](Paper *p) {
            p->textCursor().createList(QTextListFormat::ListDisc);
        }));
    act(lists, QObject::tr("Insert Numbered List"), QKeySequence(), withPaper([](Paper *p) {
            p->textCursor().createList(QTextListFormat::ListDecimal);
        }));
    format->addSeparator();
    act(format, QObject::tr("Make Plain Text"), seq("Ctrl+Shift+T"), withPaper([](Paper *p) {
            QTextCursor c = p->textCursor();
            if (!c.hasSelection())
                c.select(QTextCursor::Document);
            QTextCharFormat f;
            QFont fnt(Paper::handFamily());
            fnt.setPixelSize(16);
            f.setFont(fnt);
            c.setCharFormat(f);
        }));
}

QString NotesUi::helpHtml()
{
    return QObject::tr(
        "<h2>Notes Help</h2>"
        "<p><b>Writing notes.</b> Click New Note, or press ⌘N, and start typing. The first line is the note's title. "
        "Notes are saved as you type; there is nothing to save.</p>"
        "<p><b>To Do items.</b> Click To Do in the toolbar to turn a line into a to-do. Click its box to tick it off. "
        "Press Return for another to-do, and Return on an empty one to stop. Every to-do in every note is listed under "
        "Reminders &gt; To Do.</p>"
        "<p><b>Attachments.</b> Drag files or pictures onto a note, or click Attach. Pictures show in the note; "
        "click any other attachment to open it.</p>"
        "<p><b>Folders.</b> Click + under the list to add a folder, and drag notes onto a folder to file them.</p>"
        "<p>Notes are kept as web pages in ~/.local/share/Mavernix/Notes, with each note's attachments in a folder "
        "beside it.</p>");
}

class ListDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(opt, idx);
        s.setHeight(qMax(s.height(), 19));
        return s;
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o(opt);
        o.state &= ~QStyle::State_HasFocus;
        QStyledItemDelegate::paint(p, o, idx);
    }
};

class NoteItem : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &o) const override
    {
        const int col = treeWidget() ? treeWidget()->sortColumn() : 0;
        const QVariant a = data(col, SortRole), b = o.data(col, SortRole);
        if (a.isValid() && b.isValid())
            return QVariant::compare(a, b) == QPartialOrdering::Less;
        return text(col).localeAwareCompare(o.text(col)) < 0;
    }
};

QString NotesUi::shortTime(const QTime &t)
{
    QString f = QLocale().timeFormat(QLocale::ShortFormat);
    f.remove(QRegularExpression(QStringLiteral("[:.]ss?")));
    return QLocale().toString(t, f);
}

static QString shortDate(const QDateTime &d)
{
    const QString time = NotesUi::shortTime(d.time());
    if (d.date() == QDate::currentDate())
        return QObject::tr("Today %1").arg(time);
    if (d.date() == QDate::currentDate().addDays(-1))
        return QObject::tr("Yesterday %1").arg(time);
    return QLocale().toString(d.date(), QLocale::ShortFormat) + QLatin1Char(' ') + time;
}

namespace {
Segmented::Glyph artGlyph(const QString &name, Segmented::Glyph drawn)
{
    const QString ap = Theme::assetPath(QStringLiteral("mail/%1%2@2x.png").arg(Theme::mojave() ? QStringLiteral("moj-") : QString(), name));
    QImage art = ap.isEmpty() ? QImage() : QImage(ap);
    if (art.isNull())
        return drawn;
    art.setDevicePixelRatio(1);
    art = art.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    return [art](QPainter &p, const QRectF &r, const QColor &c) {
        QImage tinted = art;
        {
            QPainter q(&tinted);
            q.setCompositionMode(QPainter::CompositionMode_SourceIn);
            q.fillRect(tinted.rect(), c);
        }
        QSizeF size(art.width() / 2.0, art.height() / 2.0);
        const qreal fit = std::min({1.0, (r.width() - 2) / size.width(), (r.height() - 2) / size.height()});
        size *= fit;
        const QRectF target(qRound(r.center().x() - size.width() / 2), qRound(r.center().y() - size.height() / 2),
                            size.width(), size.height());
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(target, tinted);
        p.restore();
    };
}

void strokeGlyph(QPainter &p, const QColor &c, qreal w = 1.3)
{
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(c, w);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
}

void envelopeGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    strokeGlyph(p, c);
    const QRectF e(r.center().x() - 8, r.center().y() - 5.5, 16, 11);
    p.drawRect(e);
    p.drawPolyline(QPolygonF{e.topLeft(), QPointF(e.center().x(), e.center().y() + 1), e.topRight()});
}

void composeGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    strokeGlyph(p, c);
    const QPointF m = r.center();
    p.drawPolyline(QPolygonF{m + QPointF(1, -6.5), m + QPointF(-7, -6.5), m + QPointF(-7, 6.5), m + QPointF(6, 6.5), m + QPointF(6, -1)});
    QPainterPath pen;
    pen.moveTo(m + QPointF(-2.5, 3));
    pen.lineTo(m + QPointF(-1.8, 0.2));
    pen.lineTo(m + QPointF(5.5, -7.2));
    pen.lineTo(m + QPointF(7.6, -5.1));
    pen.lineTo(m + QPointF(0.3, 2.3));
    pen.closeSubpath();
    p.setBrush(c);
    p.drawPath(pen);
}

void trashGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    strokeGlyph(p, c);
    const QPointF m = r.center();
    p.drawLine(m + QPointF(-6.5, -4.5), m + QPointF(6.5, -4.5));
    p.drawPolyline(QPolygonF{m + QPointF(-2, -4.5), m + QPointF(-2, -6.5), m + QPointF(2, -6.5), m + QPointF(2, -4.5)});
    p.drawPolyline(QPolygonF{m + QPointF(-5, -4.5), m + QPointF(-4.2, 7), m + QPointF(4.2, 7), m + QPointF(5, -4.5)});
    for (qreal x : {-2.0, 0.0, 2.0})
        p.drawLine(m + QPointF(x, -2), m + QPointF(x * 0.9, 5));
}

void junkGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    const QPointF m = r.center();
    p.drawRoundedRect(QRectF(m.x() - 7, m.y() - 6.5, 3.5, 8), 1, 1);
    QPainterPath hand;
    hand.moveTo(m + QPointF(-2.5, -6.5));
    hand.lineTo(m + QPointF(5, -6.5));
    hand.quadTo(m + QPointF(7, -6.5), m + QPointF(6.8, -4));
    hand.lineTo(m + QPointF(6.2, 1.5));
    hand.lineTo(m + QPointF(1.5, 1.5));
    hand.lineTo(m + QPointF(2.2, 5.5));
    hand.quadTo(m + QPointF(2, 7.5), m + QPointF(0.5, 7.2));
    hand.lineTo(m + QPointF(-2.5, 2));
    hand.closeSubpath();
    p.drawPath(hand);
}

void arrowGlyph(QPainter &p, const QPointF &m, const QColor &, bool left, qreal head = 0)
{
    const qreal s = left ? 1 : -1;
    QPainterPath a;
    a.moveTo(m + QPointF(s * 6.5, 5));
    a.quadTo(m + QPointF(s * 6.5, -1.5), m + QPointF(s * -1, -1.5));
    p.drawPath(a);
    p.drawPolyline(QPolygonF{m + QPointF(s * (2 - head), -5.5), m + QPointF(s * (-2.5 - head), -1.5), m + QPointF(s * (2 - head), 2.5)});
}

static QPainterPath mlReplyPath()
{
    QPainterPath a;
    a.moveTo(0, 3.6);
    a.lineTo(6.2, -1.2);
    a.lineTo(6.2, 1.6);
    a.cubicTo(11.5, 1.6, 15.5, 3.5, 16.5, 8.6);
    a.cubicTo(14, 6, 11, 5.6, 6.2, 5.6);
    a.lineTo(6.2, 8.4);
    a.closeSubpath();
    return a;
}

static void mlFill(QPainter &p, const QPainterPath &path, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(path);
    p.restore();
}

void replyGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    if (Theme::mountainLion()) {
        mlFill(p, mlReplyPath().translated(r.center() - QPointF(8.25, 3.7)), c);
        return;
    }
    strokeGlyph(p, c, 1.5);
    arrowGlyph(p, r.center() + QPointF(1, 1), c, true);
}

void replyAllGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    if (Theme::mountainLion()) {
        const QPointF o = r.center() - QPointF(10.5, 3.7);
        mlFill(p, mlReplyPath().translated(o + QPointF(4.5, 0)), c);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c, 1.1, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        for (qreal d : {0.0, 2.3})
            p.drawPolyline(QPolygonF{o + QPointF(d + 5.2, -0.6), o + QPointF(d, 3.6), o + QPointF(d + 5.2, 7.8)});
        p.restore();
        return;
    }
    strokeGlyph(p, c, 1.5);
    const QPointF m = r.center() + QPointF(3, 1);
    arrowGlyph(p, m, c, true);
    p.drawPolyline(QPolygonF{m + QPointF(-2.5, -5.5), m + QPointF(-6.5, -1.5), m + QPointF(-2.5, 2.5)});
}

void forwardGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    if (Theme::mountainLion()) {
        QPainterPath a;
        a.addPolygon(QPolygonF{{0, 1.9}, {7.5, 1.9}, {7.5, -1.2}, {14.5, 4}, {7.5, 9.2}, {7.5, 6.1}, {0, 6.1}});
        a.closeSubpath();
        mlFill(p, a.translated(r.center() - QPointF(7.25, 4)), c);
        return;
    }
    strokeGlyph(p, c, 1.5);
    arrowGlyph(p, r.center() + QPointF(-1, 1), c, false);
}

void flagGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = r.center();
    p.setPen(QPen(c, 1.3));
    p.drawLine(m + QPointF(-4.5, -6.5), m + QPointF(-4.5, 7));
    QPainterPath f;
    f.moveTo(m + QPointF(-4, -6));
    f.cubicTo(m + QPointF(-1, -8), m + QPointF(1, -4), m + QPointF(5, -6));
    f.lineTo(m + QPointF(5, 1));
    f.cubicTo(m + QPointF(1, 3), m + QPointF(-1, -1), m + QPointF(-4, 1));
    f.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(226, 66, 56));
    p.drawPath(f);
}

void menuArrowGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    const QPointF m = r.center();
    p.drawPolygon(QPolygonF{m + QPointF(-3, -1.5), m + QPointF(3, -1.5), m + QPointF(0, 2)});
}

void archiveGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    strokeGlyph(p, c, 1.2);
    const QPointF m = r.center();
    p.drawRect(QRectF(m.x() - 7.5, m.y() - 6, 15, 3.5));
    p.drawPolyline(QPolygonF{m + QPointF(-6.5, -2.5), m + QPointF(-6.5, 6.5), m + QPointF(6.5, 6.5), m + QPointF(6.5, -2.5)});
    p.drawLine(m + QPointF(-2.5, 0.5), m + QPointF(2.5, 0.5));
}

void junkBoxGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    archiveGlyph(p, r, c);
    const QPointF m = r.center() + QPointF(0, 2.5);
    p.drawLine(m + QPointF(-2.2, -2.2), m + QPointF(2.2, 2.2));
    p.drawLine(m + QPointF(-2.2, 2.2), m + QPointF(2.2, -2.2));
}

void moveToGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    static QImage art = [] {
        const QString mp = Theme::assetPath(QStringLiteral("mail/moj-tb-move@2x.png"));
        QImage i = mp.isEmpty() ? QImage() : QImage(mp);
        return i.isNull() ? i : i.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }();
    if (!art.isNull()) {
        QImage t = art;
        {
            QPainter q(&t);
            q.setCompositionMode(QPainter::CompositionMode_SourceIn);
            q.fillRect(t.rect(), c);
        }
        t.setDevicePixelRatio(2);
        p.drawImage(QPointF(qRound(r.left() + 10.5), qRound(r.center().y() - 8.5)), t);
        p.setFont(Theme::font(13));
        p.setPen(c);
        p.drawText(r.adjusted(36, 0, -6, -1), Qt::AlignLeft | Qt::AlignVCenter, MailWindow::tr("Move to…"));
        return;
    }
    strokeGlyph(p, c, 1.1);
    const QRectF f(r.left() + 12.5, r.center().y() - 5, 15, 11);
    QPainterPath folder;
    folder.moveTo(f.bottomLeft());
    folder.lineTo(f.left(), f.top());
    folder.lineTo(f.left() + 5, f.top());
    folder.lineTo(f.left() + 6.5, f.top() + 2);
    folder.lineTo(f.right(), f.top() + 2);
    folder.lineTo(f.bottomRight());
    folder.closeSubpath();
    p.drawPath(folder);
    p.drawLine(QPointF(f.left(), f.top() + 4), QPointF(f.right(), f.top() + 4));
    p.setFont(Theme::font(13));
    p.setPen(c);
    p.drawText(r.adjusted(36, 0, -6, -1), Qt::AlignLeft | Qt::AlignVCenter, MailWindow::tr("Move to…"));
}

void sidebarGlyph(QPainter &p, const QRectF &r, const QColor &c, bool shown = false)
{
    strokeGlyph(p, c, 1);
    if (!Theme::mojave()) {
        const QRectF b(r.left() + 0.5, r.center().y() - 5, 11.5, 10);
        p.setRenderHint(QPainter::Antialiasing);
        p.drawRoundedRect(b, 1.5, 1.5);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        const QPointF m = b.center();
        QPolygonF t;
        if (shown)
            t << QPointF(m.x() - 3, m.y() - 2) << QPointF(m.x() + 3, m.y() - 2) << QPointF(m.x(), m.y() + 2.5);
        else
            t << QPointF(m.x() - 2, m.y() - 3) << QPointF(m.x() + 2.5, m.y()) << QPointF(m.x() - 2, m.y() + 3);
        p.drawPolygon(t);
        p.setRenderHint(QPainter::Antialiasing, false);
        return;
    }
    const QRectF b(r.left() + 0.5, r.center().y() - 4.5, 11, 9);
    p.drawRect(b);
    p.fillRect(QRectF(b.left(), b.top(), 3.5, b.height()), c);
}
}

class FavoritesBar : public QWidget {
public:
    struct Item {
        QString id, title;
        QRectF rect;
    };
    std::function<void(const QString &)> chosen;
    std::function<void()> toggle;
    bool sidebar = false;
    QString current;
    QList<Item> items;

    explicit FavoritesBar(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(24);
    }
    void setItems(const QList<QPair<QString, QString>> &list, const QString &cur)
    {
        items.clear();
        for (const auto &i : list)
            items << Item{i.first, i.second, {}};
        current = cur;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = Theme::dark();
        const bool active = window()->isActiveWindow();
        auto g = [](int v) { return QColor(v, v, v); };
        const bool mojave = Theme::mojave();
        if (mojave)
            p.fillRect(rect(), dark ? g(42) : g(236));
        else
            Paint::vgradient(p, QRectF(rect()), dark ? g(62) : g(238), dark ? g(54) : g(229));
        p.fillRect(QRectF(0, height() - 1, width(), 1), dark ? (mojave ? g(16) : g(24)) : g(194));
        QFont f = Theme::font(mojave ? 12 : 11, !mojave);
        p.setFont(f);
        const QFontMetricsF fm(f);
        const QColor text = dark ? g(190) : (active ? g(100) : g(130));
        sidebarGlyph(p, QRectF(10, 0, 12, height()), text, sidebar);
        const QString sh = mojave ? tr("Mailboxes") : sidebar ? tr("Hide") : tr("Show");
        m_toggle = QRectF(6, 0, 26 + fm.horizontalAdvance(sh), height());
        p.setPen(text);
        p.drawText(QRectF(28, 0, 60, height() - 1), Qt::AlignLeft | Qt::AlignVCenter, sh);
        qreal x = m_toggle.right() + 12;
        if (!mojave) {
            p.fillRect(QRectF(m_toggle.right() + 3, height() / 2.0 - 6, 1, 12), dark ? g(90) : g(150));
            x = m_toggle.right() + 9;
        }
        for (Item &i : items) {
            const qreal w = fm.horizontalAdvance(i.title) + 16;
            i.rect = QRectF(x, 4, w, 16);
            const bool on = i.id == current;
            if (on && !mojave) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                const QRectF pr = i.rect.adjusted(0, -0.5, 0, 0);
                if (!dark) {
                    p.setBrush(QColor(255, 255, 255, 200));
                    p.drawRoundedRect(pr.translated(0, 1), pr.height() / 2, pr.height() / 2);
                }
                QLinearGradient rim(pr.topLeft(), pr.bottomLeft());
                rim.setColorAt(0, dark ? g(30) : g(60));
                rim.setColorAt(1, dark ? g(70) : g(110));
                p.setBrush(rim);
                p.drawRoundedRect(pr, pr.height() / 2, pr.height() / 2);
                p.setBrush(dark ? g(150) : (active ? g(128) : g(157)));
                const QRectF in = pr.adjusted(1, 1, -1, -1);
                p.drawRoundedRect(in, in.height() / 2, in.height() / 2);
                p.setRenderHint(QPainter::Antialiasing, false);
                p.setPen(QColor(0, 0, 0, dark ? 60 : 90));
                p.drawText(i.rect.adjusted(0, -1, 0, -2), Qt::AlignCenter, i.title);
            }
            if (on && mojave) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(dark ? g(78) : g(206));
                p.drawRoundedRect(i.rect, 4, 4);
                p.setRenderHint(QPainter::Antialiasing, false);
            }
            p.setPen(on && !mojave ? (dark ? g(30) : Qt::white) : text);
            p.drawText(i.rect.adjusted(0, 0, 0, -1), Qt::AlignCenter, i.title);
            x += w + 4;
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (m_toggle.contains(e->position())) {
            if (toggle)
                toggle();
            return;
        }
        for (const Item &i : std::as_const(items))
            if (i.rect.contains(e->position()) && chosen)
                chosen(i.id);
    }

private:
    QRectF m_toggle;
};

void MailWindow::buildToolbarMavericks()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->setSpacing(10);
    auto group = [&](const QString &id, const QList<QPair<Segmented::Glyph, QString>> &segs, const QList<std::function<void()>> &fns,
                     int w = 36) {
        auto *b = new Segmented(Segmented::Momentary, Segmented::Textured);
        for (int i = 0; i < segs.size(); ++i) {
            b->addSegment(segs[i].first, i == segs.size() - 1 && id == QLatin1String("flag") ? 18 : w);
            b->setSegmentToolTip(i, segs[i].second);
        }
        connect(b, &Segmented::clicked, this, [fns](int seg) {
            if (seg >= 0 && seg < fns.size() && fns[seg])
                fns[seg]();
        });
        auto *t = new ToolItem(b, QString());
        tl->addWidget(t);
        m_tools.insert(id, t);
        return b;
    };
    const bool mojave = Theme::mojave();
    const bool lion = Theme::mountainLion();
    tl->setSpacing(4);
    group(QStringLiteral("getmail"), {{artGlyph(QStringLiteral("tb-getmail"), envelopeGlyph), tr("Get new mail in all accounts")}}, {[this] { getMail(); }},
          mojave ? 39 : 42);
    group(QStringLiteral("newmessage"), {{composeGlyph, tr("Write a new message")}}, {[this] { newMessage(); }}, mojave ? 40 : 43);
    tl->addSpacing(mojave ? 80 : lion ? 68 : 32);
    auto del = [this] {
        if (mailSource())
            deleteMessages();
        else
            deleteSelected();
    };
    if (mojave) {
        group(QStringLiteral("archive"), {{artGlyph(QStringLiteral("tb-archive"), archiveGlyph), tr("Archive")}}, {[this] { archiveMessages(); }}, 40);
        group(QStringLiteral("delete"), {{trashGlyph, tr("Delete")}, {artGlyph(QStringLiteral("tb-junk"), junkBoxGlyph), tr("Mark as junk")}}, {del, [this] { junkMessages(); }}, 38);
    } else {
        group(QStringLiteral("delete"), {{artGlyph(QStringLiteral("tb-delete"), trashGlyph), tr("Delete")}, {artGlyph(QStringLiteral("tb-junk"), junkGlyph), tr("Mark as junk")}}, {del, [this] { junkMessages(); }}, 40);
    }
    group(QStringLiteral("reply"), {{artGlyph(QStringLiteral("tb-reply"), replyGlyph), tr("Reply")},
                                   {artGlyph(QStringLiteral("tb-replyall"), replyAllGlyph), tr("Reply All")},
                                   {artGlyph(QStringLiteral("tb-forward"), forwardGlyph), tr("Forward")}},
          {[this] { reply(0); }, [this] { reply(1); }, [this] { reply(2); }}, mojave ? 38 : 38);
    auto *flagMenu = new QMenu(this);
    flagMenu->addAction(tr("Flag"), this, [this] { markMessages("\\Flagged", 1); });
    flagMenu->addAction(tr("Clear Flag"), this, [this] { markMessages("\\Flagged", 0); });
    Segmented *flag = group(QStringLiteral("flag"), {{flagGlyph, tr("Flag the selected messages")}, {menuArrowGlyph, QString()}},
                            {[this] { markMessages("\\Flagged", -1); }, nullptr}, mojave ? 27 : 35);
    flag->setSegmentMenu(1, flagMenu);
    if (mojave) {
        auto *moveMenu = new QMenu(this);
        connect(moveMenu, &QMenu::aboutToShow, this, [this, moveMenu] { fillMoveMenu(moveMenu); });
        Segmented *move = group(QStringLiteral("move"), {{moveToGlyph, tr("Move the selected messages to a mailbox")}}, {nullptr}, 166);
        move->setSegmentMenu(0, moveMenu);
    }
    tl->addStretch();
    m_search = new SearchField;
    m_search->setPlaceholder(mojave ? tr("Search") : QString());
    addSearch(tl, QString(), mojave ? 320 : m_mav ? 325 : 300);
    titleBar()->setToolbarVisible(true);
}

void MailWindow::fillFavorites()
{
    if (!m_favorites)
        return;
    QList<QPair<QString, QString>> list;
    bool sent = false, drafts = false;
    for (Account *a : Accounts::instance().all()) {
        sent = sent || a->byRole(QStringLiteral("sent"));
        drafts = drafts || a->byRole(QStringLiteral("drafts"));
    }
    int unread = 0;
    for (Account *a : Accounts::instance().all())
        if (Mailbox *in = a->byRole(QStringLiteral("inbox")))
            unread += in->unread();
    if (!Accounts::instance().all().isEmpty())
        list << qMakePair(QStringLiteral("box:inbox"), Theme::mojave() && unread ? tr("Inbox (%1)").arg(unread) : tr("Inbox"));
    if (sent)
        list << qMakePair(QStringLiteral("box:sent"), tr("Sent"));
    if (drafts)
        list << qMakePair(QStringLiteral("box:drafts"), tr("Drafts"));
    if (!m_mav)
        list << qMakePair(QStringLiteral("all"), tr("Notes"));
    m_favorites->sidebar = m_sources->isVisible() || !m_sources->isHidden();
    m_favorites->setItems(list, m_source.section(QLatin1Char('\n'), 0, 0));
}

void MailWindow::selectSource(const QString &id)
{
    QStandardItemModel *model = m_sources->model();
    std::function<QStandardItem *(QStandardItem *)> find = [&](QStandardItem *parent) -> QStandardItem * {
        for (int r = 0; r < parent->rowCount(); ++r) {
            QStandardItem *it = parent->child(r);
            if (it->data(IdRole).toString() == id)
                return it;
            if (QStandardItem *c = find(it))
                return c;
        }
        return nullptr;
    };
    if (QStandardItem *it = find(model->invisibleRootItem()))
        m_sources->setCurrentIndex(it->index());
}

void MailWindow::setSidebarShown(bool on)
{
    m_sources->setVisible(on);
    bottomBar(24)->setVisible(on && !Theme::mojave());
    QSettings().setValue(QStringLiteral("MavericksSidebar"), on);
    if (on)
        m_split->setSizes({Theme::mojave() ? 175 : 170, qMax(300, m_split->width() - 171)});
    fillFavorites();
}

MailWindow *MailWindow::instance()
{
    static QPointer<MailWindow> w;
    if (!w)
        w = new MailWindow;
    return w;
}

MailWindow::MailWindow()
{
    m_mav = Theme::mavericks();
    setTitle(tr("Mail"));
    setAcceptDrops(true);
    buildToolbar();

    m_sources = new SourceList;
    m_sources->setMinimumWidth(140);
    if (Theme::mojave()) {
        if (!Theme::dark())
            m_sources->setBackground(QColor(246, 246, 246));
        m_sources->setGroupTitleColor(Theme::dark() ? QColor(160, 160, 161) : QColor(118, 118, 119));
        m_sources->setGroupTitleX(9);
        m_sources->setGroupHeights(24, 31);
        m_sources->setItemHeight(26);
        m_sources->setItemInset(18);
        m_sources->setIconSize(18);
        m_sources->setIconGap(24);
        m_sources->setFontSize(13);
        m_sources->setFlatSelection(QColor(210, 210, 210), QColor(83, 84, 83));
    }
    m_sources->setContextMenuPolicy(Qt::CustomContextMenu);
    m_sources->setAcceptDrops(true);
    m_sources->viewport()->setAcceptDrops(true);
    m_sources->viewport()->installEventFilter(this);

    m_list = new QTreeWidget;
    m_list->setColumnCount(3);
    m_list->setHeaderLabels({QString(), tr("Title"), tr("Date Modified")});
    m_list->setRootIsDecorated(false);
    m_list->setAlternatingRowColors(false);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setUniformRowHeights(true);
    m_list->setItemDelegate(new ListDelegate(m_list));
    m_list->setDragEnabled(true);
    m_list->setDragDropMode(QAbstractItemView::DragOnly);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setSortingEnabled(true);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(2, QHeaderView::Interactive);
    m_list->header()->resizeSection(0, 36);
    m_list->header()->resizeSection(2, 170);
    m_list->header()->setSortIndicatorShown(true);
    m_list->setIconSize(QSize(16, 16));

    m_paper = new Paper;
    m_vsplit = new QSplitter(Qt::Vertical);
    m_vsplit->setHandleWidth(1);
    m_vsplit->addWidget(m_list);
    m_vsplit->addWidget(m_paper);
    m_vsplit->setStretchFactor(1, 1);
    m_vsplit->setCollapsible(1, false);

    m_todos = new QTreeWidget;
    m_todos->setColumnCount(3);
    m_todos->setHeaderLabels({QString(), tr("Title"), tr("Note")});
    m_todos->setRootIsDecorated(false);
    m_todos->setAlternatingRowColors(false);
    m_todos->setFrameShape(QFrame::NoFrame);
    m_todos->setUniformRowHeights(true);
    m_todos->setItemDelegate(new ListDelegate(m_todos));
    m_todos->header()->setStretchLastSection(false);
    m_todos->header()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_todos->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_todos->header()->resizeSection(0, 26);
    m_todos->header()->resizeSection(2, 220);

    m_stack = new QStackedWidget;
    m_stack->addWidget(m_vsplit);
    m_stack->addWidget(m_todos);
    buildMailPage();

    m_split = new QSplitter;
    m_split->setHandleWidth(1);
    m_split->addWidget(m_sources);
    m_split->addWidget(m_stack);
    m_split->setStretchFactor(1, 1);
    m_split->setCollapsible(1, false);
    if (m_mav) {
        auto *central = new QWidget;
        auto *v = new QVBoxLayout(central);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_favorites = new FavoritesBar;
        m_favorites->chosen = [this](const QString &id) { selectSource(id); };
        m_favorites->toggle = [this] { setSidebarShown(m_sources->isHidden()); };
        v->addWidget(m_favorites);
        v->addWidget(m_split, 1);
        setCentralWidget(central);
    } else {
        setCentralWidget(m_split);
    }

    BottomBar *bar = bottomBar(24);
    auto *plus = new GradientButton(GradientButton::plus());
    plus->setToolTip(tr("Add a mailbox or a notes folder"));
    auto *plusMenu = new QMenu(this);
    plusMenu->addAction(tr("New Message"), this, &MailWindow::newMessage);
    plusMenu->addAction(tr("New Note"), this, [this] { newNote(); });
    plusMenu->addSeparator();
    plusMenu->addAction(tr("New Mailbox…"), this, &MailWindow::newMailbox);
    plusMenu->addAction(tr("New Notes Folder…"), this, &MailWindow::newFolder);
    plusMenu->addSeparator();
    plusMenu->addAction(tr("Add Account…"), this, [this] {
        showAccounts();
        AccountsWindow::instance()->startNew();
    });
    plus->setMenu(plusMenu);
    auto *gearMenu = new QMenu(this);
    gearMenu->addAction(tr("Get All New Mail"), this, &MailWindow::getMail);
    gearMenu->addSeparator();
    gearMenu->addAction(tr("New Mailbox…"), this, &MailWindow::newMailbox);
    gearMenu->addAction(tr("Delete Mailbox…"), this, &MailWindow::deleteMailbox);
    gearMenu->addAction(tr("Erase Deleted Items…"), this, &MailWindow::eraseDeleted);
    gearMenu->addSeparator();
    gearMenu->addAction(tr("New Notes Folder…"), this, &MailWindow::newFolder);
    gearMenu->addAction(tr("Rename Folder…"), this, &MailWindow::renameFolder);
    gearMenu->addAction(tr("Delete Folder"), this, &MailWindow::deleteFolder);
    gearMenu->addSeparator();
    gearMenu->addAction(tr("Accounts…"), this, &MailWindow::showAccounts);
    auto *gear = new GradientButton(GradientButton::gear());
    gear->setMenu(gearMenu);
    bar->layout()->addWidget(plus);
    bar->layout()->addWidget(gear);
    bar->layout()->addStretch();

    buildMenus();
    publishMenus();
    restoreFrame(QStringLiteral("Window"), QSize(900, 640));
    QSettings s;
    m_split->setSizes({Theme::mojave() ? 175 : 170, 730});
    if (!m_vsplit->restoreState(s.value(QStringLiteral("ListSplit")).toByteArray()))
        m_vsplit->setSizes({190, 420});
    m_sortColumn = s.value(QStringLiteral("SortColumn"), 2).toInt();
    m_sortOrder = Qt::SortOrder(s.value(QStringLiteral("SortOrder"), int(Qt::DescendingOrder)).toInt());
    if (m_mav)
        setSidebarShown(s.value(QStringLiteral("MavericksSidebar"), !Theme::mavericks() || Theme::mojave()).toBool());

    setProperty("builtDesign", int(Theme::design()));
    connect(&Theme::instance(), &Theme::designChanged, this, [this] {
        if (property("builtDesign").toInt() == int(Theme::design()))
            return;
        const bool shown = isVisible();
        close();
        QPointer<MailWindow> old(this);
        QTimer::singleShot(0, qApp, [old, shown] {
            if (old)
                delete old.data();
            for (Account *a : Accounts::instance().all())
                a->setProperty("mavernixHooked", false);
            if (shown)
                MailWindow::instance()->show();
        });
    });

    connect(m_sources->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &idx) {
        if (m_filling || !idx.data(IdRole).isValid())
            return;
        m_source = idx.data(IdRole).toString();
        fillFavorites();
        m_search->edit()->clear();
        fillList();
        for (const auto &b : sourceMailboxes())
            b.first->syncMailbox(b.second);
    });
    connect(m_sources, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_sources->indexAt(pos);
        QMenu menu(this);
        const QString id = idx.data(IdRole).toString();
        if (id.startsWith(QLatin1String("box:")) || id.startsWith(QLatin1String("mbox:"))) {
            m_sources->setCurrentIndex(idx);
            menu.addAction(tr("Get New Mail"), this, [this] {
                for (const auto &b : sourceMailboxes())
                    b.first->syncMailbox(b.second);
            });
            menu.addSeparator();
            menu.addAction(tr("New Mailbox…"), this, &MailWindow::newMailbox);
            menu.addAction(tr("Delete Mailbox…"), this, &MailWindow::deleteMailbox)->setEnabled(id.startsWith(QLatin1String("mbox:")));
            if (id.startsWith(QLatin1String("box:trash"))) {
                menu.addSeparator();
                menu.addAction(tr("Erase Deleted Items…"), this, &MailWindow::eraseDeleted);
            }
            menu.exec(m_sources->viewport()->mapToGlobal(pos));
            return;
        }
        menu.addAction(tr("New Folder…"), this, &MailWindow::newFolder);
        if (idx.data(IdRole).toString().startsWith(QLatin1String("folder:"))) {
            m_sources->setCurrentIndex(idx);
            menu.addAction(tr("Rename Folder…"), this, &MailWindow::renameFolder);
            menu.addAction(tr("Delete Folder"), this, &MailWindow::deleteFolder)->setEnabled(Store::instance().folders().size() > 1);
        }
        menu.exec(m_sources->viewport()->mapToGlobal(pos));
    });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!m_filling)
            showSelected();
    });
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) { openInWindow(it->data(0, IdRole).toString()); });
    connect(m_list, &QWidget::customContextMenuRequested, this, &MailWindow::listContextMenu);
    connect(m_list->header(), &QHeaderView::sortIndicatorChanged, this, [this](int col, Qt::SortOrder order) {
        if (m_filling)
            return;
        m_sortColumn = col;
        m_sortOrder = order;
    });
    connect(m_todos, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int col) {
        if (m_filling || col != 0)
            return;
        const QString id = it->data(0, IdRole).toString();
        const int line = it->data(0, LineRole).toInt();
        if (m_paper->noteId() == id)
            m_paper->save();
        Store::instance().setToDo(id, line, it->checkState(0) == Qt::Checked);
    });
    connect(m_todos, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) {
        const QString id = it->data(0, IdRole).toString();
        selectNote(id);
    });
    connect(m_search, &SearchField::textChanged, this, [this] { fillList(); });
    connect(&Store::instance(), &Store::changed, this, [this] {
        QTimer::singleShot(0, this, [this] {
            fillSources();
            fillList();
        });
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        for (ToolItem *t : std::as_const(m_tools))
            if (auto *seg = qobject_cast<Segmented *>(t->control())) {
                const QStringList icons = t->property("icons").toStringList();
                for (int i = 0; i < icons.size(); ++i)
                    seg->setSegmentIcon(i, NotesUi::icon(icons[i]));
            }
        fillSources();
        fillList();
    });
    connect(m_paper, &Paper::formatChanged, this, [] {
        if (FontsPanel::instance()->isVisible())
            FontsPanel::instance()->sync();
    });

    fillSources();
    fillList();
    if (mailSource()) {
        m_mail->setFocus();
    } else {
        if (m_list->topLevelItemCount())
            m_list->setCurrentItem(m_list->topLevelItem(0));
        else
            showSelected();
        m_list->setFocus();
    }
    if (Accounts::instance().all().isEmpty() && !QSettings().value(QStringLiteral("AccountAssistantShown")).toBool()) {
        QSettings().setValue(QStringLiteral("AccountAssistantShown"), true);
        QTimer::singleShot(400, this, [] { AccountsWindow::instance()->startNew(); });
    }
}

void MailWindow::closeEvent(QCloseEvent *e)
{
    m_paper->save();
    saveFrame(QStringLiteral("Window"));
    QSettings s;
    s.setValue(QStringLiteral("ListSplit"), m_vsplit->saveState());
    s.setValue(m_mav ? QStringLiteral("MailSplitMavericks") : QStringLiteral("MailSplit"), m_mailSplit->saveState());
    s.setValue(QStringLiteral("SortColumn"), m_sortColumn);
    s.setValue(QStringLiteral("SortOrder"), int(m_sortOrder));
    Window::closeEvent(e);
}

void MailWindow::addSearch(QHBoxLayout *tl, const QString &label, int width)
{
    m_search->setMinimumWidth(qMin(width, 110));
    m_search->setMaximumWidth(width);
    m_search->setSizePolicy(QSizePolicy::Expanding, m_search->sizePolicy().verticalPolicy());
    auto *item = new ToolItem(m_search, label);
    item->setMinimumWidth(qMin(width, 110));
    item->setMaximumWidth(width);
    tl->addWidget(item, 1);
}

void MailWindow::buildToolbar()
{
    if (m_mav) {
        buildToolbarMavericks();
        return;
    }
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    auto add = [&](const QString &id, ToolItem *t, const QStringList &icons, const QString &tip) {
        t->setProperty("icons", icons);
        t->setToolTip(tip);
        tl->addWidget(t);
        m_tools.insert(id, t);
    };
    auto single = [&](const QString &id, const QString &label, const QString &tip, const std::function<void()> &fn) {
        add(id, NotesUi::toolButton(NotesUi::icon(id), label, this, fn), {id}, tip);
    };
    single(QStringLiteral("getmail"), tr("Get Mail"), tr("Get new mail in all accounts"), [this] { getMail(); });
    tl->addSpacing(6);
    add(QStringLiteral("delete"),
        NotesUi::toolGroup({QStringLiteral("erase"), QStringLiteral("junk")}, {tr("Delete"), tr("Junk")}, this,
                           {[this] {
                                if (mailSource())
                                    deleteMessages();
                                else
                                    deleteSelected();
                            },
                            [this] { junkMessages(); }}),
        {QStringLiteral("erase"), QStringLiteral("junk")}, tr("Delete the selected messages, or mark them as junk"));
    tl->addSpacing(6);
    add(QStringLiteral("reply"),
        NotesUi::toolGroup({QStringLiteral("reply"), QStringLiteral("replyall"), QStringLiteral("forward")},
                           {tr("Reply"), tr("Reply All"), tr("Forward")}, this,
                           {[this] { reply(0); }, [this] { reply(1); }, [this] { reply(2); }}),
        {QStringLiteral("reply"), QStringLiteral("replyall"), QStringLiteral("forward")}, tr("Reply to or forward the message"));
    tl->addSpacing(6);
    single(QStringLiteral("newmessage"), tr("New Message"), tr("Write a new message"), [this] { newMessage(); });
    tl->addSpacing(6);
    auto makeToDo = [this] {
        if (mailSource()) {
            if (!m_viewer->hasMessage())
                return;
            const Mime::Message &msg = m_viewer->message();
            QTextDocument doc;
            QFont font(Paper::handFamily());
            font.setPixelSize(16);
            doc.setDefaultFont(font);
            doc.setPlainText(QString(Store::Box) + QLatin1Char(' ')
                             + (msg.subject.isEmpty() ? tr("Reply to %1").arg(msg.from.shortName()) : msg.subject) + QLatin1Char('\n')
                             + tr("From %1").arg(msg.from.display()) + QLatin1Char('\n'));
            Store::instance().createNote(Store::instance().defaultFolder(), doc.toHtml(), doc.toPlainText());
            bottomBar(24)->setText(tr("Added a to-do to Notes"));
        } else if (m_stack->currentIndex() == 0) {
            m_paper->toggleToDo();
        }
    };
    add(QStringLiteral("todo"),
        NotesUi::toolGroup({QStringLiteral("new"), QStringLiteral("todo")}, {tr("Note"), tr("To Do")}, this,
                           {[this] { newNote(); }, makeToDo}),
        {QStringLiteral("new"), QStringLiteral("todo")}, tr("Write a note, or make a to-do item"));
    tl->addStretch();
    m_search = new SearchField;
    m_search->setPlaceholder(QString());
    addSearch(tl, tr("Search"), 170);
    titleBar()->setToolbarVisible(true);
}

void MailWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = tr("Mail");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix Mail\nDrawn after Mail 4 for Mac OS X 10.6");
    info.icon = QApplication::windowIcon();
    info.preferences = [this] { showAccounts(); };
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
    act(file, tr("New Message"), QKeySequence::New, [this] { newMessage(); });
    act(file, tr("New Note"), seq("Ctrl+Alt+N"), [this] { newNote(); });
    act(file, tr("New Notes Folder…"), QKeySequence(), [this] { newFolder(); });
    act(file, tr("Open Message"), seq("Ctrl+O"), [this] {
        if (mailSource()) {
            if (QTreeWidgetItem *it = m_mail->currentItem())
                emit m_mail->itemDoubleClicked(it, 0);
            return;
        }
        for (const QString &id : selectedNotes())
            openInWindow(id);
    });
    file->addSeparator();
    act(file, tr("Close"), QKeySequence::Close, [this] { close(); });
    act(file, tr("Save Attachments…"), seq("Ctrl+Shift+E"), [this] { saveAttachments(); });
    file->addSeparator();
    act(file, tr("Import Notes…"), QKeySequence(), [this] {
        const QStringList files = Aqua::getOpenFileNames(this, tr("Import"), QDir::homePath(),
                                                                tr("Text and Web Pages (*.txt *.text *.md *.html *.htm);;All Files (*)"));
        importFiles(files);
    });
    act(file, tr("Export Note…"), seq("Ctrl+Shift+S"), [this] { NotesUi::exportNote(m_paper, this); });
    act(file, tr("Send Note by Mail"), QKeySequence(), [this] { NotesUi::sendByMail(m_paper, this); });
    file->addSeparator();
    act(file, tr("Print…"), QKeySequence::Print, [this] {
        if (mailSource()) {
            if (!m_viewer->hasMessage())
                return;
            QPrinter printer(QPrinter::HighResolution);
            QPrintDialog dlg(&printer, this);
            if (dlg.exec() == QDialog::Accepted)
                m_viewer->document()->print(&printer);
            return;
        }
        NotesUi::print(m_paper, this);
    });

    NotesUi::addEditFormatMenus(bar, this, [this]() -> Paper * {
        Paper *p = Paper::active();
        return p && p->window() == this ? p : m_paper;
    });
    QMenu *edit = nullptr;
    for (QAction *a : bar->actions())
        if (a->menu() && a->text() == tr("Edit"))
            edit = a->menu();
    if (edit) {
        edit->addSeparator();
        act(edit, tr("Delete"), seq("Ctrl+Backspace"), [this] {
            if (mailSource())
                deleteMessages();
            else
                deleteSelected();
        });
        act(edit, tr("Find…"), QKeySequence::Find, [this] { m_search->edit()->setFocus(); });
    }

    QMenu *view = bar->addMenu(tr("View"));
    QMenu *sort = view->addMenu(tr("Sort By"));
    auto *g = new QActionGroup(this);
    const QStringList cols = {tr("Attachments"), tr("Title"), tr("Date Modified")};
    for (int i = 0; i < 3; ++i) {
        QAction *a = act(sort, cols[i], QKeySequence(), [this, i] { m_list->sortItems(i, m_sortOrder); m_sortColumn = i; });
        a->setCheckable(true);
        a->setChecked(i == m_sortColumn);
        g->addAction(a);
    }
    sort->addSeparator();
    act(sort, tr("Ascending"), QKeySequence(), [this] { m_sortOrder = Qt::AscendingOrder; m_list->sortItems(m_sortColumn, m_sortOrder); });
    act(sort, tr("Descending"), QKeySequence(), [this] { m_sortOrder = Qt::DescendingOrder; m_list->sortItems(m_sortColumn, m_sortOrder); });
    view->addSeparator();
    QAction *toolbar = act(view, tr("Hide Toolbar"), seq("Ctrl+Alt+T"), [this] { titleBar()->setToolbarVisible(!titleBar()->toolbarVisible()); });
    connect(view, &QMenu::aboutToShow, toolbar, [this, toolbar] {
        toolbar->setText(titleBar()->toolbarVisible() ? tr("Hide Toolbar") : tr("Show Toolbar"));
    });

    QMenu *box = bar->addMenu(tr("Mailbox"));
    act(box, tr("Get All New Mail"), seq("Ctrl+Shift+N"), [this] { getMail(); });
    box->addSeparator();
    act(box, tr("New Mailbox…"), QKeySequence(), [this] { newMailbox(); });
    act(box, tr("Delete Mailbox…"), QKeySequence(), [this] { deleteMailbox(); });
    act(box, tr("Erase Deleted Items…"), seq("Ctrl+Shift+Backspace"), [this] { eraseDeleted(); });
    box->addSeparator();
    auto go = [this](const QString &id) {
        m_source = id;
        m_search->edit()->clear();
        fillSources();
        fillList();
        for (const auto &b : sourceMailboxes())
            b.first->syncMailbox(b.second);
    };
    QMenu *goTo = box->addMenu(tr("Go To"));
    act(goTo, tr("Inbox"), seq("Ctrl+1"), [go] { go(QStringLiteral("box:inbox")); });
    act(goTo, tr("Drafts"), seq("Ctrl+2"), [go] { go(QStringLiteral("box:drafts")); });
    act(goTo, tr("Sent"), seq("Ctrl+3"), [go] { go(QStringLiteral("box:sent")); });
    if (m_mav) {
        act(goTo, tr("Notes"), seq("Ctrl+4"), [] { QProcess::startDetached(QStringLiteral("mavernix-notes"), {}); });
    } else {
        act(goTo, tr("Notes"), seq("Ctrl+4"), [go] { go(QStringLiteral("all")); });
        act(goTo, tr("To Do"), seq("Ctrl+5"), [go] { go(QStringLiteral("todo")); });
    }

    QMenu *msg = bar->addMenu(tr("Message"));
    act(msg, tr("Reply"), seq("Ctrl+R"), [this] { reply(0); });
    act(msg, tr("Reply All"), seq("Ctrl+Shift+R"), [this] { reply(1); });
    act(msg, tr("Forward"), seq("Ctrl+Shift+F"), [this] { reply(2); });
    msg->addSeparator();
    QMenu *mark = msg->addMenu(tr("Mark"));
    act(mark, tr("As Read / Unread"), seq("Ctrl+Shift+U"), [this] { markMessages("\\Seen", -1); });
    act(mark, tr("As Flagged / Unflagged"), seq("Ctrl+Shift+L"), [this] { markMessages("\\Flagged", -1); });
    act(mark, tr("As Junk Mail"), seq("Ctrl+Shift+J"), [this] { junkMessages(); });
    QMenu *move = msg->addMenu(tr("Move To"));
    connect(move, &QMenu::aboutToShow, this, [this, move] { fillMoveMenu(move); });
    act(msg, tr("Archive"), seq("Ctrl+Meta+A"), [this] { archiveMessages(); });
    msg->addSeparator();
    act(msg, tr("Add Account…"), QKeySequence(), [this] {
        showAccounts();
        AccountsWindow::instance()->startNew();
    });

    addWindowMenu(bar, this);
    addHelpMenu(bar, tr("Mail"), NotesUi::helpHtml());
}

QString MailWindow::currentSource() const
{
    return m_source;
}

QString MailWindow::currentFolder() const
{
    if (m_source.startsWith(QLatin1String("folder:")))
        return m_source.mid(7);
    return Store::instance().defaultFolder();
}

void MailWindow::fillSources()
{
    m_filling = true;
    QStandardItemModel *model = m_sources->model();
    model->clear();
    QStandardItem *current = nullptr;
    fillMailSources(current);
    if (m_mav) {
        if (!current) {
            for (int g = 0; g < model->rowCount() && !current; ++g)
                if (QStandardItem *grp = model->item(g); grp && grp->rowCount())
                    current = grp->child(0);
        }
        m_sources->expandAll();
        if (current) {
            m_source = current->data(IdRole).toString();
            m_sources->setCurrentIndex(current->index());
        } else if (!m_source.startsWith(QLatin1String("box:"))) {
            m_source = QStringLiteral("box:inbox");
        }
        m_filling = false;
        fillFavorites();
        return;
    }
    const QList<Note> all = Store::instance().notes();
    QStandardItem *rem = m_sources->addGroup(tr("Reminders"));
    QStandardItem *allItem = m_sources->addItem(rem, NotesUi::icon(QStringLiteral("notes")), tr("Notes"), QStringLiteral("all"));
    if (!all.isEmpty())
        allItem->setData(QString::number(all.size()), SourceList::BadgeRole);
    if (m_source == QLatin1String("all"))
        current = allItem;
    QStandardItem *todo = m_sources->addItem(rem, NotesUi::icon(QStringLiteral("todo-small")), tr("To Do"), QStringLiteral("todo"));
    QStandardItem *mac = m_sources->addGroup(tr("On My Computer"));
    for (const QString &f : Store::instance().folders()) {
        QStandardItem *it = m_sources->addItem(mac, NotesUi::icon(QStringLiteral("folder")), f, QStringLiteral("folder:") + f);
        const int n = int(std::count_if(all.begin(), all.end(), [&](const Note &x) { return x.folder == f; }));
        if (n)
            it->setData(QString::number(n), SourceList::BadgeRole);
        if (m_source == QLatin1String("folder:") + f)
            current = it;
    }
    const QList<ToDo> todos = Store::instance().todos();
    const int open = int(std::count_if(todos.begin(), todos.end(), [](const ToDo &t) { return !t.done; }));
    if (open)
        todo->setData(QString::number(open), SourceList::BadgeRole);
    if (m_source == QLatin1String("todo"))
        current = todo;
    if (!current) {
        current = allItem;
        m_source = QStringLiteral("all");
    }
    m_sources->expandAll();
    m_sources->setCurrentIndex(current->index());
    m_filling = false;
    fillFavorites();
}

void MailWindow::fillList()
{
    if (mailSource()) {
        fillMessages();
        return;
    }
    if (m_source == QLatin1String("todo")) {
        m_stack->setCurrentIndex(1);
        fillToDos();
        int open = 0;
        for (int i = 0; i < m_todos->topLevelItemCount(); ++i)
            if (m_todos->topLevelItem(i)->checkState(0) != Qt::Checked)
                ++open;
        const int n = m_todos->topLevelItemCount();
        setTitle(tr("To Do (%1, %2 incomplete)").arg(n == 1 ? tr("1 to do item") : tr("%1 to do items").arg(n)).arg(open));
        updateStatus();
        return;
    }
    m_stack->setCurrentIndex(0);
    m_filling = true;
    const QStringList selected = selectedNotes();
    const QString folder = m_source.startsWith(QLatin1String("folder:")) ? m_source.mid(7) : QString();
    const QString q = m_search->text().trimmed();
    m_list->setSortingEnabled(false);
    QHash<QString, QTreeWidgetItem *> rows;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        rows.insert(m_list->topLevelItem(i)->data(0, IdRole).toString(), m_list->topLevelItem(i));
    QSet<QString> keep;
    for (const Note &n : Store::instance().notes(folder)) {
        if (!q.isEmpty() && !n.plain.contains(q, Qt::CaseInsensitive) && !n.title.contains(q, Qt::CaseInsensitive))
            continue;
        keep.insert(n.id);
        QTreeWidgetItem *it = rows.value(n.id);
        if (!it) {
            it = new NoteItem(m_list);
            it->setData(0, IdRole, n.id);
        }
        const bool todo = n.plain.contains(Store::Box);
        it->setIcon(0, n.hasAttachments ? NotesUi::icon(QStringLiteral("clip-small")) : todo ? NotesUi::icon(QStringLiteral("todo-small")) : QIcon());
        it->setData(0, SortRole, int(n.hasAttachments) * 2 + int(todo));
        it->setText(1, n.title);
        it->setData(1, SortRole, n.title.toLower());
        it->setText(2, shortDate(n.modified));
        it->setData(2, SortRole, n.modified);
        it->setTextAlignment(2, Qt::AlignLeft | Qt::AlignVCenter);
    }
    for (auto i = rows.begin(); i != rows.end(); ++i)
        if (!keep.contains(i.key()))
            delete i.value();
    m_list->setSortingEnabled(true);
    m_list->sortItems(m_sortColumn, m_sortOrder);
    bool any = false;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *it = m_list->topLevelItem(i);
        const bool sel = selected.contains(it->data(0, IdRole).toString());
        it->setSelected(sel);
        if (sel && !any) {
            m_list->setCurrentItem(it, 1, QItemSelectionModel::NoUpdate);
            any = true;
        }
    }
    m_filling = false;
    if (!any && m_list->topLevelItemCount()) {
        m_list->setCurrentItem(m_list->topLevelItem(0));
    } else if (!any || m_paper->noteId() != selectedNotes().value(0)) {
        showSelected();
    }
    updateStatus();
}

void MailWindow::fillToDos()
{
    m_filling = true;
    m_todos->clear();
    const QString q = m_search->text().trimmed();
    for (const ToDo &t : Store::instance().todos()) {
        if (!q.isEmpty() && !t.text.contains(q, Qt::CaseInsensitive))
            continue;
        auto *it = new QTreeWidgetItem(m_todos);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        it->setCheckState(0, t.done ? Qt::Checked : Qt::Unchecked);
        it->setData(0, IdRole, t.note);
        it->setData(0, LineRole, t.line);
        it->setText(1, t.text);
        const Note *n = Store::instance().note(t.note);
        it->setText(2, n ? n->title : QString());
        if (t.done) {
            QFont f = it->font(1);
            f.setStrikeOut(true);
            it->setFont(1, f);
            it->setForeground(1, Theme::c().secondaryText);
        }
    }
    m_filling = false;
}

void MailWindow::updateStatus()
{
    if (m_source == QLatin1String("todo")) {
        const int n = m_todos->topLevelItemCount();
        bottomBar(24)->setText(n == 1 ? tr("1 to do") : tr("%1 to dos").arg(n));
    } else {
        const int n = m_list->topLevelItemCount();
        bottomBar(24)->setText(n == 1 ? tr("1 note") : tr("%1 notes").arg(n));
    }
    updateMailStatus();
}

QStringList MailWindow::selectedNotes() const
{
    QStringList out;
    for (QTreeWidgetItem *it : m_list->selectedItems())
        out << it->data(0, IdRole).toString();
    return out;
}

void MailWindow::showSelected()
{
    const QStringList sel = selectedNotes();
    const QString id = sel.size() == 1 ? sel.first() : QString();
    if (m_paper->noteId() != id)
        m_paper->setNote(id);
    const Note *n = Store::instance().note(id);
    setTitle(n ? tr("Notes (%1)").arg(n->title) : tr("Notes"));
    if (m_source == QLatin1String("todo"))
        setTitle(tr("To Do"));
    updateStatus();
}

void MailWindow::selectNote(const QString &id)
{
    const Note *n = Store::instance().note(id);
    if (!n)
        return;
    m_search->edit()->clear();
    if (m_source != QLatin1String("all") && m_source != QLatin1String("folder:") + n->folder) {
        m_source = QStringLiteral("all");
        fillSources();
    }
    fillList();
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        if (m_list->topLevelItem(i)->data(0, IdRole).toString() == id) {
            m_list->clearSelection();
            m_list->setCurrentItem(m_list->topLevelItem(i));
            m_list->scrollToItem(m_list->topLevelItem(i));
        }
}

void MailWindow::newNote(const QString &html, const QString &plain)
{
    if (m_mav) {
        const QString id = Store::instance().createNote(Store::instance().defaultFolder(), html, plain);
        QProcess::startDetached(QStringLiteral("mavernix-notes"), {QStringLiteral("--select"), id});
        return;
    }
    if (m_source == QLatin1String("todo") || mailSource()) {
        m_source = QStringLiteral("all");
        fillSources();
    }
    m_paper->save();
    m_search->edit()->clear();
    const QString id = Store::instance().createNote(currentFolder(), html, plain);
    selectNote(id);
    m_paper->setFocus();
    m_paper->moveCursor(QTextCursor::End);
}

void MailWindow::importFiles(const QStringList &files)
{
    QString last;
    for (const QString &f : files) {
        QFile file(f);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString text = QString::fromUtf8(file.readAll());
        QTextDocument doc;
        if (Qt::mightBeRichText(text) || f.endsWith(QLatin1String(".html"), Qt::CaseInsensitive)
            || f.endsWith(QLatin1String(".htm"), Qt::CaseInsensitive))
            doc.setHtml(text);
        else
            doc.setPlainText(text);
        QFont font(Paper::handFamily());
        font.setPixelSize(16);
        doc.setDefaultFont(font);
        last = Store::instance().createNote(currentFolder(), doc.toHtml(), doc.toPlainText());
    }
    if (!last.isEmpty())
        selectNote(last);
}

void MailWindow::deleteSelected()
{
    const QStringList ids = selectedNotes();
    if (ids.isEmpty() || m_stack->currentIndex() != 0)
        return;
    m_paper->save();
    m_paper->setNote(QString());
    int next = -1;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        if (m_list->topLevelItem(i)->isSelected())
            next = i;
    QString nextId;
    for (int i = next + 1; i < m_list->topLevelItemCount() && nextId.isEmpty(); ++i)
        if (!m_list->topLevelItem(i)->isSelected())
            nextId = m_list->topLevelItem(i)->data(0, IdRole).toString();
    for (int i = next - 1; i >= 0 && nextId.isEmpty(); --i)
        if (!m_list->topLevelItem(i)->isSelected())
            nextId = m_list->topLevelItem(i)->data(0, IdRole).toString();
    for (const QString &id : ids) {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *nw = qobject_cast<NoteWindow *>(w); nw && nw->noteId() == id)
                nw->close();
        Store::instance().removeNote(id);
    }
    m_list->clearSelection();
    fillList();
    if (!nextId.isEmpty())
        selectNote(nextId);
}

void MailWindow::newFolder()
{
    QString name = tr("New Folder");
    for (int i = 2; Store::instance().folders().contains(name); ++i)
        name = tr("New Folder %1").arg(i);
    bool ok = false;
    name = QInputDialog::getText(this, tr("New Folder"), tr("Name of the new folder:"), QLineEdit::Normal, name, &ok);
    if (ok && !Store::instance().addFolder(name) && !name.trimmed().isEmpty())
        alert(this, tr("There is already a folder called “%1”.").arg(name.trimmed()), tr("Choose another name."), {tr("OK")});
    else if (ok) {
        m_source = QStringLiteral("folder:") + name.trimmed();
        fillSources();
        fillList();
    }
}

void MailWindow::renameFolder()
{
    if (!m_source.startsWith(QLatin1String("folder:")))
        return;
    const QString from = m_source.mid(7);
    bool ok = false;
    const QString to = QInputDialog::getText(this, tr("Rename Folder"), tr("New name for “%1”:").arg(from), QLineEdit::Normal, from, &ok);
    if (ok && to.trimmed() != from && Store::instance().renameFolder(from, to)) {
        m_source = QStringLiteral("folder:") + to.trimmed();
        fillSources();
    }
}

void MailWindow::deleteFolder()
{
    if (!m_source.startsWith(QLatin1String("folder:")) || Store::instance().folders().size() < 2)
        return;
    const QString name = m_source.mid(7);
    const int n = Store::instance().notes(name).size();
    if (n && alert(this, tr("Are you sure you want to delete the folder “%1”?").arg(name),
                   n == 1 ? tr("The note in it will be moved to the Trash.") : tr("The %1 notes in it will be moved to the Trash.").arg(n),
                   {tr("Delete"), tr("Cancel")}, 1)
                 != 0)
        return;
    m_paper->save();
    m_paper->setNote(QString());
    Store::instance().removeFolder(name);
    m_source = QStringLiteral("all");
    fillSources();
    fillList();
}

void MailWindow::listContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *it = m_list->itemAt(pos);
    QMenu menu(this);
    if (it) {
        if (!it->isSelected()) {
            m_list->clearSelection();
            m_list->setCurrentItem(it);
        }
        menu.addAction(tr("Open in Separate Window"), this, [this] {
            for (const QString &id : selectedNotes())
                openInWindow(id);
        });
        QMenu *move = menu.addMenu(tr("Move To"));
        for (const QString &f : Store::instance().folders())
            move->addAction(NotesUi::icon(QStringLiteral("folder")), f, this, [this, f] {
                m_paper->save();
                for (const QString &id : selectedNotes())
                    Store::instance().moveNote(id, f);
            });
        menu.addAction(tr("Send"), this, [this] { NotesUi::sendByMail(m_paper, this); })->setEnabled(selectedNotes().size() == 1);
        menu.addSeparator();
        menu.addAction(tr("Delete"), this, &MailWindow::deleteSelected);
    } else {
        menu.addAction(tr("New Note"), this, [this] { newNote(); });
    }
    menu.exec(m_list->viewport()->mapToGlobal(pos));
}

void MailWindow::openInWindow(const QString &id)
{
    if (id.isEmpty())
        return;
    m_paper->save();
    NoteWindow::open(id);
}

void MailWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void MailWindow::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile())
            files << u.toLocalFile();
    importFiles(files);
    e->acceptProposedAction();
}

bool mailDrop(QTreeWidget *list, const QString &target, bool really);

bool MailWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_mail && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
            deleteMessages();
            return true;
        }
    }
    if (o == m_sources->viewport()) {
        if (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove) {
            auto *de = static_cast<QDropEvent *>(e);
            const QModelIndex idx = m_sources->indexAt(de->position().toPoint());
            const bool ok = (de->source() == m_list && idx.data(IdRole).toString().startsWith(QLatin1String("folder:")))
                || (de->source() == m_mail && mailDrop(m_mail, idx.data(IdRole).toString(), false));
            if (ok)
                de->acceptProposedAction();
            else
                de->ignore();
            return true;
        }
        if (e->type() == QEvent::Drop) {
            auto *de = static_cast<QDropEvent *>(e);
            const QString target = m_sources->indexAt(de->position().toPoint()).data(IdRole).toString();
            if (de->source() == m_mail && mailDrop(m_mail, target, true)) {
                de->acceptProposedAction();
                m_shown = Ref();
                showMessage();
            } else if (de->source() == m_list && target.startsWith(QLatin1String("folder:"))) {
                m_paper->save();
                for (const QString &id : selectedNotes())
                    Store::instance().moveNote(id, target.mid(7));
                de->acceptProposedAction();
            }
            return true;
        }
    }
    return Window::eventFilter(o, e);
}

void MailWindow::devShow(const QString &what)
{
    if (what.startsWith(QLatin1String("source:"))) {
        m_source = what.mid(7).replace(QLatin1Char('|'), QLatin1Char('\n'));
        fillSources();
        fillList();
    } else if (what.startsWith(QLatin1String("mail:"))) {
        const int i = what.mid(5).toInt();
        if (i < m_mail->topLevelItemCount()) {
            m_mail->clearSelection();
            m_mail->setCurrentItem(m_mail->topLevelItem(i));
        }
    } else if (what == QLatin1String("compose")) {
        ComposeWindow::Draft d;
        d.to = QStringLiteral("Kim Lee <kim@example.com>");
        d.subject = QStringLiteral("Lunch on Friday");
        d.body = QStringLiteral("Are we still on for Friday?\n");
        ComposeWindow::open(d);
    } else if (what.startsWith(QLatin1String("reply:"))) {
        reply(what.mid(6).toInt());
    } else if (what == QLatin1String("accounts")) {
        showAccounts();
    } else if (what == QLatin1String("newaccount")) {
        AccountsWindow::instance()->startNew();
    } else if (what == QLatin1String("getmail")) {
        getMail();
    } else if (what == QLatin1String("delete")) {
        deleteMessages();
    } else if (what == QLatin1String("junk")) {
        junkMessages();
    } else if (what.startsWith(QLatin1String("move:"))) {
        const QList<Ref> sel = selectedMessages();
        if (!sel.isEmpty())
            moveMessages(sel.first().account, what.mid(5).toUtf8());
    } else if (what.startsWith(QLatin1String("flag"))) {
        markMessages("\\Flagged", -1);
    } else if (what == QLatin1String("sendtest")) {
        if (Account *a = Accounts::instance().all().value(0)) {
            Mime::Outgoing m;
            m.to = {Mime::Address{QStringLiteral("Sam Rivera"), QStringLiteral("sam@example.org")}};
            m.subject = QStringLiteral("Re: Lunch on Friday? — ünïcödé");
            m.text = QStringLiteral("Friday works.\n.\nA line with a dot above.\n");
            m.attachments = {Mime::Attachment{QStringLiteral("hello.txt"), "text/plain", QByteArray(), "hello\n", false}};
            a->send(m, [this](bool ok, const QString &err) { bottomBar(24)->setText(ok ? QStringLiteral("SENT OK") : err); });
        }
    } else if (what == QLatin1String("todo")) {
        m_source = QStringLiteral("todo");
        fillSources();
        fillList();
    } else if (what.startsWith(QLatin1String("note:"))) {
        const int i = what.mid(5).toInt();
        if (i < m_list->topLevelItemCount()) {
            m_list->clearSelection();
            m_list->setCurrentItem(m_list->topLevelItem(i));
        }
    } else if (what.startsWith(QLatin1String("folder:"))) {
        m_source = what;
        fillSources();
        fillList();
    } else if (what.startsWith(QLatin1String("search:"))) {
        m_search->edit()->setText(what.mid(7));
    } else if (what == QLatin1String("fonts")) {
        m_paper->setFocus();
        NotesUi::showFonts();
    } else if (what == QLatin1String("colors")) {
        m_paper->setFocus();
        NotesUi::showColors();
    } else if (what == QLatin1String("window")) {
        openInWindow(selectedNotes().value(0));
    } else if (what == QLatin1String("focus")) {
        m_paper->setFocus();
    }
}

NoteWindow *NoteWindow::open(const QString &id)
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *nw = qobject_cast<NoteWindow *>(w); nw && nw->noteId() == id) {
            nw->show();
            nw->raise();
            nw->activateWindow();
            return nw;
        }
    auto *w = new NoteWindow(id);
    w->show();
    w->raise();
    w->activateWindow();
    return w;
}

NoteWindow::NoteWindow(const QString &id)
{
    setAttribute(Qt::WA_DeleteOnClose);
    m_paper = new Paper;
    m_paper->setNote(id);
    setCentralWidget(m_paper);
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    auto add = [&](const QString &icon, const QString &label, const std::function<void()> &fn) {
        tl->addWidget(NotesUi::toolButton(NotesUi::icon(icon), label, this, fn));
    };
    add(QStringLiteral("delete"), tr("Delete"), [this] {
        const QString nid = m_paper->noteId();
        m_paper->setNote(QString());
        Store::instance().removeNote(nid);
        close();
    });
    tl->addSpacing(10);
    add(QStringLiteral("todo"), tr("To Do"), [this] { m_paper->toggleToDo(); });
    add(QStringLiteral("attach"), tr("Attach"), [this] {
        const QStringList files = Aqua::getOpenFileNames(this, tr("Attach File"), QDir::homePath());
        if (!files.isEmpty())
            m_paper->attachFiles(files);
    });
    add(QStringLiteral("fonts"), tr("Fonts"), [] { NotesUi::showFonts(); });
    add(QStringLiteral("colors"), tr("Colors"), [] { NotesUi::showColors(); });
    tl->addStretch();
    add(QStringLiteral("send"), tr("Send"), [this] { NotesUi::sendByMail(m_paper, this); });
    titleBar()->setToolbarVisible(true);

    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = tr("Mail");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix Mail\nDrawn after Mail 4 for Mac OS X 10.6");
    info.icon = QApplication::windowIcon();
    addAppMenu(bar, this, info);
    QMenu *file = bar->addMenu(tr("File"));
    file->addAction(tr("New Note"), QKeySequence::New, this, [] {
        MailWindow::instance()->show();
        MailWindow::instance()->raise();
        MailWindow::instance()->newNote();
    });
    file->addSeparator();
    file->addAction(tr("Close"), QKeySequence::Close, this, [this] { close(); });
    file->addAction(tr("Export…"), QKeySequence(QStringLiteral("Ctrl+Shift+S")), this, [this] { NotesUi::exportNote(m_paper, this); });
    file->addSeparator();
    file->addAction(tr("Print…"), QKeySequence::Print, this, [this] { NotesUi::print(m_paper, this); });
    for (QAction *a : file->actions())
        addAction(a);
    NotesUi::addEditFormatMenus(bar, this, [this] { return m_paper; });
    addWindowMenu(bar, this);
    addHelpMenu(bar, tr("Mail"), NotesUi::helpHtml());
    publishMenus();

    auto retitle = [this] {
        const Note *n = Store::instance().note(m_paper->noteId());
        if (!n) {
            close();
            return;
        }
        setTitle(n->title);
    };
    connect(&Store::instance(), &Store::changed, this, retitle);
    retitle();
    restoreFrame(QStringLiteral("NoteWindow"), QSize(520, 560));
    m_paper->setFocus();
}

QString NoteWindow::noteId() const
{
    return m_paper->noteId();
}

void NoteWindow::closeEvent(QCloseEvent *e)
{
    m_paper->save();
    saveFrame(QStringLiteral("NoteWindow"));
    Window::closeEvent(e);
}
