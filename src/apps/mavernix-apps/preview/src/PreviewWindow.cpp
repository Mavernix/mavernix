#include "PreviewWindow.h"
#include "AquaFileDialog.h"
#include "Converter.h"

#include "AquaArt.h"
#include "AquaApp.h"
#include "AquaPaint.h"
#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QBuffer>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QImageWriter>
#include <QKeyEvent>
#include <QPointer>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <poppler-qt6.h>

#include <cmath>

using namespace Aqua;

static QList<PreviewWindow *> s_windows;

class GridFollower : public QObject {
public:
    explicit GridFollower(QListWidget *list)
        : QObject(list)
        , m_list(list)
    {
        list->viewport()->installEventFilter(this);
    }
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::Resize)
            m_list->setGridSize(QSize(qMax(60, m_list->viewport()->width() - 2), 142));
        return false;
    }

private:
    QListWidget *m_list;
};

class ThumbDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        const QString num = index.data(Qt::DisplayRole).toString();
        const bool sel = opt.state & QStyle::State_Selected;
        const QColor blue(56, 117, 215);
        const QRect r = opt.rect;
        QPixmap pm = icon.pixmap(QSize(110, 110), p->device() ? p->device()->devicePixelRatioF() : 1.0);
        const QSizeF ps = pm.deviceIndependentSize();
        const QRectF pr(r.center().x() - ps.width() / 2.0, r.top() + 8 + (110 - ps.height()), ps.width(), ps.height());
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        p->fillRect(pr.translated(0, 1).adjusted(-1, 0, 1, 1), QColor(0, 0, 0, 40));
        p->drawPixmap(pr.topLeft(), pm);
        if (sel) {
            p->setPen(QPen(blue, 2));
            p->setBrush(Qt::NoBrush);
            p->drawRect(pr.adjusted(-3, -3, 3, 3));
        }
        QFont f = Theme::font(11, sel);
        p->setFont(f);
        const QFontMetrics fm(f);
        const QRectF tr(r.left(), pr.bottom() + 5, r.width(), 15);
        if (sel) {
            const qreal w = fm.horizontalAdvance(num) + 16;
            const QRectF pill(tr.center().x() - w / 2, tr.top(), w, 15);
            p->setPen(Qt::NoPen);
            p->setBrush(blue);
            p->drawRoundedRect(pill, 7.5, 7.5);
            p->setPen(Qt::white);
        } else {
            p->setPen(Theme::c().text);
        }
        p->drawText(tr, Qt::AlignHCenter | Qt::AlignVCenter, num);
        p->restore();
    }
};

static QIcon thumbIcon(const QPixmap &pm)
{
    QIcon i;
    i.addPixmap(pm, QIcon::Normal);
    i.addPixmap(pm, QIcon::Selected);
    return i;
}

static QPointF snapped(const QRectF &r)
{
    return QPointF(std::floor(r.center().x()) + 0.5, std::floor(r.center().y()) + 0.5);
}

static void glyphHand(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = snapped(r);
    const qreal x0 = m.x() - 5.5, y0 = m.y() - 7.5;
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    const qreal tops[4] = {2, 0, 0.5, 2.5};
    for (int i = 0; i < 4; ++i)
        path.addRoundedRect(QRectF(x0 + 1 + i * 3, y0 + tops[i], 2, 9 - tops[i]), 1, 1);
    path.addRoundedRect(QRectF(x0 + 1, y0 + 6, 11, 8.5), 3.5, 3.5);
    QPainterPath thumb;
    thumb.addRoundedRect(QRectF(-1, -1, 6, 2), 1, 1);
    QTransform t;
    t.translate(x0 + 1.5, y0 + 9.5);
    t.rotate(-130);
    path.addPath(t.map(thumb));
    const QPainterPath hand = path.simplified();
    const bool lightGlyph = c.lightness() > 150;
    p.setPen(QPen(lightGlyph ? QColor(30, 30, 30, 220) : c, 1));
    p.setBrush(lightGlyph ? c : QColor(Qt::white));
    p.drawPath(hand);
    p.setPen(QPen(lightGlyph ? QColor(30, 30, 30, 200) : c, 0.8));
    for (int i = 1; i < 4; ++i)
        p.drawLine(QPointF(x0 + i * 3 + 0.5, y0 + tops[i] + 3), QPointF(x0 + i * 3 + 0.5, y0 + 7.5));
    p.restore();
}

static void glyphMarquee(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    QPen pen(c, 1, Qt::CustomDashLine);
    pen.setDashPattern({2, 2});
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    const QPointF m = snapped(r);
    p.drawRect(QRectF(m.x() - 7, m.y() - 6, 14, 12));
    p.restore();
}

static void glyphBlockArrow(QPainter &p, const QRectF &r, const QColor &c, bool up)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = snapped(r);
    QPainterPath a;
    const qreal s = up ? 1 : -1;
    const qreal mid = m.y() + 0.5 * s;
    a.moveTo(m.x(), mid - 7 * s);
    a.lineTo(m.x() + 7, mid);
    a.lineTo(m.x() + 2.5, mid);
    a.lineTo(m.x() + 2.5, mid + 6 * s);
    a.lineTo(m.x() - 2.5, mid + 6 * s);
    a.lineTo(m.x() - 2.5, mid);
    a.lineTo(m.x() - 7, mid);
    a.closeSubpath();
    p.fillPath(a, c);
    p.restore();
}

static void glyphPlusMinus(QPainter &p, const QRectF &r, const QColor &c, bool plus)
{
    p.save();
    const QPointF m = snapped(r);
    QPainterPath a;
    a.setFillRule(Qt::WindingFill);
    a.addRect(QRectF(m.x() - 6.5, m.y() - 1.5, 13, 3));
    if (plus)
        a.addRect(QRectF(m.x() - 1.5, m.y() - 6.5, 3, 13));
    p.fillPath(a.simplified(), c);
    p.restore();
}

static void glyphTextTool(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    const QPointF m = snapped(r);
    const QRectF box(m.x() - 6.5, m.y() - 6.5, 13, 13);
    QPainterPath shape;
    shape.addRect(box);
    QFont f = Theme::font(11, true);
    QPainterPath letter;
    const QFontMetricsF fm(f);
    letter.addText(QPointF(box.center().x() - fm.horizontalAdvance(QLatin1Char('A')) / 2, box.bottom() - 2.5), f, QStringLiteral("A"));
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(shape.subtracted(letter), c);
    p.restore();
}

static void glyphSidebar(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    const QRectF box(qRound(r.center().x()) - 8, qRound(r.center().y()) - 6, 16, 12);
    p.fillRect(box, c);
    if (c.alpha() > 200 && c.lightness() > 150) {
        const QColor ink(110, 110, 110);
        p.fillRect(QRectF(box.right() - 5, box.top(), 1, box.height()), ink);
        for (int i = 0; i < 3; ++i)
            p.fillRect(QRectF(box.right() - 3, box.top() + 2 + i * 3, 3, 1.5), ink);
    }
    p.restore();
}

PreviewWindow *PreviewWindow::open(const QStringList &paths, QWidget *alertParent)
{
    QStringList abs;
    for (const QString &p : paths)
        abs << QFileInfo(p).absoluteFilePath();
    for (PreviewWindow *w : s_windows)
        if (w->m_doc->paths().contains(abs.value(0))) {
            w->show();
            w->raise();
            w->activateWindow();
            return w;
        }
    QStringList pdfs, images;
    for (const QString &p : abs)
        (Converter::isPdf(p) ? pdfs : images) << p;
    PreviewWindow *last = nullptr;
    auto openOne = [&](const QStringList &files) {
        QString error;
        Document *doc = Document::open(files, &error, [&] {
            bool ok = false;
            const QString pw = QInputDialog::getText(alertParent, QObject::tr("Password"),
                                                     QObject::tr("“%1” is locked. Enter the password to open it:")
                                                         .arg(QFileInfo(files.first()).fileName()),
                                                     QLineEdit::Password, QString(), &ok);
            return ok ? pw : QString();
        });
        if (!doc) {
            if (!error.isEmpty())
                alert(alertParent, error, QObject::tr("It may be damaged or use a file format that Preview doesn't recognize."), {QObject::tr("OK")});
            return;
        }
        auto *w = new PreviewWindow(doc);
        w->show();
        last = w;
        QSettings s;
        QStringList recent = s.value(QStringLiteral("Recent")).toStringList();
        for (const QString &f : files) {
            recent.removeAll(f);
            recent.prepend(f);
        }
        while (recent.size() > 10)
            recent.removeLast();
        s.setValue(QStringLiteral("Recent"), recent);
    };
    for (const QString &p : pdfs)
        openOne({p});
    if (!images.isEmpty())
        openOne(images);
    return last;
}

PreviewWindow *PreviewWindow::active()
{
    if (auto *w = qobject_cast<PreviewWindow *>(QApplication::activeWindow()))
        return w;
    return s_windows.isEmpty() ? nullptr : s_windows.last();
}

QList<PreviewWindow *> PreviewWindow::all()
{
    return s_windows;
}

void PreviewWindow::showOpenPanel(QWidget *parent)
{
    QStringList filters;
    QStringList globs{QStringLiteral("*.pdf")};
    for (const QByteArray &f : QImageReader::supportedImageFormats())
        globs << QStringLiteral("*.") + QString::fromLatin1(f);
    filters << QObject::tr("Images and PDF Documents (%1)").arg(globs.join(QLatin1Char(' '))) << QObject::tr("All Files (*)");
    const QStringList files = Aqua::getOpenFileNames(parent, QObject::tr("Open"), QSettings().value(QStringLiteral("OpenDir"), QDir::homePath()).toString(),
                                                            filters.join(QStringLiteral(";;")));
    if (files.isEmpty())
        return;
    QSettings().setValue(QStringLiteral("OpenDir"), QFileInfo(files.first()).absolutePath());
    open(files, parent);
}

PreviewWindow::PreviewWindow(Document *doc)
    : m_doc(doc)
{
    setAttribute(Qt::WA_DeleteOnClose);
    s_windows << this;
    doc->setParent(this);
    m_view = new PageView;
    buildSidebar();
    auto *split = new QSplitter;
    split->setHandleWidth(1);
    const bool left = Theme::mojave();
    if (left)
        split->addWidget(m_sidebar);
    split->addWidget(m_view);
    if (!left)
        split->addWidget(m_sidebar);
    split->setStretchFactor(left ? 1 : 0, 1);
    split->setCollapsible(left ? 1 : 0, false);
    setCentralWidget(split);
    buildToolbar();
    buildMenus();
    publishMenus();

    const QRect avail = screen() ? screen()->availableGeometry() : QRect(0, 0, 1280, 800);
    QSizeF page = doc->pageSize(0);
    if (doc->kind() == Document::Pdf)
        page *= (screen() ? screen()->logicalDotsPerInchX() : 96) / 72.0;
    const int chrome = 22 + 56;
    QSize want = (page + QSizeF(doc->kind() == Document::Pdf ? 40 : 0, chrome + (doc->kind() == Document::Pdf ? 24 : 0))).toSize();
    if (doc->kind() == Document::Pdf || doc->count() > 1)
        want.rwidth() += 160;
    want = want.boundedTo(avail.size() * 0.92).expandedTo(QSize(420, 320));
    restoreFrame(QString(), want);
    if (s_windows.size() > 1)
        move(s_windows.at(s_windows.size() - 2)->pos() + QPoint(22, 22));

    if (Theme::mojave())
        split->setSizes({150, width() - 170});
    else
        split->setSizes({width() - 170, 150});
    m_view->setDocument(doc);
    m_sidebar->setVisible(doc->kind() == Document::Pdf || doc->count() > 1);
    refreshThumbnails();
    updateTitle();
    updateMenus();
    connect(m_view, &PageView::currentPageChanged, this, [this](int p) {
        QSignalBlocker b(m_thumbs);
        m_thumbs->setCurrentRow(p);
        updateTitle();
        updateMenus();
        InspectorPanel::instance()->follow(this);
    });
    connect(m_view, &PageView::selectionChanged, this, &PreviewWindow::updateMenus);
    connect(doc, &Document::changed, this, [this](int p) {
        if (QListWidgetItem *it = m_thumbs->item(p)) {
            const QImage t = m_doc->render(p, 120.0 / qMax(m_doc->pageSize(p).width(), m_doc->pageSize(p).height()));
            it->setIcon(thumbIcon(QPixmap::fromImage(t.scaled(110, 110, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
        }
        updateTitle();
        updateMenus();
    });
    connect(doc, &Document::pagesChanged, this, [this] {
        refreshThumbnails();
        updateTitle();
    });
    m_view->setFocus();
}

PreviewWindow::~PreviewWindow()
{
    s_windows.removeAll(this);
}

void PreviewWindow::updateTitle()
{
    QString t;
    if (m_doc->kind() == Document::Pdf)
        t = m_doc->count() > 1 ? tr("%1 (page %2 of %3)").arg(m_doc->displayName()).arg(m_view->currentPage() + 1).arg(m_doc->count())
                               : m_doc->displayName();
    else if (m_doc->count() > 1)
        t = tr("%1 (%2 of %3)").arg(QFileInfo(m_doc->path(m_view->currentPage())).fileName()).arg(m_view->currentPage() + 1).arg(m_doc->count());
    else
        t = m_doc->displayName();
    setTitle(t);
    setProxyIcon(QFileIconProvider().icon(QFileInfo(m_doc->path(m_view->currentPage()))));
    setDocumentEdited(m_doc->isModified());
}

void PreviewWindow::buildSidebar()
{
    m_sidebar = new QWidget;
    m_sidebar->setMinimumWidth(120);
    m_sidebar->setMaximumWidth(320);
    auto *v = new QVBoxLayout(m_sidebar);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_sideStack = new QStackedWidget;
    m_thumbs = new QListWidget;
    m_thumbs->setViewMode(QListView::IconMode);
    m_thumbs->setFlow(QListView::LeftToRight);
    m_thumbs->setWrapping(true);
    m_thumbs->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    new GridFollower(m_thumbs);
    m_thumbs->setMovement(QListView::Static);
    m_thumbs->setIconSize(QSize(110, 110));
    m_thumbs->setSpacing(6);
    m_thumbs->setResizeMode(QListView::Adjust);
    m_thumbs->setFrameShape(QFrame::NoFrame);
    m_thumbs->setFont(Theme::font(11));
    m_thumbs->setUniformItemSizes(false);
    m_thumbs->setItemDelegate(new ThumbDelegate(m_thumbs));
    auto applySidebarColors = [this] {
        QPalette pal = m_thumbs->palette();
        pal.setColor(QPalette::Base, Theme::c().dark ? QColor(40, 42, 46) : QColor(234, 239, 247));
        m_thumbs->setPalette(pal);
        m_results->setPalette(pal);
    };
    m_results = new QListWidget;
    m_results->setFrameShape(QFrame::NoFrame);
    m_results->setFont(Theme::font(11));
    m_results->setWordWrap(true);
    m_resultCount = new QLabel;
    m_resultCount->setFont(Theme::font(11));
    m_resultCount->setAlignment(Qt::AlignCenter);
    auto *resultsPane = new QWidget;
    auto *rv = new QVBoxLayout(resultsPane);
    rv->setContentsMargins(0, 4, 0, 0);
    rv->addWidget(m_resultCount);
    rv->addWidget(m_results, 1);
    m_sideStack->addWidget(m_thumbs);
    m_sideStack->addWidget(resultsPane);
    v->addWidget(m_sideStack, 1);
    applySidebarColors();
    connect(&Theme::instance(), &Theme::changed, this, applySidebarColors);
    connect(m_thumbs, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r >= 0 && r != m_view->currentPage())
            m_view->goToPage(r);
    });
    connect(m_results, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r < 0 || r >= m_hits.size())
            return;
        m_hit = r;
        m_view->setHighlights(m_hits, m_hit);
    });
}

void PreviewWindow::refreshThumbnails()
{
    QSignalBlocker b(m_thumbs);
    m_thumbs->clear();
    const int n = m_doc->count();
    for (int i = 0; i < n; ++i) {
        auto *it = new QListWidgetItem(m_doc->kind() == Document::Pdf ? m_doc->pageLabel(i) : QFileInfo(m_doc->path(i)).fileName(), m_thumbs);
        it->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        QPixmap blank(80, 104);
        blank.fill(Qt::white);
        it->setIcon(thumbIcon(blank));
    }
    m_thumbs->setCurrentRow(m_view->currentPage());
    auto next = std::make_shared<int>(0);
    auto *t = new QTimer(this);
    t->setInterval(0);
    connect(t, &QTimer::timeout, this, [this, t, next, n] {
        for (int k = 0; k < 3 && *next < n; ++k, ++*next) {
            const int i = *next;
            QListWidgetItem *it = m_thumbs->item(i);
            if (!it)
                continue;
            const QSizeF ps = m_doc->pageSize(i);
            const qreal px = 220.0 / qMax(1.0, qMax(ps.width(), ps.height()));
            QImage img = m_doc->render(i, px);
            if (m_doc->kind() == Document::Pdf) {
                QImage framed(img.size(), QImage::Format_ARGB32_Premultiplied);
                framed.fill(Qt::white);
                QPainter p(&framed);
                p.drawImage(0, 0, img);
                img = framed;
            }
            it->setIcon(thumbIcon(QPixmap::fromImage(img.scaled(110, 110, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
        }
        if (*next >= n)
            t->deleteLater();
    });
    t->start();
}

void PreviewWindow::toggleSidebar()
{
    m_sidebar->setVisible(!m_sidebar->isVisible());
    updateMenus();
}

static void glyphMagnifier(QPainter &p, const QRectF &r, const QColor &c, int sign)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = r.center() + QPointF(-1.5, -1.5);
    p.setPen(QPen(c, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(m, 5.5, 5.5);
    p.setPen(QPen(c, 2.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(m + QPointF(4.3, 4.3), m + QPointF(7.5, 7.5));
    p.setPen(QPen(c, 1.4));
    p.drawLine(m + QPointF(-2.8, 0), m + QPointF(2.8, 0));
    if (sign > 0)
        p.drawLine(m + QPointF(0, -2.8), m + QPointF(0, 2.8));
    p.restore();
}

static void glyphShare(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = r.center();
    p.setPen(QPen(c, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(QPolygonF{m + QPointF(-3, -4.5), m + QPointF(-7.5, -4.5), m + QPointF(-7.5, 5.5), m + QPointF(5.5, 5.5), m + QPointF(5.5, 1.5)});
    QPainterPath a;
    a.moveTo(m + QPointF(-3.5, 2.5));
    a.quadTo(m + QPointF(-2.5, -4), m + QPointF(4, -4));
    p.drawPath(a);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(QPolygonF{m + QPointF(3, -8), m + QPointF(8.5, -4), m + QPointF(3, 0)});
    p.restore();
}

static void glyphRotate(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (!Theme::mojave()) {
        const QPointF o = r.center() - QPointF(5.5, 6);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPolygon(QPolygonF{o, o + QPointF(7, 0), o + QPointF(0, 6.5)});
        QPainterPath hook;
        hook.moveTo(o + QPointF(4, 2.5));
        hook.cubicTo(o + QPointF(11.5, 5), o + QPointF(11.5, 11.8), o + QPointF(4.5, 11.6));
        hook.lineTo(o + QPointF(-1, 9.6));
        p.setPen(QPen(c, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hook);
        p.restore();
        return;
    }
    const QPointF m = r.center() + QPointF(0, 1);
    p.setPen(QPen(c, 1.8));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(m.x() - 6, m.y() - 6, 12, 12), 90 * 16, 270 * 16);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(QPolygonF{m + QPointF(-1, -10), m + QPointF(4, -6), m + QPointF(-1, -2)});
    p.restore();
}

static void glyphMarkup(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = r.center();
    p.setPen(QPen(c, 1.2));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(m, 7.5, 7.5);
    QPainterPath nib;
    nib.moveTo(m + QPointF(-3.2, 4));
    nib.lineTo(m + QPointF(0, -4.5));
    nib.lineTo(m + QPointF(3.2, 4));
    p.drawPath(nib);
    p.drawLine(m + QPointF(-1.6, 0.6), m + QPointF(1.6, 0.6));
    p.restore();
}

static void glyphPen(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = r.center();
    p.setPen(QPen(c, 1.2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(m.x() - 7.5, m.y() - 5.5, 13, 11));
    QPainterPath pen;
    pen.moveTo(m + QPointF(-3, 3.5));
    pen.lineTo(m + QPointF(-2.4, 0.6));
    pen.lineTo(m + QPointF(5.5, -7.5));
    pen.lineTo(m + QPointF(8, -5));
    pen.lineTo(m + QPointF(0, 3));
    pen.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(pen);
    p.restore();
}

static void glyphHighlighter(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m = r.center();
    p.fillRect(QRectF(m.x() - 8, m.y() + 5, 9, 1.2), c);
    QPainterPath mk;
    mk.moveTo(m + QPointF(-6.5, 3.8));
    mk.lineTo(m + QPointF(-5.5, 0.5));
    mk.lineTo(m + QPointF(3.5, -7.5));
    mk.lineTo(m + QPointF(7, -4));
    mk.lineTo(m + QPointF(-1.5, 4.2));
    mk.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(mk);
    p.restore();
}

void PreviewWindow::buildToolbarMavericks()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->setSpacing(6);
    if (!Theme::mojave()) {
        tl->setContentsMargins(8, 2, 8, 7);
        titleBar()->toolbar()->setMinimumHeight(33);
        QTimer::singleShot(0, this, [this] {
            for (ToolItem *t : titleBar()->toolbar()->findChildren<ToolItem *>(Qt::FindDirectChildrenOnly)) {
                t->setProperty("aquaTight", true);
                t->updateGeometry();
            }
        });
    }
    const bool pdf = m_doc->kind() == Document::Pdf;
    m_nav = new Segmented(Segmented::Momentary, Segmented::Textured, this);
    m_nav->addSegment(QString(), 10);
    m_nav->addSegment(QString(), 10);
    m_nav->hide();
    const QString art = Theme::mojave() ? QStringLiteral("moj-") : QStringLiteral("mav-");
    const auto a = [&art](const char *name, const Segmented::Glyph &drawn) {
        return Aqua::artGlyph(art + QLatin1String(name), drawn);
    };
    const Segmented::Glyph sideArt = Aqua::artGlyph(art + QStringLiteral("sidebar"), Segmented::Glyph());
    auto *side = new Segmented(Segmented::Momentary, Segmented::Textured);
    side->addSegment(
        [sideArt](QPainter &p, const QRectF &r, const QColor &c) {
            if (sideArt) {
                sideArt(p, QRectF(r.left(), r.top(), 24, r.height()), c);
                if (Theme::mojave()) {
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    const QPointF m(r.right() - 9, r.center().y() + 0.5);
                    p.drawPolyline(QPolygonF() << m + QPointF(-3, -1.5) << m + QPointF(0, 1.5) << m + QPointF(3, -1.5));
                } else {
                    Paint::triangle(p, QPointF(r.right() - 8, r.center().y() + 1), 5, Qt::DownArrow, c);
                }
                return;
            }
            const QRectF b(r.left() + 8.5, r.center().y() - 5.5, 14, 11);
            if (Theme::mojave()) {
                p.setPen(QPen(c, 1.2));
                p.setBrush(Qt::NoBrush);
                p.drawRect(b);
                p.fillRect(QRectF(b.left(), b.top(), 4.5, b.height()), c);
            } else {
                p.setPen(QPen(c, 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawRect(b);
                p.fillRect(QRectF(b.left() + 5.6, b.top(), 1, b.height()), c);
                p.setPen(QPen(c, 0.8));
                p.drawRect(QRectF(b.left() + 2.3, b.top() + 2.6, 1.8, 1.8));
                p.drawRect(QRectF(b.left() + 2.3, b.top() + 5.6, 1.8, 1.8));
            }
            Paint::triangle(p, QPointF(r.right() - 8, r.center().y() + 1), 5, Qt::DownArrow, c);
        },
        Theme::mojave() ? 36 : 38);
    connect(side, &Segmented::clicked, this, &PreviewWindow::toggleSidebar);
    tl->addWidget(new ToolItem(side, QString()));
    const Segmented::Glyph zoomOut = a("zoomout", [](QPainter &p, const QRectF &r, const QColor &c) { glyphMagnifier(p, r, c, -1); });
    const Segmented::Glyph zoomIn = a("zoomin", [](QPainter &p, const QRectF &r, const QColor &c) { glyphMagnifier(p, r, c, 1); });
    m_zoom = new Segmented(Segmented::Momentary, Segmented::Textured);
    if (Theme::mojave()) {
        auto *pair = new QWidget;
        auto *ph = new QHBoxLayout(pair);
        ph->setContentsMargins(0, 0, 0, 0);
        ph->setSpacing(1);
        auto *in = new Segmented(Segmented::Momentary, Segmented::Textured);
        m_zoom->addSegment(zoomOut, 37);
        in->addSegment(zoomIn, 37);
        ph->addWidget(m_zoom);
        ph->addWidget(in);
        connect(m_zoom, &Segmented::clicked, this, [this] { m_view->zoomOut(); });
        connect(in, &Segmented::clicked, this, [this] { m_view->zoomIn(); });
        tl->addWidget(new ToolItem(pair, QString()));
    } else {
        m_zoom->addSegment(zoomOut, 37);
        m_zoom->addSegment(zoomIn, 37);
        connect(m_zoom, &Segmented::clicked, this, [this](int s) { s == 0 ? m_view->zoomOut() : m_view->zoomIn(); });
        tl->addWidget(new ToolItem(m_zoom, QString()));
    }
    auto *share = new Segmented(Segmented::Momentary, Segmented::Textured);
    share->addSegment(a("share", glyphShare), Theme::mojave() ? 36 : 38);
    auto *shareMenu = new QMenu(this);
    shareMenu->addAction(tr("Save As…"), this, [this] { saveAs(); });
    shareMenu->addAction(tr("Print…"), this, [this] { print(); });
    share->setSegmentMenu(0, shareMenu);
    tl->addWidget(new ToolItem(share, QString()));
    tl->addStretch();
    m_tools = new Segmented(Segmented::SelectOne, Segmented::Textured);
    m_tools->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphHand(p, r, c); }, 32);
    if (pdf)
        m_tools->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphTextTool(p, r, c); }, 32);
    m_tools->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphMarquee(p, r, c); }, 32);
    m_tools->setSelected(1);
    m_view->setTool(pdf ? PageView::Text : PageView::Select);
    connect(m_tools, &Segmented::clicked, this, [this, pdf](int s) {
        if (pdf)
            m_view->setTool(s == 0 ? PageView::Move : s == 1 ? PageView::Text : PageView::Select);
        else
            m_view->setTool(s == 0 ? PageView::Move : PageView::Select);
        updateMenus();
    });
    {
        m_tools->hide();
        auto *mark = new Segmented(Segmented::Momentary, Segmented::Textured);
        mark->addSegment(a("highlight", glyphHighlighter), Theme::mojave() ? 33 : 34);
        mark->addSegment([](QPainter &p, const QRectF &r, const QColor &c) {
            if (Theme::mojave()) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF m(r.center().x(), r.center().y() + 0.5);
                p.drawPolyline(QPolygonF() << m + QPointF(-3, -1.5) << m + QPointF(0, 1.5) << m + QPointF(3, -1.5));
                return;
            }
            Paint::triangle(p, QPointF(r.center().x(), r.center().y() + 1), 5, Qt::DownArrow, c);
        }, Theme::mojave() ? 20 : 17);
        mark->setSegmentToolTip(0, tr("Text tool"));
        auto *toolMenu = new QMenu(this);
        const QStringList names = pdf ? QStringList{tr("Move Tool"), tr("Text Tool"), tr("Select Tool")}
                                      : QStringList{tr("Move Tool"), tr("Select Tool")};
        for (int i = 0; i < names.size(); ++i)
            toolMenu->addAction(names[i], this, [this, i] { m_tools->setSelected(i); emit m_tools->clicked(i); });
        mark->setSegmentMenu(1, toolMenu);
        connect(mark, &Segmented::clicked, this, [this](int seg) {
            if (seg == 0) {
                m_tools->setSelected(1);
                emit m_tools->clicked(1);
            }
        });
        mark->setEnabled(pdf);
        tl->addWidget(new ToolItem(mark, QString()));
    }
    auto *rotate = new Segmented(Segmented::Momentary, Segmented::Textured);
    rotate->addSegment(a("rotate", glyphRotate), Theme::mojave() ? 32 : 36);
    rotate->setSegmentToolTip(0, tr("Rotate Left"));
    connect(rotate, &Segmented::clicked, this, [this] { m_doc->rotate(m_view->currentPage(), -90); });
    tl->addWidget(new ToolItem(rotate, QString()));
    if (Theme::mojave())
        tl->addSpacing(2);
    auto *edit = new Segmented(Segmented::Momentary, Segmented::Textured);
    edit->addSegment(a("edit", Theme::mojave() ? Segmented::Glyph(glyphMarkup) : Segmented::Glyph(glyphPen)), Theme::mojave() ? 36 : 38);
    edit->setSegmentToolTip(0, tr("Select, to crop or copy"));
    connect(edit, &Segmented::clicked, this, [this, pdf] {
        m_tools->setSelected(pdf ? 2 : 1);
        m_view->setTool(PageView::Select);
        updateMenus();
    });
    tl->addWidget(new ToolItem(edit, QString()));
    m_search = new SearchField;
    m_search->setPlaceholder(Theme::mojave() ? tr("Search") : QString());
    m_search->setPreferredWidth(Theme::mojave() ? 240 : 242);
    m_search->setEnabled(pdf);
    if (pdf)
        connect(m_search, &SearchField::textChanged, this, [this](const QString &t) {
            static QTimer *timer = nullptr;
            if (!timer) {
                timer = new QTimer;
                timer->setSingleShot(true);
                timer->setInterval(350);
            }
            timer->disconnect();
            QPointer<PreviewWindow> self = this;
            QObject::connect(timer, &QTimer::timeout, this, [self, t] {
                if (self)
                    self->search(t);
            });
            timer->start();
        });
    m_searchItem = new ToolItem(m_search, QString());
    m_searchItem->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    tl->addWidget(m_searchItem);
    titleBar()->setToolbarVisible(true);
}

void PreviewWindow::buildToolbar()
{
    if (Theme::mavericks()) {
        buildToolbarMavericks();
        return;
    }
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->setSpacing(12);
    m_nav = new Segmented(Segmented::Momentary, Segmented::Capsule);
    m_nav->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphBlockArrow(p, r, c, true); }, 51);
    m_nav->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphBlockArrow(p, r, c, false); }, 51);
    connect(m_nav, &Segmented::clicked, this, [this](int s) { m_view->goToPage(m_view->currentPage() + (s == 0 ? -1 : 1)); });
    auto *navItem = new ToolItem(m_nav, QString());
    navItem->setSegmentLabels({tr("Previous"), tr("Next")});
    tl->addWidget(navItem);

    m_zoom = new Segmented(Segmented::Momentary, Segmented::Capsule);
    m_zoom->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphPlusMinus(p, r, c, false); }, 47);
    m_zoom->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphPlusMinus(p, r, c, true); }, 47);
    connect(m_zoom, &Segmented::clicked, this, [this](int s) { s == 0 ? m_view->zoomOut() : m_view->zoomIn(); });
    tl->addWidget(new ToolItem(m_zoom, tr("Zoom")));

    const bool pdf = m_doc->kind() == Document::Pdf;
    m_tools = new Segmented(Segmented::SelectOne, Segmented::Capsule);
    m_tools->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphHand(p, r, c); }, 57);
    if (pdf)
        m_tools->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphTextTool(p, r, c); }, 57);
    m_tools->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphMarquee(p, r, c); }, 57);
    m_tools->setSelected(1);
    m_view->setTool(pdf ? PageView::Text : PageView::Select);
    connect(m_tools, &Segmented::clicked, this, [this, pdf](int s) {
        if (pdf)
            m_view->setTool(s == 0 ? PageView::Move : s == 1 ? PageView::Text : PageView::Select);
        else
            m_view->setTool(s == 0 ? PageView::Move : PageView::Select);
        updateMenus();
    });
    auto *toolsItem = new ToolItem(m_tools, QString());
    toolsItem->setSegmentLabels(pdf ? QStringList{tr("Move"), tr("Text"), tr("Select")} : QStringList{tr("Move"), tr("Select")});
    tl->addWidget(toolsItem);

    tl->addStretch();
    if (pdf) {
        m_search = new SearchField;
        m_search->setPlaceholder(QString());
        m_search->setFixedWidth(150);
        connect(m_search, &SearchField::textChanged, this, [this](const QString &t) {
            static QTimer *timer = nullptr;
            if (!timer) {
                timer = new QTimer;
                timer->setSingleShot(true);
                timer->setInterval(350);
            }
            timer->disconnect();
            QPointer<PreviewWindow> self = this;
            QObject::connect(timer, &QTimer::timeout, this, [self, t] {
                if (self)
                    self->search(t);
            });
            timer->start();
        });
        m_searchItem = new ToolItem(m_search, tr("Search"));
        tl->addWidget(m_searchItem);
    }
    auto *sideButton = new Segmented(Segmented::Momentary, Segmented::Capsule);
    sideButton->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { glyphSidebar(p, r, c); }, 44);
    connect(sideButton, &Segmented::clicked, this, &PreviewWindow::toggleSidebar);
    auto *side = new ToolItem(sideButton, tr("Sidebar"));
    tl->insertWidget(tl->count() - (m_searchItem ? 1 : 0), side);
    titleBar()->setToolbarVisible(true);
}

void PreviewWindow::search(const QString &text)
{
    m_hits.clear();
    m_hit = -1;
    m_results->clear();
    if (text.trimmed().isEmpty()) {
        m_sideStack->setCurrentIndex(0);
        m_view->setHighlights({}, -1);
        return;
    }
    m_sidebar->show();
    m_sideStack->setCurrentIndex(1);
    const int n = m_doc->count();
    for (int i = 0; i < n; ++i) {
        const QList<QRectF> rects = m_doc->search(i, text, false);
        if (rects.isEmpty())
            continue;
        const QList<Document::Word> words = m_doc->words(i);
        for (const QRectF &r : rects) {
            m_hits << qMakePair(i, r);
            QString ctx;
            for (const Document::Word &w : words)
                if (qAbs(w.box.center().y() - r.center().y()) < r.height() * 0.6 && qAbs(w.box.center().x() - r.center().x()) < 160)
                    ctx += w.text + QLatin1Char(' ');
            auto *it = new QListWidgetItem(tr("Page %1\n%2").arg(m_doc->pageLabel(i), ctx.trimmed()), m_results);
            it->setSizeHint(QSize(100, 40));
        }
    }
    m_resultCount->setText(m_hits.size() == 1 ? tr("1 result") : tr("%1 results").arg(m_hits.size()));
    if (!m_hits.isEmpty()) {
        m_hit = 0;
        m_results->setCurrentRow(0);
    }
    m_view->setHighlights(m_hits, m_hit);
}

void PreviewWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = QStringLiteral("Preview");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix Preview\nDrawn after Preview 5.0 for Mac OS X 10.6");
    info.icon = QApplication::windowIcon();
    addAppMenu(bar, this, info);

    auto act = [this](QMenu *m, const QString &id, const QString &text, const QKeySequence &key, auto fn) {
        QAction *a = m->addAction(text);
        if (!key.isEmpty())
            a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        if (!id.isEmpty())
            m_act.insert(id, a);
        return a;
    };
    auto seq = [](const char *s) { return QKeySequence(QString::fromLatin1(s)); };
    const bool pdf = m_doc->kind() == Document::Pdf;

    QMenu *file = bar->addMenu(tr("File"));
    act(file, QString(), tr("Open…"), QKeySequence::Open, [this] { showOpenPanel(this); });
    QMenu *recent = file->addMenu(tr("Open Recent"));
    connect(recent, &QMenu::aboutToShow, this, [this, recent] {
        recent->clear();
        for (const QString &p : QSettings().value(QStringLiteral("Recent")).toStringList())
            recent->addAction(QFileInfo(p).fileName(), this, [this, p] { open({p}, this); });
        recent->addSeparator();
        recent->addAction(tr("Clear Menu"), this, [] { QSettings().remove(QStringLiteral("Recent")); });
    });
    file->addSeparator();
    act(file, QString(), tr("Close"), QKeySequence::Close, [this] { close(); });
    act(file, QStringLiteral("save"), tr("Save"), QKeySequence::Save, [this] { saveImages(); });
    act(file, QString(), tr("Save As…"), seq("Ctrl+Shift+S"), [this] { saveAs(); });
    act(file, QString(), tr("Revert to Saved"), QKeySequence(), [this] {
        const QStringList paths = m_doc->paths();
        QString err;
        if (Document *d = Document::open(paths, &err)) {
            for (int i = 0; i < d->count() && i < m_doc->count(); ++i)
                if (m_doc->kind() == Document::Images) {
                    m_doc->setImage(i, d->image(i));
                    m_doc->setSaved(i);
                }
            delete d;
        }
    });
    file->addSeparator();
    act(file, QString(), tr("Print…"), QKeySequence::Print, [this] { print(); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, QStringLiteral("undo"), tr("Undo"), QKeySequence::Undo, [] {})->setEnabled(false);
    act(edit, QStringLiteral("redo"), tr("Redo"), QKeySequence::Redo, [] {})->setEnabled(false);
    edit->addSeparator();
    act(edit, QStringLiteral("copy"), tr("Copy"), QKeySequence::Copy, [this] { copy(); });
    act(edit, QString(), tr("Paste"), QKeySequence::Paste, [] {});
    act(edit, QStringLiteral("delete"), tr("Delete"), QKeySequence(), [this] {
        if (m_doc->kind() == Document::Images && m_doc->count() > 1)
            m_doc->removePage(m_view->currentPage());
    });
    act(edit, QString(), tr("Select All"), QKeySequence::SelectAll, [this] { m_view->selectAll(); });
    act(edit, QString(), tr("Deselect All"), seq("Ctrl+Shift+A"), [this] { m_view->clearSelection(); });
    edit->addSeparator();
    if (pdf) {
        QMenu *find = edit->addMenu(tr("Find"));
        act(find, QString(), tr("Find…"), QKeySequence::Find, [this] {
            if (m_search) {
                m_search->setFocus();
            }
        });
        act(find, QString(), tr("Find Next"), seq("Ctrl+G"), [this] {
            if (m_hits.isEmpty())
                return;
            m_hit = (m_hit + 1) % m_hits.size();
            m_results->setCurrentRow(m_hit);
        });
        act(find, QString(), tr("Find Previous"), seq("Ctrl+Shift+G"), [this] {
            if (m_hits.isEmpty())
                return;
            m_hit = (m_hit + m_hits.size() - 1) % m_hits.size();
            m_results->setCurrentRow(m_hit);
        });
    }

    QMenu *view = bar->addMenu(tr("View"));
    act(view, QString(), tr("Actual Size"), seq("Ctrl+0"), [this] { m_view->actualSize(); });
    act(view, QString(), tr("Zoom to Fit"), seq("Ctrl+9"), [this] { m_view->zoomToFit(); });
    act(view, QString(), tr("Zoom In"), seq("Ctrl++"), [this] { m_view->zoomIn(); });
    act(view, QString(), tr("Zoom Out"), seq("Ctrl+-"), [this] { m_view->zoomOut(); });
    act(view, QStringLiteral("zoomSel"), tr("Zoom to Selection"), seq("Ctrl+*"), [this] { m_view->zoomToSelection(); });
    addAction(act(view, QString(), QString(), seq("Ctrl+="), [this] { m_view->zoomIn(); }));
    if (pdf) {
        view->addSeparator();
        auto *g = new QActionGroup(this);
        const struct {
            const char *t;
            PageView::Display d;
            const char *k;
        } modes[] = {{"Continuous Scroll", PageView::Continuous, "Ctrl+1"}, {"Single Page", PageView::SinglePage, "Ctrl+2"}, {"Two Pages", PageView::TwoPages, "Ctrl+3"}};
        for (const auto &m : modes) {
            QAction *a = act(view, QString(), tr(m.t), seq(m.k), [this, d = m.d] { m_view->setDisplay(d); });
            a->setCheckable(true);
            a->setChecked(m.d == PageView::Continuous);
            g->addAction(a);
        }
    }
    view->addSeparator();
    act(view, QStringLiteral("sidebar"), tr("Hide Sidebar"), seq("Ctrl+Shift+D"), [this] { toggleSidebar(); });
    act(view, QString(), tr("Slideshow"), seq("Ctrl+Shift+F"), [this] { slideshow(); });
    view->addSeparator();
    act(view, QStringLiteral("toolbar"), tr("Hide Toolbar"), seq("Ctrl+Alt+T"), [this] {
        titleBar()->setToolbarVisible(!titleBar()->toolbarVisible());
        updateMenus();
    });
    for (QAction *a : view->actions())
        if (a->text().isEmpty() && !a->isSeparator())
            a->setVisible(false);

    QMenu *go = bar->addMenu(tr("Go"));
    act(go, QStringLiteral("prev"), pdf ? tr("Previous Page") : tr("Previous Item"), seq("Ctrl+Alt+Up"), [this] { m_view->goToPage(m_view->currentPage() - 1); });
    act(go, QStringLiteral("next"), pdf ? tr("Next Page") : tr("Next Item"), seq("Ctrl+Alt+Down"), [this] { m_view->goToPage(m_view->currentPage() + 1); });
    act(go, QString(), pdf ? tr("First Page") : tr("First Item"), seq("Home"), [this] { m_view->goToPage(0); })->setShortcutContext(Qt::WidgetShortcut);
    act(go, QString(), pdf ? tr("Last Page") : tr("Last Item"), seq("End"), [this] { m_view->goToPage(m_doc->count() - 1); })->setShortcutContext(Qt::WidgetShortcut);
    if (pdf) {
        go->addSeparator();
        act(go, QString(), tr("Go to Page…"), seq("Ctrl+Alt+G"), [this] { goToPageDialog(); });
    }

    QMenu *tools = bar->addMenu(tr("Tools"));
    act(tools, QString(), tr("Rotate Left"), seq("Ctrl+L"), [this] { m_doc->rotate(m_view->currentPage(), -90); });
    act(tools, QString(), tr("Rotate Right"), seq("Ctrl+R"), [this] { m_doc->rotate(m_view->currentPage(), 90); });
    if (!pdf) {
        act(tools, QString(), tr("Flip Horizontal"), QKeySequence(), [this] { m_doc->flip(m_view->currentPage(), true); });
        act(tools, QString(), tr("Flip Vertical"), QKeySequence(), [this] { m_doc->flip(m_view->currentPage(), false); });
    }
    tools->addSeparator();
    if (!pdf) {
        act(tools, QString(), tr("Adjust Color…"), seq("Ctrl+Alt+C"), [this] { adjustColor(); });
        act(tools, QString(), tr("Adjust Size…"), QKeySequence(), [this] { adjustSize(); });
    }
    act(tools, QStringLiteral("crop"), tr("Crop"), seq("Ctrl+K"), [this] { crop(); });
    tools->addSeparator();
    act(tools, QString(), tr("Show Inspector"), seq("Ctrl+I"), [this] { showInspector(); });
    QMenu *toolSub = tools->addMenu(tr("Select Tool"));
    act(toolSub, QString(), tr("Move Tool"), seq("Ctrl+Alt+1"), [this] {
        m_tools->setSelected(0);
        m_view->setTool(PageView::Move);
    });
    if (pdf)
        act(toolSub, QString(), tr("Text Tool"), seq("Ctrl+Alt+2"), [this] {
            m_tools->setSelected(1);
            m_view->setTool(PageView::Text);
        });
    act(toolSub, QString(), tr("Rectangular Selection"), seq("Ctrl+Alt+3"), [this, pdf] {
        m_tools->setSelected(pdf ? 2 : 1);
        m_view->setTool(PageView::Select);
    });

    addWindowMenu(bar, this);
    addHelpMenu(bar, QStringLiteral("Preview"),
                tr("<h2>Preview Help</h2><p>Preview shows PDF documents and images.</p>"
                   "<p><b>Converting.</b> Choose File &gt; Save As and pick a format from the Format pop-up menu: "
                   "JPEG, PNG, TIFF, PDF, GIF, BMP and others. Images can become PDFs, and each page of a PDF can "
                   "become an image. Finder's Convert command does the same for several files at once.</p>"
                   "<p><b>Editing images.</b> Select part of an image and choose Tools &gt; Crop. Use Rotate, Flip, "
                   "Adjust Color and Adjust Size in the Tools menu.</p>"));
    connect(edit, &QMenu::aboutToShow, this, &PreviewWindow::updateMenus);
}

void PreviewWindow::updateMenus()
{
    const bool images = m_doc->kind() == Document::Images;
    const int cur = m_view->currentPage();
    m_nav->setSegmentEnabled(0, cur > 0);
    m_nav->setSegmentEnabled(1, cur + 1 < m_doc->count());
    if (QAction *a = m_act.value(QStringLiteral("prev")))
        a->setEnabled(cur > 0);
    if (QAction *a = m_act.value(QStringLiteral("next")))
        a->setEnabled(cur + 1 < m_doc->count());
    if (QAction *a = m_act.value(QStringLiteral("save")))
        a->setEnabled(images && m_doc->isModified());
    if (QAction *a = m_act.value(QStringLiteral("crop")))
        a->setEnabled(images && m_view->hasRectSelection());
    if (QAction *a = m_act.value(QStringLiteral("zoomSel")))
        a->setEnabled(m_view->hasRectSelection());
    if (QAction *a = m_act.value(QStringLiteral("copy")))
        a->setEnabled(m_view->hasRectSelection() || m_view->hasTextSelection() || images);
    if (QAction *a = m_act.value(QStringLiteral("delete")))
        a->setEnabled(images && m_doc->count() > 1);
    if (QAction *a = m_act.value(QStringLiteral("sidebar")))
        a->setText(m_sidebar->isVisible() ? tr("Hide Sidebar") : tr("Show Sidebar"));
    if (QAction *a = m_act.value(QStringLiteral("toolbar")))
        a->setText(titleBar()->toolbarVisible() ? tr("Hide Toolbar") : tr("Show Toolbar"));
}

void PreviewWindow::copy()
{
    if (m_view->hasTextSelection()) {
        QApplication::clipboard()->setText(m_view->selectedText());
        return;
    }
    const QImage img = m_view->hasRectSelection() ? m_view->selectedImage()
                       : m_doc->kind() == Document::Images ? m_doc->image(m_view->currentPage())
                                                           : QImage();
    if (!img.isNull())
        QApplication::clipboard()->setImage(img);
}

void PreviewWindow::crop()
{
    if (!m_view->hasRectSelection() || m_doc->kind() != Document::Images)
        return;
    const int page = m_view->selectionPage();
    const QRectF r = m_view->selectionRect();
    m_view->clearSelection();
    m_doc->crop(page, r);
    if (m_view->autoFit())
        m_view->zoomToFit();
}

bool PreviewWindow::saveImages()
{
    if (m_doc->kind() != Document::Images)
        return false;
    for (int i = 0; i < m_doc->count(); ++i) {
        if (!m_doc->isModified(i))
            continue;
        const QString path = m_doc->path(i);
        QString err;
        Converter::Options opt;
        if (Converter::formatForPath(path).name.isEmpty()) {
            alert(this, tr("The document “%1” could not be saved.").arg(QFileInfo(path).fileName()),
                  tr("Preview can't write this format. Use Save As to choose another."), {tr("OK")});
            return false;
        }
        if (!Converter::writeImages({m_doc->image(i)}, path, opt, &err)) {
            alert(this, tr("The document “%1” could not be saved.").arg(QFileInfo(path).fileName()), err, {tr("OK")});
            return false;
        }
        m_doc->setSaved(i);
    }
    updateTitle();
    updateMenus();
    return true;
}

void PreviewWindow::saveAs()
{
    const int page = m_view->currentPage();
    const QString src = m_doc->path(page);
    const QFileInfo fi(src);
    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);
    auto *name = new QLineEdit(fi.fileName());
    name->setMinimumWidth(260);
    form->addRow(tr("Save As:"), name);
    auto *where = new PopUp;
    const QList<QPair<QString, QString>> places{
        {tr("Desktop"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)},
        {tr("Documents"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)},
        {tr("Pictures"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)},
        {tr("Downloads"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)},
        {QDir(QDir::homePath()).dirName(), QDir::homePath()},
    };
    where->addItem(fi.dir().dirName(), fi.absolutePath());
    where->addSeparator();
    for (const auto &pl : places)
        where->addItem(pl.first, pl.second);
    where->addSeparator();
    where->addItem(tr("Other…"), QString());
    where->setCurrentIndex(0);
    form->addRow(tr("Where:"), where);
    auto *opts = form;
    auto *format = new PopUp;
    const QList<Converter::Format> formats = Converter::writableFormats();
    for (const Converter::Format &f : formats)
        format->addItem(f.name, f.extension);
    Converter::Format cur = Converter::formatForPath(src);
    if (m_doc->kind() == Document::Pdf)
        cur = Converter::formatForPath(QStringLiteral("x.pdf"));
    format->setCurrentIndex(qMax(0, format->findData(cur.extension.isEmpty() ? QStringLiteral("png") : cur.extension)));
    opts->addRow(tr("Format:"), format);
    auto *qualityRow = new QWidget;
    auto *qh = new QHBoxLayout(qualityRow);
    qh->setContentsMargins(0, 0, 0, 0);
    auto *least = new QLabel(tr("Least"));
    least->setFont(Theme::font(10));
    auto *best = new QLabel(tr("Best"));
    best->setFont(Theme::font(10));
    auto *quality = new QSlider(Qt::Horizontal);
    quality->setRange(0, 100);
    quality->setValue(QSettings().value(QStringLiteral("JpegQuality"), 85).toInt());
    quality->setTickPosition(QSlider::TicksBelow);
    quality->setTickInterval(25);
    qh->addWidget(least);
    qh->addWidget(quality, 1);
    qh->addWidget(best);
    opts->addRow(tr("Quality:"), qualityRow);
    auto *dpi = new QSpinBox;
    dpi->setRange(36, 1200);
    dpi->setValue(150);
    dpi->setSuffix(tr(" pixels/inch"));
    opts->addRow(tr("Resolution:"), dpi);
    auto *pages = new PopUp;
    pages->setItems({tr("Current Page"), tr("All Pages")});
    opts->addRow(tr("Pages:"), pages);
    auto *fileSize = new QLabel;
    fileSize->setFont(Theme::font(11));
    opts->addRow(tr("File Size:"), fileSize);
    v->addLayout(form);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *save = new QPushButton(tr("Save"));
    save->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    v->addLayout(buttons);

    const bool pdfSource = m_doc->kind() == Document::Pdf;
    auto refresh = [=] {
        const Converter::Format f = formats.value(format->currentIndex());
        qualityRow->setVisible(f.quality);
        opts->labelForField(qualityRow)->setVisible(f.quality);
        const bool toImage = pdfSource && f.qtName != "pdf";
        dpi->setVisible(toImage);
        opts->labelForField(dpi)->setVisible(toImage);
        pages->setVisible(toImage && m_doc->count() > 1);
        opts->labelForField(pages)->setVisible(toImage && m_doc->count() > 1);
        QString n = name->text();
        const int dot = n.lastIndexOf(QLatin1Char('.'));
        if (dot > 0)
            n = n.left(dot);
        name->setText(n + QLatin1Char('.') + f.extension);
        if (!pdfSource && f.qtName != "pdf") {
            QByteArray buf;
            QBuffer b(&buf);
            b.open(QIODevice::WriteOnly);
            QImage img = m_doc->image(page);
            if (img.width() * img.height() > 4000000)
                img = img.scaled(img.size() / 2);
            QImageWriter w(&b, f.qtName);
            if (f.quality)
                w.setQuality(quality->value());
            w.write(img);
            const qint64 est = m_doc->image(page).width() * m_doc->image(page).height() > 4000000 ? buf.size() * 4 : buf.size();
            fileSize->setText(QLocale().formattedDataSize(est, 0, QLocale::DataSizeTraditionalFormat));
        } else {
            fileSize->setText(QStringLiteral("—"));
        }
        sheet->adjustSize();
    };
    connect(format, &PopUp::activated, sheet, refresh);
    connect(quality, &QSlider::sliderReleased, sheet, refresh);
    connect(where, &PopUp::activated, sheet, [=](int i) {
        if (where->currentData().toString().isEmpty() && i == where->count() - 1) {
            const QString d = Aqua::getExistingDirectory(this, tr("Where"), fi.absolutePath());
            if (!d.isEmpty()) {
                where->addItem(QDir(d).dirName(), d);
                where->setCurrentIndex(where->count() - 1);
            } else {
                where->setCurrentIndex(0);
            }
        }
    });
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
    connect(save, &QPushButton::clicked, sheet, [sheet] { sheet->done(1); });
    refresh();
    name->setFocus();
    name->setSelection(0, qMax(0, int(name->text().lastIndexOf(QLatin1Char('.')))));
    const int r = sheet->exec();
    const QString out = QDir(where->currentData().toString()).filePath(name->text());
    const Converter::Format f = formats.value(format->currentIndex());
    const int q = quality->value();
    const int res = dpi->value();
    const bool allPages = pages->currentIndex() == 1;
    sheet->deleteLater();
    if (r != 1)
        return;
    QSettings().setValue(QStringLiteral("JpegQuality"), q);
    if (QFileInfo::exists(out) && out != src) {
        if (alert(this, tr("“%1” already exists. Do you want to replace it?").arg(QFileInfo(out).fileName()),
                  tr("A file with the same name already exists. Replacing it will overwrite its current contents."),
                  {tr("Replace"), tr("Cancel")}, 1) != 0)
            return;
    }
    Converter::Options opt;
    opt.quality = q;
    opt.dpi = res;
    QString err;
    bool ok;
    if (pdfSource) {
        if (f.qtName != "pdf" && !allPages)
            opt.page = page;
        ok = Converter::convert({src}, out, opt, &err);
    } else {
        QList<QImage> imgs;
        if (f.qtName == "pdf")
            for (int i = 0; i < m_doc->count(); ++i)
                imgs << m_doc->image(i);
        else
            imgs << m_doc->image(page);
        ok = Converter::writeImages(imgs, out, opt, &err);
        if (ok && f.qtName != "pdf" && m_doc->count() == 1)
            m_doc->setSaved(page);
    }
    if (!ok)
        alert(this, tr("The document “%1” could not be saved.").arg(QFileInfo(out).fileName()), err, {tr("OK")});
    updateTitle();
}

void PreviewWindow::print()
{
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dlg(&printer, this);
    dlg.setMinMax(1, m_doc->count());
    if (dlg.exec() != QDialog::Accepted)
        return;
    int from = printer.fromPage() > 0 ? printer.fromPage() - 1 : 0;
    int to = printer.toPage() > 0 ? printer.toPage() - 1 : m_doc->count() - 1;
    QPainter p(&printer);
    const qreal dpi = qMin<qreal>(printer.resolution(), 300);
    for (int i = from; i <= to; ++i) {
        if (i > from)
            printer.newPage();
        const QImage img = m_doc->kind() == Document::Pdf ? m_doc->render(i, dpi / 72.0) : m_doc->image(i);
        const QRect page = printer.pageLayout().paintRectPixels(printer.resolution());
        QSize s = img.size();
        s.scale(page.size(), Qt::KeepAspectRatio);
        if (m_doc->kind() == Document::Images && img.width() < page.width() && img.height() < page.height())
            s = img.size() * (printer.resolution() / 72.0) / 1.0;
        s = s.boundedTo(page.size());
        p.drawImage(QRect(QPoint(0, 0), s), img);
    }
}

void PreviewWindow::goToPageDialog()
{
    bool ok = false;
    const int n = QInputDialog::getInt(this, tr("Go to Page"), tr("Go to page number (1 to %1):").arg(m_doc->count()), m_view->currentPage() + 1, 1,
                                       m_doc->count(), 1, &ok);
    if (ok)
        m_view->goToPage(n - 1);
}

void PreviewWindow::adjustSize()
{
    const int page = m_view->currentPage();
    const QImage img = m_doc->image(page);
    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    auto *title = new QLabel(tr("Image Dimensions"));
    title->setFont(Theme::font(13, true));
    v->addWidget(title);
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);
    auto *fit = new PopUp;
    fit->setItems({tr("Custom"), QStringLiteral("320 × 240"), QStringLiteral("640 × 480"), QStringLiteral("800 × 600"),
                   QStringLiteral("1024 × 768"), QStringLiteral("1280 × 1024"), QStringLiteral("1920 × 1080")});
    form->addRow(tr("Fit into:"), fit);
    auto *w = new QSpinBox, *h = new QSpinBox;
    w->setRange(1, 30000);
    h->setRange(1, 30000);
    w->setValue(img.width());
    h->setValue(img.height());
    auto *unit = new PopUp;
    unit->setItems({tr("pixels"), tr("percent")});
    auto *wr = new QHBoxLayout;
    wr->addWidget(w);
    wr->addWidget(unit);
    wr->addStretch();
    form->addRow(tr("Width:"), wr);
    form->addRow(tr("Height:"), h);
    auto *res = new QSpinBox;
    res->setRange(1, 2400);
    res->setValue(img.dotsPerMeterX() > 100 ? qRound(img.dotsPerMeterX() * 0.0254) : 72);
    res->setSuffix(tr(" pixels/inch"));
    form->addRow(tr("Resolution:"), res);
    auto *prop = new QCheckBox(tr("Scale proportionally"));
    prop->setChecked(true);
    auto *resample = new QCheckBox(tr("Resample image"));
    resample->setChecked(true);
    form->addRow(QString(), prop);
    form->addRow(QString(), resample);
    auto *result = new QLabel;
    result->setFont(Theme::font(11));
    form->addRow(tr("Resulting Size:"), result);
    v->addLayout(form);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *ok = new QPushButton(tr("OK"));
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    v->addLayout(buttons);
    bool guard = false;
    auto pixels = [=](QSpinBox *s, int orig) { return unit->currentIndex() == 1 ? qMax(1, orig * s->value() / 100) : s->value(); };
    auto updateResult = [=] {
        const qint64 bytes = qint64(pixels(w, img.width())) * pixels(h, img.height()) * 4;
        result->setText(QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat));
    };
    connect(w, &QSpinBox::valueChanged, sheet, [=, &guard](int val) {
        if (guard || !prop->isChecked())
            return updateResult();
        guard = true;
        h->setValue(unit->currentIndex() == 1 ? val : qMax(1, qRound(val * double(img.height()) / img.width())));
        guard = false;
        fit->setCurrentIndex(0);
        updateResult();
    });
    connect(h, &QSpinBox::valueChanged, sheet, [=, &guard](int val) {
        if (guard || !prop->isChecked())
            return updateResult();
        guard = true;
        w->setValue(unit->currentIndex() == 1 ? val : qMax(1, qRound(val * double(img.width()) / img.height())));
        guard = false;
        fit->setCurrentIndex(0);
        updateResult();
    });
    connect(unit, &PopUp::activated, sheet, [=, &guard](int i) {
        guard = true;
        w->setValue(i == 1 ? 100 : img.width());
        h->setValue(i == 1 ? 100 : img.height());
        guard = false;
        updateResult();
    });
    connect(fit, &PopUp::activated, sheet, [=, &guard](int i) {
        if (i == 0)
            return;
        const QStringList wh = fit->currentText().split(QStringLiteral(" × "));
        QSize s = img.size();
        s.scale(wh.value(0).toInt(), wh.value(1).toInt(), Qt::KeepAspectRatio);
        guard = true;
        unit->setCurrentIndex(0);
        w->setValue(s.width());
        h->setValue(s.height());
        guard = false;
        updateResult();
    });
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
    connect(ok, &QPushButton::clicked, sheet, [sheet] { sheet->done(1); });
    updateResult();
    const int r = sheet->exec();
    const QSize target(pixels(w, img.width()), pixels(h, img.height()));
    const int dpiValue = res->value();
    const bool doResample = resample->isChecked();
    sheet->deleteLater();
    if (r != 1)
        return;
    QImage out = doResample ? img.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : img;
    out.setDotsPerMeterX(qRound(dpiValue / 0.0254));
    out.setDotsPerMeterY(qRound(dpiValue / 0.0254));
    m_doc->setImage(page, out);
    if (m_view->autoFit())
        m_view->zoomToFit();
}

static QImage colorAdjusted(const QImage &src, const QHash<QString, int> &v)
{
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    const double exposure = std::pow(2.0, v.value(QStringLiteral("exposure")) / 50.0);
    const double contrast = 1 + v.value(QStringLiteral("contrast")) / 100.0;
    const double saturation = 1 + v.value(QStringLiteral("saturation")) / 100.0;
    const double temp = v.value(QStringLiteral("temperature")) / 100.0;
    const double tint = v.value(QStringLiteral("tint")) / 100.0;
    const double sepia = v.value(QStringLiteral("sepia")) / 100.0;
    uchar lut[256];
    for (int i = 0; i < 256; ++i) {
        double x = i / 255.0 * exposure;
        x = (x - 0.5) * contrast + 0.5;
        lut[i] = uchar(qBound(0, int(std::lround(x * 255)), 255));
    }
    for (int y = 0; y < img.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = line[x];
            double r = lut[qRed(c)], g = lut[qGreen(c)], b = lut[qBlue(c)];
            const double l = 0.299 * r + 0.587 * g + 0.114 * b;
            r = l + (r - l) * saturation;
            g = l + (g - l) * saturation;
            b = l + (b - l) * saturation;
            r += temp * 30;
            b -= temp * 30;
            g += tint * 30;
            if (sepia > 0) {
                const double sr = l * 1.07 + 20, sg = l * 0.95 + 5, sb = l * 0.75;
                r = r + (sr - r) * sepia;
                g = g + (sg - g) * sepia;
                b = b + (sb - b) * sepia;
            }
            line[x] = qRgba(qBound(0, int(r), 255), qBound(0, int(g), 255), qBound(0, int(b), 255), qAlpha(c));
        }
    }
    const int sharp = v.value(QStringLiteral("sharpness"));
    if (sharp != 0) {
        const QImage in = img;
        const double k = sharp / 100.0;
        for (int y = 1; y < img.height() - 1; ++y) {
            QRgb *out = reinterpret_cast<QRgb *>(img.scanLine(y));
            const QRgb *a = reinterpret_cast<const QRgb *>(in.constScanLine(y - 1));
            const QRgb *m = reinterpret_cast<const QRgb *>(in.constScanLine(y));
            const QRgb *b = reinterpret_cast<const QRgb *>(in.constScanLine(y + 1));
            for (int x = 1; x < img.width() - 1; ++x) {
                auto ch = [&](int (*f)(QRgb)) {
                    const double blur = (f(a[x]) + f(b[x]) + f(m[x - 1]) + f(m[x + 1]) + 4.0 * f(m[x])) / 8.0;
                    return qBound(0, int(f(m[x]) + (f(m[x]) - blur) * k * 2), 255);
                };
                out[x] = qRgba(ch(qRed), ch(qGreen), ch(qBlue), qAlpha(m[x]));
            }
        }
    }
    return img;
}

void PreviewWindow::adjustColor()
{
    const int page = m_view->currentPage();
    auto *panel = new Panel(this, true);
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setTitle(tr("Adjust Color"));
    const QImage base = m_doc->image(page);
    auto values = std::make_shared<QHash<QString, int>>();
    auto *body = new QWidget;
    auto *form = new QFormLayout(body);
    form->setContentsMargins(14, 12, 14, 12);
    form->setLabelAlignment(Qt::AlignRight);
    QList<QSlider *> sliders;
    const struct {
        const char *key, *label;
        int min, max;
    } rows[] = {{"exposure", "Exposure:", -100, 100},   {"contrast", "Contrast:", -100, 100}, {"saturation", "Saturation:", -100, 100},
                {"temperature", "Temperature:", -100, 100}, {"tint", "Tint:", -100, 100}, {"sepia", "Sepia:", 0, 100},
                {"sharpness", "Sharpness:", -100, 100}};
    auto apply = [this, page, base, values] { m_doc->setImage(page, colorAdjusted(base, *values)); };
    for (const auto &r : rows) {
        auto *s = new QSlider(Qt::Horizontal);
        s->setRange(r.min, r.max);
        s->setValue(0);
        s->setMinimumWidth(200);
        const QString key = QString::fromLatin1(r.key);
        connect(s, &QSlider::valueChanged, panel, [values, key](int v) { values->insert(key, v); });
        connect(s, &QSlider::sliderReleased, panel, apply);
        form->addRow(tr(r.label), s);
        sliders << s;
    }
    auto *buttons = new QHBoxLayout;
    auto *autoLevels = new QPushButton(tr("Auto Levels"));
    auto *reset = new QPushButton(tr("Reset All"));
    buttons->addWidget(autoLevels);
    buttons->addStretch();
    buttons->addWidget(reset);
    form->addRow(buttons);
    connect(reset, &QPushButton::clicked, panel, [this, page, base, sliders, values] {
        for (QSlider *s : sliders) {
            QSignalBlocker b(s);
            s->setValue(0);
        }
        values->clear();
        m_doc->setImage(page, base);
    });
    connect(autoLevels, &QPushButton::clicked, panel, [this, page, base] {
        const QImage img = base.convertToFormat(QImage::Format_ARGB32);
        int hist[3][256] = {};
        for (int y = 0; y < img.height(); y += 2) {
            const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); x += 2) {
                ++hist[0][qRed(l[x])];
                ++hist[1][qGreen(l[x])];
                ++hist[2][qBlue(l[x])];
            }
        }
        const int total = ((img.height() + 1) / 2) * ((img.width() + 1) / 2);
        int lo[3], hi[3];
        for (int c = 0; c < 3; ++c) {
            int acc = 0;
            lo[c] = 0;
            while (lo[c] < 255 && (acc += hist[c][lo[c]]) < total / 200)
                ++lo[c];
            acc = 0;
            hi[c] = 255;
            while (hi[c] > 0 && (acc += hist[c][hi[c]]) < total / 200)
                --hi[c];
            if (hi[c] <= lo[c])
                lo[c] = 0, hi[c] = 255;
        }
        QImage out = img;
        for (int y = 0; y < out.height(); ++y) {
            QRgb *l = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                auto s = [&](int v, int c) { return qBound(0, (v - lo[c]) * 255 / qMax(1, hi[c] - lo[c]), 255); };
                l[x] = qRgba(s(qRed(l[x]), 0), s(qGreen(l[x]), 1), s(qBlue(l[x]), 2), qAlpha(l[x]));
            }
        }
        m_doc->setImage(page, out);
    });
    panel->setCentralWidget(body);
    panel->resize(340, 330);
    panel->show();
}

void PreviewWindow::devShow(const QString &what)
{
    if (what == QLatin1String("saveas"))
        saveAs();
    else if (what == QLatin1String("adjust"))
        adjustColor();
    else if (what == QLatin1String("size"))
        adjustSize();
    else if (what == QLatin1String("search") && m_search)
        search(qEnvironmentVariable("MAVERNIX_SEARCH", QStringLiteral("the")));
}

void PreviewWindow::showInspector()
{
    InspectorPanel::instance()->follow(this);
    InspectorPanel::instance()->show();
    InspectorPanel::instance()->raise();
}

void PreviewWindow::slideshow()
{
    auto *s = new Slideshow(m_doc, m_view->currentPage());
    s->showFullScreen();
}

void PreviewWindow::closeEvent(QCloseEvent *e)
{
    if (m_doc->isModified()) {
        const int r = alert(this, tr("Do you want to save the changes you made in the document “%1”?").arg(m_doc->displayName()),
                            tr("Your changes will be lost if you don't save them."), {tr("Save"), tr("Cancel"), tr("Don’t Save")}, 1);
        if (r == 1 || (r == 0 && !saveImages())) {
            e->ignore();
            return;
        }
    }
    Window::closeEvent(e);
    if (e->isAccepted())
        s_windows.removeAll(this);
}

void PreviewWindow::changeEvent(QEvent *e)
{
    Window::changeEvent(e);
    if (e->type() == QEvent::ActivationChange && isActiveWindow())
        InspectorPanel::instance()->follow(this);
}

InspectorPanel *InspectorPanel::instance()
{
    static InspectorPanel *p = new InspectorPanel;
    return p;
}

InspectorPanel::InspectorPanel()
    : Panel(nullptr, true)
{
    setTitle(tr("General Info"));
    m_body = new QWidget;
    new QFormLayout(m_body);
    setCentralWidget(m_body);
    resize(300, 340);
}

void InspectorPanel::follow(PreviewWindow *w)
{
    m_window = w;
    if (!w)
        return;
    Document *d = w->document();
    const int page = w->view()->currentPage();
    QWidget *body = new QWidget;
    auto *f = new QFormLayout(body);
    f->setContentsMargins(14, 12, 14, 12);
    f->setLabelAlignment(Qt::AlignRight);
    auto row = [f](const QString &k, const QString &v) {
        if (v.isEmpty())
            return;
        auto *key = new QLabel(k);
        key->setFont(Theme::font(11, true));
        auto *val = new QLabel(v);
        val->setFont(Theme::font(11));
        val->setWordWrap(true);
        val->setTextInteractionFlags(Qt::TextSelectableByMouse);
        f->addRow(key, val);
    };
    const QFileInfo fi(d->path(page));
    auto *icon = new QLabel;
    icon->setPixmap(QFileIconProvider().icon(fi).pixmap(48, 48));
    auto *nm = new QLabel(fi.fileName());
    nm->setFont(Theme::font(13, true));
    nm->setWordWrap(true);
    auto *head = new QHBoxLayout;
    head->addWidget(icon);
    head->addWidget(nm, 1);
    f->addRow(head);
    const QString size = QLocale().formattedDataSize(fi.size(), 1, QLocale::DataSizeTraditionalFormat);
    if (d->kind() == Document::Pdf) {
        const auto info = d->info();
        row(tr("Kind:"), tr("PDF Document"));
        row(tr("File Size:"), size);
        row(tr("Title:"), info.value(QStringLiteral("Title")));
        row(tr("Author:"), info.value(QStringLiteral("Author")));
        row(tr("Subject:"), info.value(QStringLiteral("Subject")));
        row(tr("Keywords:"), info.value(QStringLiteral("Keywords")));
        row(tr("Content creator:"), info.value(QStringLiteral("Creator")));
        row(tr("PDF producer:"), info.value(QStringLiteral("Producer")));
        row(tr("Version:"), info.value(QStringLiteral("Version")));
        row(tr("Number of pages:"), info.value(QStringLiteral("Pages")));
        row(tr("Encrypted:"), info.value(QStringLiteral("Encrypted")));
        const QSizeF ps = d->pageSize(page);
        row(tr("Page size:"), tr("%1 × %2 inches").arg(ps.width() / 72, 0, 'f', 2).arg(ps.height() / 72, 0, 'f', 2));
    } else {
        const QImage img = d->image(page);
        QImageReader r(fi.filePath());
        row(tr("Kind:"), QString::fromLatin1(r.format()).toUpper() + tr(" image"));
        row(tr("File Size:"), size);
        row(tr("Image Size:"), tr("%1 × %2 pixels").arg(img.width()).arg(img.height()));
        const int dpi = img.dotsPerMeterX() > 100 ? qRound(img.dotsPerMeterX() * 0.0254) : 72;
        row(tr("Image DPI:"), tr("%1 pixels/inch").arg(dpi));
        row(tr("Color Model:"), img.isGrayscale() ? tr("Gray") : tr("RGB"));
        row(tr("Alpha channel:"), img.hasAlphaChannel() ? tr("Yes") : tr("No"));
        row(tr("Depth:"), QString::number(img.depth()));
    }
    row(tr("Created:"), QLocale().toString(fi.birthTime().isValid() ? fi.birthTime() : fi.metadataChangeTime(), QLocale::LongFormat));
    row(tr("Modified:"), QLocale().toString(fi.lastModified(), QLocale::LongFormat));
    setCentralWidget(body);
    if (m_body)
        m_body->deleteLater();
    m_body = body;
}

Slideshow::Slideshow(Document *doc, int start)
    : m_doc(doc)
    , m_index(start)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Slideshow"));
    setCursor(Qt::BlankCursor);
    QPalette p = palette();
    p.setColor(QPalette::Window, Qt::black);
    setPalette(p);
    setAutoFillBackground(true);
    QTimer::singleShot(0, this, [this] { go(m_index); });
}

void Slideshow::go(int i)
{
    if (!m_doc || i < 0 || i >= m_doc->count())
        return;
    m_index = i;
    const QSizeF ps = m_doc->pageSize(i);
    const qreal s = qMin(width() / ps.width(), height() / ps.height()) * devicePixelRatioF();
    m_image = m_doc->kind() == Document::Pdf ? m_doc->render(i, s) : m_doc->image(i);
    update();
}

void Slideshow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    if (m_image.isNull())
        return;
    QSizeF s = m_image.size();
    s.scale(size(), Qt::KeepAspectRatio);
    if (m_doc && m_doc->kind() == Document::Images && m_image.width() <= width() && m_image.height() <= height())
        s = m_image.size();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s), m_image);
}

void Slideshow::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Escape:
        close();
        break;
    case Qt::Key_Left:
    case Qt::Key_Up:
    case Qt::Key_PageUp:
    case Qt::Key_Backspace:
        go(m_index - 1);
        break;
    default:
        go(m_index + 1);
        break;
    }
}

void Slideshow::mousePressEvent(QMouseEvent *)
{
    go(m_index + 1);
}
