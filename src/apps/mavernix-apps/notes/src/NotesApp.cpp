#include "NotesApp.h"
#include "AquaFileDialog.h"
#include "Store.h"

#include "AquaArt.h"
#include "AquaApp.h"
#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QMouseEvent>
#include <QPushButton>
#include <QRandomGenerator>
#include <cmath>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QTextTable>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <QVBoxLayout>

using namespace Aqua;

static const int IdRole = Qt::UserRole;
static const int SubRole = Qt::UserRole + 1;
static const int DateRole = Qt::UserRole + 2;

static bool mojave() { return Theme::mojave(); }
static bool lion() { return Theme::mountainLion(); }

static QFont noteFont()
{
    if (lion()) {
        static const QString hand = firstInstalled({QStringLiteral("Noteworthy"), QStringLiteral("Marker Felt"),
                                                    QStringLiteral("Chalkboard SE"), QStringLiteral("Chalkboard"),
                                                    QStringLiteral("Comic Neue"), QStringLiteral("Purisa"),
                                                    QStringLiteral("Comic Sans MS"), QStringLiteral("Comic Relief")},
                                                   Theme::family());
        QFont f(hand);
        f.setPixelSize(16);
        return f;
    }
    static const QString helv = firstInstalled({QStringLiteral("Helvetica Neue"), QStringLiteral("Helvetica"),
                                                QStringLiteral("Nimbus Sans"), QStringLiteral("Liberation Sans")},
                                               Theme::family());
    QFont f(mojave() ? Theme::family() : helv);
    f.setPixelSize(14);
    return f;
}

static QPixmap paperTile()
{
    const bool dark = Theme::dark();
    if (!dark && !mojave()) {
        const QString p = Theme::assetPath(QStringLiteral("aqua/art/%1-paper@2x.png").arg(lion() ? QStringLiteral("ml") : QStringLiteral("mav")));
        QPixmap art = p.isEmpty() ? QPixmap() : QPixmap(p);
        if (!art.isNull()) {
            art.setDevicePixelRatio(2);
            return art;
        }
    }
    const QColor base = mojave() ? (dark ? QColor(40, 40, 42) : QColor(248, 249, 246)) : lion() ? (dark ? QColor(58, 54, 38) : QColor(240, 233, 170)) : dark ? QColor(48, 47, 44) : QColor(241, 239, 226);
    QImage img(128, 128, QImage::Format_RGB32);
    QRandomGenerator rng(7);
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const int d = int(rng.bounded(7)) - 3;
            img.setPixel(x, y, qRgb(qBound(0, base.red() + d, 255), qBound(0, base.green() + d, 255), qBound(0, base.blue() + d, 255)));
        }
    return QPixmap::fromImage(img);
}

static QString shortTime(const QTime &t)
{
    QString f = QLocale().timeFormat(QLocale::ShortFormat);
    f.remove(QStringLiteral(":ss")).remove(QStringLiteral(".ss"));
    return QLocale().toString(t, f);
}

static QString shortDate(const QDateTime &d, bool timeToday)
{
    const QDate today = QDate::currentDate();
    if (d.date() == today)
        return timeToday ? shortTime(d.time()) : QApplication::translate("Notes", "Today");
    if (d.date() == today.addDays(-1))
        return QApplication::translate("Notes", "Yesterday");
    if (d.date().daysTo(today) < 7)
        return QLocale().dayName(d.date().dayOfWeek());
    return QLocale().toString(d.date(), QLocale::ShortFormat);
}

namespace {
class RuledList : public QListView {
protected:
    void paintEvent(QPaintEvent *e) override
    {
        if (lion()) {
            QPainter p(viewport());
            const QColor dot = Theme::dark() ? QColor(86, 86, 88) : QColor(165, 164, 163);
            auto rule = [&](int y) {
                for (int x = 0; x < viewport()->width(); x += 2)
                    p.fillRect(QRect(x, y, 1, 1), dot);
            };
            const int pitch = 37;
            int y = -1;
            for (int i = 0; i < model()->rowCount(); ++i) {
                const QRect r = visualRect(model()->index(i, 0));
                if (r.isValid())
                    y = r.bottom();
            }
            if (y < 0)
                y = -1 - (verticalScrollBar()->value() % pitch);
            for (y += pitch; y < viewport()->height(); y += pitch)
                rule(y);
            for (int i = 0; i < model()->rowCount(); ++i) {
                const QRect r = visualRect(model()->index(i, 0));
                if (r.isValid() && r.bottom() >= 0 && r.top() < viewport()->height())
                    rule(r.bottom());
            }
        }
        QListView::paintEvent(e);
    }
};

class NoteDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(200, mojave() ? 56 : lion() ? 37 : 37);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        const Colors &c = Theme::c();
        const bool sel = opt.state & QStyle::State_Selected;
        const bool focus = opt.state & QStyle::State_HasFocus || (opt.widget && opt.widget->hasFocus());
        const QRect r = opt.rect;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QString title = idx.data(Qt::DisplayRole).toString();
        const QString date = idx.data(DateRole).toString();
        const QString sub = idx.data(SubRole).toString();
        if (mojave()) {
            if (sel)
                p->fillRect(r, focus ? QColor(255, 200, 40, 70) : c.dark ? QColor(62, 62, 65) : QColor(226, 226, 226));
            else
                p->fillRect(QRect(r.left() + 24, r.bottom(), r.width() - 24, 1), c.dark ? QColor(56, 56, 59) : QColor(222, 222, 222));
            QFont tf = Theme::font(13, true);
            p->setFont(tf);
            p->setPen(c.dark ? QColor(232, 232, 234) : QColor(38, 38, 38));
            const QRect tr(r.left() + 24, r.top() + 8, r.width() - 36, 18);
            p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(tf).elidedText(title, Qt::ElideRight, tr.width()));
            QFont df = Theme::font(12, true);
            p->setFont(df);
            p->setPen(c.dark ? QColor(200, 200, 204) : QColor(68, 68, 69));
            const int dw = QFontMetrics(df).horizontalAdvance(date);
            p->drawText(QRect(r.left() + 24, r.top() + 28, dw, 18), Qt::AlignLeft | Qt::AlignVCenter, date);
            p->setFont(Theme::font(12));
            p->setPen(c.dark ? QColor(150, 150, 155) : QColor(128, 128, 128));
            const QRect sr(r.left() + 24 + dw + 8, r.top() + 28, r.width() - 36 - dw - 8, 18);
            p->drawText(sr, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(p->font()).elidedText(sub, Qt::ElideRight, sr.width()));
        } else if (lion()) {
            if (sel)
                p->fillRect(r.adjusted(0, 0, 0, -1), c.dark ? QColor(64, 64, 67) : QColor(225, 225, 226));
            QFont tf = noteFont();
            tf.setPixelSize(14);
            tf.setBold(true);
            p->setFont(tf);
            p->setPen(c.dark ? QColor(232, 232, 234) : QColor(25, 25, 25));
            const QRect tr(r.left() + 15, r.top() + 2, r.width() - 25, 19);
            p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(tf).elidedText(title, Qt::ElideRight, tr.width()));
            p->setFont(Theme::font(11));
            p->setPen(c.dark ? QColor(150, 150, 154) : QColor(140, 140, 140));
            p->drawText(QRect(r.left() + 15, r.top() + 20, r.width() - 25, 14), Qt::AlignLeft | Qt::AlignVCenter, date);
        } else {
            const bool dark = c.dark;
            if (sel)
                p->fillRect(r, dark ? QColor(70, 72, 76) : QColor(236, 236, 236));
            QFont tf = noteFont();
            tf.setPixelSize(13);
            tf.setBold(true);
            p->setFont(tf);
            p->setPen(sel ? (dark ? QColor(160, 185, 225) : QColor(108, 128, 162)) : (dark ? QColor(230, 230, 230) : QColor(30, 30, 30)));
            const QRect tr(r.left() + 25, r.top() + 3, r.width() - 40, 18);
            p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(tf).elidedText(title, Qt::ElideRight, tr.width()));
            QFont df = noteFont();
            df.setPixelSize(11);
            p->setFont(df);
            p->setPen(dark ? QColor(150, 150, 150) : QColor(128, 128, 128));
            p->drawText(QRect(r.left() + 25, r.top() + 20, r.width() - 40, 14), Qt::AlignLeft | Qt::AlignVCenter, date);
            if (!sel) {
                p->setRenderHint(QPainter::Antialiasing, false);
                p->setPen(QPen(dark ? QColor(90, 90, 90) : QColor(175, 175, 175), 1, Qt::DotLine));
                p->drawLine(QPoint(r.left() + 25, r.bottom()), QPoint(r.right() - 18, r.bottom()));
            }
        }
        p->restore();
    }
};

Segmented *toolGlyph(const Segmented::Glyph &g, const QString &tip, int width = 36)
{
    auto *s = new Segmented(Segmented::Momentary);
    if (Theme::mojave() && width == 36)
        width = 39;
    s->addSegment(g, width);
    s->setSegmentToolTip(0, tip);
    return s;
}

void penFor(QPainter &p, const QColor &c, qreal w = 1.3)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
}
}

NotePaper::NotePaper(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(mojave() ? 24 : lion() ? 22 : 20, lion() ? 18 : 14, 24, 10);
    v->setSpacing(6);
    m_date = new QLabel;
    m_date->setAlignment(mojave() ? Qt::AlignCenter : Qt::AlignRight);
    m_date->setFont(mojave() ? Theme::font(12) : [] { QFont f = noteFont(); f.setPixelSize(14); return f; }());
    v->addWidget(m_date);
    m_edit = new QTextEdit;
    m_edit->setFrameShape(QFrame::NoFrame);
    m_edit->setAcceptRichText(true);
    m_edit->viewport()->setAutoFillBackground(false);
    m_edit->setAutoFillBackground(false);
    m_edit->document()->setDefaultFont(noteFont());
    m_edit->document()->setDocumentMargin(2);
    applyColors();
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        applyColors();
        update();
    });
    if (lion())
        connect(m_edit->verticalScrollBar(), &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    if (lion())
        connect(m_edit->document()->documentLayout(), &QAbstractTextDocumentLayout::update, this, qOverload<>(&QWidget::update));
    v->addWidget(m_edit, 1);
    m_bottom = new QWidget;
    auto *h = new QHBoxLayout(m_bottom);
    h->setContentsMargins(0, 0, 0, 0);
    v->addWidget(m_bottom);
    m_bottom->setVisible(!mojave());
}

void NotePaper::applyColors()
{
    const bool dark = Theme::dark();
    QPalette dp = m_date->palette();
    dp.setColor(QPalette::WindowText, mojave() ? (dark ? QColor(140, 140, 145) : QColor(140, 140, 140)) : lion() ? (dark ? QColor(222, 140, 110) : QColor(196, 108, 84)) : QColor(150, 150, 150));
    m_date->setPalette(dp);
    QPalette ep = m_edit->palette();
    ep.setColor(QPalette::Base, Qt::transparent);
    ep.setColor(QPalette::Text, mojave() ? (dark ? QColor(223, 223, 225) : QColor(38, 38, 38)) : lion() ? (dark ? QColor(236, 228, 200) : QColor(35, 28, 20)) : dark ? QColor(230, 230, 230) : QColor(20, 20, 20));
    m_edit->setPalette(ep);
}

void NotePaper::setDate(const QDateTime &d)
{
    if (!d.isValid()) {
        m_date->clear();
        return;
    }
    if (mojave())
        m_date->setText(QLocale().toString(d.date(), QStringLiteral("MMMM d, yyyy")) + tr(" at ")
                        + shortTime(d.time()));
    else
        m_date->setText(QLocale().toString(d.date(), QStringLiteral("MMM d")) + QStringLiteral(", ")
                        + shortTime(d.time()));
}

void NotePaper::paintEvent(QPaintEvent *)
{
    static QPixmap tile;
    static bool tileMoj = false, tileDark = false;
    if (tile.isNull() || tileMoj != mojave() || tileDark != Theme::dark()) {
        tile = paperTile();
        tileMoj = mojave();
        tileDark = Theme::dark();
    }
    QPainter p(this);
    p.drawTiledPixmap(rect(), tile);
    if (!lion())
        return;
    const QRect er = m_edit->geometry();
    const QPoint origin = m_edit->viewport()->mapTo(this, QPoint(0, 0));
    const int scroll = m_edit->verticalScrollBar()->value();
    QTextDocument *doc = m_edit->document();
    QAbstractTextDocumentLayout *layout = doc->documentLayout();
    qreal step = QFontMetricsF(doc->defaultFont()).lineSpacing();
    qreal y = 0;
    QList<qreal> rules;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QRectF br = layout->blockBoundingRect(b);
        QTextLayout *tl = b.layout();
        for (int i = 0; tl && i < tl->lineCount(); ++i) {
            const QTextLine line = tl->lineAt(i);
            y = br.top() + line.y() + line.height();
            step = line.height();
            rules << y;
        }
    }
    if (rules.isEmpty())
        y = doc->documentMargin() + step;
    for (qreal ny = y + step; origin.y() + ny - scroll < height(); ny += step)
        rules << ny;
    p.setPen(QPen(Theme::dark() ? QColor(92, 86, 60) : QColor(204, 198, 150), 1));
    for (qreal r : std::as_const(rules)) {
        const qreal py = std::floor(origin.y() + r - scroll + 2) + 0.5;
        if (py > er.top() && py < height())
            p.drawLine(QPointF(0, py), QPointF(width(), py));
    }
    static const QPixmap torn = [] {
        const QString tp = Theme::assetPath(QStringLiteral("notes/ml-torn@2x.png"));
        QPixmap pm = tp.isEmpty() ? QPixmap() : QPixmap(tp);
        pm.setDevicePixelRatio(2);
        return pm;
    }();
    if (!Theme::dark())
        p.drawTiledPixmap(QRectF(0, 0, width(), torn.height() / 2.0), torn);
    else
    {
        QImage t = torn.toImage();
        QPainter tp(&t);
        tp.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        tp.fillRect(t.rect(), QColor(30, 28, 22, 170));
        tp.end();
        QPixmap dt = QPixmap::fromImage(t);
        dt.setDevicePixelRatio(2);
        p.drawTiledPixmap(QRectF(0, 0, width(), torn.height() / 2.0), dt);
    }
}

NotesWindow *NotesWindow::instance()
{
    static QPointer<NotesWindow> w;
    if (!w)
        w = new NotesWindow;
    return w;
}

NotesWindow::NotesWindow()
{
    m_moj = mojave();
    m_design = int(Theme::design());
    const bool ml = lion();
    setTitle(tr("Notes"));
    if (ml) {
        titleBar()->setBackground(
            [](QPainter &p, const QRectF &r, bool active) {
                static const QPixmap hide = [] {
                    const QString lp = Theme::assetPath(QStringLiteral("notes/ml-leather@2x.png"));
                    QPixmap pm = lp.isEmpty() ? QPixmap() : QPixmap(lp);
                    pm.setDevicePixelRatio(2);
                    return pm;
                }();
                const qreal h = hide.height() / 2.0;
                p.save();
                p.translate(r.topLeft());
                p.scale(1, r.height() / h);
                p.drawTiledPixmap(QRectF(0, 0, r.width(), h), hide);
                p.restore();
                if (Theme::dark())
                    p.fillRect(r, QColor(0, 0, 0, 80));
                if (!active)
                    p.fillRect(r, Theme::dark() ? QColor(40, 40, 42, 110) : QColor(200, 190, 185, 110));
            },
            QColor(250, 240, 230));
    }
    Store &store = Store::instance();

    m_folderPane = new QWidget;
    auto *fv = new QVBoxLayout(m_folderPane);
    fv->setContentsMargins(0, 0, 0, 0);
    fv->setSpacing(0);
    m_folders = new SourceList;
    m_folders->setContextMenuPolicy(Qt::CustomContextMenu);
    fv->addWidget(m_folders, 1);
    if (m_moj) {
        m_folders->setItemHeight(24);
        m_folders->setItemInset(20);
        m_folders->setFontSize(13);
    }
    auto *newFolderBtn = new QPushButton(m_moj ? tr("  New Folder") : tr("New Folder"));
    newFolderBtn->setFlat(true);
    newFolderBtn->setCursor(Qt::PointingHandCursor);
    newFolderBtn->setIcon([] {
        QPixmap pm(32, 32);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::dark() ? QColor(170, 170, 174) : QColor(120, 120, 120));
        p.drawEllipse(QRectF(2, 2, 28, 28));
        p.setBrush(mojave() && Theme::dark() ? QColor(44, 45, 48) : mojave() ? QColor(236, 236, 235) : Qt::white);
        p.drawRect(QRectF(14.5, 8, 3, 16));
        p.drawRect(QRectF(8, 14.5, 16, 3));
        p.end();
        pm.setDevicePixelRatio(2);
        return QIcon(pm);
    }());
    newFolderBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; text-align: left; padding: 8px 12px; color: %1; }")
                                    .arg(Theme::dark() ? QStringLiteral("#c8c8cc") : QStringLiteral("#606060")));
    fv->addWidget(newFolderBtn);
    if (ml) {
        newFolderBtn->hide();
        m_folders->setPlainGroupTitles(true);
        m_folders->setSelectionText(QColor(190, 96, 60));
        m_folders->setGroupHeights(33, 30);
    }
    connect(newFolderBtn, &QPushButton::clicked, this, &NotesWindow::newFolder);

    auto *listPane = new QWidget;
    auto *lv = new QVBoxLayout(listPane);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);
    m_search = new SearchField;
    m_search->setPlaceholder(m_moj ? tr("Search") : QString());
    if (!m_moj) {
        auto *sw = new QWidget;
        auto *sh = new QHBoxLayout(sw);
        sh->setContentsMargins(ml ? 14 : 17, ml ? 10 : 15, ml ? 14 : 20, 8);
        sh->addWidget(m_search);
        lv->addWidget(sw);
    }
    m_model = new QStandardItemModel(this);
    m_list = new RuledList;
    m_list->setModel(m_model);
    m_list->setItemDelegate(new NoteDelegate(m_list));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->installEventFilter(this);
    Segmented *lionPlus = nullptr;
    QFrame *box = nullptr;
    if (ml) {
        box = new QFrame;
        box->setFrameShape(QFrame::Box);
        box->setObjectName(QStringLiteral("notesBox"));
        auto *bv = new QVBoxLayout(box);
        bv->setContentsMargins(1, 1, 1, 1);
        bv->addWidget(m_list);
        m_list->setStyleSheet(QStringLiteral("QListView { background: transparent; border: none; }"));
        m_list->viewport()->setAutoFillBackground(false);
        auto *bw = new QWidget;
        auto *bwl = new QVBoxLayout(bw);
        bwl->setContentsMargins(14, 0, 14, 0);
        bwl->addWidget(box);
        lv->addWidget(bw, 1);
        auto *foot = new QWidget;
        auto *fh = new QHBoxLayout(foot);
        fh->setContentsMargins(12, 8, 14, 10);
        lionPlus = toolGlyph(Aqua::artGlyph(QStringLiteral("ml-add"), [](QPainter &p, const QRectF &r, const QColor &c) {
            penFor(p, c, 1.6);
            const QPointF m = r.center();
            p.drawLine(m + QPointF(-5, 0), m + QPointF(5, 0));
            p.drawLine(m + QPointF(0, -5), m + QPointF(0, 5));
        }), tr("New Note"), 27);
        lionPlus->setProperty("aquaWhite", true);
        fh->addWidget(lionPlus);
        fh->addStretch();
        auto *views = new Segmented(Segmented::SelectOne);
        auto paneGlyph = [](bool folders) {
            return [folders](QPainter &p, const QRectF &r, const QColor &c) {
                penFor(p, c, 1);
                const QRectF b(r.center().x() - 7.5, r.center().y() - 5.5, 15, 11);
                p.drawRect(b);
                const qreal split = folders ? b.left() + 5 : b.right() - 6;
                p.drawLine(QPointF(split, b.top()), QPointF(split, b.bottom()));
                for (int i = 0; i < 3; ++i) {
                    const qreal y = b.top() + 3 + i * 2.5;
                    p.drawLine(QPointF(folders ? b.left() + 1.5 : b.left() + 2, y), QPointF(folders ? split - 1.5 : split - 2, y));
                }
            };
        };
        views->addSegment(Aqua::artGlyph(QStringLiteral("ml-3col"), paneGlyph(true)), 32);
        views->addSegment(Aqua::artGlyph(QStringLiteral("ml-2col"), paneGlyph(false)), 32);
        views->setProperty("aquaWhite", true);
        views->setSegmentToolTip(0, tr("Show Folders"));
        views->setSegmentToolTip(1, tr("Hide Folders"));
        views->setSelected(QSettings().value(QStringLiteral("ShowFolders"), true).toBool() ? 0 : 1);
        connect(views, &Segmented::clicked, this, [this](int seg) { setFoldersShown(seg == 0); });
        fh->addWidget(views);
        lv->addWidget(foot);
        connect(lionPlus, &Segmented::clicked, this, &NotesWindow::newNote);
    } else {
        lv->addWidget(m_list, 1);
    }
    auto paintPanes = [this, listPane, box] {
        if (box) {
            const bool d = Theme::dark();
            box->setStyleSheet(d ? QStringLiteral("QFrame#notesBox { border: 1px solid #4a4a4d; background: #2b2b2d; }")
                                 : QStringLiteral("QFrame#notesBox { border: 1px solid #c0bfbe; background: #f0eeed; }"));
            m_folders->setBackground(d ? QColor(42, 42, 44) : QColor(232, 231, 230));
            m_folders->viewport()->update();
        }
        const bool moj = mojave();
        QPalette pal = m_list->palette();
        const QColor bg = moj ? (Theme::dark() ? QColor(36, 37, 39) : QColor(248, 249, 246)) : lion() ? QColor(Qt::transparent) : Theme::dark() ? Theme::c().listBase : QColor(250, 250, 250);
        pal.setColor(QPalette::Base, bg);
        pal.setColor(QPalette::Window, bg);
        m_list->setPalette(pal);
        if (lion())
            pal.setColor(QPalette::Window, Theme::dark() ? QColor(50, 50, 52) : QColor(240, 238, 237));
        listPane->setAutoFillBackground(true);
        listPane->setPalette(pal);
    };
    paintPanes();
    connect(&Theme::instance(), &Theme::changed, this, paintPanes);

    m_paper = new NotePaper;
    m_paper->editor()->installEventFilter(this);
    m_paper->editor()->viewport()->installEventFilter(this);

    auto *split = new QSplitter;
    split->setHandleWidth(1);
    split->addWidget(m_folderPane);
    split->addWidget(listPane);
    split->addWidget(m_paper);
    split->setStretchFactor(2, 1);
    split->setCollapsible(2, false);
    split->setSizes({m_moj ? 165 : ml ? 150 : 180, m_moj ? 270 : ml ? 234 : 242, 560});
    m_split = split;
    m_listPane = listPane;
    setCentralWidget(split);
    if (!m_moj)
        m_search->edit()->setFocusPolicy(Qt::ClickFocus);

    if (m_moj) {
        buildToolbar();
        titleBar()->setToolbarVisible(true);
        titleBar()->setCompact(true);
        connect(split, &QSplitter::splitterMoved, this, [this] { QTimer::singleShot(0, this, &NotesWindow::alignToolbar); });
        split->installEventFilter(this);
        QTimer::singleShot(0, this, &NotesWindow::alignToolbar);
    } else if (ml) {
        titleBar()->setToolbarVisible(false);
        auto *row = static_cast<QHBoxLayout *>(m_paper->bottomRow()->layout());
        const QColor brown(178, 92, 62);
        auto flat = [this](const QIcon &icon, const QString &tip) {
            auto *b = new QToolButton;
            b->setAutoRaise(true);
            b->setIcon(icon);
            b->setIconSize(QSize(18, 18));
            b->setToolTip(tip);
            b->setStyleSheet(QStringLiteral("QToolButton { border: none; background: transparent; }"));
            return b;
        };
        auto drawn = [brown](const std::function<void(QPainter &)> &fn) {
            QPixmap pm(36, 36);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.scale(2, 2);
            penFor(p, brown, 1.3);
            fn(p);
            p.end();
            pm.setDevicePixelRatio(2);
            return QIcon(pm);
        };
        const QIcon trashArt = Aqua::artIcon(QStringLiteral("ml-trash")), shareArt = Aqua::artIcon(QStringLiteral("ml-share"));
        QToolButton *trash = flat(!trashArt.isNull() ? trashArt : drawn([](QPainter &p) {
            p.drawLine(QPointF(3, 4.5), QPointF(15, 4.5));
            p.drawPolyline(QPolygonF{QPointF(7, 4.5), QPointF(7, 2.5), QPointF(11, 2.5), QPointF(11, 4.5)});
            p.drawPolyline(QPolygonF{QPointF(4.5, 4.5), QPointF(5.3, 16), QPointF(12.7, 16), QPointF(13.5, 4.5)});
            for (qreal x : {7.0, 9.0, 11.0})
                p.drawLine(QPointF(x, 7), QPointF(x, 13.5));
        }), tr("Delete Note"));
        QToolButton *share = flat(!shareArt.isNull() ? shareArt : drawn([](QPainter &p) {
            p.drawPolyline(QPolygonF{QPointF(9, 6), QPointF(3, 6), QPointF(3, 15), QPointF(13, 15), QPointF(13, 10)});
            QPainterPath a;
            a.moveTo(6, 12);
            a.quadTo(7, 5, 15, 4.5);
            p.drawPath(a);
            p.drawPolyline(QPolygonF{QPointF(12, 2), QPointF(15, 4.5), QPointF(12.5, 7.5)});
        }), tr("Share"));
        row->addStretch(1);
        row->addWidget(trash);
        row->addSpacing(24);
        row->addWidget(share);
        row->addStretch(1);
        connect(trash, &QToolButton::clicked, this, &NotesWindow::deleteNote);
        connect(share, &QToolButton::clicked, this, [this, share] { shareMenu(share->mapToGlobal(QPoint(0, share->height()))); });
    } else {
        titleBar()->setToolbarVisible(false);
        auto *row = static_cast<QHBoxLayout *>(m_paper->bottomRow()->layout());
        auto *plus = toolGlyph(Aqua::artGlyph(QStringLiteral("mav-add"), [](QPainter &p, const QRectF &r, const QColor &c) {
            penFor(p, c, 1.6);
            const QPointF m = r.center();
            p.drawLine(m + QPointF(-5, 0), m + QPointF(5, 0));
            p.drawLine(m + QPointF(0, -5), m + QPointF(0, 5));
        }), tr("New Note"), 27);
        auto *share = toolGlyph([](QPainter &p, const QRectF &r, const QColor &c) {
            penFor(p, c, 1.3);
            const QPointF m = r.center();
            p.drawRect(QRectF(m.x() - 7, m.y() - 3, 12, 9));
            QPainterPath arrow;
            arrow.moveTo(m + QPointF(-2, 2));
            arrow.quadTo(m + QPointF(-1, -5), m + QPointF(7, -5));
            p.drawPath(arrow);
            p.drawLine(m + QPointF(4, -8), m + QPointF(7, -5));
            p.drawLine(m + QPointF(4, -2), m + QPointF(7, -5));
        }, tr("Share"), 36);
        row->addWidget(plus);
        row->addStretch(1);
        row->addWidget(share);
        connect(plus, &Segmented::clicked, this, &NotesWindow::newNote);
        connect(share, &Segmented::clicked, this, [this, share] { shareMenu(share->mapToGlobal(QPoint(0, share->height()))); });
    }
    setFoldersShown(QSettings().value(QStringLiteral("ShowFolders"), m_moj || ml).toBool());

    m_save = new QTimer(this);
    m_save->setSingleShot(true);
    m_save->setInterval(500);
    connect(m_save, &QTimer::timeout, this, &NotesWindow::saveNow);
    connect(m_paper->editor(), &QTextEdit::textChanged, this, [this] {
        if (m_loading)
            return;
        formatHeading();
        m_save->start();
    });

    connect(m_folders->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &idx) {
        if (m_filling || !idx.data(IdRole).isValid())
            return;
        saveNow();
        m_folder = idx.data(IdRole).toString();
        fillList();
    });
    connect(m_folders, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QString f = m_folders->indexAt(pos).data(IdRole).toString();
        QMenu menu(this);
        menu.addAction(tr("New Folder"), this, &NotesWindow::newFolder);
        if (!f.isEmpty()) {
            m_folder = f;
            menu.addAction(tr("Rename Folder"), this, &NotesWindow::renameFolder);
            menu.addAction(tr("Delete Folder"), this, &NotesWindow::deleteFolder)->setEnabled(Store::instance().folders().size() > 1);
        }
        menu.exec(m_folders->viewport()->mapToGlobal(pos));
    });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &idx) {
        if (m_filling)
            return;
        const QString id = idx.data(IdRole).toString();
        if (id == m_note && !id.isEmpty() && Store::instance().note(id))
            return;
        saveNow();
        showNote(id);
    });
    connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QMenu menu(this);
        menu.addAction(tr("New Note"), this, &NotesWindow::newNote);
        if (m_list->indexAt(pos).isValid()) {
            menu.addAction(tr("Delete"), this, &NotesWindow::deleteNote);
            QMenu *move = menu.addMenu(tr("Move To"));
            for (const QString &f : Store::instance().folders())
                move->addAction(f, this, [this, f] {
                    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes())
                        Store::instance().moveNote(i.data(IdRole).toString(), f);
                });
            menu.addSeparator();
            menu.addAction(tr("Share"), this, [this, pos] { shareMenu(m_list->viewport()->mapToGlobal(pos)); });
        }
        menu.exec(m_list->viewport()->mapToGlobal(pos));
    });
    connect(m_search, &SearchField::textChanged, this, [this] { fillList(); });
    connect(&store, &Store::changed, this, [this] {
        fillFolders();
        fillList();
    });
    connect(&store, &Store::noteChanged, this, [this](const QString &id) {
        if (id == m_note && !m_paper->editor()->hasFocus())
            showNote(id);
    });

    buildMenus();
    publishMenus();
    restoreFrame(QStringLiteral("Window"), m_moj ? QSize(1000, 640) : ml ? QSize(740, 440) : QSize(730, 545));
    fillFolders();
    fillList();
    if (m_model->rowCount())
        m_list->setCurrentIndex(m_model->index(0, 0));
    else
        showNote(QString());

    connect(&Theme::instance(), &Theme::designChanged, this, [this] {
        if (m_design == int(Theme::design()))
            return;
        saveNow();
        const QString note = m_note;
        hide();
        deleteLater();
        QTimer::singleShot(0, qApp, [note] {
            NotesWindow *w = NotesWindow::instance();
            w->show();
            w->selectNote(note);
        });
    });
}

void NotesWindow::alignToolbar()
{
    if (!m_tbLead || !m_split || !m_tbFirst->isVisible())
        return;
    const int origin = m_split->mapTo(this, QPoint(0, 0)).x();
    const int folders = m_folderPane->isVisible() ? m_folderPane->width() + m_split->handleWidth() : 0;
    const int leadTarget = origin + qMax(68 + 8, folders + 3);
    const int firstX = m_tbFirst->mapTo(this, QPoint(0, 0)).x() + 1;
    const int lead = qMax(0, m_tbLead->width() + leadTarget - firstX);
    const int listRight = m_listPane->mapTo(this, QPoint(m_listPane->width(), 0)).x() + m_split->handleWidth();
    const int midX = m_tbMid->mapTo(this, QPoint(0, 0)).x() + 1 + (lead - m_tbLead->width());
    const int gap = qMax(12, m_tbGap->width() + listRight + 4 - midX);
    if (lead != m_tbLead->width())
        m_tbLead->setFixedWidth(lead);
    if (gap != m_tbGap->width())
        m_tbGap->setFixedWidth(gap);
}

void NotesWindow::buildToolbar()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->setSpacing(Theme::mojave() ? 3 : 8);
    const QColor none;
    const auto art = [](const char *name, const Segmented::Glyph &drawn) {
        return Theme::mojave() ? Aqua::artGlyph(QStringLiteral("moj-") + QLatin1String(name), drawn) : drawn;
    };
    auto sidebar = toolGlyph(art("sidebar", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.2);
        const QRectF b(r.center().x() - 8, r.center().y() - 6, 16, 12);
        p.drawRoundedRect(b, 1.5, 1.5);
        p.drawLine(QPointF(b.left() + 5, b.top()), QPointF(b.left() + 5, b.bottom()));
        for (int i = 0; i < 3; ++i)
            p.drawLine(QPointF(b.left() + 1.8, b.top() + 3 + i * 2.5), QPointF(b.left() + 3.2, b.top() + 3 + i * 2.5));
    }), tr("Show Folders"));
    auto attachments = toolGlyph(art("attachments", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.1);
        const QPointF m = r.center();
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x)
                p.drawRoundedRect(QRectF(m.x() - 7 + x * 8, m.y() - 6 + y * 7, 6, 5), 1, 1);
    }), tr("Attachments"));
    auto trash = toolGlyph(art("trash", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.2);
        const QPointF m = r.center();
        p.drawLine(m + QPointF(-6, -5), m + QPointF(6, -5));
        p.drawLine(m + QPointF(-2, -7), m + QPointF(2, -7));
        QPainterPath can;
        can.moveTo(m + QPointF(-5, -5));
        can.lineTo(m + QPointF(-4, 7));
        can.lineTo(m + QPointF(4, 7));
        can.lineTo(m + QPointF(5, -5));
        p.drawPath(can);
        for (int i = -1; i <= 1; ++i)
            p.drawLine(m + QPointF(i * 2, -2.5), m + QPointF(i * 2, 4.5));
    }), tr("Delete"));
    auto compose = toolGlyph(art("compose", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.2);
        const QPointF m = r.center();
        p.drawRoundedRect(QRectF(m.x() - 7, m.y() - 5, 12, 12), 1.5, 1.5);
        p.drawLine(m + QPointF(-1, 2), m + QPointF(7, -6));
        p.drawLine(m + QPointF(-2, 3), m + QPointF(-1, 2));
    }), tr("New Note"));
    Segmented::Glyph lockGlyph = art("lock", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.2);
        const QPointF m = r.center() + QPointF(-5, 0);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(m.x() - 5, m.y() - 1, 10, 8), 1.2, 1.2);
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(m.x() - 3.2, m.y() - 6, 6.4, 8), 0, 180 * 16);
        p.drawLine(m + QPointF(8, 0), m + QPointF(10, 2));
        p.drawLine(m + QPointF(10, 2), m + QPointF(12, 0));
    });
    if (Theme::mojave()) {
        lockGlyph = [g = lockGlyph](QPainter &p, const QRectF &r, const QColor &c) {
            g(p, r.translated(-5, 0), c);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF m(r.center().x() + 8, r.center().y() + 1);
            p.drawPolyline(QPolygonF{m + QPointF(-3, -1.5), m, m + QPointF(3, -1.5)});
            p.restore();
        };
    }
    auto lock = toolGlyph(lockGlyph, tr("Lock Note"), Theme::mojave() ? 39 : 42);
    lock->setSegmentEnabled(0, false);
    auto table = toolGlyph(art("table", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.1);
        const QRectF b(r.center().x() - 8, r.center().y() - 6, 16, 12);
        p.drawRect(b);
        p.drawLine(QPointF(b.left(), b.top() + 4), QPointF(b.right(), b.top() + 4));
        p.drawLine(QPointF(b.left(), b.top() + 8), QPointF(b.right(), b.top() + 8));
        p.drawLine(QPointF(b.left() + 5.3, b.top()), QPointF(b.left() + 5.3, b.bottom()));
        p.drawLine(QPointF(b.left() + 10.6, b.top()), QPointF(b.left() + 10.6, b.bottom()));
    }), tr("Table"));
    auto check = toolGlyph(art("check", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.2);
        const QPointF m = r.center();
        p.drawEllipse(m, 7, 7);
        p.drawPolyline(QPolygonF{m + QPointF(-3.5, 0.3), m + QPointF(-1, 3), m + QPointF(3.8, -2.8)});
    }), tr("Checklist"));
    auto format = toolGlyph(art("format", [](QPainter &p, const QRectF &r, const QColor &c) {
        p.setPen(c);
        p.setFont(Theme::font(15));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("Aa"));
    }), tr("Format"));
    auto photo = toolGlyph([](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.1);
        const QPointF m = r.center() + QPointF(-5, 0);
        p.drawRoundedRect(QRectF(m.x() - 7, m.y() - 5, 13, 10), 1.5, 1.5);
        p.drawPolyline(QPolygonF{m + QPointF(-6, 4), m + QPointF(-2, 0), m + QPointF(1, 3), m + QPointF(3, 1), m + QPointF(5, 4)});
        p.drawEllipse(m + QPointF(2.5, -2), 1.2, 1.2);
        p.drawLine(m + QPointF(9, 0), m + QPointF(11, 2));
        p.drawLine(m + QPointF(11, 2), m + QPointF(13, 0));
    }, tr("Add Photos or Files"), 42);
    auto people = toolGlyph(art("people", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.1);
        const QPointF m = r.center();
        p.drawEllipse(m + QPointF(-2, -3), 3, 3);
        p.drawArc(QRectF(m.x() - 7, m.y() + 1, 10, 9), 0, 180 * 16);
        p.drawEllipse(m + QPointF(5, 3), 3.5, 3.5);
        p.drawLine(m + QPointF(5, 1), m + QPointF(5, 5));
        p.drawLine(m + QPointF(3, 3), m + QPointF(7, 3));
    }), tr("Add People"));
    people->setSegmentEnabled(0, false);
    auto share = toolGlyph(art("share", [](QPainter &p, const QRectF &r, const QColor &c) {
        penFor(p, c, 1.2);
        const QPointF m = r.center();
        p.drawPolyline(QPolygonF{m + QPointF(-3, -2), m + QPointF(-6, -2), m + QPointF(-6, 8), m + QPointF(6, 8), m + QPointF(6, -2), m + QPointF(3, -2)});
        p.drawLine(m + QPointF(0, 3), m + QPointF(0, -8));
        p.drawLine(m + QPointF(-3, -5), m + QPointF(0, -8));
        p.drawLine(m + QPointF(3, -5), m + QPointF(0, -8));
    }), tr("Share"));

    m_tbLead = new QWidget;
    m_tbLead->setFixedWidth(68);
    tl->addWidget(m_tbLead);
    for (QWidget *w : {static_cast<QWidget *>(sidebar), static_cast<QWidget *>(attachments), static_cast<QWidget *>(trash),
                       static_cast<QWidget *>(compose)})
        tl->addWidget(w);
    m_tbGap = new QWidget;
    m_tbGap->setFixedWidth(40);
    tl->addWidget(m_tbGap);
    m_tbFirst = sidebar;
    m_tbMid = lock;
    for (QWidget *w : {static_cast<QWidget *>(lock), static_cast<QWidget *>(table), static_cast<QWidget *>(check),
                       static_cast<QWidget *>(format)})
        tl->addWidget(w);
    tl->addStretch(1);
    for (QWidget *w : {static_cast<QWidget *>(photo), static_cast<QWidget *>(people), static_cast<QWidget *>(share)})
        tl->addWidget(w);
    m_search->setParent(nullptr);
    m_search->setPreferredWidth(210);
    tl->addWidget(m_search);

    connect(sidebar, &Segmented::clicked, this, [this] { setFoldersShown(!m_folderPane->isVisible()); });
    connect(attachments, &Segmented::clicked, this, [this, attachments] {
        QMenu menu(this);
        for (const Note &n : Store::instance().notes()) {
            const QFileInfoList files = QDir(Store::instance().attachmentDir(n.id)).entryInfoList(QDir::Files);
            for (const QFileInfo &fi : files)
                menu.addAction(fi.fileName() + QStringLiteral(" — ") + n.title, this,
                               [p = fi.absoluteFilePath()] { QDesktopServices::openUrl(QUrl::fromLocalFile(p)); });
        }
        if (menu.isEmpty())
            menu.addAction(tr("No Attachments"))->setEnabled(false);
        menu.exec(attachments->mapToGlobal(QPoint(0, attachments->height())));
    });
    connect(trash, &Segmented::clicked, this, &NotesWindow::deleteNote);
    connect(compose, &Segmented::clicked, this, &NotesWindow::newNote);
    connect(table, &Segmented::clicked, this, &NotesWindow::insertTable);
    connect(check, &Segmented::clicked, this, &NotesWindow::insertChecklist);
    connect(format, &Segmented::clicked, this, [this, format] {
        QMenu menu(this);
        QTextEdit *e = m_paper->editor();
        auto size = [e](int px, bool bold) {
            QTextCursor c = e->textCursor();
            c.select(QTextCursor::BlockUnderCursor);
            QTextCharFormat f;
            f.setFontPointSize(0);
            QFont font = noteFont();
            font.setPixelSize(px);
            font.setBold(bold);
            f.setFont(font);
            c.mergeCharFormat(f);
        };
        menu.addAction(tr("Title"), this, [size] { size(24, true); });
        menu.addAction(tr("Heading"), this, [size] { size(18, true); });
        menu.addAction(tr("Body"), this, [size] { size(14, false); });
        menu.addSeparator();
        menu.addAction(tr("Bulleted List"), this, [e] { e->textCursor().createList(QTextListFormat::ListDisc); });
        menu.addAction(tr("Dashed List"), this, [e] {
            QTextListFormat f;
            f.setStyle(QTextListFormat::ListDisc);
            f.setNumberPrefix(QString());
            e->textCursor().createList(QTextListFormat::ListSquare);
        });
        menu.addAction(tr("Numbered List"), this, [e] { e->textCursor().createList(QTextListFormat::ListDecimal); });
        menu.exec(format->mapToGlobal(QPoint(0, format->height())));
    });
    connect(photo, &Segmented::clicked, this, &NotesWindow::insertPicture);
    connect(share, &Segmented::clicked, this, [this, share] { shareMenu(share->mapToGlobal(QPoint(0, share->height()))); });
    Q_UNUSED(none)
}

void NotesWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = tr("Notes");
    info.version = QApplication::applicationVersion();
    info.icon = QApplication::windowIcon();
    addAppMenu(bar, this, info);
    auto act = [this](QMenu *m, const QString &text, const QKeySequence &key, const std::function<void()> &fn) {
        QAction *a = m->addAction(text);
        a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    QMenu *file = bar->addMenu(tr("File"));
    act(file, tr("New Note"), QKeySequence::New, [this] { newNote(); });
    act(file, tr("New Folder"), QKeySequence(QStringLiteral("Ctrl+Shift+N")), [this] { newFolder(); });
    file->addSeparator();
    act(file, tr("Close"), QKeySequence::Close, [this] { close(); });
    file->addSeparator();
    act(file, tr("Export as PDF…"), QKeySequence(), [this] {
        const QString title = Store::instance().note(m_note) ? Store::instance().note(m_note)->title : tr("Note");
        const QString path = Aqua::getSaveFileName(this, tr("Export as PDF"), QDir::homePath() + QLatin1Char('/') + title + QStringLiteral(".pdf"),
                                                          tr("PDF (*.pdf)"));
        if (path.isEmpty())
            return;
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(path);
        m_paper->editor()->document()->print(&printer);
    });
    act(file, tr("Print…"), QKeySequence::Print, [this] { printNote(); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    QTextEdit *e = m_paper->editor();
    act(edit, tr("Undo"), QKeySequence::Undo, [e] { e->undo(); });
    act(edit, tr("Redo"), QKeySequence(QStringLiteral("Ctrl+Shift+Z")), [e] { e->redo(); });
    edit->addSeparator();
    act(edit, tr("Cut"), QKeySequence::Cut, [e] { e->cut(); });
    act(edit, tr("Copy"), QKeySequence::Copy, [e] { e->copy(); });
    act(edit, tr("Paste"), QKeySequence::Paste, [e] { e->paste(); });
    act(edit, tr("Paste and Match Style"), QKeySequence(QStringLiteral("Ctrl+Alt+Shift+V")),
        [e] { e->insertPlainText(QApplication::clipboard()->text()); });
    act(edit, tr("Delete Note"), QKeySequence(), [this] { deleteNote(); });
    act(edit, tr("Select All"), QKeySequence::SelectAll, [e] { e->selectAll(); });
    edit->addSeparator();
    act(edit, tr("Find"), QKeySequence::Find, [this] { m_search->edit()->setFocus(); });

    QMenu *format = bar->addMenu(tr("Format"));
    act(format, tr("Bold"), QKeySequence::Bold, [e] { e->setFontWeight(e->fontWeight() > QFont::Normal ? QFont::Normal : QFont::Bold); });
    act(format, tr("Italic"), QKeySequence::Italic, [e] { e->setFontItalic(!e->fontItalic()); });
    act(format, tr("Underline"), QKeySequence::Underline, [e] { e->setFontUnderline(!e->fontUnderline()); });
    format->addSeparator();
    act(format, tr("Bigger"), QKeySequence(QStringLiteral("Ctrl++")), [e] {
        QTextCharFormat f;
        f.setFontPointSize(qMax<qreal>(6, e->currentFont().pointSizeF() > 0 ? e->currentFont().pointSizeF() + 2 : 13));
        e->mergeCurrentCharFormat(f);
    });
    act(format, tr("Smaller"), QKeySequence(QStringLiteral("Ctrl+-")), [e] {
        QTextCharFormat f;
        f.setFontPointSize(qMax<qreal>(6, e->currentFont().pointSizeF() > 0 ? e->currentFont().pointSizeF() - 2 : 9));
        e->mergeCurrentCharFormat(f);
    });
    format->addSeparator();
    act(format, tr("Checklist"), QKeySequence(QStringLiteral("Ctrl+Shift+L")), [this] { insertChecklist(); });
    act(format, tr("Table"), QKeySequence(QStringLiteral("Ctrl+Alt+T")), [this] { insertTable(); });
    act(format, tr("Bulleted List"), QKeySequence(QStringLiteral("Ctrl+Shift+7")), [e] { e->textCursor().createList(QTextListFormat::ListDisc); });
    act(format, tr("Numbered List"), QKeySequence(QStringLiteral("Ctrl+Shift+8")), [e] { e->textCursor().createList(QTextListFormat::ListDecimal); });
    format->addSeparator();
    act(format, tr("Attach Files…"), QKeySequence(QStringLiteral("Ctrl+Shift+A")), [this] { insertPicture(); });

    QMenu *view = bar->addMenu(tr("View"));
    QAction *folders = act(view, tr("Show Folders"), QKeySequence(), [this] { setFoldersShown(!m_folderPane->isVisible()); });
    connect(view, &QMenu::aboutToShow, folders, [this, folders] {
        folders->setText(m_folderPane->isVisible() ? tr("Hide Folders") : tr("Show Folders"));
    });
    addWindowMenu(bar, this);
    addHelpMenu(bar, tr("Notes"),
                tr("<h2>Notes Help</h2>"
                   "<p><b>Writing.</b> Click + (or press ⌘N) and type. The first line is the note's title; notes are saved as you "
                   "type.</p><p><b>Folders.</b> Choose View › Show Folders, then New Folder. Drag notes, or use Move To in a note's "
                   "menu.</p><p><b>Checklists.</b> Format › Checklist puts a box in front of the line; click the box to tick it.</p>"
                   "<p><b>Sharing.</b> The Share button mails or copies a note, or saves it as a PDF.</p>"
                   "<p>These are the notes Mail keeps in Snow Leopard: the same notes, in ~/.local/share/Mavernix/Notes.</p>"));
}

void NotesWindow::setFoldersShown(bool on)
{
    m_folderPane->setVisible(on);
    QSettings().setValue(QStringLiteral("ShowFolders"), on);
}

QString NotesWindow::currentFolder() const
{
    return m_folder.isEmpty() ? Store::instance().defaultFolder() : m_folder;
}

void NotesWindow::fillFolders()
{
    m_filling = true;
    m_folders->model()->clear();
    QStandardItem *group = m_folders->addGroup(m_moj ? tr("On My Mac") : tr("On My Mac"));
    QStandardItem *current = nullptr;
    const QList<Note> all = Store::instance().notes();
    if (!m_moj) {
        QStandardItem *allItem = m_folders->addItem(group, QIcon(), lion() ? tr("All Notes") : tr("All On My Mac"), QString());
        allItem->setData(QString(), IdRole);
        if (m_folder.isEmpty())
            current = allItem;
    }
    for (const QString &f : Store::instance().folders()) {
        QStandardItem *it = m_folders->addItem(group, QIcon(), f, f);
        if (!m_moj) {
            const int n = int(std::count_if(all.begin(), all.end(), [&](const Note &x) { return x.folder == f; }));
            if (n)
                it->setData(QString::number(n), SourceList::BadgeRole);
        }
        if (f == m_folder || (!current && m_moj && m_folder.isEmpty()))
            current = it;
    }
    m_folders->expandAll();
    if (current) {
        m_folder = current->data(IdRole).toString();
        m_folders->setCurrentIndex(current->index());
    }
    m_filling = false;
}

void NotesWindow::fillList()
{
    m_filling = true;
    const QString keep = m_note;
    QList<Note> notes = Store::instance().notes(m_folder);
    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.modified > b.modified; });
    const QString q = m_search->edit()->text().trimmed();
    m_model->clear();
    QModelIndex current;
    for (const Note &n : notes) {
        if (!q.isEmpty() && !n.plain.contains(q, Qt::CaseInsensitive))
            continue;
        auto *it = new QStandardItem(n.title.isEmpty() ? tr("New Note") : n.title);
        it->setData(n.id, IdRole);
        it->setData(shortDate(n.modified, !m_moj), DateRole);
        const QStringList lines = n.plain.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QString sub = lines.value(1).trimmed();
        if (sub.isEmpty())
            sub = n.hasAttachments ? tr("Attachment") : tr("No additional text");
        it->setData(sub, SubRole);
        m_model->appendRow(it);
        if (n.id == keep)
            current = it->index();
    }
    m_filling = false;
    if (current.isValid()) {
        m_list->selectionModel()->setCurrentIndex(current, QItemSelectionModel::ClearAndSelect);
    } else if (m_model->rowCount()) {
        m_list->setCurrentIndex(m_model->index(0, 0));
    } else {
        showNote(QString());
    }
}

void NotesWindow::showNote(const QString &id)
{
    m_loading = true;
    m_note = id;
    const Note *n = Store::instance().note(id);
    QTextEdit *e = m_paper->editor();
    e->setReadOnly(!n);
    if (n) {
        e->document()->setBaseUrl(QUrl::fromLocalFile(Store::instance().attachmentDir(id) + QLatin1Char('/')));
        e->setHtml(Store::instance().html(id));
        m_paper->setDate(n->modified);
        if (!m_moj)
            setTitle(n->title.isEmpty() ? tr("Notes") : tr("Notes — %1").arg(n->title));
    } else {
        e->clear();
        m_paper->setDate(QDateTime());
        if (!m_moj)
            setTitle(tr("Notes"));
    }
    if (m_moj)
        titleBar()->setTitle(QString());
    e->document()->setModified(false);
    m_loading = false;
}

void NotesWindow::formatHeading()
{
    if (!m_moj)
        return;
    QTextEdit *e = m_paper->editor();
    QTextBlock first = e->document()->firstBlock();
    if (first.text().isEmpty())
        return;
    bool needs = false;
    for (auto it = first.begin(); !it.atEnd(); ++it)
        if (it.fragment().charFormat().fontWeight() < QFont::Bold)
            needs = true;
    if (!needs)
        return;
    m_loading = true;
    QTextCursor c(first);
    c.select(QTextCursor::BlockUnderCursor);
    if (c.selectedText().isEmpty()) {
        c.movePosition(QTextCursor::StartOfBlock);
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    }
    QTextCharFormat f;
    f.setFontWeight(QFont::Bold);
    if (m_moj) {
        QFont font = noteFont();
        font.setPixelSize(20);
        font.setBold(true);
        f.setFont(font, QTextCharFormat::FontPropertiesSpecifiedOnly);
    }
    c.mergeCharFormat(f);
    m_loading = false;
}

void NotesWindow::saveNow()
{
    m_save->stop();
    if (m_note.isEmpty() || !Store::instance().note(m_note))
        return;
    QTextEdit *e = m_paper->editor();
    if (!e->document()->isModified())
        return;
    const QString plain = e->toPlainText();
    const bool attachments = QDir(Store::instance().attachmentDir(m_note)).exists()
                             && !QDir(Store::instance().attachmentDir(m_note)).isEmpty();
    m_filling = true;
    Store::instance().saveNote(m_note, e->toHtml(), plain, attachments);
    m_filling = false;
    e->document()->setModified(false);
    m_paper->setDate(QDateTime::currentDateTime());
    if (!m_moj)
        setTitle(Store::titleOf(plain).isEmpty() ? tr("Notes") : tr("Notes — %1").arg(Store::titleOf(plain)));
}

void NotesWindow::newNote()
{
    saveNow();
    for (const Note &n : Store::instance().notes(m_folder))
        if (n.plain.trimmed().isEmpty() && !n.hasAttachments) {
            selectNote(n.id);
            m_paper->editor()->setFocus();
            return;
        }
    const QString id = Store::instance().createNote(currentFolder());
    m_search->edit()->clear();
    selectNote(id);
    m_paper->editor()->setFocus();
}

void NotesWindow::selectNote(const QString &id)
{
    if (const Note *n = Store::instance().note(id); n && !m_folder.isEmpty() && n->folder != m_folder) {
        m_folder = n->folder;
        fillFolders();
    }
    if (id != m_note)
        saveNow();
    m_note = id;
    fillList();
    if (m_note == id)
        showNote(id);
}

void NotesWindow::deleteNote()
{
    QStringList ids;
    for (const QModelIndex &i : m_list->selectionModel()->selectedIndexes())
        ids << i.data(IdRole).toString();
    if (ids.isEmpty() && !m_note.isEmpty())
        ids << m_note;
    if (ids.isEmpty())
        return;
    const int row = m_list->currentIndex().row();
    m_note.clear();
    for (const QString &id : ids)
        Store::instance().removeNote(id);
    if (m_model->rowCount())
        m_list->setCurrentIndex(m_model->index(qBound(0, row, m_model->rowCount() - 1), 0));
}

void NotesWindow::newFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Folder"), tr("Name of the new folder:"), QLineEdit::Normal, tr("New Folder"), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!Store::instance().addFolder(name)) {
        alert(this, tr("A folder named “%1” already exists.").arg(name), tr("Choose a different name."), {tr("OK")});
        return;
    }
    m_folder = name;
    setFoldersShown(true);
    fillFolders();
    fillList();
}

void NotesWindow::renameFolder()
{
    if (m_folder.isEmpty())
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename Folder"), tr("New name:"), QLineEdit::Normal, m_folder, &ok).trimmed();
    if (!ok || name.isEmpty() || name == m_folder)
        return;
    if (Store::instance().renameFolder(m_folder, name))
        m_folder = name;
    fillFolders();
}

void NotesWindow::deleteFolder()
{
    if (m_folder.isEmpty() || Store::instance().folders().size() < 2)
        return;
    const int n = int(Store::instance().notes(m_folder).size());
    if (n && alert(this, tr("Are you sure you want to delete the folder “%1”?").arg(m_folder),
                   tr("Its %n note(s) will be deleted too.", nullptr, n), {tr("Delete"), tr("Cancel")}, 1) != 0)
        return;
    Store::instance().removeFolder(m_folder);
    m_folder.clear();
    fillFolders();
    fillList();
}

void NotesWindow::insertChecklist()
{
    QTextCursor c = m_paper->editor()->textCursor();
    c.movePosition(QTextCursor::StartOfBlock);
    const QString t = c.block().text();
    if (t.startsWith(Store::Box) || t.startsWith(Store::Checked)) {
        c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor, t.size() > 1 && t.at(1) == QLatin1Char(' ') ? 2 : 1);
        c.removeSelectedText();
    } else {
        c.insertText(QString(Store::Box) + QLatin1Char(' '));
    }
    m_paper->editor()->setFocus();
}

void NotesWindow::insertTable()
{
    QTextTableFormat f;
    f.setBorder(1);
    f.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    f.setBorderBrush(Theme::dark() ? QColor(90, 90, 94) : QColor(190, 190, 190));
    f.setCellPadding(5);
    f.setCellSpacing(0);
    f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    m_paper->editor()->textCursor().insertTable(2, 2, f);
    m_paper->editor()->setFocus();
}

void NotesWindow::insertPicture()
{
    if (m_note.isEmpty())
        newNote();
    const QStringList files = Aqua::getOpenFileNames(this, tr("Add Photos or Files"), QDir::homePath());
    if (files.isEmpty())
        return;
    const QString dir = Store::instance().attachmentDir(m_note);
    QDir().mkpath(dir);
    QTextCursor c = m_paper->editor()->textCursor();
    for (const QString &src : files) {
        QString name = QFileInfo(src).fileName();
        if (QFile::exists(dir + QLatin1Char('/') + name))
            name = QUuid::createUuid().toString(QUuid::Id128).left(6) + QLatin1Char('-') + name;
        QFile::copy(src, dir + QLatin1Char('/') + name);
        const QUrl url = QUrl::fromLocalFile(dir + QLatin1Char('/') + name);
        if (!QImageReader::imageFormat(src).isEmpty()) {
            const QImage img(src);
            const int w = qMin(img.width(), qMax(200, m_paper->editor()->viewport()->width() - 40));
            c.insertHtml(QStringLiteral("<img src=\"%1\" width=\"%2\"><br>").arg(url.toString()).arg(w));
        } else {
            c.insertHtml(QStringLiteral("<a href=\"%1\">%2</a><br>").arg(url.toString(), name.toHtmlEscaped()));
        }
    }
    m_paper->editor()->document()->setModified(true);
    saveNow();
}

void NotesWindow::shareMenu(const QPoint &at)
{
    if (m_note.isEmpty())
        return;
    saveNow();
    QMenu menu(this);
    menu.addAction(tr("Mail"), this, [this] {
        const QString plain = m_paper->editor()->toPlainText();
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("subject"), Store::titleOf(plain));
        q.addQueryItem(QStringLiteral("body"), plain);
        QUrl url(QStringLiteral("mailto:"));
        url.setQuery(q);
        QDesktopServices::openUrl(url);
    });
    menu.addAction(tr("Copy Note"), this, [this] {
        auto *md = new QMimeData;
        md->setHtml(m_paper->editor()->toHtml());
        md->setText(m_paper->editor()->toPlainText());
        QApplication::clipboard()->setMimeData(md);
    });
    menu.addSeparator();
    menu.addAction(tr("Print…"), this, &NotesWindow::printNote);
    menu.exec(at);
}

void NotesWindow::printNote()
{
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dlg(&printer, this);
    if (dlg.exec() == QDialog::Accepted)
        m_paper->editor()->document()->print(&printer);
}

bool NotesWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_split && e->type() == QEvent::Resize)
        QTimer::singleShot(0, this, &NotesWindow::alignToolbar);
    if (o == m_list && e->type() == QEvent::KeyPress) {
        const auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Delete || k->key() == Qt::Key_Backspace) {
            deleteNote();
            return true;
        }
    }
    if (m_paper && o == m_paper->editor()->viewport() && e->type() == QEvent::MouseButtonPress) {
        const auto *m = static_cast<QMouseEvent *>(e);
        QTextCursor c = m_paper->editor()->cursorForPosition(m->position().toPoint());
        const QTextBlock b = c.block();
        const QString t = b.text();
        if (!t.isEmpty() && (t.at(0) == Store::Box || t.at(0) == Store::Checked) && c.positionInBlock() <= 1) {
            QTextCursor box(b);
            box.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            const QTextCharFormat f = box.charFormat();
            box.insertText(QString(t.at(0) == Store::Box ? Store::Checked : Store::Box), f);
            return true;
        }
    }
    return Window::eventFilter(o, e);
}

void NotesWindow::closeEvent(QCloseEvent *e)
{
    saveNow();
    if (const Note *n = Store::instance().note(m_note); n && n->plain.trimmed().isEmpty() && !n->hasAttachments)
        Store::instance().removeNote(m_note);
    saveFrame(QStringLiteral("Window"));
    Window::closeEvent(e);
}

void NotesWindow::devShow(const QString &what)
{
    if (what == QLatin1String("folders"))
        setFoldersShown(true);
    else if (what == QLatin1String("new"))
        newNote();
    else if (what.startsWith(QLatin1String("type:"))) {
        m_paper->editor()->setFocus();
        m_paper->editor()->insertPlainText(what.mid(5).replace(QLatin1Char('|'), QLatin1Char('\n')));
    } else if (what == QLatin1String("checklist"))
        insertChecklist();
}
