#include "FinderWindow.h"
#include "Convert.h"
#include "Alert.h"

#include "Chrome.h"
#include "Dialogs.h"
#include "FileOps.h"
#include "CopyProgress.h"
#include "FilePanel.h"
#include "FileUtil.h"
#include "Models.h"
#include "Panels.h"
#include "Sidebar.h"
#include "SmartFolders.h"
#include "Theme.h"
#include "Views.h"
#include "Volumes.h"
#ifdef HAVE_WAYLAND_APPMENU
#include "WaylandAppMenu.h"
#include <qpa/qplatformnativeinterface.h>
#endif
#ifdef HAVE_DBUS
#include "DBusMenuExporter.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#endif

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFileSystemModel>
#include <QGuiApplication>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QWindow>

#include <cmath>
#include <unistd.h>

namespace {
using Frame::drawNinePatch;
using Frame::makeShadow;
using Frame::shadowMargins;

class InnerRimOverlay : public QWidget {
public:
    explicit InnerRimOverlay(QWidget *frame, bool enabled)
        : QWidget(frame)
        , m_frame(frame)
        , m_enabled(enabled)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setObjectName(QStringLiteral("mavernixInnerRim"));
        frame->installEventFilter(this);
        connect(&Theme::instance(), &Theme::changed, this, [this] {
            sync();
            update();
        });
        sync();
    }

    void setEnabledForFrame(bool enabled)
    {
        m_enabled = enabled;
        sync();
        update();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_frame && (e->type() == QEvent::Resize || e->type() == QEvent::Show ||
                             e->type() == QEvent::ChildAdded || e->type() == QEvent::LayoutRequest)) {
            sync();
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        if (!m_enabled || !Theme::dark() || !Theme::mojave())
            return;
        const QWidget *win = window();
        if (!win || win->isFullScreen())
            return;
        const bool active = win->isActiveWindow();
        const QColor topCol = active ? QColor(255, 255, 255, 0x38) : QColor(255, 255, 255, 0x24);
        const QColor sideCol = active ? QColor(255, 255, 255, 0x2e) : QColor(255, 255, 255, 0x1c);
        const QColor botCol = active ? QColor(255, 255, 255, 0x29) : QColor(255, 255, 255, 0x18);

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        constexpr qreal rad = 4.5;

        // Top line + rounded upper corners
        QPainterPath top;
        top.moveTo(r.left(), r.top() + rad);
        top.quadTo(r.topLeft(), QPointF(r.left() + rad, r.top()));
        top.lineTo(r.right() - rad, r.top());
        top.quadTo(r.topRight(), QPointF(r.right(), r.top() + rad));
        p.setPen(QPen(topCol, 1));
        p.drawPath(top);

        // Left & right straight edges
        if (r.bottom() - rad > r.top() + rad) {
            p.setPen(QPen(sideCol, 1));
            p.drawLine(QPointF(r.left(), r.top() + rad), QPointF(r.left(), r.bottom() - rad));
            p.drawLine(QPointF(r.right(), r.top() + rad), QPointF(r.right(), r.bottom() - rad));
        }

        // Bottom line + rounded lower corners
        QPainterPath bot;
        bot.moveTo(r.left(), r.bottom() - rad);
        bot.quadTo(r.bottomLeft(), QPointF(r.left() + rad, r.bottom()));
        bot.lineTo(r.right() - rad, r.bottom());
        bot.quadTo(r.bottomRight(), QPointF(r.right(), r.bottom() - rad));
        p.setPen(QPen(botCol, 1));
        p.drawPath(bot);
    }

private:
    void sync()
    {
        if (!m_frame)
            return;
        const bool show = m_enabled && Theme::dark() && Theme::mojave() &&
                          (!window() || !window()->isFullScreen());
        if (geometry() != m_frame->rect())
            setGeometry(m_frame->rect());
        setVisible(show);
        if (show)
            raise();
    }

    QWidget *m_frame;
    bool m_enabled;
};

class LineHandle : public QSplitterHandle {
public:
    using QSplitterHandle::QSplitterHandle;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), orientation() == Qt::Horizontal ? Theme::c().sidebarBorder : Theme::c().headerLine);
    }
};

class LineSplitter : public QSplitter {
public:
    using QSplitter::QSplitter;

protected:
    QSplitterHandle *createHandle() override { return new LineHandle(orientation(), this); }
};

class TagRow : public QWidget {
public:
    TagRow(const QStringList &active, std::function<void(const QString &)> toggle, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_active(active)
        , m_toggle(std::move(toggle))
    {
        setMouseTracking(true);
        setFixedSize(30 + 7 * 21, 40);
    }

protected:
    QRectF dot(int i) const { return QRectF(26 + i * 21, 3, 16, 16); }
    int hit(const QPoint &pos) const
    {
        for (int i = 0; i < 7; ++i)
            if (dot(i).adjusted(-2, -3, 3, 3).contains(pos))
                return i;
        return -1;
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto &defs = FileUtil::tagDefs();
        const QColor ring = Theme::dark() ? QColor(42, 42, 44) : Qt::white;
        for (int i = 0; i < defs.size(); ++i) {
            const qreal r = i == m_hover ? 7.5 : 6;
            p.setPen(QPen(ring, 1.5));
            p.setBrush(defs[i].color);
            p.drawEllipse(dot(i).center(), r, r);
            if (m_active.contains(defs[i].name, Qt::CaseInsensitive)) {
                p.setPen(QPen(Qt::white, 1.6));
                p.drawLine(dot(i).center() + QPointF(-3, 0), dot(i).center() + QPointF(-1, 2.5));
                p.drawLine(dot(i).center() + QPointF(-1, 2.5), dot(i).center() + QPointF(3.5, -2.5));
            }
        }
        if (m_hover >= 0) {
            const QString name = QApplication::translate("Finder", defs[m_hover].name.toUtf8().constData());
            const bool remove = m_active.contains(defs[m_hover].name, Qt::CaseInsensitive);
            p.setFont(Theme::font(12));
            p.setPen(Theme::dark() ? QColor(170, 170, 170) : QColor(120, 120, 120));
            p.drawText(QRect(0, 22, width(), 16), Qt::AlignCenter,
                       remove ? QApplication::translate("Finder", "Remove Tag “%1”").arg(name)
                              : QApplication::translate("Finder", "Add Tag “%1”").arg(name));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const int h = hit(e->pos());
        if (h != m_hover) {
            m_hover = h;
            update();
        }
    }
    void leaveEvent(QEvent *) override
    {
        m_hover = -1;
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        const int i = hit(e->pos());
        if (i < 0)
            return;
        m_toggle(FileUtil::tagDefs()[i].name);
        for (QWidget *w = parentWidget(); w; w = w->parentWidget())
            if (auto *m = qobject_cast<QMenu *>(w)) {
                m->close();
                break;
            }
    }

private:
    QStringList m_active;
    std::function<void(const QString &)> m_toggle;
    int m_hover = -1;
};

QIcon dotIcon(const QColor &c)
{
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    Glyph::tagDot(p, QPointF(8, 8), 5.5, c);
    return QIcon(pm);
}

QString itemsText(int n)
{
    return n == 1 ? QApplication::translate("Finder", "1 item") : QApplication::translate("Finder", "%1 items").arg(n);
}
}

FinderWindow::FinderWindow(const QString &path, const WindowOptions &opts, QWidget *parent)
    : QWidget(parent)
    , m_opts(opts)
{
    setAttribute(Qt::WA_DeleteOnClose);
    if (!opts.systemTitleBar) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
    }
    setMouseTracking(true);
    setWindowIcon(FileUtil::themeIcon(QStringLiteral("mavernix-finder"), QStringLiteral("system-file-manager")));

    QSettings s;
    m_mode = ViewMode(qBound(0, s.value(QStringLiteral("View/Mode"), int(List)).toInt(), 3));
    m_sortColumn = qBound(0, s.value(QStringLiteral("View/SortColumn"), int(Col::Name)).toInt(), 3);
    m_sortOrder = Qt::SortOrder(s.value(QStringLiteral("View/SortOrder"), int(Qt::AscendingOrder)).toInt());
    m_iconSize = qBound(16, s.value(QStringLiteral("View/IconSize"), 64).toInt(), 256);

    buildUi();
    buildActions();
    m_showPathBar = s.value(QStringLiteral("View/ShowPathBar"), true).toBool();
    m_showStatusBar = s.value(QStringLiteral("View/ShowStatusBar"), true).toBool();
    m_showSidebar = s.value(QStringLiteral("View/ShowSidebar"), true).toBool();
    m_showToolbar = s.value(QStringLiteral("View/ShowToolbar"), true).toBool();
    applyChromeVisibility();
    connect(&PrefsNotifier::instance(), &PrefsNotifier::changed, this, &FinderWindow::reloadPrefs);
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &FinderWindow::updateMenus);
    connect(&PrefsNotifier::instance(), &PrefsNotifier::menuBarModeChanged, this, &FinderWindow::buildMenuBar);
    m_model->setShowHidden(s.value(QStringLiteral("View/ShowHidden"), false).toBool());

    QString start = path.isEmpty() ? QDir::homePath() : QDir::cleanPath(QDir(path).absolutePath());
    QString selectAfter;
    if (QFileInfo(start).isFile()) {
        selectAfter = start;
        start = QFileInfo(start).absolutePath();
    }
    if (!QFileInfo(start).isDir())
        start = QDir::homePath();
    TabState first;
    first.loc = {Location::Folder, start, QString(), 1};
    m_tabs.append(first);
    applyFolderViewSettings(first.loc);
    m_tabs[0].mode = m_mode;

    connect(&Theme::instance(), &Theme::changed, this, &FinderWindow::applyTheme);
    FileOps::Notifier &n = FileOps::Notifier::instance();
    connect(&n, &FileOps::Notifier::busy, this, [this](const QString &t) {
        m_busyText = t;
        m_status->setTextClickable(true);
        updateStatus();
    });
    connect(&n, &FileOps::Notifier::finished, this, [this](const QStringList &made) {
        FolderSizes::instance().markStale();
        if (tab().loc.kind == Location::Smart)
            QTimer::singleShot(300, this, &FinderWindow::refreshSmartFolder);
        if (FileOps::Notifier::instance().running() == 0) {
            m_busyText.clear();
            m_status->setTextClickable(false);
        }
        QStringList here;
        const QString dir = currentDir();
        for (const QString &p : made)
            if (QFileInfo(p).absolutePath() == dir)
                here << p;
        if (!here.isEmpty())
            selectPathsSoon(here, false);
        scheduleStatus();
    });

    m_fsAnim = new QVariantAnimation(this);
    connect(m_fsAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        if (isFullScreen() && m_fsTitleHidden && m_toolbar->parent() == m_frame) {
            const int barH = qMax(22, m_toolbar->height());
            m_toolbar->setGeometry(0, v.toInt(), m_frame->width(), barH);
        }
    });
    connect(m_fsAnim, &QVariantAnimation::finished, this, [this] {
        if (isFullScreen() && m_fsTitleHidden && !m_fsBarShown)
            m_toolbar->hide();
    });
#ifdef HAVE_DBUS
    QDBusConnection::sessionBus().connect(
        QString(),
        QStringLiteral("/org/mavernix/Shell/FullscreenBar"),
        QStringLiteral("org.mavernix.Shell.FullscreenBar"),
        QStringLiteral("Changed"),
        this,
        SLOT(onFullscreenBarChanged(QString,bool,int,int,QString)));
#endif
    updateMargins();
    const QMargins m = layout()->contentsMargins();
    const QRect saved = s.value(QStringLiteral("Window/FrameGeometry")).toRect();
    QSize frame(907, 600);
    if (saved.isValid() && saved.width() >= 400 && saved.height() >= 260)
        frame = saved.size();
    resize(frame + QSize(m.left() + m.right(), m.top() + m.bottom()));
    if (saved.isValid()) {
        const QPoint at = saved.topLeft() - QPoint(m.left(), m.top());
        for (QScreen *sc : QGuiApplication::screens())
            if (sc->availableGeometry().contains(saved.center())) {
                move(at);
                break;
            }
    }
    buildMenuBar();
    applyLocation();
    reloadPrefs();
    if (!selectAfter.isEmpty())
        selectPathsSoon({selectAfter}, false);
}

FinderWindow::~FinderWindow()
{
    for (SearchJob *job : findChildren<SearchJob *>()) {
        job->cancel();
        job->wait();
    }
}

void FinderWindow::buildUi()
{
    m_frame = new QWidget(this);
    m_frame->installEventFilter(this);
    auto *root = new QVBoxLayout(this);
    root->setSpacing(0);
    root->addWidget(m_frame);

    auto *v = new QVBoxLayout(m_frame);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    new InnerRimOverlay(m_frame, !m_opts.systemTitleBar && m_opts.shadow);
    m_toolbar = new TitleToolbar(m_frame);
    m_toolbar->setSystemTitleBar(m_opts.systemTitleBar);
    v->addWidget(m_toolbar);
    m_tabBar = new TabBar(m_frame);
    m_tabBar->hide();
    v->addWidget(m_tabBar);
    m_scope = new ScopeBar(m_frame);
    m_scope->hide();
    v->addWidget(m_scope);

    m_split = new LineSplitter(Qt::Horizontal, m_frame);
    m_split->setHandleWidth(1);
    m_split->setChildrenCollapsible(false);
    m_sidebar = new Sidebar;
    m_split->addWidget(m_sidebar);
    auto *right = new QWidget;
    auto *rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(0);
    m_stack = new QStackedWidget;
    rv->addWidget(m_stack, 1);
    m_pathBar = new PathBar;
    rv->addWidget(m_pathBar);
    m_split->addWidget(right);
    m_split->setStretchFactor(0, 0);
    m_split->setStretchFactor(1, 1);
    const int sidebarWidth =
        QSettings().value(QStringLiteral("View/SidebarWidth"), Theme::snowLeopard() ? 192 : Theme::mojave() ? 154 : 135).toInt();
    m_split->setSizes({sidebarWidth, 714});
    v->addWidget(m_split, 1);
    m_status = new StatusBar(m_frame);
    connect(m_status, &StatusBar::textClicked, this, [this](const QPoint &tip) { CopyProgress::open(this, tip); });
    v->addWidget(m_status);

    m_model = new FinderModel(this);
    m_results = new ResultsModel(this);

    m_icons = new FinderIconView;
    m_list = new FinderListView;
    m_columns = new FinderColumnView;
    m_coverList = new FinderListView;
    m_coverPage = new LineSplitter(Qt::Vertical);
    m_coverPage->setHandleWidth(1);
    m_coverPage->setChildrenCollapsible(false);
    m_cover = new CoverFlow(m_coverList);
    m_coverPage->addWidget(m_cover);
    m_coverPage->addWidget(m_coverList);
    m_coverPage->setSizes({280, 300});
    m_stack->addWidget(m_icons);
    m_stack->addWidget(m_list);
    m_stack->addWidget(m_columns);
    m_stack->addWidget(m_coverPage);

    m_columns->setModel(m_model);
    connect(m_columns->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FinderWindow::scheduleStatus);
    connect(m_columns, &FinderColumnView::columnCreated, this, [this](QAbstractItemView *col) {
        col->installEventFilter(this);
        col->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(col, &QWidget::customContextMenuRequested, this,
                [this, col](const QPoint &pos) { showContextMenu(col, pos); });
        connect(col, &QAbstractItemView::doubleClicked, this, [this, col](const QModelIndex &i) {
            if (!ViewKit::isDir(i)) {
                playIconLaunchEffect(i, col);
                openPaths({ViewKit::pathOf(i)}, false);
            }
        });
        auto *drops = new DropHandler(col, [col] { return ViewKit::pathOf(col->rootIndex()); });
        connect(drops, &DropHandler::dropped, this,
                [this](const QStringList &p, const QString &d, bool mv) { FileOps::transfer(this, p, d, mv); });
        connect(drops, &DropHandler::springOpen, this, [this](const QString &dir) {
            const QModelIndex idx = m_model->indexForPath(dir);
            if (idx.isValid())
                m_columns->setCurrentIndex(idx);
        });
    });
    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_icons), static_cast<QAbstractItemView *>(m_list),
                                    static_cast<QAbstractItemView *>(m_coverList)})
        watchView(view);
    m_cover->installEventFilter(this);
    connect(m_list, &FinderListView::sortRequested, this, [this](int col, Qt::SortOrder ord) { applySort(col, ord, true); });
    connect(m_coverList, &FinderListView::sortRequested, this, [this](int col, Qt::SortOrder ord) { applySort(col, ord, true); });
    connect(m_results, &QAbstractItemModel::modelReset, this, [this] {
        for (FinderListView *lv : {m_list, m_coverList}) {
            if (lv->model() != m_results)
                continue;
            lv->applyColumnLayout();
            QSignalBlocker b(lv->header());
            lv->header()->setSortIndicator(m_sortColumn, m_sortOrder);
        }
    });
    for (QAbstractItemModel *m : {static_cast<QAbstractItemModel *>(m_model), static_cast<QAbstractItemModel *>(m_results)}) {
        connect(m, &QAbstractItemModel::rowsInserted, this, &FinderWindow::scheduleStatus);
        connect(m, &QAbstractItemModel::rowsRemoved, this, &FinderWindow::scheduleStatus);
        connect(m, &QAbstractItemModel::modelReset, this, &FinderWindow::scheduleStatus);
    }
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &FinderWindow::syncFolderRoot);
    connect(m_model, &QAbstractItemModel::layoutChanged, this, &FinderWindow::syncFolderRoot);
    connect(m_model->fs(), &QFileSystemModel::directoryLoaded, this, &FinderWindow::scheduleStatus);
    connect(m_model->fs(), &QFileSystemModel::directoryLoaded, this, &FinderWindow::syncFolderRoot);
    connect(m_model->fs(), &QFileSystemModel::fileRenamed, this, [](const QString &dir, const QString &from, const QString &to) {
        FileOps::recordRename(QDir(dir).filePath(from), QDir(dir).filePath(to));
    });

    m_sidebar->viewport()->installEventFilter(this);
    m_sidebar->viewport()->setMouseTracking(true);
    connect(m_sidebar, &Sidebar::placeActivated, this, [this](const QString &p) {
        if (p == QLatin1String(Sidebar::RecentsToken))
            navigate({Location::Recents, QString(), QString(), 1});
        else if (SmartQuery::isSmartFolder(p))
            navigate({Location::Smart, p, QString(), 1});
        else
            openFolder(p);
    });
    connect(m_sidebar, &Sidebar::tagActivated, this,
            [this](const QString &t) { navigate({Location::Tag, QDir::homePath(), t, 0}); });
    connect(m_sidebar, &Sidebar::openInNewTab, this, &FinderWindow::addTab);
    connect(m_sidebar, &Sidebar::dropped, this,
            [this](const QStringList &p, const QString &d, bool mv) { FileOps::transfer(this, p, d, mv); });

    m_statusDelay.setSingleShot(true);
    m_statusDelay.setInterval(60);
    connect(&m_statusDelay, &QTimer::timeout, this, &FinderWindow::updateStatus);
    m_smartTimer.setInterval(8000);
    connect(&m_smartTimer, &QTimer::timeout, this, &FinderWindow::refreshSmartFolder);
    connect(m_scope, &ScopeBar::saveClicked, this, [this] { newSmartFolder(true); });
    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(350);
    connect(&m_searchDelay, &QTimer::timeout, this, &FinderWindow::startSearch);
    m_selectRetry.setInterval(80);
    connect(&m_selectRetry, &QTimer::timeout, this, [this] {
        QAbstractItemView *v = activeView();
        QModelIndexList found;
        for (const QString &p : m_pendingSelect) {
            QModelIndex idx;
            if (v->model() == m_model) {
                idx = m_model->indexForPath(p);
            } else {
                for (int r = 0; r < m_results->rowCount(); ++r)
                    if (m_results->path(r) == p)
                        idx = m_results->index(r, 0);
            }
            if (idx.isValid())
                found << idx;
        }
        if (found.size() < m_pendingSelect.size() && ++m_selectTries < 25)
            return;
        m_selectRetry.stop();
        if (found.isEmpty())
            return;
        QItemSelection sel;
        for (const QModelIndex &i : found)
            sel.select(i, i);
        v->selectionModel()->select(sel, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        v->selectionModel()->setCurrentIndex(found.first(), QItemSelectionModel::NoUpdate);
        v->scrollTo(found.first());
        v->setFocus();
        if (m_pendingRename && found.size() == 1)
            v->edit(found.first());
    });

    connect(m_toolbar, &TitleToolbar::closeClicked, this, &QWidget::close);
    connect(m_toolbar, &TitleToolbar::minimizeClicked, this, &QWidget::showMinimized);
    connect(m_toolbar, &TitleToolbar::zoomClicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
    connect(m_toolbar, &TitleToolbar::fullscreenClicked, this, [this] {
        if (Theme::snowLeopard()) {
            if (QAction *t = m_act.value(QStringLiteral("toolbar")))
                t->trigger();
        }
        else
            isFullScreen() ? showNormal() : showFullScreen();
    });
    connect(m_toolbar, &TitleToolbar::titlePathMenuRequested, this, [this](const QPoint &globalPos) {
        const Location &loc = tab().loc;
        if (loc.kind != Location::Folder)
            return;
        QMenu menu(this);
        QAction *first = nullptr;
        QString cur = QDir::cleanPath(loc.path);
        const QString home = QDir::cleanPath(QDir::homePath());
        while (true) {
            const QFileInfo fi(cur);
            const QString label = (cur == QLatin1String("/"))
                ? FileUtil::rootDiskName()
                : FileUtil::displayName(fi);
            const QIcon icon = (cur == QLatin1String("/"))
                ? FileUtil::themeIcon(QStringLiteral("drive-harddisk"), QStringLiteral("drive-harddisk"))
                : (cur == home
                       ? FileUtil::themeIcon(QStringLiteral("user-home"), QStringLiteral("folder"))
                       : FileUtil::icon(fi));
            QAction *act = menu.addAction(icon, label, this, [this, cur] { openFolder(cur); });
            if (!first)
                first = act;
            if (cur == QLatin1String("/"))
                break;
            const QString parent = QDir::cleanPath(fi.absolutePath());
            if (parent == cur)
                break;
            cur = parent;
        }
        const QString host = QSysInfo::machineHostName();
        if (!host.isEmpty()) {
            menu.addAction(FileUtil::themeIcon(QStringLiteral("computer"), QStringLiteral("drive-harddisk")),
                           host, this, [this] { openFolder(QStringLiteral("/")); });
        }
        if (first)
            menu.setActiveAction(first);
        menu.exec(globalPos);
    });
    connect(m_toolbar, &TitleToolbar::toolbarContextMenuRequested, this, [this](const QPoint &globalPos) {
        QMenu menu(this);
        if (QAction *a = m_act.value(QStringLiteral("toolbar")))
            menu.addAction(a);
        if (QAction *a = m_act.value(QStringLiteral("pathBar")))
            menu.addAction(a);
        if (QAction *a = m_act.value(QStringLiteral("statusBar")))
            menu.addAction(a);
        if (QAction *a = m_act.value(QStringLiteral("sidebar")))
            menu.addAction(a);
        menu.addSeparator();
        if (QAction *a = m_act.value(QStringLiteral("viewOptions")))
            menu.addAction(a);
        menu.exec(globalPos);
    });
    connect(m_toolbar->nav, &SegButton::clicked, this, [this](int seg) { seg == 0 ? goBack() : goForward(); });
    connect(m_toolbar->view, &SegButton::clicked, this, [this](int seg) { setViewMode(ViewMode(seg)); });
    connect(m_toolbar->quickLook, &SegButton::clicked, this, &FinderWindow::toggleQuickLook);

    auto *arrange = new QMenu(this);
    m_toolbar->arrange->setMenu(arrange, true);
    connect(m_toolbar->arrange, &SegButton::aboutToShowMenu, this, [this, arrange] {
        arrange->clear();
        auto *group = new QActionGroup(arrange);
        const QPair<int, QString> items[] = {{Col::Name, tr("Name")}, {Col::Kind, tr("Kind")},
                                             {Col::Date, tr("Date Modified")}, {Col::Size, tr("Size")}};
        for (const auto &it : items) {
            QAction *a = arrange->addAction(it.second);
            a->setCheckable(true);
            a->setChecked(m_sortColumn == it.first);
            group->addAction(a);
            const int col = it.first;
            connect(a, &QAction::triggered, this, [this, col] {
                applySort(col, col == Col::Date || col == Col::Size ? Qt::DescendingOrder : Qt::AscendingOrder);
            });
        }
    });

    auto *share = new QMenu(this);
    m_toolbar->share->setMenu(share);
    connect(m_toolbar->share, &SegButton::aboutToShowMenu, this, [this, share] {
        share->clear();
        populateShare(share, selectedPaths());
    });

    auto *newMenu = new QMenu(this);
    m_toolbar->newItem->setMenu(newMenu, true);
    connect(m_toolbar->newItem, &SegButton::aboutToShowMenu, this, [this, newMenu] {
        newMenu->clear();
        const QString dir = currentDir();
        newMenu->addAction(FileUtil::themeIcon(QStringLiteral("folder-new"), QStringLiteral("folder")), tr("New Folder"), this,
                           [this] { newFolder(); })->setEnabled(!dir.isEmpty() && QFileInfo(dir).isWritable());
        newMenu->addSeparator();
        populateNewDocument(newMenu, dir);
    });

    auto *tags = new QMenu(this);
    m_toolbar->tags->setMenu(tags);
    connect(m_toolbar->tags, &SegButton::aboutToShowMenu, this, [this, tags] {
        tags->clear();
        const QStringList paths = selectedPaths();
        for (const FileUtil::TagDef &t : FileUtil::tagDefs()) {
            QAction *a = tags->addAction(dotIcon(t.color), QApplication::translate("Finder", t.name.toUtf8().constData()));
            a->setCheckable(true);
            bool all = !paths.isEmpty();
            for (const QString &p : paths)
                all = all && FileUtil::tags(p).contains(t.name, Qt::CaseInsensitive);
            a->setChecked(all);
            const QString name = t.name;
            connect(a, &QAction::triggered, this, [this, name] { toggleTag(name); });
        }
    });

    auto *actionMenu = new QMenu(this);
    m_toolbar->action->setMenu(actionMenu, true);
    connect(m_toolbar->action, &SegButton::aboutToShowMenu, this, [this, actionMenu] {
        actionMenu->clear();
        populateMenu(actionMenu, selectedPaths());
    });

    SearchField *search = m_toolbar->search;
    connect(search, &SearchField::textEdited, this, [this](const QString &) { m_searchDelay.start(); });
    connect(search, &SearchField::returnPressed, this, [this] {
        m_searchDelay.stop();
        startSearch();
    });
    connect(search, &SearchField::cleared, this, [this] {
        endSearch();
        activeView()->setFocus();
    });
    connect(m_scope, &ScopeBar::scopeChanged, this, [this](int scope) {
        Location loc = tab().loc;
        loc.scope = scope;
        navigate(loc, false);
    });

    connect(m_tabBar, &TabBar::tabClicked, this, &FinderWindow::switchTab);
    connect(m_tabBar, &TabBar::tabClosed, this, &FinderWindow::closeTab);
    connect(m_tabBar, &TabBar::newTabClicked, this, [this] { addTab(tab().loc.kind == Location::Folder ? tab().loc.path : QDir::homePath()); });
    connect(m_pathBar, &PathBar::pathClicked, this, [this](const QString &p) { openFolder(p); });
    connect(m_status, &StatusBar::sliderMoved, this, [this](int px) {
        m_iconSize = qBound(16, px, 256);
        m_icons->setIconPixels(m_iconSize);
        if (!m_tabs.isEmpty())
            QSettings().setValue(locationViewKey(tab().loc) + QStringLiteral("/IconSize"), m_iconSize);
    });
}

void FinderWindow::watchView(QAbstractItemView *v)
{
    v->installEventFilter(this);
    v->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(v, &QWidget::customContextMenuRequested, this, [this, v](const QPoint &pos) { showContextMenu(v, pos); });
    connect(v, &QAbstractItemView::doubleClicked, this, [this, v](const QModelIndex &i) {
        if (!ViewKit::isDir(i))
            playIconLaunchEffect(i, v);
        openPaths({ViewKit::pathOf(i)}, QApplication::keyboardModifiers() & Qt::ControlModifier);
    });
    auto *drops = new DropHandler(v, [this] { return currentDir(); });
    connect(drops, &DropHandler::dropped, this,
            [this](const QStringList &p, const QString &d, bool mv) { FileOps::transfer(this, p, d, mv); });
    connect(drops, &DropHandler::springOpen, this, [this](const QString &dir) {
        openFolder(dir);
        raise();
        activateWindow();
    });
}

QAction *FinderWindow::act(const QString &id, const QString &text, const QKeySequence &key, std::function<void()> fn)
{
    auto *a = new QAction(text, this);
    if (!key.isEmpty())
        a->setShortcut(key);
    a->setShortcutContext(Qt::WindowShortcut);
    if (fn)
        connect(a, &QAction::triggered, this, fn);
    addAction(a);
    m_act.insert(id, a);
    return a;
}

QList<FinderWindow *> FinderWindow::windows()
{
    QList<FinderWindow *> out;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *f = qobject_cast<FinderWindow *>(w))
            if (f->isVisible())
                out << f;
    return out;
}

static QString newWindowPath()
{
    const QString p = QSettings().value(QStringLiteral("General/NewWindowPath"), QDir::homePath()).toString();
    return QFileInfo(p).isDir() ? p : QDir::homePath();
}

void FinderWindow::buildActions()
{
    using K = QKeySequence;
    auto key = [](const char *k) { return QKeySequence(QString::fromLatin1(k)); };
    auto go = [this](QStandardPaths::StandardLocation l) {
        return [this, l] { openFolder(QStandardPaths::writableLocation(l)); };
    };
    const QString home = QDir::homePath();

    const QString appName = Theme::appDisplayName(QStringLiteral("mavernix-finder"), tr("Files"));
    act(QStringLiteral("about"), tr("About %1").arg(appName), K(), [this] { Panels::showAbout(this); });
    act(QStringLiteral("prefs"), tr("Preferences…"), key("Ctrl+,"), [this] { PreferencesDialog::showFor(this); })
        ->setMenuRole(QAction::PreferencesRole);
    act(QStringLiteral("emptyTrash"), tr("Empty Trash…"), key("Ctrl+Shift+Backspace"), [this] { FileOps::emptyTrash(this); });
    act(QStringLiteral("hide"), tr("Hide %1").arg(appName), K(), [] {
        for (FinderWindow *w : windows())
            w->showMinimized();
    });
    act(QStringLiteral("quit"), tr("Quit %1").arg(appName), key("Ctrl+Q"), [] { QApplication::closeAllWindows(); });

    act(QStringLiteral("newWindow"), tr("New %1 Window").arg(appName), key("Ctrl+N"), [this] {
        const QString p = newWindowPath();
        auto *w = new FinderWindow(p, m_opts);
        w->show();
    });
    act(QStringLiteral("newFolder"), tr("New Folder"), key("Ctrl+Shift+N"), [this] { newFolder(); });
    act(QStringLiteral("newSmartFolder"), tr("New Smart Folder"), key("Ctrl+Alt+N"), [this] { newSmartFolder(false); });
    act(QStringLiteral("newFolderSel"), tr("New Folder with Selection"), key("Ctrl+Alt+N"), [this] {
        const QString f = FileOps::newFolderWithSelection(this, selectedPaths());
        if (!f.isEmpty())
            selectPathsSoon({f}, true);
    });
    act(QStringLiteral("newTab"), tr("New Tab"), key("Ctrl+T"), [this] {
        addTab(currentDir().isEmpty() ? newWindowPath() : currentDir());
    });
    act(QStringLiteral("open"), tr("Open"), key("Ctrl+O"), [this] { openSelection(); });
    act(QStringLiteral("close"), tr("Close Window"), key("Ctrl+W"), [this] { m_tabs.size() > 1 ? closeTab(m_tab) : void(close()); });
    act(QStringLiteral("info"), tr("Get Info"), key("Ctrl+I"), [this] { showInfo(); });
    act(QStringLiteral("compress"), tr("Compress"), K(), [this] { FileOps::compress(this, selectedPaths()); });
    act(QStringLiteral("extract"), tr("Extract Here"), K(), [this] { FileOps::extract(this, selectedPaths()); });
    act(QStringLiteral("extractTo"), tr("Extract To…"), K(), [this] { extractTo(selectedPaths()); });
    act(QStringLiteral("duplicate"), tr("Duplicate"), key("Ctrl+D"), [this] { FileOps::duplicate(this, selectedPaths()); });
    act(QStringLiteral("hide"), tr("Hide"), key("Ctrl+Alt+H"), [this] {
        const QStringList paths = selectedPaths();
        if (paths.isEmpty())
            return;
        hidePaths(paths, !FileUtil::isListedHidden(paths.first()));
    });
    act(QStringLiteral("alias"), tr("Make Alias"), key("Ctrl+L"), [this] { FileOps::makeAlias(this, selectedPaths()); });
    act(QStringLiteral("quickLook"), tr("Quick Look"), key("Ctrl+Y"), [this] { toggleQuickLook(); });
    act(QStringLiteral("original"), tr("Show Original"), key("Ctrl+R"), [this] { showOriginal(); });
    act(QStringLiteral("addSidebar"), tr("Add to Sidebar"), K(), [this] {
        for (const QString &p : selectedPaths())
            if (QFileInfo(p).isDir())
                m_sidebar->addFavorite(p);
    });
    act(QStringLiteral("trash"), tr("Move to Trash"), key("Ctrl+Backspace"), [this] { trashSelection(); });
    act(QStringLiteral("eject"), tr("Eject"), key("Ctrl+E"), [this] {
        if (currentDir().isEmpty())
            return;
        const QStorageInfo si(currentDir());
        if (si.isValid() && !si.rootPath().isEmpty() && si.rootPath() != QLatin1String("/")) {
            const QString target = si.rootPath();
            openFolder(QDir::homePath());
            QProcess::startDetached(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-u"), target});
        }
    });
    act(QStringLiteral("find"), tr("Find"), key("Ctrl+F"), [this] { m_toolbar->search->focusField(); });
    act(QStringLiteral("tags"), tr("Tags…"), K(), [this] {
        if (Panels::editTags(this, selectedPaths())) {
            m_model->refreshTags();
            activeView()->viewport()->update();
        }
    });

    act(QStringLiteral("undo"), tr("Undo"), key("Ctrl+Z"), [this] { FileOps::undo(this); });
    act(QStringLiteral("redo"), tr("Redo"), key("Ctrl+Shift+Z"), {})->setEnabled(false);
    act(QStringLiteral("cut"), tr("Cut"), K::Cut, [this] {
        if (!selectedPaths().isEmpty())
            FileOps::copyToClipboard(selectedPaths(), true);
    });
    act(QStringLiteral("copy"), tr("Copy"), K::Copy, [this] {
        if (!selectedPaths().isEmpty())
            FileOps::copyToClipboard(selectedPaths(), false);
    });
    act(QStringLiteral("paste"), tr("Paste Item"), K::Paste, [this] {
        if (!currentDir().isEmpty())
            FileOps::paste(this, currentDir());
    });
    act(QStringLiteral("moveHere"), tr("Move Item Here"), key("Ctrl+Alt+V"), [this] {
        const QMimeData *md = QApplication::clipboard()->mimeData();
        if (!md || currentDir().isEmpty())
            return;
        QStringList paths;
        for (const QUrl &u : md->urls())
            if (u.isLocalFile())
                paths << u.toLocalFile();
        FileOps::transfer(this, paths, currentDir(), true);
        QApplication::clipboard()->clear();
    });
    act(QStringLiteral("selectAll"), tr("Select All"), K::SelectAll, [this] { selectAll(); });

    const char *viewNames[] = {QT_TR_NOOP("as Icons"), QT_TR_NOOP("as List"), QT_TR_NOOP("as Columns"), QT_TR_NOOP("as Cover Flow")};
    for (int i = 0; i < 4; ++i) {
        QAction *a = act(QStringLiteral("view%1").arg(i), tr(viewNames[i]), QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)),
                         [this, i] { setViewMode(ViewMode(i)); });
        a->setCheckable(true);
    }
    act(QStringLiteral("cleanUp"), tr("Clean Up"), K(), [this] { m_icons->doItemsLayout(); });
    act(QStringLiteral("tabBar"), tr("Show Tab Bar"), key("Ctrl+Shift+T"), [this] {
        m_forceTabBar = !m_forceTabBar;
        refreshTabBar();
    });
    act(QStringLiteral("pathBar"), tr("Show Path Bar"), key("Ctrl+Alt+P"), [this] {
        m_showPathBar = !m_showPathBar;
        applyChromeVisibility();
    });
    act(QStringLiteral("statusBar"), tr("Show Status Bar"), key("Ctrl+/"), [this] {
        m_showStatusBar = !m_showStatusBar;
        applyChromeVisibility();
    });
    act(QStringLiteral("sidebar"), tr("Hide Sidebar"), key("Ctrl+Alt+S"), [this] {
        m_showSidebar = !m_showSidebar;
        applyChromeVisibility();
    });
    act(QStringLiteral("toolbar"), tr("Hide Toolbar"), K(), [this] {
        m_showToolbar = !m_showToolbar;
        applyChromeVisibility();
    });
    act(QStringLiteral("viewOptions"), tr("Show View Options"), key("Ctrl+J"), [this] { showViewOptions(); });
    auto toggleHidden = [this] {
        QSettings().setValue(QStringLiteral("View/ShowHidden"), !m_model->showHidden());
        PrefsNotifier::instance().notify();
    };
    act(QStringLiteral("hidden"), tr("Show Hidden Files"), key("Ctrl+Shift+."), toggleHidden)->setCheckable(true);
    act(QStringLiteral("hidden2"), QString(), key("Ctrl+H"), toggleHidden);
    act(QStringLiteral("refresh"), tr("Refresh"), key("F5"), [this] { applyLocation(); });

    act(QStringLiteral("back"), tr("Back"), key("Ctrl+["), [this] { goBack(); });
    act(QStringLiteral("forward"), tr("Forward"), key("Ctrl+]"), [this] { goForward(); });
    act(QStringLiteral("up"), tr("Enclosing Folder"), key("Ctrl+Up"), [this] { goUp(); });
    act(QStringLiteral("back2"), QString(), key("Alt+Left"), [this] { goBack(); });
    act(QStringLiteral("forward2"), QString(), key("Alt+Right"), [this] { goForward(); });
    act(QStringLiteral("up2"), QString(), key("Alt+Up"), [this] { goUp(); });
    act(QStringLiteral("goRecents"), (Theme::mojave() ? tr("Recents") : tr("All My Files")), key("Ctrl+Shift+F"), [this] { navigate({Location::Recents, QString(), QString(), 1}); });
    act(QStringLiteral("goDocuments"), tr("Documents"), key("Ctrl+Shift+O"), go(QStandardPaths::DocumentsLocation));
    act(QStringLiteral("goDesktop"), tr("Desktop"), key("Ctrl+Shift+D"), go(QStandardPaths::DesktopLocation));
    act(QStringLiteral("goDownloads"), tr("Downloads"), key("Ctrl+Alt+L"), go(QStandardPaths::DownloadLocation));
    act(QStringLiteral("goHome"), tr("Home"), key("Ctrl+Shift+H"), [this, home] { openFolder(home); });
    act(QStringLiteral("goComputer"), tr("Computer"), key("Ctrl+Shift+C"), [this] { openFolder(QStringLiteral("/")); });
    act(QStringLiteral("goNetwork"), tr("Network"), key("Ctrl+Shift+K"), [this] {
        const QString gvfs = QStringLiteral("/run/user/%1/gvfs").arg(getuid());
        if (QFileInfo(gvfs).isDir())
            openFolder(gvfs);
        else
            connectToServer();
    });
    act(QStringLiteral("goApplications"), tr("Applications"), key("Ctrl+Shift+A"), [this] { openFolder(FileUtil::applicationsPath()); });
    act(QStringLiteral("goTrash"), tr("Trash"), K(), [this] {
        QDir().mkpath(FileUtil::trashFilesPath());
        openFolder(FileUtil::trashFilesPath());
    });
    act(QStringLiteral("goToFolder"), tr("Go to Folder…"), key("Ctrl+Shift+G"), [this] { goToFolderDialog(); });
    act(QStringLiteral("connect"), tr("Connect to Server…"), key("Ctrl+K"), [this] { connectToServer(); });

    act(QStringLiteral("minimize"), tr("Minimize"), key("Ctrl+M"), [this] { showMinimized(); });
    act(QStringLiteral("zoom"), tr("Zoom"), K(), [this] { isMaximized() ? showNormal() : showMaximized(); });
    act(QStringLiteral("prevTab"), tr("Show Previous Tab"), key("Ctrl+Shift+Tab"), [this] { switchTab((m_tab + m_tabs.size() - 1) % m_tabs.size()); });
    act(QStringLiteral("nextTab"), tr("Show Next Tab"), key("Ctrl+Tab"), [this] { switchTab((m_tab + 1) % m_tabs.size()); });
    act(QStringLiteral("moveTab"), tr("Move Tab to New Window"), K(), [this] { moveTabToNewWindow(); });
    act(QStringLiteral("merge"), tr("Merge All Windows"), K(), [this] { mergeAllWindows(); });
    act(QStringLiteral("front"), tr("Bring All to Front"), K(), [] {
        for (FinderWindow *w : windows()) {
            w->showNormal();
            w->raise();
        }
    });
    act(QStringLiteral("help"), tr("%1 Help").arg(Theme::appDisplayName(QStringLiteral("mavernix-finder"), tr("Files"))), key("F1"), [this] { Panels::showHelp(this); });
}

void FinderWindow::buildMenuBar()
{
    const QString mode = QSettings().value(QStringLiteral("Window/MenuBar"), QStringLiteral("auto")).toString();
    if (m_menuBar) {
        m_menuBar->hide();
        m_menuBar->deleteLater();
        m_menuBar = nullptr;
    }
    m_menuExport = nullptr;
    m_menuOnShell = false;
    m_menuChecks.clear();
    m_windowEntries.clear();
    m_dynamicKeys.clear();
    if (mode == QLatin1String("hidden")) {
        updateMargins();
        return;
    }
#ifdef HAVE_WAYLAND_APPMENU
    if (WaylandAppMenu::available())
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar, true);
#endif
    m_menuBar = new QMenuBar(this);
    bool useQtGlobalMenu = mode == QLatin1String("auto");
#ifdef HAVE_WAYLAND_APPMENU
    if (WaylandAppMenu::available())
        useQtGlobalMenu = false;
#endif
    m_menuBar->setNativeMenuBar(useQtGlobalMenu);
    const bool native = m_menuBar->isNativeMenuBar();
    auto a = [this](const char *id) { return m_act.value(QString::fromLatin1(id)); };

    QMenu *finder = m_menuBar->addMenu(Theme::appDisplayName(QStringLiteral("mavernix-finder"), tr("Files")));
    finder->addAction(a("about"));
    finder->addSeparator();
    finder->addAction(a("prefs"));
    finder->addSeparator();
    finder->addAction(a("emptyTrash"));
    finder->addSeparator();
    m_menuServices = finder->addMenu(tr("Services"));
    finder->addSeparator();
    finder->addAction(a("hide"));
    finder->addAction(a("quit"));

    QMenu *file = m_menuBar->addMenu(tr("File"));
    file->addAction(a("newWindow"));
    file->addAction(a("newFolder"));
    file->addAction(a("newFolderSel"));
    file->addAction(a("newSmartFolder"));
    m_menuNewDoc = file->addMenu(tr("New Document"));
    file->addAction(a("newTab"));
    file->addAction(a("open"));
    m_menuOpenWith = file->addMenu(tr("Open With"));
    file->addAction(a("close"));
    file->addSeparator();
    file->addAction(a("info"));
    file->addSeparator();
    file->addAction(a("compress"));
    m_menuConvert = file->addMenu(tr("Convert"));
    file->addAction(a("extract"));
    file->addAction(a("extractTo"));
    file->addAction(a("duplicate"));
    file->addAction(a("hide"));
    file->addAction(a("alias"));
    file->addAction(a("quickLook"));
    file->addAction(a("original"));
    file->addAction(a("addSidebar"));
    file->addSeparator();
    file->addAction(a("trash"));
    file->addAction(a("eject"));
    file->addSeparator();
    file->addAction(a("find"));
    file->addSeparator();
    file->addAction(a("tags"));
    if (!native)
        connect(file, &QMenu::aboutToShow, this, [this, file] {
            if (m_menuOnShell)
                return;
            for (QAction *x : file->actions())
                if (qobject_cast<QWidgetAction *>(x))
                    file->removeAction(x), x->deleteLater();
            if (!selectedPaths().isEmpty())
                addTagRow(file, selectedPaths());
        });

    QMenu *edit = m_menuBar->addMenu(tr("Edit"));
    edit->addAction(a("undo"));
    edit->addAction(a("redo"));
    edit->addSeparator();
    edit->addAction(a("cut"));
    edit->addAction(a("copy"));
    edit->addAction(a("paste"));
    edit->addAction(a("moveHere"));
    edit->addAction(a("selectAll"));

    QMenu *view = m_menuBar->addMenu(tr("View"));
    auto *modes = new QActionGroup(view);
    for (int i = 0; i < 4; ++i) {
        view->addAction(a(QStringLiteral("view%1").arg(i).toLatin1().constData()));
        modes->addAction(m_act.value(QStringLiteral("view%1").arg(i)));
    }
    view->addSeparator();
    view->addAction(a("cleanUp"));
    QMenu *arrange = view->addMenu(tr("Arrange By"));
    auto *arrangeGroup = new QActionGroup(arrange);
    const QPair<int, QString> cols[] = {{Col::Name, tr("Name")}, {Col::Kind, tr("Kind")},
                                        {Col::Date, tr("Date Modified")}, {Col::Size, tr("Size")}};
    for (const auto &c : cols) {
        const int col = c.first;
        QAction *x = arrange->addAction(c.second, this, [this, col] {
            applySort(col, col == Col::Date || col == Col::Size ? Qt::DescendingOrder : Qt::AscendingOrder);
        });
        x->setCheckable(true);
        arrangeGroup->addAction(x);
        m_menuChecks.append({x, [this, col] { return m_sortColumn == col; }});
    }
    view->addSeparator();
    view->addAction(a("tabBar"));
    view->addAction(a("pathBar"));
    view->addAction(a("statusBar"));
    view->addAction(a("sidebar"));
    view->addSeparator();
    view->addAction(a("toolbar"));
    view->addSeparator();
    view->addAction(a("viewOptions"));
    view->addSeparator();
    view->addAction(a("hidden"));
    QMenu *look = view->addMenu(tr("Appearance"));
    auto *lookGroup = new QActionGroup(look);
    const QPair<Theme::Mode, QString> looks[] = {{Theme::Auto, tr("Automatic")}, {Theme::Light, tr("Light")}, {Theme::Dark, tr("Dark")}};
    for (const auto &m : looks) {
        const Theme::Mode mode = m.first;
        QAction *x = look->addAction(m.second, this, [mode] { Theme::instance().setMode(mode); });
        x->setCheckable(true);
        lookGroup->addAction(x);
        m_menuChecks.append({x, [mode] { return Theme::instance().mode() == mode; }});
    }
    view->addAction(a("refresh"));

    QMenu *goMenu = m_menuBar->addMenu(tr("Go"));
    goMenu->addAction(a("back"));
    goMenu->addAction(a("forward"));
    goMenu->addAction(a("up"));
    goMenu->addSeparator();
    for (const char *id : {"goRecents", "goDocuments", "goDesktop", "goDownloads", "goHome", "goComputer", "goNetwork",
                           "goApplications", "goTrash"})
        goMenu->addAction(a(id));
    goMenu->addSeparator();
    m_menuRecent = goMenu->addMenu(tr("Recent Folders"));
    goMenu->addSeparator();
    goMenu->addAction(a("goToFolder"));
    goMenu->addAction(a("connect"));

    QMenu *window = m_menuBar->addMenu(tr("Window"));
    window->addAction(a("minimize"));
    window->addAction(a("zoom"));
    window->addSeparator();
    window->addAction(a("prevTab"));
    window->addAction(a("nextTab"));
    window->addAction(a("moveTab"));
    window->addAction(a("merge"));
    window->addSeparator();
    window->addAction(a("front"));
    window->addSeparator();
    m_menuWindow = window;

    QMenu *help = m_menuBar->addMenu(tr("Help"));
    help->addAction(a("help"));

    if (!native) {
        static_cast<QVBoxLayout *>(m_frame->layout())->insertWidget(0, m_menuBar);
        m_menuBar->show();
#ifdef HAVE_DBUS
        if (mode == QLatin1String("auto")) {
            static int serial = 0;
            m_menuPath = QStringLiteral("/org/mavernix/Finder/Window%1").arg(++serial);
            QList<QMenu *> menus;
            for (QAction *top : m_menuBar->actions())
                if (top->menu())
                    menus << top->menu();
            auto *exporter = new DBusMenuExporter(menus, m_menuBar);
            exporter->publish(m_menuPath);
            m_menuExport = exporter;
            registerMenusWithShell();
        }
#endif
    }
    m_dynamicKeys.clear();
    updateMargins();
    updateMenus();
}

#ifdef HAVE_DBUS
static const char kRegistrar[] = "com.canonical.AppMenu.Registrar";
#endif

void FinderWindow::registerMenusWithShell()
{
#ifdef HAVE_DBUS
    if (!m_menuExport) {
#ifdef HAVE_WAYLAND_APPMENU
        static bool told = false;
        if (!told && m_menuBar) {
            told = true;
            WaylandAppMenu::note(m_menuBar->isNativeMenuBar() ? QStringLiteral("Qt's own global menu is in use")
                                                              : QStringLiteral("menus are set to stay in the window"));
        }
#endif
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
#ifdef HAVE_WAYLAND_APPMENU
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland")) && WaylandAppMenu::available()) {
        if (!testAttribute(Qt::WA_WState_Created)) {
            setMenusOnShell(true);
            return;
        }
        QDBusConnection shell = WaylandAppMenu::shellBus();
        const QStringList on = m_menuExport->property("publishedOn").toStringList();
        if (shell.name() != bus.name() && !on.contains(shell.name())) {
            static_cast<DBusMenuExporter *>(m_menuExport)->publish(m_menuPath, shell);
            m_menuExport->setProperty("publishedOn", on + QStringList{shell.name()});
        }
        const bool sent = WaylandAppMenu::publish(windowHandle(), shell.baseService(), m_menuPath);
        setMenusOnShell(sent || !isVisible());
        return;
    }
#endif
    if (!m_registrarWatch) {
        auto *watch = new QDBusServiceWatcher(QString::fromLatin1(kRegistrar), bus,
                                              QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this,
                [this](const QString &, const QString &, const QString &owner) {
                    if (owner.isEmpty())
                        setMenusOnShell(false);
                    else
                        registerMenusWithShell();
                });
        m_registrarWatch = watch;
    }
    if (!bus.interface() || !bus.interface()->isServiceRegistered(QString::fromLatin1(kRegistrar))) {
#ifdef HAVE_WAYLAND_APPMENU
        WaylandAppMenu::note(QStringLiteral("no menu registrar on the bus (shell not running?): menus stay in the window"));
#endif
        setMenusOnShell(false);
        return;
    }
    if (!testAttribute(Qt::WA_WState_Created)) {
        setMenusOnShell(true);
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(kRegistrar), QStringLiteral("/com/canonical/AppMenu/Registrar"),
                                                       QString::fromLatin1(kRegistrar), QStringLiteral("RegisterWindow"));
    call << uint(winId()) << QVariant::fromValue(QDBusObjectPath(m_menuPath));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    const QPointer<QObject> exporter(m_menuExport);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, exporter] {
        watcher->deleteLater();
        if (exporter && exporter == m_menuExport)
            setMenusOnShell(!watcher->isError());
    });
#endif
}

void FinderWindow::setMenusOnShell(bool on)
{
    if (!m_menuBar || m_menuBar->isNativeMenuBar() || on == m_menuOnShell)
        return;
    m_menuOnShell = on;
    m_menuBar->setVisible(!on);
    updateMargins();
}

void FinderWindow::refreshDynamicMenus()
{
    if (!m_menuBar || !m_menuServices)
        return;
    const QStringList sel = selectedPaths();
    const QString dir = currentDir();
    auto changed = [this](const QString &which, const QString &key) {
        if (m_dynamicKeys.value(which) == key)
            return false;
        m_dynamicKeys.insert(which, key);
        return true;
    };
    if (changed(QStringLiteral("services"), sel.join(QLatin1Char('\n')) + QLatin1Char('|') + dir)) {
        m_menuServices->clear();
        populateServices(m_menuServices, sel);
    }
    if (changed(QStringLiteral("newdoc"), dir)) {
        m_menuNewDoc->clear();
        populateNewDocument(m_menuNewDoc, dir);
    }
    const QString one = sel.size() == 1 && !QFileInfo(sel.first()).isDir() ? sel.first() : QString();
    if (changed(QStringLiteral("openwith"), one)) {
        m_menuOpenWith->clear();
        if (!one.isEmpty())
            populateOpenWith(m_menuOpenWith, one);
        m_menuOpenWith->setEnabled(!one.isEmpty());
    }
    if (changed(QStringLiteral("convert"), sel.join(QLatin1Char('\n')))) {
        m_menuConvert->clear();
        const bool can = !sel.isEmpty() && !Convert::targetsFor(sel).isEmpty();
        if (can)
            Convert::populate(m_menuConvert, this, sel);
        m_menuConvert->setEnabled(can);
        m_menuConvert->setTitle(!can ? tr("Convert")
                                     : sel.size() == 1 ? tr("Convert “%1” To").arg(FileUtil::displayName(QFileInfo(sel.first())))
                                                       : tr("Convert %1 Items To").arg(sel.size()));
    }
    const QStringList recent = QSettings().value(QStringLiteral("Go/RecentFolders")).toStringList();
    if (changed(QStringLiteral("recent"), recent.join(QLatin1Char('\n')))) {
        m_menuRecent->clear();
        for (const QString &p : recent) {
            if (!QFileInfo(p).isDir())
                continue;
            const QFileInfo fi(p);
            m_menuRecent->addAction(FileUtil::icon(fi), FileUtil::displayName(fi), this, [this, p] { openFolder(p); });
        }
        m_menuRecent->addSeparator();
        m_menuRecent->addAction(tr("Clear Menu"), this, [this] {
            QSettings().remove(QStringLiteral("Go/RecentFolders"));
            refreshDynamicMenus();
        });
    }
    QStringList titles;
    for (FinderWindow *w : windows())
        titles << QString::number(quintptr(w)) + w->windowTitle();
    if (changed(QStringLiteral("windows"), titles.join(QLatin1Char('\n')))) {
        qDeleteAll(m_windowEntries);
        m_windowEntries.clear();
        for (FinderWindow *w : windows()) {
            QPointer<FinderWindow> target(w);
            auto *x = new QAction(w->windowTitle(), m_menuWindow);
            x->setCheckable(true);
            x->setChecked(w == this);
            connect(x, &QAction::triggered, this, [target] {
                if (!target)
                    return;
                target->showNormal();
                target->raise();
                target->activateWindow();
            });
            m_menuWindow->addAction(x);
            m_windowEntries << x;
        }
    }
}

void FinderWindow::refreshAllWindowMenus()
{
    QTimer::singleShot(0, [] {
        for (FinderWindow *w : windows())
            w->refreshDynamicMenus();
    });
}

void FinderWindow::updateMenus()
{
    if (m_act.isEmpty())
        return;
    for (const auto &check : m_menuChecks)
        check.first->setChecked(check.second());
    const QStringList sel = selectedPaths();
    const bool any = !sel.isEmpty();
    const bool folder = tab().loc.kind == Location::Folder;
    const QString dir = currentDir();
    const QString name = any ? FileUtil::displayName(QFileInfo(sel.first())) : QString();
    auto a = [this](const char *id) { return m_act.value(QString::fromLatin1(id)); };
    auto named = [&](const QString &one, const QString &many) {
        return sel.size() == 1 ? one.arg(name) : many.arg(sel.size());
    };

    a("newFolder")->setEnabled(folder && QFileInfo(dir).isWritable());
    a("newFolderSel")->setEnabled(folder && any);
    a("newFolderSel")->setText(sel.size() > 1 ? tr("New Folder with Selection (%1 Items)").arg(sel.size()) : tr("New Folder with Selection"));
    for (const char *id : {"open", "info", "duplicate", "hide", "alias", "quickLook", "cut", "copy"})
        a(id)->setEnabled(any || QString::fromLatin1(id) == QLatin1String("info"));
    a("hide")->setText(any && FileUtil::isListedHidden(sel.first()) ? tr("Unhide") : tr("Hide"));
    a("compress")->setEnabled(any);
    a("compress")->setText(any ? named(tr("Compress “%1”"), tr("Compress %1 Items")) : tr("Compress"));
    bool archives = any;
    for (const QString &p : sel)
        archives = archives && FileOps::isArchive(p);
    a("extract")->setEnabled(archives);
    a("extractTo")->setEnabled(archives);
    a("quickLook")->setText(any ? named(tr("Quick Look “%1”"), tr("Quick Look %1 Items")) : tr("Quick Look"));
    a("copy")->setText(any ? named(tr("Copy “%1”"), tr("Copy %1 Items")) : tr("Copy"));
    a("original")->setEnabled(sel.size() == 1 && QFileInfo(sel.first()).isSymLink());
    a("addSidebar")->setEnabled(any && QFileInfo(sel.first()).isDir());
    a("trash")->setEnabled(any && !FileUtil::isInTrash(sel.first()));
    a("eject")->setEnabled(folder && QStorageInfo(dir).rootPath() != QLatin1String("/"));
    a("tags")->setEnabled(any);
    const bool canPaste = folder && FileOps::clipboardHasFiles();
    a("paste")->setEnabled(canPaste);
    a("moveHere")->setEnabled(canPaste);
    const QString undo = FileOps::undoTitle();
    a("undo")->setEnabled(!undo.isEmpty());
    a("undo")->setText(undo.isEmpty() ? tr("Undo") : undo);
    for (int i = 0; i < 4; ++i)
        m_act.value(QStringLiteral("view%1").arg(i))->setChecked(m_mode == i);
    m_act.value(QStringLiteral("view2"))->setEnabled(folder);
    a("cleanUp")->setEnabled(m_mode == Icons);
    a("tabBar")->setText(m_tabBar->isVisible() ? tr("Hide Tab Bar") : tr("Show Tab Bar"));
    a("pathBar")->setText(m_showPathBar ? tr("Hide Path Bar") : tr("Show Path Bar"));
    a("statusBar")->setText(m_showStatusBar ? tr("Hide Status Bar") : tr("Show Status Bar"));
    a("sidebar")->setText(m_showSidebar ? tr("Hide Sidebar") : tr("Show Sidebar"));
    a("toolbar")->setText(m_showToolbar ? tr("Hide Toolbar") : tr("Show Toolbar"));
    a("hidden")->setChecked(m_model->showHidden());
    a("back")->setEnabled(!tab().back.isEmpty());
    a("forward")->setEnabled(!tab().fwd.isEmpty());
    a("up")->setEnabled(folder && tab().loc.path != QLatin1String("/"));
    a("prevTab")->setEnabled(m_tabs.size() > 1);
    a("nextTab")->setEnabled(m_tabs.size() > 1);
    a("moveTab")->setEnabled(m_tabs.size() > 1);
    a("merge")->setEnabled(windows().size() > 1);
}

void FinderWindow::applyChromeVisibility()
{
    m_pathBar->setVisible(m_showPathBar);
    m_status->setVisible(m_showStatusBar);
    m_sidebar->setVisible(m_showSidebar);
    m_toolbar->setToolbarVisible(m_showToolbar);
    QSettings s;
    s.setValue(QStringLiteral("View/ShowPathBar"), m_showPathBar);
    s.setValue(QStringLiteral("View/ShowStatusBar"), m_showStatusBar);
    s.setValue(QStringLiteral("View/ShowSidebar"), m_showSidebar);
    s.setValue(QStringLiteral("View/ShowToolbar"), m_showToolbar);
}

void FinderWindow::reloadPrefs()
{
    FileUtil::loadPrefs();
    QSettings s;
    const bool hidden = s.value(QStringLiteral("View/ShowHidden"), false).toBool();
    if (hidden != m_model->showHidden())
        m_model->setShowHidden(hidden);
    const bool showStatus = s.value(QStringLiteral("View/ShowStatusBar"), true).toBool();
    if (showStatus != m_showStatusBar) {
        m_showStatusBar = showStatus;
        m_status->setVisible(m_showStatusBar);
    }
    const QString key = locationViewKey(tab().loc);
    m_iconSize = qBound(16, s.value(key + QStringLiteral("/IconSize"), s.value(QStringLiteral("View/IconSize"), m_iconSize)).toInt(), 256);
    m_icons->setIconPixels(m_iconSize);
    m_status->setSliderValue(m_iconSize);
    const int col = qBound(0, s.value(key + QStringLiteral("/SortColumn"), s.value(QStringLiteral("View/SortColumn"), m_sortColumn)).toInt(), 3);
    const auto order = Qt::SortOrder(s.value(key + QStringLiteral("/SortOrder"), s.value(QStringLiteral("View/SortOrder"), int(m_sortOrder))).toInt());
    m_model->invalidate();
    applySort(col, order, false);
    for (FinderListView *lv : {m_list, m_coverList}) {
        lv->applyColumnLayout();
        lv->header()->setSectionHidden(Col::Date, !s.value(QStringLiteral("View/ShowDateColumn"), true).toBool());
        lv->header()->setSectionHidden(Col::Size, !s.value(QStringLiteral("View/ShowSizeColumn"), true).toBool());
        lv->header()->setSectionHidden(Col::Kind, !s.value(QStringLiteral("View/ShowKindColumn"), true).toBool());
        lv->doItemsLayout();
    }
    m_columns->doItemsLayout();
    m_cover->reset();
    updateChrome();
    scheduleStatus();
    for (QWidget *w : findChildren<QWidget *>())
        w->update();
}

void FinderWindow::applyTheme()
{
    FileUtil::clearCaches();
    m_shadow = QImage();
    m_list->applyTheme();
    m_coverList->applyTheme();
    m_icons->applyTheme();
    m_columns->applyTheme();
    m_sidebar->applyTheme();
    m_cover->reset();
    if (m_menuBar && !m_menuBar->isNativeMenuBar())
        m_menuBar->setStyleSheet(Theme::menuBarStyleSheet(!layout()->contentsMargins().isNull() && m_opts.shadow));
    update();
    for (QWidget *w : findChildren<QWidget *>())
        w->update();
    updateMenus();
}

void FinderWindow::attachModel(QAbstractItemModel *m)
{
    for (FinderListView *lv : {m_list, m_coverList}) {
        if (lv->model() == m)
            continue;
        QItemSelectionModel *old = lv->selectionModel();
        lv->setModel(m);
        delete old;
        lv->applyColumnLayout();
        {
            QSignalBlocker b(lv->header());
            lv->header()->setSortIndicator(m_sortColumn, m_sortOrder);
        }
        connect(lv->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FinderWindow::scheduleStatus);
    }
    if (m_icons->model() != m) {
        QItemSelectionModel *old = m_icons->selectionModel();
        m_icons->setModel(m);
        delete old;
        connect(m_icons->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FinderWindow::scheduleStatus);
    }
}

void FinderWindow::navigate(const Location &loc, bool record)
{
    if (loc.kind == Location::Folder && !QFileInfo(loc.path).isDir()) {
        Alerts::warning(this, tr("The folder “%1” can’t be found.").arg(loc.path));
        return;
    }
    TabState &t = tab();
    if (record && loc != t.loc) {
        t.back.append(t.loc);
        if (t.back.size() > 100)
            t.back.removeFirst();
        t.fwd.clear();
    }
    t.loc = loc;
    if (loc.kind == Location::Folder) {
        QSettings s;
        QStringList recent = s.value(QStringLiteral("Go/RecentFolders")).toStringList();
        recent.removeAll(loc.path);
        recent.prepend(loc.path);
        s.setValue(QStringLiteral("Go/RecentFolders"), QStringList(recent.mid(0, 10)));
    }
    applyLocation();
}

void FinderWindow::syncFolderRoot()
{
    if (m_tabs.isEmpty() || m_tab < 0 || m_tab >= m_tabs.size())
        return;
    const Location &loc = tab().loc;
    if (loc.kind != Location::Folder || m_list->model() != m_model)
        return;
    const QModelIndex src = m_model->fs()->index(loc.path);
    const QModelIndex idx = m_model->mapFromSource(src);
    if (!idx.isValid()) {
        // Ensure intermediate hidden/unfetched ancestors are fetched into the proxy.
        QModelIndex cur;
        QString built;
        const QStringList parts = QDir::cleanPath(loc.path).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        cur = m_model->mapFromSource(m_model->fs()->index(QStringLiteral("/")));
        if (cur.isValid() && m_model->canFetchMore(cur))
            m_model->fetchMore(cur);
        for (const QString &part : parts) {
            built += QLatin1Char('/') + part;
            cur = m_model->mapFromSource(m_model->fs()->index(built));
            if (!cur.isValid())
                break;
            if (m_model->canFetchMore(cur))
                m_model->fetchMore(cur);
        }
        return;
    }
    if (m_list->rootIndex() != idx)
        m_list->setRootIndex(idx);
    if (m_icons->rootIndex() != idx)
        m_icons->setRootIndex(idx);
    if (m_coverList->rootIndex() != idx)
        m_coverList->setRootIndex(idx);
    if (m_columns->rootIndex() != idx)
        m_columns->setRootIndex(idx);
}

void FinderWindow::applyLocation()
{
    if (m_search) {
        m_search->cancel();
        m_search = nullptr;
    }
    if (m_smartRefresh) {
        m_smartRefresh->cancel();
        m_smartRefresh = nullptr;
    }
    const Location &loc = tab().loc;
    const bool folder = loc.kind == Location::Folder;
    if (loc.kind == Location::Smart)
        m_smartTimer.start();
    else
        m_smartTimer.stop();
    if (folder) {
        attachModel(m_model);
        m_model->fs()->setRootPath(loc.path);
        m_model->setOpenPath(loc.path);
        const QModelIndex idx = m_model->mapFromSource(m_model->fs()->index(loc.path));
        for (QAbstractItemView *v : {static_cast<QAbstractItemView *>(m_list), static_cast<QAbstractItemView *>(m_icons),
                                     static_cast<QAbstractItemView *>(m_coverList)})
            if (v->selectionModel())
                v->selectionModel()->clear();
        m_list->setRootIndex(idx);
        m_icons->setRootIndex(idx);
        m_coverList->setRootIndex(idx);
        if (m_columns->rootIndex() != idx)
            m_columns->setRootIndex(idx);
        if (!idx.isValid()) {
            syncFolderRoot();
            QTimer::singleShot(0, this, &FinderWindow::syncFolderRoot);
        }
        m_pathBar->setPath(loc.path);
        m_sidebar->selectPath(loc.path);
        m_scope->hide();
        if (!m_toolbar->search->text().isEmpty())
            m_toolbar->search->clear();
    } else {
        attachModel(m_results);
        m_results->clear();
        for (QAbstractItemView *v : {static_cast<QAbstractItemView *>(m_list), static_cast<QAbstractItemView *>(m_icons),
                                     static_cast<QAbstractItemView *>(m_coverList)})
            v->setRootIndex(QModelIndex());
        m_pathBar->setLabel(locationTitle(loc), locationIcon(loc));
        if (loc.kind == Location::Recents) {
            m_scope->hide();
            m_sidebar->selectPath(QString::fromLatin1(Sidebar::RecentsToken));
            m_results->append(recentFiles());
        } else if (loc.kind == Location::Smart) {
            m_scope->hide();
            m_sidebar->selectPath(loc.path);
            if (!m_toolbar->search->text().isEmpty())
                m_toolbar->search->clear();
            const SmartQuery q = SmartQuery::load(loc.path);
            const bool usable = QFileInfo::exists(loc.path) && !q.isEmpty();
            auto *job = new SearchJob(q.searchRoot(), usable ? q.matcher() : SearchJob::Match([](const QString &, const QFileInfo &) {
                                                                                 return false;
                                                                             }),
                                      m_model->showHidden());
            if (!usable)
                m_smartTimer.stop();
            connect(job, &QThread::finished, job, &QObject::deleteLater);
            connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
                if (job != m_search)
                    return;
                m_results->append(paths);
                scheduleStatus();
            });
            connect(job, &QThread::finished, this, [this, job] {
                if (job == m_search) {
                    m_results->sort(m_sortColumn, m_sortOrder);
                    m_search = nullptr;
                    scheduleStatus();
                }
            });
            m_search = job;
            job->start();
        } else {
            const bool tag = loc.kind == Location::Tag;
            if (tag) {
                m_scope->hide();
                m_sidebar->selectTag(loc.query);
            } else {
                m_sidebar->selectPath(QString());
                m_scope->setScopes({tr("This Mac"), QStringLiteral("“%1”").arg(FileUtil::displayName(QFileInfo(loc.path)))},
                                   loc.scope);
                m_scope->show();
                if (m_toolbar->search->text() != loc.query) {
                    m_toolbar->search->edit()->setText(loc.query);
                    m_toolbar->search->update();
                }
            }
            const QString root = (tag || loc.scope == 0) ? QDir::homePath() : loc.path;
            auto *job = new SearchJob(root, loc.query, tag ? SearchJob::ByTag : SearchJob::ByName, m_model->showHidden(), this);
            connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
                if (job != m_search)
                    return;
                m_results->append(paths);
                scheduleStatus();
            });
            connect(job, &QThread::finished, this, [this, job] {
                if (job == m_search) {
                    m_results->sort(m_sortColumn, m_sortOrder);
                    m_search = nullptr;
                    scheduleStatus();
                }
                job->deleteLater();
            });
            m_search = job;
            job->start();
        }
        m_results->sort(m_sortColumn, m_sortOrder);
    }

    applyFolderViewSettings(loc);
    ViewMode mode = m_mode;
    if (!folder && mode == Columns)
        mode = List;
    m_mode = mode;
    tab().mode = mode;
    m_stack->setCurrentIndex(mode);
    m_toolbar->view->setChecked(mode);
    m_status->setSliderVisible(mode == Icons);
    m_cover->reset();
    if (m_quickLook)
        m_quickLook->hide();
    updateChrome();
    scheduleStatus();
    if (!m_toolbar->search->edit()->hasFocus()) {
        if (QAbstractItemView *v = activeView())
            v->setFocus();
    }
}

QString FinderWindow::locationViewKey(const Location &loc)
{
    QString raw;
    switch (loc.kind) {
    case Location::Folder:
        raw = QStringLiteral("dir:") + QDir::cleanPath(loc.path);
        break;
    case Location::Recents:
        raw = QStringLiteral("special:recents");
        break;
    case Location::Smart:
        raw = QStringLiteral("smart:") + QDir::cleanPath(loc.path);
        break;
    case Location::Tag:
        raw = QStringLiteral("tag:") + loc.query;
        break;
    case Location::Search:
        raw = QStringLiteral("special:search");
        break;
    }
    return QStringLiteral("FolderViews/")
        + QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha1).toHex());
}

void FinderWindow::applyFolderViewSettings(const Location &loc)
{
    QSettings s;
    const QString key = locationViewKey(loc);
    const int defMode = qBound(0, s.value(QStringLiteral("View/Mode"), int(List)).toInt(), 3);
    const int defCol = qBound(0, s.value(QStringLiteral("View/SortColumn"), int(Col::Name)).toInt(), 3);
    const int defOrder = s.value(QStringLiteral("View/SortOrder"), int(Qt::AscendingOrder)).toInt();
    const int defIcon = qBound(16, s.value(QStringLiteral("View/IconSize"), 64).toInt(), 256);

    m_mode = ViewMode(qBound(0, s.value(key + QStringLiteral("/Mode"), defMode).toInt(), 3));
    m_iconSize = qBound(16, s.value(key + QStringLiteral("/IconSize"), defIcon).toInt(), 256);
    m_icons->setIconPixels(m_iconSize);
    m_status->setSliderValue(m_iconSize);
    const int col = qBound(0, s.value(key + QStringLiteral("/SortColumn"), defCol).toInt(), 3);
    const auto order = Qt::SortOrder(s.value(key + QStringLiteral("/SortOrder"), defOrder).toInt());
    applySort(col, order, false);
}

void FinderWindow::setViewMode(ViewMode mode)
{
    tab().mode = mode;
    QSettings().setValue(locationViewKey(tab().loc) + QStringLiteral("/Mode"), int(mode));
    const QStringList keep = selectedPaths();
    applyLocation();
    if (!keep.isEmpty())
        selectPathsSoon(keep, false);
}

QString FinderWindow::locationTitle(const Location &loc) const
{
    switch (loc.kind) {
    case Location::Folder: return FileUtil::displayName(QFileInfo(loc.path));
    case Location::Recents: return (Theme::mojave() ? tr("Recents") : tr("All My Files"));
    case Location::Tag: return QApplication::translate("Finder", loc.query.toUtf8().constData());
    case Location::Search: return tr("Searching “%1”").arg(loc.query);
    case Location::Smart: return SmartQuery::load(loc.path).name;
    }
    return QString();
}

QIcon FinderWindow::locationIcon(const Location &loc) const
{
    switch (loc.kind) {
    case Location::Folder: return FileUtil::icon(QFileInfo(loc.path));
    case Location::Recents: return FileUtil::themeIcon(QStringLiteral("document-open-recent"), QStringLiteral("folder"));
    case Location::Tag: return dotIcon(FileUtil::tagColor(loc.query));
    case Location::Search: return FileUtil::themeIcon(QStringLiteral("system-search"), QStringLiteral("edit-find"));
    case Location::Smart: return FileUtil::themeIcon(QStringLiteral("folder-saved-search"), QStringLiteral("folder"));
    }
    return QIcon();
}

void FinderWindow::updateChrome()
{
    const TabState &t = tab();
    const QString title = locationTitle(t.loc);
    m_toolbar->setTitle(title, locationIcon(t.loc));
    m_toolbar->setProxyPath(t.loc.kind == Location::Folder ? t.loc.path : QString());
    if (title != windowTitle()) {
        setWindowTitle(title);
        refreshAllWindowMenus();
    }
    m_toolbar->nav->setSegmentEnabled(0, !t.back.isEmpty());
    m_toolbar->nav->setSegmentEnabled(1, !t.fwd.isEmpty());
    m_toolbar->view->setSegmentEnabled(Columns, t.loc.kind == Location::Folder);
    refreshTabBar();
}

void FinderWindow::scheduleStatus()
{
    m_statusDelay.start();
}

void FinderWindow::updateStatus()
{
    const QStringList sel = selectedPaths();
    m_toolbar->share->setSegmentEnabled(0, !sel.isEmpty());
    m_toolbar->tags->setSegmentEnabled(0, !sel.isEmpty());
    m_toolbar->quickLook->setSegmentEnabled(0, !sel.isEmpty());
    if (m_quickLook && m_quickLook->isOpen() && !sel.isEmpty() && m_quickLook->path() != sel.first()) {
        QPixmap iconPix;
        const QRect iconRect = selectedIconRectInWindow(&iconPix);
        m_quickLook->showPath(sel.first(), iconRect, iconPix);
    }
    if (!m_busyText.isEmpty()) {
        m_status->setText(m_busyText);
        return;
    }
    const Location &loc = tab().loc;
    int total;
    QString text;
    if (loc.kind == Location::Folder) {
        const QString dir = currentDir();
        total = m_model->rowCount(m_model->indexForPath(dir));
        text = sel.isEmpty() ? itemsText(total) : tr("%1 of %2 selected").arg(sel.size()).arg(total);
        const QString free = FileUtil::freeSpaceString(dir);
        if (!free.isEmpty())
            text += QStringLiteral(", ") + free;
    } else {
        total = m_results->rowCount();
        text = sel.isEmpty() ? itemsText(total) : tr("%1 of %2 selected").arg(sel.size()).arg(total);
        if (m_search)
            text += QStringLiteral(" — ") + tr("Searching…");
    }
    m_status->setText(text);
    updateMenus();
    refreshDynamicMenus();
}

void FinderWindow::applySort(int column, Qt::SortOrder order, bool persist)
{
    m_sortColumn = column;
    m_sortOrder = order;
    m_model->sort(column, order);
    m_results->sort(column, order);
    for (FinderListView *lv : {m_list, m_coverList}) {
        QSignalBlocker b(lv->header());
        lv->header()->setSortIndicator(column, order);
        lv->header()->viewport()->update();
    }
    if (persist && !m_tabs.isEmpty()) {
        QSettings s;
        const QString key = locationViewKey(tab().loc);
        s.setValue(key + QStringLiteral("/SortColumn"), column);
        s.setValue(key + QStringLiteral("/SortOrder"), int(order));
    }
}

void FinderWindow::refreshTabBar()
{
    const bool show = m_tabs.size() > 1 || m_forceTabBar;
    if (show) {
        QStringList titles;
        for (const TabState &t : m_tabs)
            titles << locationTitle(t.loc);
        m_tabBar->setTabs(titles, m_tab);
    }
    if (m_tabBar->isVisible() != show) {
        m_tabBar->setVisible(show);
        m_toolbar->setTabsVisible(show);
    }
}

void FinderWindow::addTab(const QString &path)
{
    TabState t;
    t.loc = {SmartQuery::isSmartFolder(path) ? Location::Smart : Location::Folder, path, QString(), 1};
    t.mode = tab().mode;
    m_tabs.insert(m_tab + 1, t);
    switchTab(m_tab + 1);
}

void FinderWindow::focusSearch()
{
    m_toolbar->search->focusField();
}

void FinderWindow::reveal(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    openFolder(QFileInfo(paths.first()).absolutePath());
    selectPathsSoon(paths, false);
}

void FinderWindow::switchTab(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    m_tab = index;
    if (tab().loc.kind != Location::Search && !m_toolbar->search->text().isEmpty())
        m_toolbar->search->clear();
    applyLocation();
}

void FinderWindow::closeTab(int index)
{
    if (m_tabs.size() <= 1 || index < 0 || index >= m_tabs.size())
        return;
    m_tabs.removeAt(index);
    if (m_tab > index || m_tab >= m_tabs.size())
        m_tab = qMax(0, m_tab - 1);
    applyLocation();
}

QAbstractItemView *FinderWindow::activeView() const
{
    switch (m_stack->currentIndex()) {
    case Icons: return m_icons;
    case Columns: {
        QAbstractItemView *c = m_columns->focusColumn();
        return c ? c : static_cast<QAbstractItemView *>(m_columns);
    }
    case CoverFlowMode: return m_coverList;
    default: return m_list;
    }
}

QStringList FinderWindow::selectedPaths() const
{
    QStringList out;
    if (m_stack->currentIndex() == Columns) {
        QAbstractItemView *col = m_columns->focusColumn();
        if (!col || !m_columns->selectionModel())
            return out;
        for (const QModelIndex &i : m_columns->selectionModel()->selectedIndexes())
            if (i.column() == 0 && i.parent() == col->rootIndex())
                out << ViewKit::pathOf(i);
        return out;
    }
    QAbstractItemView *v = activeView();
    if (!v->selectionModel())
        return out;
    for (const QModelIndex &i : v->selectionModel()->selectedIndexes()) {
        if (i.column() != 0)
            continue;
        const QString p = ViewKit::pathOf(i);
        if (!p.isEmpty() && !out.contains(p))
            out << p;
    }
    return out;
}

QString FinderWindow::currentDir() const
{
    const Location &loc = tab().loc;
    if (loc.kind != Location::Folder)
        return QString();
    if (m_stack->currentIndex() == Columns) {
        QAbstractItemView *col = m_columns->focusColumn();
        if (col && col->rootIndex().isValid())
            return ViewKit::pathOf(col->rootIndex());
    }
    return loc.path;
}

void FinderWindow::goBack()
{
    TabState &t = tab();
    if (t.back.isEmpty())
        return;
    t.fwd.append(t.loc);
    const QString from = t.loc.path;
    t.loc = t.back.takeLast();
    applyLocation();
    if (t.loc.kind == Location::Folder && QFileInfo(from).absolutePath() == t.loc.path)
        selectPathsSoon({from}, false);
}

void FinderWindow::goForward()
{
    TabState &t = tab();
    if (t.fwd.isEmpty())
        return;
    t.back.append(t.loc);
    t.loc = t.fwd.takeLast();
    applyLocation();
}

void FinderWindow::goUp()
{
    const Location &loc = tab().loc;
    if (loc.kind != Location::Folder || loc.path == QLatin1String("/"))
        return;
    const QString child = loc.path;
    openFolder(QFileInfo(child).absolutePath());
    selectPathsSoon({child}, false);
}

void FinderWindow::openPaths(const QStringList &paths, bool newTab)
{
    bool navigated = false;
    for (const QString &p : paths) {
        if (p.isEmpty())
            continue;
        if (SmartQuery::isSmartFolder(p)) {
            const Location smart{Location::Smart, p, QString(), 1};
            if (newTab || navigated) {
                addTab(p);
            } else {
                navigate(smart);
                navigated = true;
            }
            continue;
        }
        if (QFileInfo(p).isDir()) {
            if (newTab || navigated) {
                addTab(p);
            } else {
                openFolder(p);
                navigated = true;
            }
        } else {
            openFile(p);
        }
    }
}

void FinderWindow::openSelection(bool newTab)
{
    openPaths(selectedPaths(), newTab);
}

void FinderWindow::startRename()
{
    if (tab().loc.kind != Location::Folder)
        return;
    QAbstractItemView *v = activeView();
    if (!v->selectionModel())
        return;
    QModelIndex idx = v->currentIndex();
    if (!idx.isValid() || !v->selectionModel()->isSelected(idx)) {
        const QModelIndexList sel = v->selectionModel()->selectedIndexes();
        if (sel.isEmpty())
            return;
        idx = sel.first();
    }
    idx = idx.sibling(idx.row(), 0);
    if (!(idx.flags() & Qt::ItemIsEditable))
        return;
    v->scrollTo(idx);
    v->edit(idx);
}

void FinderWindow::newFolder()
{
    const QString dir = currentDir();
    if (dir.isEmpty())
        return;
    const QString made = FileOps::newFolder(this, dir);
    if (!made.isEmpty())
        selectPathsSoon({made}, true);
}

void FinderWindow::selectPathsSoon(const QStringList &paths, bool rename)
{
    m_pendingSelect = paths;
    m_pendingRename = rename;
    m_selectTries = 0;
    m_selectRetry.start();
}

void FinderWindow::trashSelection()
{
    const QStringList paths = selectedPaths();
    if (!paths.isEmpty())
        FileOps::trash(this, paths);
}

void FinderWindow::deleteSelection()
{
    const QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;
    FileOps::deleteNow(this, paths);
}

namespace {
class IconLaunchOverlay : public QWidget {
public:
    IconLaunchOverlay(QWidget *parent, const QRect &baseRect, const QPixmap &pixmap)
        : QWidget(parent)
        , m_base(baseRect)
        , m_pixmap(pixmap)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_DeleteOnClose, true);
        const qreal maxScale = 1.9;
        const int w = int(std::ceil(baseRect.width() * maxScale)) + 8;
        const int h = int(std::ceil(baseRect.height() * maxScale)) + 8;
        setGeometry(baseRect.center().x() - w / 2, baseRect.center().y() - h / 2, w, h);
        show();
        raise();

        auto *anim = new QVariantAnimation(this);
        anim->setDuration(280);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            m_t = v.toReal();
            update();
        });
        connect(anim, &QVariantAnimation::finished, this, &QWidget::close);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_pixmap.isNull())
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const qreal scale = 1.0 + 0.9 * m_t;
        const qreal alpha = qBound(0.0, 0.85 * (1.0 - m_t), 1.0);
        p.setOpacity(alpha);
        const qreal dw = m_base.width() * scale;
        const qreal dh = m_base.height() * scale;
        const QRectF dst((width() - dw) / 2.0, (height() - dh) / 2.0, dw, dh);
        p.drawPixmap(dst, m_pixmap, m_pixmap.rect());
    }

private:
    QRect m_base;
    QPixmap m_pixmap;
    qreal m_t = 0.0;
};
}

QRect FinderWindow::itemIconRectInWindow(const QModelIndex &idx, QAbstractItemView *view, QPixmap *outIcon) const
{
    if (!idx.isValid() || !view || !view->viewport())
        return QRect();
    const QModelIndex nameIdx = idx.column() == 0 ? idx : idx.sibling(idx.row(), 0);
    const QRect vr = view->visualRect(nameIdx);
    if (!vr.isValid() || vr.isEmpty() || !view->viewport()->rect().intersects(vr))
        return QRect();
    QRect local;
    int iconPx = 16;
    if (view == m_icons) {
        iconPx = m_icons->iconPixels();
        local = QRect(vr.x() + (vr.width() - iconPx) / 2, vr.y() + 6, iconPx, iconPx);
    } else if (m_stack->currentIndex() == Columns) {
        local = QRect(vr.x() + 7, vr.y() + (vr.height() - 16) / 2, 16, 16);
    } else {
        local = QRect(vr.x() + 6, vr.y() + (vr.height() - 16) / 2, 16, 16);
    }
    if (outIcon) {
        const QIcon ic = nameIdx.data(Qt::DecorationRole).value<QIcon>();
        if (!ic.isNull())
            *outIcon = ic.pixmap(QSize(iconPx, iconPx), devicePixelRatioF());
    }
    const QPoint tl = view->viewport()->mapTo(const_cast<FinderWindow *>(this), local.topLeft());
    return QRect(tl, local.size());
}

QRect FinderWindow::selectedIconRectInWindow(QPixmap *outIcon) const
{
    QAbstractItemView *v = activeView();
    if (!v || !v->selectionModel())
        return QRect();
    for (const QModelIndex &i : v->selectionModel()->selectedIndexes()) {
        if (i.column() == 0)
            return itemIconRectInWindow(i, v, outIcon);
    }
    return QRect();
}

void FinderWindow::playIconLaunchEffect(const QModelIndex &idx, QAbstractItemView *view)
{
    QPixmap pix;
    const QRect r = itemIconRectInWindow(idx, view, &pix);
    if (r.isEmpty() || pix.isNull())
        return;
    new IconLaunchOverlay(this, r, pix);
}

void FinderWindow::toggleQuickLook()
{
    if (m_quickLook && m_quickLook->isOpen()) {
        m_quickLook->closeAnimated(selectedIconRectInWindow());
        return;
    }
    const QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;
    if (!m_quickLook)
        m_quickLook = new QuickLook(this);
    QPixmap iconPix;
    const QRect iconRect = selectedIconRectInWindow(&iconPix);
    m_quickLook->showPath(paths.first(), iconRect, iconPix);
}

void FinderWindow::showInfo()
{
    QStringList paths = selectedPaths();
    if (paths.isEmpty() && !currentDir().isEmpty())
        paths << currentDir();
    for (const QString &p : paths.mid(0, 6))
        (new InfoDialog(p, this))->show();
}

void FinderWindow::selectAll()
{
    activeView()->selectAll();
}

void FinderWindow::startSearch()
{
    const QString q = m_toolbar->search->text().trimmed();
    if (q.isEmpty()) {
        endSearch();
        return;
    }
    const Location &cur = tab().loc;
    Location loc;
    loc.kind = Location::Search;
    loc.query = q;
    if (cur.kind == Location::Search) {
        loc.path = cur.path;
        loc.scope = cur.scope;
        navigate(loc, false);
    } else {
        loc.path = cur.kind == Location::Folder ? cur.path : QDir::homePath();
        loc.scope = cur.kind == Location::Folder ? 1 : 0;
        navigate(loc, true);
    }
}

void FinderWindow::endSearch()
{
    m_searchDelay.stop();
    const Location &loc = tab().loc;
    if (loc.kind != Location::Search)
        return;
    if (!tab().back.isEmpty())
        goBack();
    else
        openFolder(loc.path);
}

void FinderWindow::newSmartFolder(bool fromSearch)
{
    SmartQuery start;
    const Location &loc = tab().loc;
    if (fromSearch && loc.kind == Location::Search) {
        start.text = loc.query;
        start.name = loc.query;
        start.root = loc.scope == 0 ? QString() : loc.path;
    }
    QString here = currentDir();
    if (here.isEmpty() && loc.kind == Location::Search)
        here = loc.path;
    auto *dlg = new SmartFolderDialog(start, here, this);
    QPointer<FinderWindow> self(this);
    connect(dlg, &SmartFolderDialog::saved, this, [self](const QString &path, bool sidebar) {
        if (!self)
            return;
        if (sidebar) {
            self->m_sidebar->addFavorite(path);
            Sidebar::refreshAll();
        }
        self->navigate({Location::Smart, path, QString(), 1});
    });
    dlg->show();
}

void FinderWindow::refreshSmartFolder()
{
    const Location &loc = tab().loc;
    if (loc.kind != Location::Smart || m_search || m_smartRefresh || !isVisible())
        return;
    if (!QFileInfo::exists(loc.path)) {
        m_smartTimer.stop();
        return;
    }
    const SmartQuery q = SmartQuery::load(loc.path);
    if (q.isEmpty())
        return;
    auto *job = new SearchJob(q.searchRoot(), q.matcher(), m_model->showHidden());
    connect(job, &QThread::finished, job, &QObject::deleteLater);
    m_smartFound.clear();
    connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
        if (job == m_smartRefresh)
            m_smartFound << paths;
    });
    const QString file = loc.path;
    connect(job, &QThread::finished, this, [this, job, file] {
        if (job != m_smartRefresh)
            return;
        m_smartRefresh = nullptr;
        if (tab().loc.kind != Location::Smart || tab().loc.path != file)
            return;
        m_results->sync(m_smartFound);
        m_smartFound.clear();
        scheduleStatus();
    });
    m_smartRefresh = job;
    job->start();
}

void FinderWindow::goToFolderDialog()
{
    bool ok = false;
    QString target = Alerts::getText(this, tr("Go to Folder"), tr("Go to the folder:"), currentDir().isEmpty() ? QDir::homePath() : currentDir(), &ok);
    if (!ok || target.trimmed().isEmpty())
        return;
    target = target.trimmed();
    if (target.startsWith(QLatin1Char('~')))
        target = QDir::homePath() + target.mid(1);
    if (QUrl(target).isLocalFile())
        target = QUrl(target).toLocalFile();
    if (QDir::isRelativePath(target))
        target = QDir(currentDir().isEmpty() ? QDir::homePath() : currentDir()).filePath(target);
    const QFileInfo fi(target);
    if (fi.isDir()) {
        openFolder(QDir::cleanPath(fi.absoluteFilePath()));
    } else if (fi.exists()) {
        openFolder(fi.absolutePath());
        selectPathsSoon({fi.absoluteFilePath()}, false);
    } else {
        Alerts::warning(this, tr("The folder can’t be found."));
    }
}

void FinderWindow::openTerminal(const QString &dir)
{
    if (!FileUtil::openTerminal(dir))
        Alerts::warning(this, tr("No terminal app was found. Install one, such as kitty."));
}

void FinderWindow::toggleTag(const QString &tag)
{
    const QStringList paths = selectedPaths();
    bool all = !paths.isEmpty();
    for (const QString &p : paths)
        all = all && FileUtil::tags(p).contains(tag, Qt::CaseInsensitive);
    bool failed = false;
    for (const QString &p : paths) {
        QStringList t = FileUtil::tags(p);
        if (all)
            t.removeAll(tag);
        else if (!t.contains(tag, Qt::CaseInsensitive))
            t << tag;
        failed = !FileUtil::setTags(p, t) || failed;
    }
    if (failed)
        Alerts::warning(this, tr("Tags can’t be stored on this disk."));
    m_model->refreshTags();
    activeView()->viewport()->update();
}

void FinderWindow::populateViewMenu(QMenu *menu)
{
    if (m_mode == Icons) {
        menu->addAction(tr("Clean Up"), this, [this] { m_icons->doItemsLayout(); });
    }
    QMenu *sort = menu->addMenu(m_mode == Icons ? tr("Clean Up By") : tr("Sort By"));
    auto *sg = new QActionGroup(sort);
    const QPair<int, QString> cols[] = {{Col::Name, tr("Name")}, {Col::Kind, tr("Kind")},
                                        {Col::Date, tr("Date Modified")}, {Col::Size, tr("Size")}};
    for (const auto &c : cols) {
        const int col = c.first;
        QAction *a = sort->addAction(c.second, this, [this, col] {
            applySort(col, col == Col::Date || col == Col::Size ? Qt::DescendingOrder : Qt::AscendingOrder);
        });
        a->setCheckable(true);
        a->setChecked(m_sortColumn == col);
        sg->addAction(a);
    }
    menu->addAction(tr("Show View Options"), this, [this] { showViewOptions(); });
}

void FinderWindow::populateNewDocument(QMenu *menu, const QString &dir)
{
    const bool ok = !dir.isEmpty() && QFileInfo(dir).isWritable();
    const auto templates = FileOps::documentTemplates();
    for (int i = 0; i < templates.size(); ++i) {
        if (i == 2)
            menu->addSeparator();
        const FileOps::DocTemplate t = templates[i];
        const QIcon icon = t.source.isEmpty() ? FileUtil::themeIcon(i == 0 ? QStringLiteral("text-x-generic") : QStringLiteral("application-octet-stream"),
                                                                    QStringLiteral("text-x-generic"))
                                              : FileUtil::icon(QFileInfo(t.source));
        menu->addAction(icon, t.title, this, [this, dir, t] {
            const QString made = FileOps::newDocument(this, dir, t);
            if (!made.isEmpty())
                selectPathsSoon({made}, true);
        })->setEnabled(ok);
    }
    if (templates.size() <= 2) {
        menu->addSeparator();
        menu->addAction(tr("Add templates to your Templates folder"))->setEnabled(false);
    }
}

void FinderWindow::populateShare(QMenu *menu, const QStringList &paths)
{
    const QString mail = QStandardPaths::findExecutable(QStringLiteral("xdg-email"));
    menu->addAction(FileUtil::themeIcon(QStringLiteral("mail-message-new"), QStringLiteral("text-x-generic")), tr("Email"), this, [paths, mail] {
        QStringList args;
        for (const QString &p : paths)
            if (QFileInfo(p).isFile())
                args << QStringLiteral("--attach") << p;
        QProcess::startDetached(mail, args);
    })->setEnabled(!mail.isEmpty() && !paths.isEmpty());
    menu->addAction(tr("Copy Path"), this, [paths] { QApplication::clipboard()->setText(paths.join(QLatin1Char('\n'))); })
        ->setEnabled(!paths.isEmpty());
    menu->addAction(tr("Copy Link"), this, [paths] {
        QStringList urls;
        for (const QString &p : paths)
            urls << QUrl::fromLocalFile(p).toString();
        QApplication::clipboard()->setText(urls.join(QLatin1Char('\n')));
    })->setEnabled(!paths.isEmpty());
}

void FinderWindow::populateServices(QMenu *menu, const QStringList &paths)
{
    const QString dir = paths.size() == 1 && QFileInfo(paths.first()).isDir() ? paths.first() : currentDir();
    menu->addAction(FileUtil::themeIcon(QStringLiteral("utilities-terminal"), QStringLiteral("application-x-executable")),
                    tr("New Terminal at Folder"), this, [this, dir] { openTerminal(dir); })
        ->setEnabled(!dir.isEmpty());
    menu->addAction(tr("New Terminal Tab at Folder"), this, [this, dir] {
        if (!FileUtil::openTerminalTab(dir))
            openTerminal(dir);
    })->setEnabled(!dir.isEmpty());
    if (paths.size() == 1 && FileUtil::isImage(paths.first())) {
        const QString img = paths.first();
        menu->addAction(tr("Set Desktop Picture"), this, [this, img] {
            if (!FileUtil::setDesktopPicture(img))
                Alerts::warning(this, tr("The desktop picture couldn’t be changed."));
        });
    }
    if (!paths.isEmpty()) {
        bool allExec = true;
        for (const QString &p : paths)
            allExec = allExec && QFileInfo(p).isExecutable();
        if (!QFileInfo(paths.first()).isDir())
            menu->addAction(allExec ? tr("Don’t Allow Running as Program") : tr("Allow Running as Program"), this, [this, paths, allExec] {
                for (const QString &p : paths) {
                    QFile::Permissions perm = QFile::permissions(p);
                    const QFile::Permissions x = QFile::ExeOwner | QFile::ExeUser | QFile::ExeGroup | QFile::ExeOther;
                    perm = allExec ? (perm & ~x) : (perm | QFile::ExeOwner | QFile::ExeUser |
                                                    ((perm & QFile::ReadGroup) ? QFile::ExeGroup : QFile::Permissions()) |
                                                    ((perm & QFile::ReadOther) ? QFile::ExeOther : QFile::Permissions()));
                    if (!QFile::setPermissions(p, perm))
                        Alerts::warning(this, tr("“%1” couldn’t be changed.").arg(QFileInfo(p).fileName()));
                }
            });
        menu->addAction(tr("Copy Path"), this, [paths] { QApplication::clipboard()->setText(paths.join(QLatin1Char('\n'))); });
        if (paths.size() == 1 && QFileInfo(paths.first()).isDir())
            menu->addAction(tr("Add to Sidebar"), this, [this, paths] { m_sidebar->addFavorite(paths.first()); });
    }
}

void FinderWindow::populateOpenWith(QMenu *menu, const QString &path)
{
    const auto apps = FileUtil::appsFor(path);
    for (const FileUtil::App &app : apps) {
        const QString desktop = app.desktopPath;
        menu->addAction(app.icon, app.name, this, [desktop, path] { FileUtil::launch(desktop, {path}); });
    }
    if (apps.isEmpty())
        menu->addAction(tr("No Applications"))->setEnabled(false);
    menu->addSeparator();
    menu->addAction(tr("Other…"), this, [this, path] {
        const QString app = FilePanel::getOpenFileName(this, tr("Choose Application"), FileUtil::applicationsPath(),
                                                         {{tr("Applications"), {QStringLiteral("*.desktop")}, {}}});
        if (!app.isEmpty())
            FileUtil::launch(app, {path});
    });
}

void FinderWindow::addTagRow(QMenu *menu, const QStringList &paths)
{
    QStringList common;
    for (const FileUtil::TagDef &t : FileUtil::tagDefs()) {
        bool all = true;
        for (const QString &p : paths)
            all = all && FileUtil::tags(p).contains(t.name, Qt::CaseInsensitive);
        if (all)
            common << t.name;
    }
    auto *row = new QWidgetAction(menu);
    row->setDefaultWidget(new TagRow(common, [this](const QString &t) { toggleTag(t); }));
    menu->addAction(row);
}

void FinderWindow::populateMenu(QMenu *menu, const QStringList &paths)
{
    const bool folderView = tab().loc.kind == Location::Folder;
    if (!paths.isEmpty()) {
        const QString first = paths.first();
        const QFileInfo fi(first);
        const QString name = FileUtil::displayName(fi);
        const bool one = paths.size() == 1;
        const bool dir = one && fi.isDir();
        const bool inTrash = FileUtil::isInTrash(first);
        auto named = [&](const QString &single, const QString &many) {
            return one ? single.arg(name) : many.arg(paths.size());
        };

        if (dir) {
            menu->addAction(tr("Open in New Tab"), this, [this, first] { addTab(first); });
        } else {
            menu->addAction(tr("Open"), this, [this, paths] { openPaths(paths, false); });
            if (one) {
                populateOpenWith(menu->addMenu(tr("Open With")), first);
                if (FileUtil::isProgram(fi)) {
                    menu->addAction(tr("Run"), this, [first] { FileUtil::runProgram(first, false); });
                    menu->addAction(tr("Run in Terminal"), this, [first] { FileUtil::runProgram(first, true); });
                }
            }
            bool archives = true;
            for (const QString &p : paths)
                archives = archives && FileOps::isArchive(p);
            if (archives) {
                menu->addAction(tr("Extract Here"), this, [this, paths] { FileOps::extract(this, paths); });
                menu->addAction(tr("Extract To…"), this, [this, paths] { extractTo(paths); });
            }
        }
        menu->addSeparator();
        if (inTrash) {
            menu->addAction(tr("Put Back"), this, [this, paths] { FileOps::putBack(this, paths); });
            menu->addAction(tr("Delete Immediately…"), this, [this] { deleteSelection(); });
            menu->addAction(tr("Empty Trash"), this, [this] { FileOps::emptyTrash(this); });
        } else {
            menu->addAction(tr("Move to Trash"), this, [this, paths] { FileOps::trash(this, paths); });
        }
        menu->addSeparator();
        menu->addAction(tr("Get Info"), this, [this] { showInfo(); });
        if (one && folderView)
            menu->addAction(tr("Rename"), this, [this] { startRename(); });
        menu->addAction(named(tr("Compress “%1”"), tr("Compress %1 Items")), this, [this, paths] { FileOps::compress(this, paths); });
        if (!inTrash && !Convert::targetsFor(paths).isEmpty())
            Convert::populate(menu->addMenu(named(tr("Convert “%1” To"), tr("Convert %1 Items To"))), this, paths);
        menu->addAction(tr("Duplicate"), this, [this, paths] { FileOps::duplicate(this, paths); });
        menu->addAction(tr("Make Alias"), this, [this, paths] { FileOps::makeAlias(this, paths); });
        const bool listed = FileUtil::isListedHidden(paths.first());
        menu->addAction(listed ? named(tr("Unhide “%1”"), tr("Unhide %1 Items")) : named(tr("Hide “%1”"), tr("Hide %1 Items")), this,
                        [this, paths, listed] { hidePaths(paths, !listed); });
        if (one && fi.isSymLink())
            menu->addAction(tr("Show Original"), this, [this] { showOriginal(); });
        menu->addAction(named(tr("Quick Look “%1”"), tr("Quick Look %1 Items")), this, [this] { toggleQuickLook(); });
        populateShare(menu->addMenu(tr("Share")), paths);
        menu->addSeparator();
        menu->addAction(tr("Cut"), this, [paths] { FileOps::copyToClipboard(paths, true); });
        menu->addAction(named(tr("Copy “%1”"), tr("Copy %1 Items")), this, [paths] { FileOps::copyToClipboard(paths, false); });
        if (dir)
            menu->addAction(tr("Paste Into Folder"), this, [this, first] { FileOps::paste(this, first); })
                ->setEnabled(FileOps::clipboardHasFiles() && fi.isWritable());
        if (!one && folderView)
            menu->addAction(tr("New Folder with Selection (%1 Items)").arg(paths.size()), this, [this, paths] {
                const QString f = FileOps::newFolderWithSelection(this, paths);
                if (!f.isEmpty())
                    selectPathsSoon({f}, true);
            });
        menu->addSeparator();
        if (m_mode == Icons)
            menu->addAction(tr("Clean Up Selection"), this, [this] { m_icons->doItemsLayout(); });
        menu->addAction(tr("Show View Options"), this, [this] { showViewOptions(); });
        menu->addSeparator();
        menu->addAction(tr("Tags…"), this, [this, paths] {
            if (Panels::editTags(this, paths)) {
                m_model->refreshTags();
                activeView()->viewport()->update();
            }
        });
        addTagRow(menu, paths);
        menu->addSeparator();
        if (paths.size() == 1 && QFileInfo(paths.first()).isDir()) {
            const QString d = paths.first();
            menu->addAction(tr("New Terminal at Folder"), this, [this, d] { openTerminal(d); });
        }
        populateServices(menu->addMenu(tr("Services")), paths);
        return;
    }

    const QString dir = currentDir();
    const bool writable = !dir.isEmpty() && QFileInfo(dir).isWritable();
    menu->addAction(tr("New Folder"), this, [this] { newFolder(); })->setEnabled(writable);
    populateNewDocument(menu->addMenu(tr("New Document")), dir);
    menu->addAction(tr("Get Info"), this, [this] { showInfo(); })->setEnabled(!dir.isEmpty());
    menu->addSeparator();
    menu->addAction(tr("Paste Item"), this, [this, dir] { FileOps::paste(this, dir); })
        ->setEnabled(writable && FileOps::clipboardHasFiles());
    menu->addSeparator();
    populateViewMenu(menu);
    QAction *hidden = menu->addAction(tr("Show Hidden Files"), this, [] {
        QSettings().setValue(QStringLiteral("View/ShowHidden"), !QSettings().value(QStringLiteral("View/ShowHidden")).toBool());
        PrefsNotifier::instance().notify();
    });
    hidden->setCheckable(true);
    hidden->setChecked(m_model->showHidden());
    if (folderView && dir == FileUtil::trashFilesPath()) {
        menu->addSeparator();
        menu->addAction(tr("Empty Trash"), this, [this] { FileOps::emptyTrash(this); });
    }
    menu->addSeparator();
    if (!currentDir().isEmpty()) {
        const QString d = currentDir();
        menu->addAction(tr("New Terminal at Folder"), this, [this, d] { openTerminal(d); });
    }
    populateServices(menu->addMenu(tr("Services")), {});
}

void FinderWindow::openFile(const QString &path)
{
    const QFileInfo fi(path);
    if (Volumes::isDiskImage(path)) {
        setCursor(Qt::BusyCursor);
        QPointer<FinderWindow> self(this);
        Volumes::instance().openImage(path, this, [self](const QString &where) {
            if (!self)
                return;
            self->unsetCursor();
            if (!where.isEmpty())
                self->openFolder(where);
        });
        return;
    }
    if (!FileUtil::isProgram(fi) || path.endsWith(QLatin1String(".AppImage"), Qt::CaseInsensitive)) {
        if (FileUtil::isProgram(fi))
            FileUtil::runProgram(path, false);
        else
            FileUtil::open(path);
        return;
    }
    const bool script = FileUtil::isScript(fi);
    const QString policy = QSettings().value(QStringLiteral("Advanced/ExecutableText"), QStringLiteral("ask")).toString();
    if (script && policy == QLatin1String("run"))
        return void(FileUtil::runProgram(path, false));
    if (script && policy == QLatin1String("display"))
        return void(QDesktopServices::openUrl(QUrl::fromLocalFile(path)));

    FinderAlert box(this);
    box.setStandard(true);
    box.setIcon(FileUtil::icon(fi));
    box.setMessage(script ? tr("Do you want to run “%1”, or display its contents?").arg(fi.fileName())
                          : tr("Do you want to run “%1”?").arg(fi.fileName()));
    box.setInformativeText(script ? tr("“%1” is an executable text file.").arg(fi.fileName())
                                  : tr("“%1” is a program.").arg(fi.fileName()));
    const int run = box.addButton(tr("Run"));
    const int cancel = box.addButton(tr("Cancel"));
    const int show = script ? box.addButton(tr("Display")) : -1;
    const int term = box.addButton(tr("Run in Terminal"), FinderAlert::Left);
    box.setCancelButton(cancel);
    const int chosen = box.run();
    if (chosen == run)
        FileUtil::runProgram(path, false);
    else if (chosen == term)
        FileUtil::runProgram(path, true);
    else if (show >= 0 && chosen == show)
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void FinderWindow::showViewOptions()
{
    if (m_viewOptions) {
        m_viewOptions->close();
        return;
    }
    m_viewOptions = new ViewOptions(ViewOptions::Mode(m_mode), locationTitle(tab().loc), m_sortColumn, m_iconSize, this);
    connect(m_viewOptions, &ViewOptions::sortChanged, this, [this](int col, Qt::SortOrder order) {
        applySort(col, order, true);
    });
    connect(m_viewOptions, &ViewOptions::iconSizeChanged, this, [this](int px) {
        m_iconSize = qBound(16, px, 256);
        m_icons->setIconPixels(m_iconSize);
        m_status->setSliderValue(m_iconSize);
        if (!m_tabs.isEmpty())
            QSettings().setValue(locationViewKey(tab().loc) + QStringLiteral("/IconSize"), m_iconSize);
    });
    connect(m_viewOptions, &ViewOptions::useAsDefaultsRequested, this, [this] {
        QSettings s;
        s.setValue(QStringLiteral("View/Mode"), int(m_mode));
        s.setValue(QStringLiteral("View/SortColumn"), m_sortColumn);
        s.setValue(QStringLiteral("View/SortOrder"), int(m_sortOrder));
        s.setValue(QStringLiteral("View/IconSize"), m_iconSize);
    });
    m_viewOptions->move(mapToGlobal(QPoint(width() - 280, 90)));
    m_viewOptions->show();
}

void FinderWindow::connectToServer()
{
    auto *dlg = new ConnectDialog(this);
    connect(dlg, &ConnectDialog::connected, this, [this](const QString &mount) { openFolder(mount); });
    dlg->show();
}

void FinderWindow::moveTabToNewWindow()
{
    if (m_tabs.size() < 2)
        return;
    const Location loc = tab().loc;
    auto *w = new FinderWindow(loc.kind == Location::Folder ? loc.path : QDir::homePath(), m_opts);
    w->move(pos() + QPoint(30, 30));
    w->show();
    closeTab(m_tab);
}

void FinderWindow::mergeAllWindows()
{
    for (FinderWindow *w : windows()) {
        if (w == this)
            continue;
        for (const TabState &t : w->m_tabs)
            m_tabs.append(t);
        w->close();
    }
    refreshTabBar();
}

void FinderWindow::extractTo(const QStringList &archives)
{
    if (archives.isEmpty())
        return;
    const QString dest = FilePanel::getExistingDirectory(this, tr("Extract To"), QFileInfo(archives.first()).absolutePath());
    if (!dest.isEmpty())
        FileOps::extract(this, archives, dest);
}

void FinderWindow::showOriginal()
{
    const QStringList sel = selectedPaths();
    if (sel.size() != 1 || !QFileInfo(sel.first()).isSymLink())
        return;
    const QFileInfo target(QFileInfo(sel.first()).symLinkTarget());
    if (!target.exists()) {
        Alerts::warning(this, tr("The alias “%1” can’t be opened because the original item can’t be found.")
                                                    .arg(QFileInfo(sel.first()).fileName()));
        return;
    }
    reveal({target.absoluteFilePath()});
}

void FinderWindow::hidePaths(const QStringList &paths, bool hide)
{
    FileUtil::setListedHidden(paths, hide);
    if (hide && m_model->showHidden()) {
        QSettings().setValue(QStringLiteral("View/ShowHidden"), false);
        PrefsNotifier::instance().notify();
    }
    m_model->refilter();
}

void FinderWindow::showContextMenu(QAbstractItemView *view, const QPoint &pos)
{
    const QModelIndex idx = view->indexAt(pos);
    if (idx.isValid() && !view->selectionModel()->isSelected(idx)) {
        view->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        view->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
    } else if (!idx.isValid()) {
        view->clearSelection();
    }
    view->setFocus();
    QMenu menu(this);
    populateMenu(&menu, idx.isValid() ? selectedPaths() : QStringList());
    menu.exec(view->viewport()->mapToGlobal(pos));
}

void FinderWindow::sendFullscreenTitlebarHover(bool hovered)
{
#ifdef HAVE_DBUS
    if (m_fsHoverSent == hovered)
        return;
    m_fsHoverSent = hovered;
    const QString output = (windowHandle() && windowHandle()->screen())
        ? windowHandle()->screen()->name()
        : QString();
    QDBusMessage sig = QDBusMessage::createSignal(
        QStringLiteral("/org/mavernix/Shell/FullscreenBar"),
        QStringLiteral("org.mavernix.Shell.FullscreenBar"),
        QStringLiteral("TitlebarHover"));
    sig << output << hovered;
    QDBusConnection::sessionBus().send(sig);
#else
    Q_UNUSED(hovered);
#endif
}

void FinderWindow::setFullscreenTitleShown(bool shown, int panelHeight, int durationMs, const QString &curve)
{
    if (!isFullScreen() || !m_fsTitleHidden || m_toolbar->parent() != m_frame)
        return;
    m_fsPanelHeight = qMax(0, panelHeight);
    m_fsDurationMs = qMax(0, durationMs);
    m_fsCurve = curve;
    const int barH = qMax(22, m_toolbar->height());
    const int startY = m_toolbar->isVisible() ? m_toolbar->y() : -barH;
    const int endY = shown ? m_fsPanelHeight : -barH;
    m_fsBarShown = shown;
    if (shown) {
        m_fsPendingHide = false;
        if (!m_toolbar->isVisible()) {
            m_toolbar->setGeometry(0, startY, m_frame->width(), barH);
            m_toolbar->raise();
            m_toolbar->show();
        } else {
            m_toolbar->raise();
        }
    } else {
        sendFullscreenTitlebarHover(false);
    }
    if (m_fsDurationMs <= 0 || startY == endY) {
        m_fsAnim->stop();
        m_toolbar->setGeometry(0, endY, m_frame->width(), barH);
        if (!shown)
            m_toolbar->hide();
        return;
    }
    QEasingCurve::Type ec = QEasingCurve::InOutQuad;
    if (curve.contains(QLatin1String("out-cubic"), Qt::CaseInsensitive))
        ec = QEasingCurve::OutCubic;
    else if (curve.contains(QLatin1String("out"), Qt::CaseInsensitive) && !curve.contains(QLatin1String("in-out"), Qt::CaseInsensitive))
        ec = QEasingCurve::OutQuad;
    else if (curve.contains(QLatin1String("linear"), Qt::CaseInsensitive))
        ec = QEasingCurve::Linear;
    m_fsAnim->stop();
    m_fsAnim->setDuration(m_fsDurationMs);
    m_fsAnim->setEasingCurve(ec);
    m_fsAnim->setStartValue(startY);
    m_fsAnim->setEndValue(endY);
    m_fsAnim->start();
}

#ifdef HAVE_DBUS
void FinderWindow::onFullscreenBarChanged(const QString &output, bool shown, int panelHeight, int durationMs, const QString &curve)
{
    if (!isFullScreen() || !m_fsTitleHidden)
        return;
    if (!output.isEmpty() && windowHandle() && windowHandle()->screen()
        && windowHandle()->screen()->name() != output)
        return;
    if (shown && !isActiveWindow())
        return;
    if (!shown && (m_toolbar->underMouse() || QApplication::activePopupWidget())) {
        m_fsPendingHide = true;
        sendFullscreenTitlebarHover(true);
        return;
    }
    setFullscreenTitleShown(shown, panelHeight, durationMs, curve);
}
#endif

bool FinderWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == windowHandle() && (e->type() == QEvent::PlatformSurface || e->type() == QEvent::Expose))
        QTimer::singleShot(0, this, &FinderWindow::registerMenusWithShell);
    if (isFullScreen() && m_fsTitleHidden && (e->type() == QEvent::MouseMove || e->type() == QEvent::HoverMove)) {
        if (auto *w = qobject_cast<QWidget *>(o); w && w->window() == this) {
            const QPoint local = (e->type() == QEvent::MouseMove)
                ? static_cast<QMouseEvent *>(e)->pos()
                : static_cast<QHoverEvent *>(e)->position().toPoint();
            const int y = w->mapTo(this, local).y();
            const int barH = qMax(22, m_toolbar->height());
            const bool overTitle = m_fsBarShown && y >= 0 && y <= m_fsPanelHeight + barH + 2;
            const bool keepOpen = overTitle || (m_fsBarShown && QApplication::activePopupWidget());
            sendFullscreenTitlebarHover(keepOpen);
            if (m_fsPendingHide && !keepOpen && y > m_fsPanelHeight + barH + 8) {
                m_fsPendingHide = false;
                setFullscreenTitleShown(false, m_fsPanelHeight, m_fsDurationMs, m_fsCurve);
            } else if (!m_fsBarShown && y <= 4) {
                setFullscreenTitleShown(true, m_fsPanelHeight, m_fsDurationMs, m_fsCurve);
            }
        }
    }
    if (o == m_frame) {
        if (e->type() == QEvent::Enter)
            unsetCursor();
        return false;
    }
    if (o == m_sidebar->viewport()) {
        bool &dragging = m_sidebarDrag;
        if (e->type() == QEvent::Leave && !dragging) {
            m_sidebar->viewport()->unsetCursor();
            return false;
        }
        auto *me = static_cast<QMouseEvent *>(e);
        const int edge = m_sidebar->viewport()->width() - 4;
        if (e->type() == QEvent::MouseMove) {
            if (dragging) {
                const int w = qBound(120, m_split->mapFromGlobal(me->globalPos()).x(), m_split->width() / 2);
                m_split->setSizes({w, m_split->width() - w - 1});
                return true;
            }
            if (me->pos().x() >= edge)
                m_sidebar->viewport()->setCursor(Qt::SplitHCursor);
            else
                m_sidebar->viewport()->unsetCursor();
        } else if (e->type() == QEvent::MouseButtonPress && me->button() == Qt::LeftButton && me->pos().x() >= edge) {
            dragging = true;
            return true;
        } else if (e->type() == QEvent::MouseButtonRelease && dragging) {
            dragging = false;
            if (!m_sidebar->viewport()->rect().contains(me->pos()) || me->pos().x() < edge)
                m_sidebar->viewport()->unsetCursor();
            QSettings().setValue(QStringLiteral("View/SidebarWidth"), m_split->sizes().value(0));
            return true;
        }
        return false;
    }

    if (e->type() != QEvent::KeyPress)
        return QWidget::eventFilter(o, e);
    auto *view = qobject_cast<QAbstractItemView *>(o);
    if (!view && o != m_cover)
        return false;
    if (view && QApplication::focusWidget() != view && view->isAncestorOf(QApplication::focusWidget()))
        return false;
    auto *k = static_cast<QKeyEvent *>(e);
    const Qt::KeyboardModifiers mods = k->modifiers() & ~Qt::KeypadModifier;
    const int key = k->key();
    if ((key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_F2) && mods == Qt::NoModifier) {
        startRename();
        return true;
    }
    if (key == Qt::Key_Space && mods == Qt::NoModifier) {
        toggleQuickLook();
        return true;
    }
    if (key == Qt::Key_Escape && m_quickLook && m_quickLook->isOpen()) {
        m_quickLook->closeAnimated(selectedIconRectInWindow());
        return true;
    }
    if (mods == Qt::ControlModifier && (key == Qt::Key_Down || key == Qt::Key_O)) {
        openSelection();
        return true;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_Up) {
        goUp();
        return true;
    }
    if ((key == Qt::Key_Backspace && mods == Qt::ControlModifier) || (key == Qt::Key_Delete && mods == Qt::NoModifier)) {
        trashSelection();
        return true;
    }
    if (key == Qt::Key_Delete && mods == Qt::ShiftModifier) {
        deleteSelection();
        return true;
    }
    return false;
}

static bool setSurfaceMargins(QWidget *w, const QMargins &m)
{
#ifdef HAVE_WAYLAND_APPMENU
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return false;
    QWindow *win = w->windowHandle();
    QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
    if (!win || !win->handle() || !native)
        return false;
    using SetMargins = void (*)(QWindow *, const QMargins &);
    auto set = reinterpret_cast<SetMargins>(reinterpret_cast<void (*)()>(native->nativeResourceFunctionForWindow("setmargins")));
    if (!set)
        return false;
    set(win, m);
    return true;
#else
    Q_UNUSED(w);
    Q_UNUSED(m);
    return false;
#endif
}

void FinderWindow::applySurfaceMargins(bool keepSize)
{
    const QMargins m = layout()->contentsMargins();
    if (m_surfaceSet && m == m_surfaceMargins)
        return;
    const QSize before = size();
    if (!setSurfaceMargins(this, m))
        return;
    const QMargins was = m_surfaceSet ? m_surfaceMargins : QMargins();
    m_surfaceMargins = m;
    m_surfaceSet = true;
    if (keepSize && was != m)
        resize(before);
}

void FinderWindow::updateMargins()
{
    const bool fs = isFullScreen();
    auto *frameLay = qobject_cast<QVBoxLayout *>(m_frame->layout());
    if (!fs) {
        sendFullscreenTitlebarHover(false);
        m_fsBarShown = false;
        m_fsPendingHide = false;
        if (m_fsAnim)
            m_fsAnim->stop();
        if (m_fsFilterInstalled && qApp) {
            qApp->removeEventFilter(this);
            m_fsFilterInstalled = false;
        }
        if (m_fsTitleHidden) {
            m_fsTitleHidden = false;
            if (frameLay && m_toolbar->parent() == m_frame) {
                frameLay->insertWidget(0, m_toolbar);
                m_toolbar->show();
            }
        }
    } else {
        if (!m_fsFilterInstalled && qApp) {
            qApp->installEventFilter(this);
            m_fsFilterInstalled = true;
        }
        if (!m_fsTitleHidden && m_toolbar->parent() == m_frame && frameLay) {
            m_fsTitleHidden = true;
            m_fsBarShown = false;
            m_fsPendingHide = false;
            frameLay->removeWidget(m_toolbar);
            m_toolbar->hide();
        }
    }
    const bool full = isMaximized() || fs;
    QMargins m;
    if (!m_opts.systemTitleBar && !full)
        m = m_opts.shadow ? shadowMargins() : QMargins(1, 1, 1, 1);
    layout()->setContentsMargins(m);
    const bool square = full || m_opts.systemTitleBar || !m_opts.shadow;
    const bool inWindowBar = m_menuBar && !m_menuBar->isNativeMenuBar() && !m_menuOnShell;
    if (inWindowBar)
        m_menuBar->setStyleSheet(Theme::menuBarStyleSheet(!square));
    m_toolbar->setSystemTitleBar(m_opts.systemTitleBar);
    m_toolbar->setSquareCorners(square || inWindowBar);
    m_status->setSquareCorners(square);
    if (m_surfaceSet)
        applySurfaceMargins(false);
    if (auto *w = m_frame->findChild<QWidget *>(QStringLiteral("mavernixInnerRim"), Qt::FindDirectChildrenOnly))
        static_cast<InnerRimOverlay *>(w)->setEnabledForFrame(!m_opts.systemTitleBar && m_opts.shadow && !full);
    update();
}

void FinderWindow::paintEvent(QPaintEvent *)
{
    const QMargins m = layout()->contentsMargins();
    if (m.isNull())
        return;
    QPainter p(this);
    const FinderColors &c = Theme::c();
    const QRect f = m_frame->geometry();
    if (!m_opts.shadow) {
        p.fillRect(rect(), c.dark ? QColor(10, 10, 10) : QColor(120, 120, 120));
        return;
    }
    const bool active = isActiveWindow();
    if (m_shadow.isNull() || m_shadowActive != active) {
        m_shadowActive = active;
        m_shadow = makeShadow(active ? (c.dark ? 200 : 150) : (c.dark ? 150 : 90));
    }
    const QMargins sm = shadowMargins();
    const QMargins slices(sm.left() + 12, sm.top() + 12, sm.right() + 12, sm.bottom() + 12);
    drawNinePatch(p, f.marginsAdded(sm), m_shadow, slices);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(c.windowHairline, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(f).adjusted(-0.5, -0.5, 0.5, 0.5), 5, 5);
}

void FinderWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (isFullScreen() && m_fsTitleHidden && m_toolbar->parent() == m_frame && m_toolbar->isVisible())
        m_toolbar->setGeometry(0, m_toolbar->y(), m_frame->width(), qMax(22, m_toolbar->height()));
    if (m_quickLook)
        m_quickLook->syncToParent();
}

void FinderWindow::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::ActivationChange) {
        if (isActiveWindow()) {
            if (windowHandle())
                windowHandle()->setProperty("_mavernix_moving", false);
            registerMenusWithShell();
        } else {
            sendFullscreenTitlebarHover(false);
        }
        update();
        for (QWidget *w : findChildren<QWidget *>())
            w->update();
    } else if (e->type() == QEvent::WindowStateChange) {
        updateMargins();
    }
}

void FinderWindow::saveSettings()
{
    QSettings s;
    if (!isMaximized() && !isFullScreen())
        s.setValue(QStringLiteral("Window/FrameGeometry"), QRect(m_frame->mapToGlobal(QPoint(0, 0)), m_frame->size()));
    s.setValue(QStringLiteral("View/SidebarWidth"), m_split->sizes().value(0));
}

void FinderWindow::showEvent(QShowEvent *e)
{
    if (!m_surfaceSet)
        applySurfaceMargins(!isMaximized() && !isFullScreen());
    QWidget::showEvent(e);
    if (QWindow *w = windowHandle())
        w->installEventFilter(this);
    registerMenusWithShell();
    QTimer::singleShot(0, this, &FinderWindow::registerMenusWithShell);
    QTimer::singleShot(250, this, &FinderWindow::registerMenusWithShell);
    QTimer::singleShot(1000, this, &FinderWindow::registerMenusWithShell);
}

void FinderWindow::closeEvent(QCloseEvent *e)
{
    sendFullscreenTitlebarHover(false);
#ifdef HAVE_DBUS
    if (m_menuOnShell && testAttribute(Qt::WA_WState_Created)) {
        QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(kRegistrar),
                                                           QStringLiteral("/com/canonical/AppMenu/Registrar"),
                                                           QString::fromLatin1(kRegistrar), QStringLiteral("UnregisterWindow"));
        call << uint(winId());
        QDBusConnection::sessionBus().asyncCall(call);
    }
#endif
    saveSettings();
    refreshAllWindowMenus();
    if (m_quickLook)
        m_quickLook->close();
    for (SearchJob *job : findChildren<SearchJob *>())
        job->cancel();
    e->accept();
}

Qt::Edges FinderWindow::edgesAt(const QPoint &p) const
{
    const QMargins m = layout()->contentsMargins();
    if (m.isNull())
        return {};
    const QRect f = m_frame->geometry();
    const int reach = 10, corner = 16;
    if (!f.adjusted(-reach, -reach, reach, reach).contains(p) || f.contains(p))
        return {};
    const bool l = p.x() < f.left(), r = p.x() > f.right(), t = p.y() < f.top(), b = p.y() > f.bottom();
    Qt::Edges e;
    if (l || ((t || b) && p.x() < f.left() + corner))
        e |= Qt::LeftEdge;
    if (r || ((t || b) && p.x() > f.right() - corner))
        e |= Qt::RightEdge;
    if (t || ((l || r) && p.y() < f.top() + corner))
        e |= Qt::TopEdge;
    if (b || ((l || r) && p.y() > f.bottom() - corner))
        e |= Qt::BottomEdge;
    return e;
}

void FinderWindow::mousePressEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->pos());
    if (e->button() == Qt::LeftButton && edges && windowHandle())
        windowHandle()->startSystemResize(edges);
}

void FinderWindow::mouseMoveEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->pos());
    if (!edges)
        unsetCursor();
    else if (edges == Qt::LeftEdge || edges == Qt::RightEdge)
        setCursor(Qt::SizeHorCursor);
    else if (edges == Qt::TopEdge || edges == Qt::BottomEdge)
        setCursor(Qt::SizeVerCursor);
    else if (edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge))
        setCursor(Qt::SizeFDiagCursor);
    else
        setCursor(Qt::SizeBDiagCursor);
}

void FinderWindow::leaveEvent(QEvent *)
{
    unsetCursor();
}
