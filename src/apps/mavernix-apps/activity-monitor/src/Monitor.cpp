#include "Monitor.h"

#include "AquaApp.h"
#include "AquaArt.h"
#include "AquaPaint.h"
#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QFile>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStackedWidget>
#include <QDateTime>
#include <QDir>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <QVBoxLayout>

#include <csignal>
#include <cmath>
#include <unistd.h>

using namespace Aqua;

static const int SortRole = Qt::UserRole + 1;
static const int PidRole = Qt::UserRole + 2;

static const QColor kUser(80, 220, 60), kSystem(230, 40, 40), kNice(60, 120, 255);
static const QColor kFree(80, 200, 50), kWired(220, 40, 40), kActive(235, 200, 30), kInactive(40, 110, 230);
static const QColor kIn(60, 120, 255), kOut(230, 40, 40);

HistoryGraph::HistoryGraph(Style style, QWidget *parent)
    : QWidget(parent)
    , m_style(style)
{
    setMinimumSize(160, 70);
}

void HistoryGraph::add(double a, double b)
{
    m_av << a;
    m_bv << b;
    const int keep = 600;
    if (m_av.size() > keep) {
        m_av.remove(0, m_av.size() - keep);
        m_bv.remove(0, m_bv.size() - keep);
    }
    update();
}

void HistoryGraph::clear()
{
    m_av.clear();
    m_bv.clear();
    update();
}

void HistoryGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QRect r = rect();
    if (m_light) {
        const bool moj = Theme::mojave(), dark = Theme::dark();
        p.setFont(Theme::font(10, true));
        p.setPen(dark ? QColor(166, 166, 168) : moj ? QColor(127, 127, 127) : QColor(95, 95, 95));
        p.drawText(QRectF(0, 4.5, r.width(), 13), Qt::AlignCenter, m_caption);
        const QColor rule = dark ? QColor(166, 166, 168) : moj ? QColor(198, 198, 198) : QColor(220, 220, 220);
        if (moj) {
            p.fillRect(QRectF(14, 22, r.width() - 28, 1), rule);
        } else {
            QLinearGradient g(14, 0, r.width() - 14, 0);
            QColor clear = rule;
            clear.setAlpha(0);
            g.setColorAt(0, clear);
            g.setColorAt(0.2, rule);
            g.setColorAt(0.8, rule);
            g.setColorAt(1, clear);
            p.fillRect(QRectF(14, 22, r.width() - 28, 1), g);
        }
        p.translate(0, 24);
        r = QRect(0, 0, r.width(), r.height() - 26);
    } else {
        p.fillRect(r, Qt::black);
        if (Theme::mountainLion() && r.width() < 120)
            p.setPen(Qt::NoPen);
        else
            p.setPen(QColor(40, 40, 40));
        for (int y = r.height() / 4; y < r.height(); y += r.height() / 4)
            p.drawLine(0, y, r.width(), y);
        for (int x = r.width() - 25; x > 0; x -= 25)
            p.drawLine(x, 0, x, r.height());
    }
    const int step = m_light ? 1 : 2;
    const int n = qMin(int(m_av.size()), r.width() / step + 1);
    double max = m_fixedMax;
    if (max <= 0) {
        for (int i = m_av.size() - n; i < m_av.size(); ++i)
            max = qMax(max, m_style == Stacked ? m_av[i] + m_bv[i] : qMax(m_av[i], m_bv[i]));
        max = qMax(max * 1.1, 1.0);
    }
    for (int k = 0; k < n; ++k) {
        const int i = int(m_av.size()) - 1 - k;
        const int x = r.width() - (k + 1) * step;
        if (m_style == Stacked) {
            const int ha = int(m_av[i] / max * r.height());
            const int hb = int(m_bv[i] / max * r.height());
            p.fillRect(QRect(x, r.height() - hb, step, hb), m_b);
            p.fillRect(QRect(x, r.height() - hb - ha, step, ha), m_a);
        } else {
            const int mid = r.height() / 2;
            const int ha = int(m_av[i] / max * (mid - 1));
            const int hb = int(m_bv[i] / max * (mid - 1));
            p.fillRect(QRect(x, mid - ha, step, ha), m_a);
            p.fillRect(QRect(x, mid, step, hb), m_b);
        }
    }
    if (m_light) {
        if (m_style == Mirrored) {
            p.setPen(Theme::dark() ? QColor(80, 80, 80) : QColor(210, 210, 210));
            p.drawLine(0, r.height() / 2, r.width(), r.height() / 2);
        }
        return;
    }
    if (m_style == Mirrored) {
        p.setPen(QColor(90, 90, 90));
        p.drawLine(0, r.height() / 2, r.width(), r.height() / 2);
        if (m_fixedMax <= 0) {
            p.setPen(QColor(220, 220, 220));
            QFont f = Theme::font(9);
            p.setFont(f);
            p.drawText(QRect(4, 2, r.width() - 8, 12), Qt::AlignLeft | Qt::AlignTop,
                       QStringLiteral("Peak: %1").arg(m_unit.isEmpty() ? QString::number(max / 1.1, 'f', 0)
                                                                     : Sampler::formatBytes(qint64(max / 1.1)) + m_unit));
        }
    }
    p.setPen(QColor(100, 100, 100));
    p.drawRect(r.adjusted(0, 0, -1, -1));
}

PieChart::PieChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(110, 100);
}

void PieChart::setSlices(const QList<QPair<double, QColor>> &slices, const QString &caption)
{
    m_slices = slices;
    m_caption = caption;
    update();
}

void PieChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int capH = 16;
    const qreal d = qMin(width() - 10, height() - capH - 14);
    const QRectF top((width() - d) / 2, 4, d, d * 0.82);
    const qreal depth = d * 0.1;
    double total = 0;
    for (const auto &s : m_slices)
        total += qMax(0.0, s.first);
    if (total <= 0)
        total = 1;
    auto drawSlices = [&](const QRectF &rect, bool side) {
        double start = 90 * 16;
        for (const auto &s : m_slices) {
            const double span = -s.first / total * 360 * 16;
            QColor c = side ? s.second.darker(160) : s.second;
            QRadialGradient g(rect.center() - QPointF(rect.width() * 0.15, rect.height() * 0.2), rect.width() * 0.75);
            g.setColorAt(0, side ? c : c.lighter(135));
            g.setColorAt(1, side ? c.darker(120) : c);
            p.setBrush(g);
            p.setPen(QPen(side ? c.darker(130) : c.darker(150), 0.8));
            p.drawPie(rect, int(start), int(span));
            start += span;
        }
    };
    for (int i = int(depth); i > 0; --i)
        drawSlices(top.translated(0, i), true);
    drawSlices(top, false);
    QLinearGradient gloss(top.topLeft(), QPointF(top.left(), top.center().y()));
    gloss.setColorAt(0, QColor(255, 255, 255, 120));
    gloss.setColorAt(1, QColor(255, 255, 255, 0));
    p.setBrush(gloss);
    p.setPen(Qt::NoPen);
    p.drawEllipse(top.adjusted(d * 0.12, 2, -d * 0.12, -top.height() * 0.45));
    p.setPen(Theme::c().text);
    p.setFont(Theme::font(11, true));
    p.drawText(QRectF(0, height() - capH, width(), capH), Qt::AlignCenter, m_caption);
}

static QIcon stopIcon()
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPolygonF oct;
    for (int i = 0; i < 8; ++i) {
        const double a = (22.5 + 45 * i) * M_PI / 180;
        oct << QPointF(32 + 27 * std::cos(a), 33 + 27 * std::sin(a));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 50));
    p.drawPolygon(oct.translated(0, 1.5));
    QLinearGradient g(0, 6, 0, 60);
    g.setColorAt(0, QColor(236, 104, 98));
    g.setColorAt(0.5, QColor(214, 70, 64));
    g.setColorAt(1, QColor(176, 40, 36));
    p.setPen(QPen(QColor(150, 40, 36), 1.4));
    p.setBrush(g);
    p.drawPolygon(oct);
    QLinearGradient gloss(0, 6, 0, 33);
    gloss.setColorAt(0, QColor(255, 255, 255, 90));
    gloss.setColorAt(1, QColor(255, 255, 255, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(gloss);
    p.drawPolygon(oct);
    return QIcon(pm);
}

static QIcon infoIcon()
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QRadialGradient g(QPointF(26, 20), 40);
    g.setColorAt(0, QColor(120, 180, 255));
    g.setColorAt(1, QColor(20, 70, 190));
    p.setPen(QPen(QColor(10, 40, 120), 1.5));
    p.setBrush(g);
    p.drawEllipse(QRectF(4, 4, 56, 56));
    QLinearGradient gl(0, 5, 0, 32);
    gl.setColorAt(0, QColor(255, 255, 255, 170));
    gl.setColorAt(1, QColor(255, 255, 255, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(gl);
    p.drawEllipse(QRectF(12, 6, 40, 26));
    QFont f(QStringLiteral("Georgia"));
    f.setPixelSize(38);
    f.setBold(true);
    f.setItalic(true);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 2, 64, 62), Qt::AlignCenter, QStringLiteral("i"));
    return QIcon(pm);
}

static QIcon sampleIcon()
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF pie(8, 12, 40, 40);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 40));
    p.drawEllipse(pie.translated(0, 2));
    QRadialGradient face(pie.center() - QPointF(6, 8), 30);
    face.setColorAt(0, QColor(252, 246, 236));
    face.setColorAt(1, QColor(222, 208, 190));
    p.setBrush(face);
    p.setPen(QPen(QColor(150, 140, 128), 1.2));
    p.drawEllipse(pie);
    QRadialGradient slice(pie.center(), 22);
    slice.setColorAt(0, QColor(238, 120, 120));
    slice.setColorAt(1, QColor(200, 60, 60));
    p.setBrush(slice);
    p.setPen(QPen(QColor(170, 50, 50), 1));
    p.drawPie(pie, 30 * 16, 70 * 16);
    p.setPen(QPen(QColor(70, 70, 74), 4.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(48, 30), QPointF(58, 40));
    QRadialGradient lens(QPointF(38, 18), 14);
    lens.setColorAt(0, QColor(255, 255, 255, 120));
    lens.setColorAt(1, QColor(200, 220, 240, 90));
    p.setBrush(lens);
    p.setPen(QPen(QColor(90, 90, 94), 2.6));
    p.drawEllipse(QPointF(40, 22), 11, 11);
    return QIcon(pm);
}

static Monitor *s_monitor = nullptr;

Monitor *Monitor::instance()
{
    return s_monitor;
}

class RowDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QSize sz = QStyledItemDelegate::sizeHint(opt, idx);
        sz.setHeight(18);
        return sz;
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        if (!Theme::mavericks() || idx.column() != 1 )
            return QStyledItemDelegate::paint(p, opt, idx);
        QStyleOptionViewItem o = opt;
        initStyleOption(&o, idx);
        const QWidget *w = opt.widget;
        QStyle *st = w ? w->style() : QApplication::style();
        st->drawPrimitive(QStyle::PE_PanelItemViewItem, &o, p, w);
        o.rect.adjust(17, 0, 0, 0);
        st->drawControl(QStyle::CE_ItemViewItem, &o, p, w);
    }
};

class ProcessProxy : public QSortFilterProxyModel {
public:
    std::function<bool(int pid)> accept;
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        const QModelIndex idx = sourceModel()->index(row, 0, parent);
        const int pid = idx.data(PidRole).toInt();
        if (accept && !accept(pid))
            return false;
        const QString q = filterRegularExpression().pattern();
        if (q.isEmpty())
            return true;
        const QString name = sourceModel()->index(row, 1, parent).data().toString();
        return name.contains(q, Qt::CaseInsensitive) || QString::number(pid).startsWith(q) ||
               sourceModel()->index(row, 2, parent).data().toString().contains(q, Qt::CaseInsensitive);
    }
};

Monitor::Monitor()
    : m_uid(getuid())
{
    s_monitor = this;
    m_mav = Theme::mavericks();
    setTitle(QStringLiteral("Activity Monitor"));
    static Sampler *shared = new Sampler(qApp);
    m_sampler = shared;
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, m_sampler, &Sampler::sample);
    connect(m_sampler, &Sampler::sampled, this, &Monitor::refresh);

    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels({tr("PID"), tr("Process Name"), tr("User"), tr("% CPU"), tr("Threads"),
                                        m_mav ? tr("Memory") : tr("Real Mem"), tr("Kind"), tr("Virtual Mem"), tr("Shared Mem"),
                                        tr("Private Mem"), tr("CPU Time"), tr("Idle Wake Ups"), tr("Bytes Written"), tr("Bytes Read"),
                                        tr("Energy Impact"), tr("Sent Bytes"), tr("Rcvd Bytes")});
    if (Theme::mavericks())
        for (int i = 0; i < ColCount; ++i)
            if (i != ColName && i != ColUser && i != ColKind)
                m_model->setHeaderData(i, Qt::Horizontal, int(Theme::mojave() ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignCenter), Qt::TextAlignmentRole);
    auto *proxy = new ProcessProxy(this);
    proxy->accept = [this](int pid) { return accepts(m_sampler->processes().value(pid)); };
    m_proxy = proxy;
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(SortRole);
    m_proxy->setRecursiveFilteringEnabled(true);
    m_proxy->setDynamicSortFilter(true);

    m_view = new QTreeView;
    m_view->setModel(m_proxy);
    m_view->setRootIsDecorated(false);
    m_view->setUniformRowHeights(true);
    m_view->setAlternatingRowColors(true);
    m_view->setSortingEnabled(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setIconSize(QSize(16, 16));
    m_view->setItemDelegate(new RowDelegate(m_view));
    m_view->setFont(Theme::font(11));
    m_view->header()->setFont(Theme::font(11));
    m_view->header()->setStretchLastSection(false);
    m_view->header()->setSectionsMovable(true);
    m_view->sortByColumn(ColCpu, Qt::DescendingOrder);
    const int widths[] = {56, 220, 110, 84, 64, 80, 96, 86, 86, 86, 80, 92, 92, 86, 92, 86, 86};
    static_assert(sizeof(widths) / sizeof(*widths) == ColCount, "a width for every column");
    for (int i = 0; i < ColCount; ++i)
        m_view->setColumnWidth(i, widths[i]);
    const QSettings s;
    if (m_mav) {
        m_view->setColumnWidth(ColName, 200);
        m_view->setColumnWidth(ColPid, 52);
        m_view->setColumnWidth(ColCpu, 86);
        for (int c : {int(ColReal), int(ColRead), int(ColSent), int(ColRcvd)})
            m_view->setColumnWidth(c, 96);
        for (int c : {int(ColWritten), int(ColEnergy), int(ColWakeups)})
            m_view->setColumnWidth(c, 108);
        if (!Theme::mojave()) {
            m_view->setColumnWidth(ColName, 202);
            m_view->setColumnWidth(ColCpu, 79);
            m_view->setColumnWidth(ColCpuTime, 67);
            m_view->setColumnWidth(ColThreads, 59);
            m_view->setColumnWidth(ColWakeups, 97);
            m_view->setColumnWidth(ColPid, 42);
        }
        if (Theme::mojave()) {
            m_view->setColumnWidth(ColName, 202);
            m_view->setColumnWidth(ColCpu, 78);
            m_view->setColumnWidth(ColCpuTime, 74);
            m_view->setColumnWidth(ColThreads, 63);
            m_view->setColumnWidth(ColWakeups, 101);
            m_view->setColumnWidth(ColPid, 43);
        }
        m_view->header()->setStretchLastSection(true);
        m_view->header()->setSectionsMovable(false);
    } else {
        m_view->header()->setSectionResizeMode(ColName, QHeaderView::Stretch);
        const QList<QVariant> hidden =
            s.value(QStringLiteral("HiddenColumns"), QVariantList{ColKind, ColShared, ColPrivate, ColCpuTime}).toList();
        for (const QVariant &h : hidden)
            m_view->setColumnHidden(h.toInt(), true);
        for (int c = ColWakeups; c < ColCount; ++c)
            m_view->setColumnHidden(c, true);
    }
    connect(m_view, &QTreeView::doubleClicked, this, [this] { inspectSelected(); });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        const bool any = !selectedPids().isEmpty();
        for (QWidget *w : m_needSelection)
            w->setEnabled(any);
        for (const char *k : {"quit", "inspect", "sample", "signal"})
            if (QAction *a = m_act.value(QString::fromLatin1(k)))
                a->setEnabled(any);
    });

    auto *split = new QSplitter(Qt::Vertical);
    split->setHandleWidth(1);
    split->addWidget(m_view);
    split->addWidget(m_mav ? buildBottomMavericks() : buildBottom());
    split->setStretchFactor(0, 1);
    split->setChildrenCollapsible(false);
    setCentralWidget(split);

    if (m_mav)
        buildToolbarMavericks();
    else
        buildToolbar();
    connect(m_show, &PopUp::activated, this, [this](int i) {
        QSettings().setValue(QStringLiteral("Show"), i);
        if (i == SelectedProcesses)
            m_selectedFilter = QSet<int>(selectedPids().begin(), selectedPids().end());
        if ((i == AllHierarchically) != m_hier)
            rebuildModel();
        m_proxy->invalidate();
        if (m_hier)
            m_view->expandAll();
        updateTitle();
    });
    connect(m_filter, &SearchField::textChanged, this, [this](const QString &t) {
        m_proxy->setFilterRegularExpression(QRegularExpression(QRegularExpression::escape(t)));
        m_proxy->setFilterFixedString(t);
        if (m_hier)
            m_view->expandAll();
    });
    titleBar()->setToolbarVisible(true);
    m_view->setFocus();
    updateTitle();
    if (m_mav) {
        int tab = s.value(QStringLiteral("Tab"), 0).toInt();
        if (qEnvironmentVariableIsSet("MAVERNIX_TAB"))
            tab = qEnvironmentVariableIntValue("MAVERNIX_TAB");
        setTab(qBound(0, tab, 4));
    }
    buildMenus();
    publishMenus();
    restoreFrame(QStringLiteral("Frame"), QSize(800, 620));

    m_sampler->sample();
    QTimer::singleShot(400, m_sampler, &Sampler::sample);
    setInterval(QSettings().value(QStringLiteral("Interval"), 2000).toInt());

    setProperty("builtDesign", int(Theme::design()));
    connect(&Theme::instance(), &Theme::designChanged, this, [this] {
        if (property("builtDesign").toInt() == int(Theme::design()))
            return;
        saveFrame(QStringLiteral("Frame"));
        const bool shown = isVisible();
        QPointer<Monitor> old(this);
        QTimer::singleShot(0, qApp, [old, shown] {
            if (!old)
                return;
            old->hide();
            old->deleteLater();
            auto *m = new Monitor;
            if (shown)
                m->show();
        });
    });
}

void Monitor::updateTitle()
{
    if (m_mav)
        setTitle(tr("Activity Monitor (%1)").arg(m_show->currentText()));
}

void Monitor::closeEvent(QCloseEvent *e)
{
    saveFrame(QStringLiteral("Frame"));
    if (m_mav) {
        QSettings().setValue(QStringLiteral("Tab"), m_tab);
    } else {
        QList<QVariant> hidden;
        for (int i = 0; i < ColCount; ++i)
            if (m_view->isColumnHidden(i))
                hidden << i;
        QSettings().setValue(QStringLiteral("HiddenColumns"), hidden);
    }
    Window::closeEvent(e);
}

static QMenu *searchMenu(QWidget *parent)
{
    auto *m = new QMenu(parent);
    m->addAction(QObject::tr("Recent Searches"))->setEnabled(false);
    m->addAction(QObject::tr("No Recent Searches"))->setEnabled(false);
    return m;
}

void Monitor::buildToolbar()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    auto *quit = new ToolItem(stopIcon(), tr("Quit Process"));
    const QIcon inspectArt = Aqua::artIcon(QStringLiteral("ml-inspect"));
    const QIcon sampleArt = Aqua::artIcon(QStringLiteral("ml-sample"));
    auto *inspect = new ToolItem(inspectArt.isNull() ? infoIcon() : inspectArt, tr("Inspect"));
    auto *sample = new ToolItem(sampleArt.isNull() ? sampleIcon() : sampleArt, tr("Sample Process"));
    connect(quit, &ToolItem::clicked, this, &Monitor::quitSelected);
    connect(inspect, &ToolItem::clicked, this, &Monitor::inspectSelected);
    connect(sample, &ToolItem::clicked, this, &Monitor::sampleSelected);
    tl->setContentsMargins(4, 1, 8, 2);
    tl->setSpacing(1);
    tl->addWidget(quit);
    tl->addWidget(inspect);
    tl->addWidget(sample);
    for (ToolItem *t : {quit, inspect, sample}) {
        t->setEnabled(false);
        m_needSelection << t;
    }
    tl->addStretch();
    m_show = new PopUp(nullptr, PopUp::Small);
    m_show->setItems({tr("All Processes"), tr("All Processes, Hierarchically"), tr("My Processes"), tr("System Processes"),
                      tr("Other User Processes"), tr("Active Processes"), tr("Inactive Processes"), tr("Windowed Processes"),
                      tr("Selected Processes")});
    m_show->setCurrentIndex(QSettings().value(QStringLiteral("Show"), int(MyProcesses)).toInt());
    m_show->setTextured(true);
    m_show->setMinimumTextWidth(169);
    tl->addWidget(new ToolItem(m_show, tr("Show")));
    tl->addSpacing(6);
    m_filter = new SearchField;
    m_filter->setPlaceholder(Theme::mojave() ? tr("Search") : tr("Filter"));
    m_filter->setFixedWidth(152);
    m_filter->setMenu(searchMenu(this));
    tl->addWidget(new ToolItem(m_filter, tr("Filter")));
}

void Monitor::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = QStringLiteral("Activity Monitor");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = m_mav ? tr("Mavernix Activity Monitor\nDrawn after Activity Monitor 10.9") : tr("Mavernix Activity Monitor\nDrawn after Activity Monitor 10.6");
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

    QMenu *file = bar->addMenu(tr("File"));
    act(file, QString(), tr("Close"), seq("Ctrl+W"), [this] { close(); });
    act(file, QString(), tr("Save…"), seq("Ctrl+S"), [this] {
        QString text;
        for (const ProcInfo &p : m_sampler->processes())
            text += QStringLiteral("%1\t%2\t%3\t%4\t%5\n").arg(p.pid).arg(p.name, p.user).arg(p.cpu, 0, 'f', 1).arg(Sampler::formatBytes(p.rss));
        const QString path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + QStringLiteral("/Activity Monitor.txt");
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(text.toUtf8());
    });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, QString(), tr("Copy"), seq("Ctrl+C"), [this] {
        QStringList lines;
        for (int pid : selectedPids()) {
            const ProcInfo p = m_sampler->processes().value(pid);
            lines << QStringLiteral("%1\t%2\t%3\t%4").arg(p.pid).arg(p.name, p.user).arg(p.cpu, 0, 'f', 1);
        }
        QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
    });
    act(edit, QString(), tr("Select All"), seq("Ctrl+A"), [this] { m_view->selectAll(); });
    edit->addSeparator();
    act(edit, QString(), tr("Find"), seq("Ctrl+F"), [this] { m_filter->setFocus(); });

    QMenu *view = bar->addMenu(tr("View"));
    QMenu *cols = view->addMenu(tr("Columns"));
    for (int i = 0; i < ColCount; ++i) {
        if (i == ColName)
            continue;
        QAction *a = cols->addAction(m_model->headerData(i, Qt::Horizontal).toString());
        a->setCheckable(true);
        a->setChecked(!m_view->isColumnHidden(i));
        connect(a, &QAction::toggled, this, [this, i](bool on) { m_view->setColumnHidden(i, !on); });
    }
    view->addSeparator();
    auto *showGroup = new QActionGroup(this);
    for (int i = 0; i <= SelectedProcesses; ++i) {
        QAction *a = view->addAction(m_show->itemText(i));
        a->setCheckable(true);
        showGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] {
            m_show->setCurrentIndex(i);
            emit m_show->activated(i);
        });
        connect(view, &QMenu::aboutToShow, a, [this, a, i] { a->setChecked(m_show->currentIndex() == i); });
    }
    view->addSeparator();
    act(view, QString(), tr("Filter Processes"), seq("Ctrl+Alt+F"), [this] { m_filter->setFocus(); });
    act(view, QStringLiteral("inspect"), tr("Inspect Process"), seq("Ctrl+I"), [this] { inspectSelected(); });
    act(view, QStringLiteral("sample"), tr("Sample Process"), seq("Ctrl+Alt+S"), [this] { sampleSelected(); });
    act(view, QStringLiteral("quit"), tr("Quit Process"), seq("Ctrl+Alt+Q"), [this] { quitSelected(); });
    act(view, QStringLiteral("signal"), tr("Send Signal to Process…"), QKeySequence(), [this] { sendSignal(); });
    view->addSeparator();
    QMenu *freq = view->addMenu(tr("Update Frequency"));
    auto *fg = new QActionGroup(this);
    const struct {
        const char *t;
        int ms;
    } freqs[] = {{"Very often (0.5 sec)", 500}, {"Often (1 sec)", 1000}, {"Normally (2 sec)", 2000}, {"Less often (5 sec)", 5000}};
    for (const auto &f : freqs) {
        QAction *a = freq->addAction(tr(f.t));
        a->setCheckable(true);
        a->setChecked(QSettings().value(QStringLiteral("Interval"), 2000).toInt() == f.ms);
        fg->addAction(a);
        const int ms = f.ms;
        connect(a, &QAction::triggered, this, [this, ms] { setInterval(ms); });
    }
    act(view, QString(), tr("Clear CPU History"), seq("Ctrl+K"), [this] { m_cpuGraph->clear(); });

    QMenu *win = addWindowMenu(bar, this);
    QAction *first = win->actions().value(3);
    auto *am = new QAction(tr("Activity Monitor"), this);
    am->setShortcut(seq("Ctrl+1"));
    connect(am, &QAction::triggered, this, [this] {
        show();
        raise();
        activateWindow();
    });
    auto *usage = new QAction(tr("CPU Usage"), this);
    usage->setShortcut(seq("Ctrl+2"));
    connect(usage, &QAction::triggered, this, [this] {
        static QPointer<CpuUsage> w;
        if (!w)
            w = new CpuUsage(m_sampler);
        w->show();
        w->raise();
    });
    auto *hist = new QAction(tr("CPU History"), this);
    hist->setShortcut(seq("Ctrl+3"));
    connect(hist, &QAction::triggered, this, [this] {
        static QPointer<CpuHistory> w;
        if (!w)
            w = new CpuHistory(m_sampler);
        w->show();
        w->raise();
    });
    for (QAction *a : {am, usage, hist}) {
        addAction(a);
        win->insertAction(first, a);
    }
    win->insertSeparator(first);
    addHelpMenu(bar, QStringLiteral("Activity Monitor"),
                tr("<h2>Activity Monitor Help</h2><p>Activity Monitor shows the processes running on this computer and how "
                   "they use its processor, memory, disks and network.</p>"
                   "<p>Select a process and click <b>Quit Process</b> to end it, or <b>Inspect</b> for details. "
                   "Use the <b>Show</b> menu to choose which processes appear, and the tabs below the list for "
                   "CPU, System Memory, Disk Activity, Disk Usage and Network.</p>"));
    for (const char *k : {"quit", "inspect", "sample", "signal"})
        m_act.value(QString::fromLatin1(k))->setEnabled(false);
}

static QLabel *valueLabel()
{
    auto *l = new QLabel(QStringLiteral("0"));
    l->setFont(Theme::font(11));
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    l->setMinimumWidth(80);
    return l;
}

class Swatch : public QWidget {
public:
    explicit Swatch(const QColor &c)
        : m_color(c)
    {
        setFixedSize(20, 20);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        Paint::vgradient(p, QRectF(rect()), QColor(252, 252, 252), QColor(222, 222, 222));
        p.setPen(QColor(150, 150, 150));
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        const QRectF in = QRectF(rect()).adjusted(5, 5, -5, -5);
        p.fillRect(in, m_color);
        p.setPen(QColor(0, 0, 0, 140));
        p.drawRect(in.adjusted(-0.5, -0.5, 0.5, 0.5));
    }

private:
    QColor m_color;
};

QWidget *Monitor::buildBottom()
{
    auto *tabs = new QTabWidget;
    tabs->setDocumentMode(false);
    tabs->setMinimumHeight(190);
    auto addPair = [this](QGridLayout *g, int row, int col, const QString &key, const QString &label, const QColor &color = QColor()) {
        col = col == 0 ? 0 : 4;
        g->setColumnMinimumWidth(3, 40);
        auto *l = new QLabel(label);
        l->setFont(Theme::font(11));
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        g->addWidget(l, row, col);
        QLabel *v = valueLabel();
        v->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        v->setMinimumWidth(70);
        if (color.isValid() && color != QColor(Qt::black)) {
            QPalette p = v->palette();
            p.setColor(QPalette::WindowText, Theme::dark() ? color : color.darker(135));
            v->setPalette(p);
        }
        g->addWidget(v, row, col + 1);
        if (color.isValid()) {
            auto *sw = new Swatch(color);
            g->addWidget(sw, row, col + 2, Qt::AlignLeft | Qt::AlignVCenter);
        }
        m_values.insert(key, v);
    };
    auto boxed = [](const QString &title, QWidget *w) {
        auto *box = new QWidget;
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(2);
        auto *t = new QLabel(title);
        t->setFont(Theme::font(11));
        t->setAlignment(Qt::AlignCenter);
        if (Theme::mountainLion()) {
            v->addWidget(t);
            v->addWidget(w, 1);
        } else {
            v->addWidget(w, 1);
            v->addWidget(t);
        }
        return box;
    };

    auto *cpu = new QWidget;
    auto *ch = new QHBoxLayout(cpu);
    ch->setContentsMargins(16, 10, 16, 8);
    auto *cg = new QGridLayout;
    addPair(cg, 0, 0, QStringLiteral("user"), tr("% User:"), kUser);
    addPair(cg, 1, 0, QStringLiteral("system"), tr("% System:"), kSystem);
    addPair(cg, 2, 0, QStringLiteral("idle"), tr("% Idle:"), QColor(Qt::black));
    addPair(cg, 0, 2, QStringLiteral("threads"), tr("Threads:"));
    addPair(cg, 1, 2, QStringLiteral("procs"), tr("Processes:"));
    cg->setRowStretch(4, 1);
    ch->addLayout(cg);
    ch->addSpacing(20);
    m_cpuGraph = new HistoryGraph(HistoryGraph::Stacked);
    m_cpuGraph->setColors(kUser, kSystem);
    m_cpuGraph->setFixedMax(100);
    m_cpuGraph->setFixedSize(Theme::mountainLion() ? QSize(94, 70) : QSize(182, 66));
    auto *cpuBox = boxed(tr("CPU Usage"), m_cpuGraph);
    if (Theme::mountainLion()) {
        ch->addSpacing(96);
        ch->addWidget(cpuBox, 0, Qt::AlignTop);
        ch->addStretch(1);
    } else {
        ch->addStretch(1);
        ch->addWidget(cpuBox, 0, Qt::AlignTop);
    }
    tabs->addTab(cpu, tr("CPU"));

    auto *mem = new QWidget;
    auto *mh = new QHBoxLayout(mem);
    mh->setContentsMargins(16, 10, 16, 8);
    auto *mg = new QGridLayout;
    addPair(mg, 0, 0, QStringLiteral("free"), tr("Free:"), kFree);
    addPair(mg, 1, 0, QStringLiteral("wired"), tr("Wired:"), kWired);
    addPair(mg, 2, 0, QStringLiteral("active"), tr("Active:"), kActive);
    addPair(mg, 3, 0, QStringLiteral("inactive"), tr("Inactive:"), kInactive);
    addPair(mg, 4, 0, QStringLiteral("used"), tr("Used:"));
    addPair(mg, 0, 2, QStringLiteral("vmsize"), tr("VM size:"));
    addPair(mg, 1, 2, QStringLiteral("pageins"), tr("Page ins:"));
    addPair(mg, 2, 2, QStringLiteral("pageouts"), tr("Page outs:"));
    addPair(mg, 3, 2, QStringLiteral("swap"), tr("Swap used:"));
    mg->setRowStretch(5, 1);
    mh->addLayout(mg);
    mh->addStretch();
    m_memPie = new PieChart;
    mh->addWidget(m_memPie);
    tabs->addTab(mem, tr("System Memory"));

    auto *da = new QWidget;
    auto *dh = new QHBoxLayout(da);
    dh->setContentsMargins(16, 10, 16, 8);
    auto *dg = new QGridLayout;
    addPair(dg, 0, 0, QStringLiteral("readsin"), tr("Reads in:"));
    addPair(dg, 1, 0, QStringLiteral("writesout"), tr("Writes out:"));
    addPair(dg, 2, 0, QStringLiteral("readssec"), tr("Reads in/sec:"), kIn);
    addPair(dg, 3, 0, QStringLiteral("writessec"), tr("Writes out/sec:"), kOut);
    addPair(dg, 0, 2, QStringLiteral("dataread"), tr("Data read:"));
    addPair(dg, 1, 2, QStringLiteral("datawritten"), tr("Data written:"));
    addPair(dg, 2, 2, QStringLiteral("datareadsec"), tr("Data read/sec:"), kIn);
    addPair(dg, 3, 2, QStringLiteral("datawrittensec"), tr("Data written/sec:"), kOut);
    dg->setRowStretch(4, 1);
    dh->addLayout(dg);
    auto *dr = new QVBoxLayout;
    auto *dio = new QRadioButton(tr("IO"));
    m_diskData = new QRadioButton(tr("Data"));
    m_diskData->setChecked(true);
    for (QRadioButton *b : {dio, m_diskData}) {
        b->setFont(Theme::font(11));
        dr->addWidget(b);
    }
    dr->addStretch();
    dh->addLayout(dr);
    m_diskGraph = new HistoryGraph(HistoryGraph::Mirrored);
    m_diskGraph->setColors(kIn, kOut);
    m_diskGraph->setUnit(tr("/sec"));
    connect(m_diskData, &QRadioButton::toggled, this, [this](bool on) {
        m_diskBytes = on;
        m_diskGraph->clear();
        m_diskGraph->setUnit(on ? tr("/sec") : QString());
    });
    dh->addWidget(m_diskGraph, 1);
    tabs->addTab(da, tr("Disk Activity"));

    auto *du = new QWidget;
    auto *uh = new QHBoxLayout(du);
    uh->setContentsMargins(16, 10, 16, 8);
    auto *uv = new QVBoxLayout;
    m_diskPopup = new PopUp(nullptr, PopUp::Small);
    uv->addWidget(m_diskPopup, 0, Qt::AlignLeft);
    auto *ug = new QGridLayout;
    addPair(ug, 0, 0, QStringLiteral("utilized"), tr("Space utilized:"), kInactive);
    addPair(ug, 1, 0, QStringLiteral("spacefree"), tr("Space free:"), kFree);
    uv->addLayout(ug);
    uv->addStretch();
    uh->addLayout(uv);
    uh->addStretch();
    m_diskPie = new PieChart;
    uh->addWidget(m_diskPie);
    connect(m_diskPopup, &PopUp::activated, this, &Monitor::updateBottom);
    tabs->addTab(du, tr("Disk Usage"));

    auto *net = new QWidget;
    auto *nh = new QHBoxLayout(net);
    nh->setContentsMargins(16, 10, 16, 8);
    auto *ng = new QGridLayout;
    addPair(ng, 0, 0, QStringLiteral("pin"), tr("Packets in:"));
    addPair(ng, 1, 0, QStringLiteral("pout"), tr("Packets out:"));
    addPair(ng, 2, 0, QStringLiteral("pinsec"), tr("Packets in/sec:"), kIn);
    addPair(ng, 3, 0, QStringLiteral("poutsec"), tr("Packets out/sec:"), kOut);
    addPair(ng, 0, 2, QStringLiteral("din"), tr("Data received:"));
    addPair(ng, 1, 2, QStringLiteral("dout"), tr("Data sent:"));
    addPair(ng, 2, 2, QStringLiteral("dinsec"), tr("Data received/sec:"), kIn);
    addPair(ng, 3, 2, QStringLiteral("doutsec"), tr("Data sent/sec:"), kOut);
    ng->setRowStretch(4, 1);
    nh->addLayout(ng);
    auto *nr = new QVBoxLayout;
    auto *pk = new QRadioButton(tr("Packets"));
    m_netData = new QRadioButton(tr("Data"));
    m_netData->setChecked(true);
    for (QRadioButton *b : {pk, m_netData}) {
        b->setFont(Theme::font(11));
        nr->addWidget(b);
    }
    nr->addStretch();
    nh->addLayout(nr);
    m_netGraph = new HistoryGraph(HistoryGraph::Mirrored);
    m_netGraph->setColors(kIn, kOut);
    m_netGraph->setUnit(tr("/sec"));
    connect(m_netData, &QRadioButton::toggled, this, [this](bool on) {
        m_netBytes = on;
        m_netGraph->clear();
        m_netGraph->setUnit(on ? tr("/sec") : QString());
    });
    nh->addWidget(m_netGraph, 1);
    tabs->addTab(net, tr("Network"));

    const QList<DiskInfo> disks = Sampler::disks();
    for (const DiskInfo &d : disks)
        m_diskPopup->addItem(d.name, d.mountPoint);
    m_diskPopup->setCurrentIndex(0);
    return tabs;
}

#define kMavSystem (Theme::mojave() ? QColor(237, 77, 61) : QColor(255, 62, 26))
#define kMavUser (Theme::mojave() ? QColor(78, 173, 243) : QColor(16, 109, 253))
static const QColor kMavPressure(88, 190, 60);

static void stopGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    const QPointF m(std::floor(r.center().x()) + 0.5, std::floor(r.center().y()) + 0.5);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath disc;
    disc.addEllipse(m, 7, 7);
    QPainterPathStroker st;
    st.setWidth(1.8);
    st.setCapStyle(Qt::RoundCap);
    QPainterPath x;
    x.moveTo(m + QPointF(-2.7, -2.7));
    x.lineTo(m + QPointF(2.7, 2.7));
    x.moveTo(m + QPointF(2.7, -2.7));
    x.lineTo(m + QPointF(-2.7, 2.7));
    p.fillPath(disc.subtracted(st.createStroke(x)), c);
}

static void infoGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    const QPointF m(std::floor(r.center().x()) + 0.5, std::floor(r.center().y()) + 0.5);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath disc;
    disc.addEllipse(m, 7, 7);
    QPainterPath i;
    i.addEllipse(QPointF(m.x(), m.y() - 3.6), 1.25, 1.25);
    i.addRoundedRect(QRectF(m.x() - 1, m.y() - 1.2, 2, 5.6), 0.8, 0.8);
    p.fillPath(disc.subtracted(i), c);
}

static void gearGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF m(r.left() + 13, r.center().y());
    QPainterPath gear;
    const int teeth = 8;
    for (int i = 0; i < teeth * 2; ++i) {
        const double a0 = i * M_PI / teeth - M_PI / teeth / 2, a1 = a0 + M_PI / teeth;
        const double rad = i % 2 ? 5.2 : 7.0;
        const QPointF p0 = m + QPointF(std::cos(a0) * rad, std::sin(a0) * rad);
        if (i == 0)
            gear.moveTo(p0);
        else
            gear.lineTo(p0);
        gear.lineTo(m + QPointF(std::cos(a1) * rad, std::sin(a1) * rad));
    }
    gear.closeSubpath();
    gear.addEllipse(m, 2.3, 2.3);
    gear.setFillRule(Qt::OddEvenFill);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(gear);
    QPolygonF tri;
    const QPointF a(r.right() - 9, r.center().y() - 1);
    tri << a + QPointF(-3, -1.5) << a + QPointF(3, -1.5) << a + QPointF(0, 2);
    p.drawPolygon(tri);
}

void Monitor::buildToolbarMavericks()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->setSpacing(Theme::mojave() ? 7 : Theme::mavericks() ? 6 : 8);
    auto button = [&](const Segmented::Glyph &g, int w, const QString &tip) {
        auto *b = new Segmented(Segmented::Momentary, Segmented::Textured);
        b->addSegment(g, w);
        b->setSegmentToolTip(0, tip);
        tl->addWidget(b, 0, Qt::AlignVCenter);
        return b;
    };
    const QString v = Theme::mojave() ? QStringLiteral("moj-") : QStringLiteral("mav-");
    const Segmented::Glyph gearArt = Aqua::artGlyph(v + QStringLiteral("gear"), Segmented::Glyph());
    const Segmented::Glyph gearWithArrow = [gearArt](QPainter &p, const QRectF &r, const QColor &c) {
        if (!gearArt)
            return gearGlyph(p, r, c);
        gearArt(p, QRectF(r.left(), r.top(), 26, r.height()), c);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF a(r.right() - 9, r.center().y() - 1);
        if (Theme::mojave()) {
            p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF() << a + QPointF(-3, -1) << a + QPointF(0, 2) << a + QPointF(3, -1));
            return;
        }
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        QPolygonF tri;
        tri << a + QPointF(-3, -1.5) << a + QPointF(3, -1.5) << a + QPointF(0, 2);
        p.drawPolygon(tri);
    };
    titleBar()->toolbar()->setMinimumHeight(Theme::mojave() ? 33 : 37);
    if (Theme::mojave())
        tl->setContentsMargins(8, 0, 8, 5);
    const int bw = Theme::mojave() ? 31 : 32;
    Segmented *quit = button(Aqua::artGlyph(v + QStringLiteral("stop"), stopGlyph), bw, tr("Quit Process"));
    Segmented *inspect = button(Aqua::artGlyph(v + QStringLiteral("info"), infoGlyph), bw, tr("Inspect selected process"));
    Segmented *gear = button(gearWithArrow, Theme::mojave() ? 37 : 40, QString());
    connect(quit, &Segmented::clicked, this, &Monitor::quitSelected);
    connect(inspect, &Segmented::clicked, this, &Monitor::inspectSelected);
    auto *menu = new QMenu(this);
    menu->addAction(tr("Sample Process"), this, &Monitor::sampleSelected);
    menu->addAction(tr("Send Signal to Process…"), this, &Monitor::sendSignal);
    menu->addSeparator();
    menu->addAction(tr("Inspect Process"), this, &Monitor::inspectSelected);
    gear->setSegmentMenu(0, menu);
    for (Segmented *b : {quit, inspect}) {
        b->setEnabled(false);
        m_needSelection << b;
    }
    tl->addStretch(1);
    m_tabs = new Segmented(Segmented::SelectOne, Segmented::Textured);
    const struct {
        const char *t;
        int w;
        int w14;
    } tabs[] = {{"CPU", 49, 55}, {"Memory", 72, 73}, {"Energy", 64, 68}, {"Disk", 49, 53}, {"Network", 75, 77}};
    for (const auto &t : tabs)
        m_tabs->addSegment(tr(t.t), Theme::mojave() ? t.w14 : t.w);
    m_tabs->setTextSize(13);
    connect(m_tabs, &Segmented::clicked, this, &Monitor::setTab);
    tl->addWidget(m_tabs, 0, Qt::AlignVCenter);
    tl->addStretch(1);
    m_show = new PopUp(this, PopUp::Small);
    m_show->hide();
    m_show->setItems({tr("All Processes"), tr("All Processes, Hierarchically"), tr("My Processes"), tr("System Processes"),
                      tr("Other User Processes"), tr("Active Processes"), tr("Inactive Processes"), tr("Windowed Processes"),
                      tr("Selected Processes")});
    m_show->setCurrentIndex(QSettings().value(QStringLiteral("Show"), int(MyProcesses)).toInt());
    m_filter = new SearchField;
    m_filter->setFixedWidth(Theme::mojave() ? 147 : 118);
    if (Theme::mojave())
        m_filter->setPlaceholder(tr("Search"));
    m_filter->setMenu(searchMenu(this));
    tl->addWidget(m_filter, 0, Qt::AlignVCenter);
    if (Theme::mojave()) {
        auto *lead = new QSpacerItem(0, 1, QSizePolicy::Fixed, QSizePolicy::Minimum);
        tl->insertSpacerItem(tl->indexOf(m_tabs) - 1, lead);
        struct Centre : QObject {
            QSpacerItem *lead;
            QWidget *tabs, *bar;
            Centre(QSpacerItem *l, QWidget *t, QWidget *b) : QObject(b), lead(l), tabs(t), bar(b) {}
            bool eventFilter(QObject *, QEvent *e) override
            {
                if (e->type() == QEvent::Resize || e->type() == QEvent::Show)
                    QTimer::singleShot(0, this, [this] {
                        QWidget *win = bar->window();
                        const int mid = win->width() / 2;
                        const int at = tabs->mapTo(win, QPoint(tabs->width() / 2, 0)).x();
                        const int w = qMax(0, lead->sizeHint().width() + mid - at);
                        if (w != lead->sizeHint().width()) {
                            lead->changeSize(w, 1, QSizePolicy::Fixed, QSizePolicy::Minimum);
                            bar->layout()->invalidate();
                        }
                    });
                return false;
            }
        };
        QWidget *bar = m_tabs->parentWidget();
        bar->installEventFilter(new Centre(lead, m_tabs, bar));
    }
}

void Monitor::setTab(int tab)
{
    m_tab = tab;
    m_tabs->setSelected(tab);
    if (m_pages)
        m_pages->setCurrentIndex(tab);
    static const QList<int> cols[] = {
        {ColName, ColCpu, ColCpuTime, ColThreads, ColWakeups, ColPid, ColUser},
        {ColName, ColReal, ColPrivate, ColThreads, ColPid, ColUser},
        {ColName, ColEnergy, ColWakeups, ColPid, ColUser},
        {ColName, ColWritten, ColRead, ColKind, ColPid, ColUser},
        {ColName, ColSent, ColRcvd, ColPid, ColUser},
    };
    static const int sortCol[] = {ColCpu, ColReal, ColEnergy, ColWritten, ColName};
    const QList<int> &show = cols[tab];
    QHeaderView *h = m_view->header();
    for (int c = 0; c < ColCount; ++c)
        m_view->setColumnHidden(c, !show.contains(c));
    for (int i = 0; i < show.size(); ++i)
        h->moveSection(h->visualIndex(show[i]), i);
    m_view->sortByColumn(sortCol[tab], sortCol[tab] == ColName ? Qt::AscendingOrder : Qt::DescendingOrder);
}

class StatList : public QWidget {
public:
    explicit StatList(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        m_grid = new QGridLayout(this);
        m_grid->setContentsMargins(10, 3, 10, 3);
        m_grid->setVerticalSpacing(0);
        m_grid->setHorizontalSpacing(12);
        m_grid->setAlignment(Qt::AlignTop);
        setFixedWidth(Theme::mojave() ? 178 : 179);
    }
    QLabel *add(const QString &label, const QColor &color = QColor())
    {
        const int row = m_rows;
        auto *l = new QLabel(label);
        l->setFont(Theme::font(11));
        l->setFixedHeight(20);
        auto *v = new QLabel(QStringLiteral("0"));
        v->setFont(Theme::font(11));
        v->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        v->setFixedHeight(20);
        if (color.isValid()) {
            QPalette pal = v->palette();
            pal.setColor(QPalette::WindowText, color);
            v->setPalette(pal);
        }
        m_grid->addWidget(l, row, 0);
        m_grid->addWidget(v, row, 1);
        ++m_rows;
        return v;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QColor rule = Theme::dark() ? QColor(166, 166, 168) : Theme::mojave() ? QColor(197, 197, 197) : QColor(214, 214, 214);
        const qreal in = Theme::mojave() ? 6 : 0;
        const int rules = qMin(qMax(m_rows - 1, 2), m_rows);
        for (int i = 1; i <= rules; ++i) {
            const double y = 3 + i * 20 - 1;
            p.fillRect(QRectF(in, y, width() - 2 * in, 1), rule);
        }
    }

private:
    QGridLayout *m_grid;
    int m_rows = 0;
};

class StatBox : public QWidget {
public:
    explicit StatBox(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        m_row = new QHBoxLayout(this);
        m_row->setContentsMargins(1, 1, 1, 1);
        m_row->setSpacing(1);
        setFixedHeight(87);
    }
    void add(QWidget *w, int width = 0)
    {
        if (width)
            w->setFixedWidth(width);
        m_row->addWidget(w);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = Theme::dark(), moj = Theme::mojave();
        const QColor edge = moj ? QColor(127, 127, 128) : QColor(169, 169, 169);
        const QColor split = dark ? QColor(166, 166, 168) : moj ? QColor(197, 197, 197) : QColor(169, 169, 169);
        const QRectF b(rect());
        p.setPen(Qt::NoPen);
        p.setBrush(edge);
        p.drawRoundedRect(b, 4, 4);
        p.setBrush(dark ? QColor(57, 58, 60) : Qt::white);
        p.drawRoundedRect(b.adjusted(1, 1, -1, -1), 3, 3);
        p.setRenderHint(QPainter::Antialiasing, false);
        for (int i = 1; i < m_row->count(); ++i)
            if (QWidget *w = m_row->itemAt(i)->widget())
                p.fillRect(QRectF(w->x() - 1, 1, 1, height() - 2), split);
    }

private:
    QHBoxLayout *m_row;
};

QWidget *Monitor::buildBottomMavericks()
{
    m_pages = new QStackedWidget;
    m_pages->setFixedHeight(Theme::mojave() ? 117 : 112);
    auto page = [this](StatBox *box) {
        auto *w = new QWidget;
        auto *h = new QHBoxLayout(w);
        if (Theme::mojave())
            h->setContentsMargins(0, 15, 0, 15);
        else
            h->setContentsMargins(0, 12, 0, 13);
        h->addStretch();
        h->addWidget(box);
        h->addStretch();
        m_pages->addWidget(w);
    };
    auto list = [this](std::initializer_list<std::tuple<const char *, const char *, QColor>> rows) {
        auto *l = new StatList;
        for (const auto &[key, label, color] : rows)
            m_values.insert(QString::fromLatin1(key), l->add(tr(label), color));
        return l;
    };
    auto graph = [](HistoryGraph::Style style, const QString &caption, const QColor &a, const QColor &b) {
        auto *g = new HistoryGraph(style);
        g->setColors(a, b);
        g->setCaption(caption);
        g->setFixedWidth(Theme::mojave() ? 182 : 179);
        return g;
    };
    const QColor none;

    auto *cpu = new StatBox;
    cpu->add(list({{"system", "System:", kMavSystem}, {"user", "User:", kMavUser}, {"idle", "Idle:", none}}));
    m_cpuGraph = graph(HistoryGraph::Stacked, tr("CPU LOAD"), kMavUser, kMavSystem);
    m_cpuGraph->setFixedMax(100);
    cpu->add(m_cpuGraph);
    cpu->add(list({{"threads", "Threads:", none}, {"procs", "Processes:", none}}), Theme::mojave() ? 177 : 0);
    page(cpu);

    auto *mem = new StatBox;
    mem->add(list({{"mphys", "Physical Memory:", none}, {"mused", "Memory Used:", none}, {"mvirt", "Virtual Memory:", none},
                   {"mswap", "Swap Used:", none}}), 200);
    m_memGraph = graph(HistoryGraph::Stacked, tr("MEMORY PRESSURE"), kMavPressure, kMavPressure);
    m_memGraph->setFixedMax(100);
    mem->add(m_memGraph);
    mem->add(list({{"mapp", "App Memory:", none}, {"mcache", "File Cache:", none}, {"mwired", "Wired Memory:", none},
                   {"mbuffers", "Buffers:", none}}), 190);
    page(mem);

    auto *en = new StatBox;
    m_energyGraph = graph(HistoryGraph::Stacked, tr("ENERGY IMPACT"), QColor(70, 140, 230), QColor(70, 140, 230));
    en->add(m_energyGraph);
    en->add(list({{"charge", "Remaining charge:", none}, {"remaining", "Time remaining:", none}, {"onbattery", "Time on battery:", none}}),
            200);
    m_batteryGraph = graph(HistoryGraph::Stacked, tr("BATTERY (Last 12 hours)"), kMavPressure, kMavPressure);
    m_batteryGraph->setFixedMax(100);
    en->add(m_batteryGraph);
    page(en);

    auto ioPage = [&](const char *const keys[8], const char *const labels[8], const QStringList &kinds, bool *bytes,
                      HistoryGraph **out, const QString &caption) {
        auto *box = new StatBox;
        box->add(list({{keys[0], labels[0], none}, {keys[1], labels[1], none}, {keys[2], labels[2], kMavUser}, {keys[3], labels[3], kMavSystem}}),
                 200);
        auto *mid = new QWidget;
        mid->setFixedWidth(180);
        HistoryGraph *g = graph(HistoryGraph::Mirrored, caption, kMavUser, kMavSystem);
        g->setParent(mid);
        auto *pop = new PopUp(mid, PopUp::Small);
        pop->setItems(kinds);
        pop->setCurrentIndex(*bytes ? 1 : 0);
        auto *v = new QVBoxLayout(mid);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(g);
        pop->raise();
        connect(pop, &PopUp::activated, this, [this, g, bytes](int i) {
            *bytes = i == 1;
            g->clear();
            updateBottom();
        });
        pop->adjustSize();
        pop->move(180 - pop->width() - 4, 22);
        box->add(mid);
        box->add(list({{keys[4], labels[4], none}, {keys[5], labels[5], none}, {keys[6], labels[6], kMavUser}, {keys[7], labels[7], kMavSystem}}),
                 210);
        *out = g;
        page(box);
    };
    m_diskBytes = false;
    m_netBytes = false;
    static const char *const dk[] = {"readsin", "writesout", "readssec", "writessec", "dataread", "datawritten", "datareadsec", "datawrittensec"};
    static const char *const dl[] = {"Reads in:", "Writes out:", "Reads in/sec:", "Writes out/sec:",
                                     "Data read:", "Data written:", "Data read/sec:", "Data written/sec:"};
    ioPage(dk, dl, {tr("IO"), tr("Data")}, &m_diskBytes, &m_diskGraph, QString());
    static const char *const nk[] = {"pin", "pout", "pinsec", "poutsec", "din", "dout", "dinsec", "doutsec"};
    static const char *const nl[] = {"Packets in:", "Packets out:", "Packets in/sec:", "Packets out/sec:",
                                     "Data received:", "Data sent:", "Data received/sec:", "Data sent/sec:"};
    ioPage(nk, nl, {tr("Packets"), tr("Data")}, &m_netBytes, &m_netGraph, QString());
    return m_pages;
}

struct Battery {
    bool present = false;
    bool discharging = false;
    int percent = 0;
    double hoursLeft = -1;
};

static Battery readBattery()
{
    Battery b;
    const QDir dir(QStringLiteral("/sys/class/power_supply"));
    for (const QString &n : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        auto read = [&](const char *f) {
            QFile file(dir.filePath(n) + QLatin1Char('/') + QLatin1String(f));
            return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll()).trimmed() : QString();
        };
        if (read("type") != QLatin1String("Battery"))
            continue;
        b.present = true;
        b.percent = read("capacity").toInt();
        b.discharging = read("status") == QLatin1String("Discharging");
        double now = read("energy_now").toDouble(), rate = read("power_now").toDouble();
        if (now <= 0) {
            now = read("charge_now").toDouble();
            rate = read("current_now").toDouble();
        }
        if (b.discharging && rate > 0)
            b.hoursLeft = now / rate;
        break;
    }
    return b;
}

void Monitor::updateBattery()
{
    auto v = [this](const char *k, const QString &t) {
        if (QLabel *l = m_values.value(QString::fromLatin1(k)))
            l->setText(t);
    };
    const Battery b = readBattery();
    const QString dash = QStringLiteral("--");
    if (!b.present) {
        v("charge", dash);
        v("remaining", dash);
        v("onbattery", dash);
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!b.discharging)
        m_onBatterySince = 0;
    else if (!m_onBatterySince)
        m_onBatterySince = now;
    auto hm = [](qint64 mins) { return QStringLiteral("%1:%2").arg(mins / 60).arg(mins % 60, 2, 10, QLatin1Char('0')); };
    v("charge", QStringLiteral("%1%").arg(b.percent));
    v("remaining", b.hoursLeft >= 0 ? hm(qint64(b.hoursLeft * 60)) : (b.discharging ? tr("Calculating…") : dash));
    v("onbattery", m_onBatterySince ? hm((now - m_onBatterySince) / 60) : dash);
    m_batteryGraph->add(b.percent, 0);
}

void Monitor::setInterval(int ms)
{
    QSettings().setValue(QStringLiteral("Interval"), ms);
    m_timer->start(ms);
}

bool Monitor::accepts(const ProcInfo &p) const
{
    if (p.pid == 0)
        return false;
    const int show = m_show->currentIndex();
    if (p.kernel && show != AllProcesses && show != AllHierarchically && show != SystemProcesses)
        return false;
    switch (Show(m_show->currentIndex())) {
    case MyProcesses:
        return p.uid == m_uid;
    case SystemProcesses:
        return p.uid == 0;
    case OtherUserProcesses:
        return p.uid != m_uid && p.uid != 0;
    case ActiveProcesses:
        return p.cpu > 0.05 || p.state == 'R';
    case InactiveProcesses:
        return !(p.cpu > 0.05 || p.state == 'R');
    case WindowedProcesses:
        return p.windowed;
    case SelectedProcesses:
        return m_selectedFilter.contains(p.pid);
    default:
        return true;
    }
}

static QString cpuTime(qint64 ticks)
{
    const long hz = sysconf(_SC_CLK_TCK);
    const qint64 cs = ticks * 100 / hz;
    const qint64 s = cs / 100;
    return QStringLiteral("%1:%2.%3").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0')).arg(cs % 100, 2, 10, QLatin1Char('0'));
}

QList<QStandardItem *> Monitor::makeRow(const ProcInfo &p)
{
    QList<QStandardItem *> row;
    for (int i = 0; i < ColCount; ++i) {
        auto *it = new QStandardItem;
        it->setEditable(false);
        it->setData(p.pid, PidRole);
        if (i != ColName && i != ColUser && i != ColKind)
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row << it;
    }
    {
        static const QIcon blank = [] {
            QPixmap pm(16, 16);
            pm.fill(Qt::transparent);
            return QIcon(pm);
        }();
        const QIcon ic = Sampler::iconFor(p);
        row[ColName]->setIcon(ic.isNull() ? blank : ic);
    }
    updateRow(row, p);
    return row;
}

void Monitor::updateRow(QList<QStandardItem *> row, const ProcInfo &p)
{
    auto set = [&](int c, const QString &text, const QVariant &sort) {
        if (row[c]->text() != text)
            row[c]->setText(text);
        if (row[c]->data(SortRole) != sort)
            row[c]->setData(sort, SortRole);
    };
    set(ColPid, QString::number(p.pid), p.pid);
    set(ColName, p.name, p.name.toLower());
    set(ColUser, p.user, p.user);
    set(ColCpu, QString::number(p.cpu, 'f', 1), p.cpu);
    set(ColThreads, QString::number(p.threads), p.threads);
    set(ColReal, Sampler::formatBytes(p.rss), p.rss);
    set(ColKind, p.kind, p.kind);
    set(ColVirtual, Sampler::formatBytes(p.vsize), p.vsize);
    set(ColShared, Sampler::formatBytes(p.shared), p.shared);
    set(ColPrivate, Sampler::formatBytes(p.priv), p.priv);
    set(ColCpuTime, cpuTime(p.cpuTicks), p.cpuTicks);
    if (!m_mav)
        return;
    qint64 wakes = 0;
    {
        QFile f(QStringLiteral("/proc/%1/status").arg(p.pid));
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray all = f.readAll();
            const int at = all.indexOf("voluntary_ctxt_switches:");
            if (at >= 0 && (at == 0 || all.at(at - 1) == '\n')) {
                const qint64 n = all.mid(at + 24, all.indexOf('\n', at) - at - 24).trimmed().toLongLong();
                if (m_ctx.contains(p.pid))
                    wakes = qMax<qint64>(0, n - m_ctx.value(p.pid));
                m_ctx.insert(p.pid, n);
            }
        }
    }
    set(ColWakeups, QString::number(wakes), wakes);
    set(ColWritten, Sampler::formatBytes(p.writeBytes), p.writeBytes);
    set(ColRead, Sampler::formatBytes(p.readBytes), p.readBytes);
    const double secs = qMax(0.5, m_timer->interval() / 1000.0);
    const double energy = p.cpu + wakes / secs * 0.05;
    set(ColEnergy, QString::number(energy, 'f', 1), energy);
    m_energySum += energy;
    const QString none = QStringLiteral("--");
    set(ColSent, none, 0);
    set(ColRcvd, none, 0);
    if (!p.command.isEmpty())
        row[ColName]->setToolTip(p.command);
}

void Monitor::rebuildModel()
{
    m_hier = m_show->currentIndex() == AllHierarchically;
    m_view->setRootIsDecorated(m_hier);
    m_model->removeRows(0, m_model->rowCount());
    m_rows.clear();
    refresh();
}

void Monitor::refresh()
{
    const QHash<int, ProcInfo> &procs = m_sampler->processes();
    for (auto it = m_rows.begin(); it != m_rows.end();) {
        if (!procs.contains(it.key())) {
            QStandardItem *item = it.value();
            QList<QList<QStandardItem *>> orphans;
            while (item->rowCount())
                orphans << item->takeRow(0);
            QStandardItem *parent = item->parent() ? item->parent() : m_model->invisibleRootItem();
            parent->removeRow(item->row());
            for (const auto &o : orphans)
                m_model->appendRow(o);
            m_ctx.remove(it.key());
            it = m_rows.erase(it);
        } else {
            ++it;
        }
    }
    QList<int> pids = procs.keys();
    std::sort(pids.begin(), pids.end());
    for (int pid : pids) {
        const ProcInfo &p = procs[pid];
        if (QStandardItem *first = m_rows.value(pid)) {
            QStandardItem *parent = first->parent() ? first->parent() : m_model->invisibleRootItem();
            QList<QStandardItem *> row;
            for (int c = 0; c < ColCount; ++c)
                row << parent->child(first->row(), c);
            updateRow(row, p);
            continue;
        }
        const QList<QStandardItem *> row = makeRow(p);
        QStandardItem *parent = m_hier ? m_rows.value(p.ppid) : nullptr;
        if (parent)
            parent->appendRow(row);
        else
            m_model->appendRow(row);
        m_rows.insert(pid, row.first());
    }
    if (m_show->currentIndex() == ActiveProcesses || m_show->currentIndex() == InactiveProcesses)
        m_proxy->invalidate();
    if (m_hier && m_view->property("expanded").toBool() == false) {
        m_view->expandAll();
        m_view->setProperty("expanded", true);
    }
    updateBottom();
}

void Monitor::updateBottom()
{
    const SystemSample &s = m_sampler->system();
    auto v = [this](const char *k, const QString &t) {
        if (QLabel *l = m_values.value(QString::fromLatin1(k)))
            l->setText(t);
    };
    auto pct = [](double x) { return QString::number(x, 'f', 2); };
    if (m_mav) {
        const QString sign = Theme::mojave() ? QStringLiteral("%") : QStringLiteral(" %");
        v("system", pct(s.system) + sign);
        v("user", pct(s.user + s.nice) + sign);
        v("idle", pct(s.idle) + sign);
        v("threads", QString::number(s.threads));
        v("procs", QString::number(s.processes));
        m_cpuGraph->add(s.user + s.nice, s.system);
        const qint64 vm = s.memTotal + s.swapTotal;
        v("mphys", Sampler::formatBytes(s.memTotal));
        v("mused", Sampler::formatBytes(s.used));
        v("mvirt", Sampler::formatBytes(vm));
        v("mswap", Sampler::formatBytes(s.swapUsed));
        v("mapp", Sampler::formatBytes(s.appMem));
        v("mcache", Sampler::formatBytes(s.fileCache));
        v("mwired", Sampler::formatBytes(s.wired));
        v("mbuffers", Sampler::formatBytes(s.buffers));
        const double pressure = s.memTotal ? qBound(0.0, 100.0 * double(s.used) / double(s.memTotal), 100.0) : 0;
        m_memGraph->add(pressure, 0);
        m_energyGraph->add(m_energySum, 0);
        m_energySum = 0;
        updateBattery();
        v("readsin", QString::number(s.readsIn));
        v("writesout", QString::number(s.writesOut));
        v("readssec", QString::number(s.readsPerSec, 'f', 0));
        v("writessec", QString::number(s.writesPerSec, 'f', 0));
        v("dataread", Sampler::formatBytes(s.dataRead));
        v("datawritten", Sampler::formatBytes(s.dataWritten));
        v("datareadsec", Sampler::formatBytes(qint64(s.readBytesPerSec)));
        v("datawrittensec", Sampler::formatBytes(qint64(s.writeBytesPerSec)));
        m_diskGraph->add(m_diskBytes ? s.readBytesPerSec : s.readsPerSec, m_diskBytes ? s.writeBytesPerSec : s.writesPerSec);
        v("pin", QString::number(s.packetsIn));
        v("pout", QString::number(s.packetsOut));
        v("pinsec", QString::number(s.packetsInPerSec, 'f', 0));
        v("poutsec", QString::number(s.packetsOutPerSec, 'f', 0));
        v("din", Sampler::formatBytes(s.dataReceived));
        v("dout", Sampler::formatBytes(s.dataSent));
        v("dinsec", Sampler::formatBytes(qint64(s.bytesInPerSec)));
        v("doutsec", Sampler::formatBytes(qint64(s.bytesOutPerSec)));
        m_netGraph->add(m_netBytes ? s.bytesInPerSec : s.packetsInPerSec, m_netBytes ? s.bytesOutPerSec : s.packetsOutPerSec);
        return;
    }
    v("user", pct(s.user));
    v("system", pct(s.system));
    v("nice", pct(s.nice));
    v("idle", pct(s.idle));
    v("threads", QString::number(s.threads));
    v("procs", QString::number(s.processes));
    m_cpuGraph->add(s.user + s.nice, s.system);

    v("free", Sampler::formatBytes(s.memFree));
    v("wired", Sampler::formatBytes(s.wired));
    v("active", Sampler::formatBytes(s.active));
    v("inactive", Sampler::formatBytes(s.inactive));
    v("used", Sampler::formatBytes(s.used));
    const qint64 vm = s.memTotal + s.swapTotal;
    v("vmsize", Sampler::formatBytes(vm));
    v("pageins", QStringLiteral("%1 (%2)").arg(s.pageIns).arg(Sampler::formatBytes(s.pageIns * 1024)));
    v("pageouts", QStringLiteral("%1 (%2)").arg(s.pageOuts).arg(Sampler::formatBytes(s.pageOuts * 1024)));
    v("swap", Sampler::formatBytes(s.swapUsed));
    const qint64 rest = qMax<qint64>(0, s.memTotal - s.memFree - s.wired - s.active - s.inactive);
    m_memPie->setSlices({{double(s.memFree), kFree}, {double(s.wired + rest), kWired}, {double(s.active), kActive}, {double(s.inactive), kInactive}},
                        Sampler::formatBytes(s.memTotal));

    v("readsin", QString::number(s.readsIn));
    v("writesout", QString::number(s.writesOut));
    v("readssec", QString::number(s.readsPerSec, 'f', 0));
    v("writessec", QString::number(s.writesPerSec, 'f', 0));
    v("dataread", Sampler::formatBytes(s.dataRead));
    v("datawritten", Sampler::formatBytes(s.dataWritten));
    v("datareadsec", Sampler::formatBytes(qint64(s.readBytesPerSec)));
    v("datawrittensec", Sampler::formatBytes(qint64(s.writeBytesPerSec)));
    if (m_diskBytes)
        m_diskGraph->add(s.readBytesPerSec, s.writeBytesPerSec);
    else
        m_diskGraph->add(s.readsPerSec, s.writesPerSec);

    v("pin", QString::number(s.packetsIn));
    v("pout", QString::number(s.packetsOut));
    v("pinsec", QString::number(s.packetsInPerSec, 'f', 0));
    v("poutsec", QString::number(s.packetsOutPerSec, 'f', 0));
    v("din", Sampler::formatBytes(s.dataReceived));
    v("dout", Sampler::formatBytes(s.dataSent));
    v("dinsec", Sampler::formatBytes(qint64(s.bytesInPerSec)));
    v("doutsec", Sampler::formatBytes(qint64(s.bytesOutPerSec)));
    if (m_netBytes)
        m_netGraph->add(s.bytesInPerSec, s.bytesOutPerSec);
    else
        m_netGraph->add(s.packetsInPerSec, s.packetsOutPerSec);

    const QString mount = m_diskPopup->currentData().toString();
    for (const DiskInfo &d : Sampler::disks())
        if (d.mountPoint == mount) {
            v("utilized", Sampler::formatBytes(d.total - d.free));
            v("spacefree", Sampler::formatBytes(d.free));
            m_diskPie->setSlices({{double(d.total - d.free), kInactive}, {double(d.free), kFree}}, Sampler::formatBytes(d.total));
        }
}

QList<int> Monitor::selectedPids() const
{
    QList<int> out;
    for (const QModelIndex &i : m_view->selectionModel()->selectedRows())
        out << i.data(PidRole).toInt();
    return out;
}

void Monitor::quitSelected()
{
    const QList<int> pids = selectedPids();
    if (pids.isEmpty())
        return;
    const ProcInfo p = m_sampler->processes().value(pids.first());
    const QString what = pids.size() == 1 ? tr("Do you really want to quit “%1”?").arg(p.name)
                                          : tr("Do you really want to quit these %1 processes?").arg(pids.size());
    const int r = alert(this, tr("Are you sure you want to quit this process?"), what, {tr("Quit"), tr("Cancel"), tr("Force Quit")}, 1);
    if (r == 1)
        return;
    const int sig = r == 2 ? SIGKILL : SIGTERM;
    QStringList denied;
    for (int pid : pids)
        if (::kill(pid, sig) != 0)
            denied << QString::number(pid);
    if (!denied.isEmpty()) {
        QStringList args{QStringLiteral("kill"), QStringLiteral("-%1").arg(sig)};
        args << denied;
        if (!QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
            QProcess::startDetached(QStringLiteral("pkexec"), args);
        else
            alert(this, tr("You don't have permission to quit this process."), tr("It belongs to another user."), {tr("OK")});
    }
    QTimer::singleShot(300, m_sampler, &Sampler::sample);
}

void Monitor::sendSignal()
{
    const QList<int> pids = selectedPids();
    if (pids.isEmpty())
        return;
    const QStringList sigs{QStringLiteral("Hangup (SIGHUP)"), QStringLiteral("Interrupt (SIGINT)"), QStringLiteral("Quit (SIGQUIT)"),
                           QStringLiteral("Kill (SIGKILL)"),  QStringLiteral("Terminate (SIGTERM)"), QStringLiteral("Stop (SIGSTOP)"),
                           QStringLiteral("Continue (SIGCONT)"), QStringLiteral("User 1 (SIGUSR1)"), QStringLiteral("User 2 (SIGUSR2)")};
    const int nums[] = {SIGHUP, SIGINT, SIGQUIT, SIGKILL, SIGTERM, SIGSTOP, SIGCONT, SIGUSR1, SIGUSR2};
    bool ok = false;
    const QString chosen = QInputDialog::getItem(this, tr("Send Signal to Process"), tr("Signal:"), sigs, 4, false, &ok);
    if (!ok)
        return;
    const int sig = nums[sigs.indexOf(chosen)];
    for (int pid : pids)
        ::kill(pid, sig);
}

void Monitor::inspectSelected()
{
    for (int pid : selectedPids().mid(0, 8)) {
        auto *w = new ProcessInspector(m_sampler, pid);
        w->show();
    }
}

void Monitor::sampleSelected()
{
    const QList<int> pids = selectedPids();
    if (pids.isEmpty())
        return;
    const ProcInfo p = m_sampler->processes().value(pids.first());
    auto *w = new Panel(this);
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->setTitle(tr("Sample of %1").arg(p.name));
    auto *text = new QPlainTextEdit;
    text->setReadOnly(true);
    QFont mono(Theme::monoFamily());
    mono.setPixelSize(11);
    text->setFont(mono);
    text->setPlainText(tr("Sampling process %1 for 3 seconds with 1 millisecond of run time between samples\nSampling completed, processing symbols…\n").arg(p.pid));
    w->setCentralWidget(text);
    w->resize(640, 480);
    w->show();
    auto *proc = new QProcess(w);
    QString prog;
    QStringList args;
    if (!QStandardPaths::findExecutable(QStringLiteral("eu-stack")).isEmpty()) {
        prog = QStringLiteral("eu-stack");
        args = {QStringLiteral("-p"), QString::number(p.pid)};
    } else if (!QStandardPaths::findExecutable(QStringLiteral("gdb")).isEmpty()) {
        prog = QStringLiteral("gdb");
        args = {QStringLiteral("-batch"), QStringLiteral("-p"), QString::number(p.pid), QStringLiteral("-ex"), QStringLiteral("thread apply all bt")};
    }
    auto fallback = [text, p] {
        QString out = QStringLiteral("\nAnalysis of %1 (pid %2)\nCommand: %3\nThreads: %4\n\n").arg(p.name).arg(p.pid).arg(p.command).arg(p.threads);
        QFile wchan(QStringLiteral("/proc/%1/wchan").arg(p.pid));
        if (wchan.open(QIODevice::ReadOnly))
            out += QStringLiteral("Waiting in: %1\n").arg(QString::fromLatin1(wchan.readAll()));
        QFile stack(QStringLiteral("/proc/%1/stack").arg(p.pid));
        if (stack.open(QIODevice::ReadOnly))
            out += QStringLiteral("\nKernel stack:\n") + QString::fromLatin1(stack.readAll());
        out += QStringLiteral("\nBinary Images:\n") + Sampler::mapsSummary(p.pid);
        text->appendPlainText(out);
    };
    if (prog.isEmpty()) {
        fallback();
        return;
    }
    QObject::connect(proc, &QProcess::finished, text, [proc, text, fallback](int code) {
        const QString out = QString::fromLocal8Bit(proc->readAllStandardOutput());
        if (code != 0 || out.trimmed().isEmpty())
            fallback();
        else
            text->appendPlainText(out);
    });
    proc->start(prog, args);
}

CpuHistory::CpuHistory(Sampler *s)
    : Panel(nullptr, true)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setTitle(tr("CPU History"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(4, 4, 4, 4);
    v->setSpacing(4);
    for (int i = 0; i < s->system().cpus; ++i) {
        auto *g = new HistoryGraph(HistoryGraph::Stacked);
        g->setColors(kUser, kSystem);
        g->setFixedMax(100);
        g->setMinimumHeight(40);
        v->addWidget(g);
        m_graphs << g;
    }
    setCentralWidget(body);
    resize(320, qMin(700, 30 + 48 * s->system().cpus));
    connect(s, &Sampler::sampled, this, [this, s] {
        const SystemSample &x = s->system();
        for (int i = 0; i < m_graphs.size() && i < x.perCpuUser.size(); ++i)
            m_graphs[i]->add(x.perCpuUser[i], x.perCpuSystem[i]);
    });
}

class UsageMeters : public QWidget {
public:
    explicit UsageMeters(Sampler *s)
        : m_s(s)
    {
        connect(s, &Sampler::sampled, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        const SystemSample &x = m_s->system();
        const int n = qMax(1, int(x.perCpuUser.size()));
        const qreal w = width() / qreal(n);
        const int segs = 20;
        for (int i = 0; i < n; ++i) {
            const double u = x.perCpuUser.value(i), sy = x.perCpuSystem.value(i);
            const int lit = int(std::round((u + sy) / 100 * segs));
            const int litSys = int(std::round(sy / 100 * segs));
            const qreal sh = (height() - 4) / qreal(segs);
            for (int k = 0; k < segs; ++k) {
                const QRectF r(i * w + 3, height() - 2 - (k + 1) * sh + 1, w - 6, sh - 2);
                QColor c = k < litSys ? kSystem : k < lit ? kUser : QColor(30, 50, 30);
                p.fillRect(r, c);
            }
        }
    }

private:
    Sampler *m_s;
};

CpuUsage::CpuUsage(Sampler *s)
    : Panel(nullptr, true)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setTitle(tr("CPU Usage"));
    setCentralWidget(new UsageMeters(s));
    resize(qMax(80, 18 * s->system().cpus + 20), 180);
}

ProcessInspector::ProcessInspector(Sampler *s, int pid)
    : Panel(Monitor::instance())
    , m_s(s)
    , m_pid(pid)
{
    setAttribute(Qt::WA_DeleteOnClose);
    const ProcInfo p = s->processes().value(pid);
    setTitle(QStringLiteral("%1 (%2)").arg(p.name).arg(pid));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(14, 10, 14, 10);
    auto *top = new QFormLayout;
    auto add = [this](QFormLayout *f, const QString &key, const QString &label) {
        auto *l = new QLabel;
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        f->addRow(label, l);
        m_v.insert(key, l);
    };
    add(top, QStringLiteral("parent"), tr("Parent Process:"));
    add(top, QStringLiteral("group"), tr("Process Group:"));
    add(top, QStringLiteral("cpu"), tr("% CPU:"));
    add(top, QStringLiteral("user"), tr("User:"));
    v->addLayout(top);
    auto *tabs = new QTabWidget;
    auto *mem = new QWidget;
    auto *mf = new QFormLayout(mem);
    add(mf, QStringLiteral("real"), tr("Real Memory Size:"));
    add(mf, QStringLiteral("virtual"), tr("Virtual Memory Size:"));
    add(mf, QStringLiteral("shared"), tr("Shared Memory Size:"));
    add(mf, QStringLiteral("private"), tr("Private Memory Size:"));
    tabs->addTab(mem, tr("Memory"));
    auto *stats = new QWidget;
    auto *sf = new QFormLayout(stats);
    add(sf, QStringLiteral("threads"), tr("Threads:"));
    add(sf, QStringLiteral("files"), tr("Open Files:"));
    add(sf, QStringLiteral("cputime"), tr("CPU Time:"));
    add(sf, QStringLiteral("switches"), tr("Context Switches:"));
    add(sf, QStringLiteral("faults"), tr("Faults:"));
    add(sf, QStringLiteral("nice"), tr("Nice:"));
    tabs->addTab(stats, tr("Statistics"));
    m_files = new QListWidget;
    m_files->setFont(Theme::font(11));
    tabs->addTab(m_files, tr("Open Files and Ports"));
    v->addWidget(tabs, 1);
    auto *buttons = new QHBoxLayout;
    auto *sample = new QPushButton(tr("Sample"));
    auto *quit = new QPushButton(tr("Quit"));
    buttons->addStretch();
    buttons->addWidget(sample);
    buttons->addWidget(quit);
    v->addLayout(buttons);
    setCentralWidget(body);
    resize(420, 420);
    connect(quit, &QPushButton::clicked, this, [this] {
        const int r = alert(this, tr("Are you sure you want to quit this process?"), QString(), {tr("Quit"), tr("Cancel"), tr("Force Quit")}, 1);
        if (r != 1)
            ::kill(m_pid, r == 2 ? SIGKILL : SIGTERM);
    });
    connect(sample, &QPushButton::clicked, this, [] {});
    connect(s, &Sampler::sampled, this, &ProcessInspector::refresh);
    refresh();
}

void ProcessInspector::refresh()
{
    const auto &procs = m_s->processes();
    if (!procs.contains(m_pid)) {
        setTitle(windowTitle() + tr(" (exited)"));
        disconnect(m_s, nullptr, this, nullptr);
        return;
    }
    const ProcInfo p = procs.value(m_pid);
    auto set = [this](const char *k, const QString &t) {
        if (QLabel *l = m_v.value(QString::fromLatin1(k)))
            l->setText(t);
    };
    set("parent", QStringLiteral("%1 (%2)").arg(procs.value(p.ppid).name).arg(p.ppid));
    QFile st(QStringLiteral("/proc/%1/stat").arg(m_pid));
    QString group = QString::number(m_pid);
    qint64 minflt = 0, majflt = 0;
    if (st.open(QIODevice::ReadOnly)) {
        const QByteArray s = st.readAll();
        const QList<QByteArray> f = s.mid(s.lastIndexOf(')') + 2).split(' ');
        if (f.size() > 10) {
            const int pg = f[2].toInt();
            group = QStringLiteral("%1 (%2)").arg(procs.value(pg).name).arg(pg);
            minflt = f[7].toLongLong();
            majflt = f[9].toLongLong();
        }
    }
    set("group", group);
    set("cpu", QString::number(p.cpu, 'f', 1));
    set("user", QStringLiteral("%1 (%2)").arg(p.user).arg(p.uid));
    set("real", Sampler::formatBytes(p.rss));
    set("virtual", Sampler::formatBytes(p.vsize));
    set("shared", Sampler::formatBytes(p.shared));
    set("private", Sampler::formatBytes(p.priv));
    set("threads", QString::number(p.threads));
    const QStringList files = Sampler::openFiles(m_pid);
    set("files", QString::number(files.size()));
    set("cputime", cpuTime(p.cpuTicks));
    QFile status(QStringLiteral("/proc/%1/status").arg(m_pid));
    qint64 sw = 0;
    if (status.open(QIODevice::ReadOnly))
        for (const QByteArray &l : status.readAll().split('\n'))
            if (l.contains("ctxt_switches:"))
                sw += l.mid(l.indexOf(':') + 1).trimmed().toLongLong();
    set("switches", QString::number(sw));
    set("faults", QString::number(minflt + majflt));
    set("nice", QString::number(p.nice));
    QStringList cur;
    for (int i = 0; i < m_files->count(); ++i)
        cur << m_files->item(i)->text();
    if (cur != files) {
        m_files->clear();
        m_files->addItems(files.isEmpty() ? QStringList{tr("(not available for this process)")} : files);
    }
}
