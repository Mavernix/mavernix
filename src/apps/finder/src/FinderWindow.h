#pragma once

#include <QHash>
#include <QImage>
#include <functional>
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QWidget>

class CoverFlow;
class QAction;
class QMenuBar;
class QVariantAnimation;
class ViewOptions;
class FinderColumnView;
class FinderIconView;
class FinderListView;
class FinderModel;
class PathBar;
class QAbstractItemModel;
class QAbstractItemView;
class QMenu;
class QSplitter;
class QStackedWidget;
class QuickLook;
class ResultsModel;
class ScopeBar;
class SearchJob;
class Sidebar;
class StatusBar;
class TabBar;
class TitleToolbar;

struct WindowOptions {
    bool shadow = true;
    bool systemTitleBar = false;
};

class FinderWindow : public QWidget {
    Q_OBJECT
public:
    enum ViewMode { Icons, List, Columns, CoverFlowMode };
    struct Location {
        enum Kind { Folder, Recents, Search, Tag, Smart } kind = Folder;
        QString path;
        QString query;
        int scope = 1;
        bool operator==(const Location &o) const
        {
            return kind == o.kind && path == o.path && query == o.query && scope == o.scope;
        }
        bool operator!=(const Location &o) const { return !(*this == o); }
    };

    explicit FinderWindow(const QString &path, const WindowOptions &opts = WindowOptions(), QWidget *parent = nullptr);
    ~FinderWindow() override;

    void navigate(const Location &loc, bool record = true);
    void openFolder(const QString &path) { navigate({Location::Folder, path, QString(), 1}); }
    void addTab(const QString &path);
    void focusSearch();
    static QList<FinderWindow *> windows();
    void reveal(const QStringList &paths);
    void setViewMode(ViewMode mode);
    void newSmartFolder(bool fromSearch = false);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void changeEvent(QEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct TabState {
        Location loc;
        QVector<Location> back, fwd;
        ViewMode mode = List;
    };

    void buildUi();
    void buildActions();
    void buildMenuBar();
    void updateMenus();
    void refreshDynamicMenus();
    static void refreshAllWindowMenus();
    void reloadPrefs();
    void applyChromeVisibility();
    QAction *act(const QString &id, const QString &text, const QKeySequence &key, std::function<void()> fn);
    void populateNewDocument(QMenu *menu, const QString &dir);
    void populateShare(QMenu *menu, const QStringList &paths);
    void populateServices(QMenu *menu, const QStringList &paths);
    void populateOpenWith(QMenu *menu, const QString &path);
    void addTagRow(QMenu *menu, const QStringList &paths);
    void openFile(const QString &path);
    void showViewOptions();
    void connectToServer();
    void moveTabToNewWindow();
    void mergeAllWindows();
    void showOriginal();
    void extractTo(const QStringList &archives);
    void applyTheme();
    void applyLocation();
    void syncFolderRoot();
    void attachModel(QAbstractItemModel *m);
    void watchView(QAbstractItemView *v);
    void updateChrome();
    void updateStatus();
    void scheduleStatus();
    void updateMargins();
    void applySurfaceMargins(bool keepSize);
    void saveSettings();
    void applySort(int column, Qt::SortOrder order, bool persist = true);
    void applyFolderViewSettings(const Location &loc);
    static QString locationViewKey(const Location &loc);

    TabState &tab() { return m_tabs[m_tab]; }
    const TabState &tab() const { return m_tabs[m_tab]; }
    void switchTab(int index);
    void closeTab(int index);
    void refreshTabBar();

    QAbstractItemView *activeView() const;
    QStringList selectedPaths() const;
    QString currentDir() const;
    QString locationTitle(const Location &loc) const;
    QIcon locationIcon(const Location &loc) const;

    void goBack();
    void goForward();
    void goUp();
    void openPaths(const QStringList &paths, bool newTab);
    void openSelection(bool newTab = false);
    void startRename();
    void newFolder();
    void trashSelection();
    void deleteSelection();
    void toggleQuickLook();
    QRect itemIconRectInWindow(const QModelIndex &idx, QAbstractItemView *view, QPixmap *outIcon = nullptr) const;
    QRect selectedIconRectInWindow(QPixmap *outIcon = nullptr) const;
    void playIconLaunchEffect(const QModelIndex &idx, QAbstractItemView *view);
    void showInfo();
    void selectAll();
    void selectPathsSoon(const QStringList &paths, bool rename);
    void startSearch();
    void endSearch();
    void refreshSmartFolder();
    void goToFolderDialog();
    void openTerminal(const QString &dir);
    void toggleTag(const QString &tag);

    void populateMenu(QMenu *menu, const QStringList &paths);
    void populateViewMenu(QMenu *menu);
    void hidePaths(const QStringList &paths, bool hide);
    void showContextMenu(QAbstractItemView *view, const QPoint &pos);

    Qt::Edges edgesAt(const QPoint &p) const;

    WindowOptions m_opts;
    QWidget *m_frame = nullptr;
    TitleToolbar *m_toolbar = nullptr;
    TabBar *m_tabBar = nullptr;
    ScopeBar *m_scope = nullptr;
    QSplitter *m_split = nullptr;
    Sidebar *m_sidebar = nullptr;
    QStackedWidget *m_stack = nullptr;
    PathBar *m_pathBar = nullptr;
    StatusBar *m_status = nullptr;
    FinderListView *m_list = nullptr;
    FinderIconView *m_icons = nullptr;
    FinderColumnView *m_columns = nullptr;
    QSplitter *m_coverPage = nullptr;
    CoverFlow *m_cover = nullptr;
    FinderListView *m_coverList = nullptr;
    QPointer<QuickLook> m_quickLook;

    FinderModel *m_model = nullptr;
    ResultsModel *m_results = nullptr;
    QPointer<SearchJob> m_search;
    QPointer<SearchJob> m_smartRefresh;
    QStringList m_smartFound;
    QTimer m_smartTimer;

    QVector<TabState> m_tabs;
    int m_tab = 0;
    ViewMode m_mode = List;
    int m_sortColumn = 0;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    int m_iconSize = 64;
    QString m_busyText;

    QTimer m_searchDelay;
    QTimer m_statusDelay;
    QTimer m_selectRetry;
    QStringList m_pendingSelect;
    bool m_pendingRename = false;
    int m_selectTries = 0;

    QHash<QString, QAction *> m_act;
    QMenuBar *m_menuBar = nullptr;
    void registerMenusWithShell();
    void setMenusOnShell(bool on);
    QObject *m_menuExport = nullptr;
    QString m_menuPath;
    bool m_menuOnShell = false;
    QObject *m_registrarWatch = nullptr;
    QMenu *m_menuServices = nullptr;
    QMenu *m_menuNewDoc = nullptr;
    QMenu *m_menuOpenWith = nullptr;
    QMenu *m_menuConvert = nullptr;
    QMenu *m_menuRecent = nullptr;
    QMenu *m_menuWindow = nullptr;
    QList<QAction *> m_windowEntries;
    QHash<QString, QString> m_dynamicKeys;
    QVector<QPair<QAction *, std::function<bool()>>> m_menuChecks;
    QPointer<ViewOptions> m_viewOptions;
    bool m_forceTabBar = false;
    bool m_sidebarDrag = false;
    bool m_showPathBar = true;
    bool m_showStatusBar = true;
    bool m_showSidebar = true;
    bool m_showToolbar = true;

    QImage m_shadow;
    bool m_shadowActive = true;
#ifdef HAVE_DBUS
private slots:
    void onFullscreenBarChanged(const QString &output, bool shown, int panelHeight, int durationMs, const QString &curve);
#endif

private:
    void setFullscreenTitleShown(bool shown, int panelHeight, int durationMs, const QString &curve);
    void sendFullscreenTitlebarHover(bool hovered);
    QMargins m_surfaceMargins;
    bool m_surfaceSet = false;
    bool m_fsBarShown = false;
    bool m_fsPendingHide = false;
    bool m_fsFilterInstalled = false;
    bool m_fsTitleHidden = false;
    bool m_fsHoverSent = false;
    int m_fsPanelHeight = 24;
    int m_fsDurationMs = 220;
    QString m_fsCurve = QStringLiteral("ease-in-out");
    QVariantAnimation *m_fsAnim = nullptr;
};
