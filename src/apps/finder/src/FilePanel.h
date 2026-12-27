#pragma once

#include <QAbstractButton>
#include <QDialog>
#include <QIcon>
#include <QImage>
#include <QPointer>
#include <QPushButton>
#include <QStringList>
#include <QTimer>
#include <QVariant>
#include <QVector>

class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QAbstractItemView;
class QModelIndex;
class QSplitter;
class QStackedWidget;
class FinderColumnView;
class FinderIconView;
class FinderListView;
class FinderModel;
class PanelProxy;
class ResultsModel;
class SearchField;
class SearchJob;
class SegButton;
class Sidebar;

struct PanelFilter {
    QString name;
    QStringList globs;
    QStringList mimes;
    bool matches(const QString &fileName) const;
    bool isAll() const;
};

struct PanelChoice {
    QString id, label;
    QList<QPair<QString, QString>> options;
    QString value;
};

class AquaButton : public QPushButton {
    Q_OBJECT
public:
    explicit AquaButton(const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *e) override;
};

class AquaPopup : public QAbstractButton {
    Q_OBJECT
public:
    struct Item {
        QIcon icon;
        QString text;
        QVariant data;
        bool separator = false;
    };
    explicit AquaPopup(QWidget *parent = nullptr);
    void setItems(const QVector<Item> &items, int current);
    int current() const { return m_current; }
    void setCurrent(int index);
    QVariant currentData() const { return m_items.value(m_current).data; }
    QSize sizeHint() const override;

signals:
    void activated(int index);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    void popup();
    QVector<Item> m_items;
    int m_current = -1;
};

class TagField : public QWidget {
    Q_OBJECT
public:
    explicit TagField(QWidget *parent = nullptr);
    QStringList tags() const;
    void setTags(const QStringList &tags);
    void applyTheme();
    QLineEdit *edit() const { return m_edit; }

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void addTag(const QString &tag);
    void layoutTokens();
    void showChoices();
    QLineEdit *m_edit;
    class QCompleter *m_completer;
    QStringList m_tags;
    QVector<QRect> m_rects;
    int m_selected = -1;
};

class FilePanel : public QDialog {
    Q_OBJECT
public:
    enum Mode { Open, Save };
    explicit FilePanel(Mode mode, QWidget *parent = nullptr);
    ~FilePanel() override;

    void setTitle(const QString &title);
    void setAcceptLabel(const QString &label);
    void setMultiple(bool on);
    void setDirectoryMode(bool on);
    void setFilters(const QVector<PanelFilter> &filters, int current = 0);
    void setChoices(const QVector<PanelChoice> &choices);
    void setFolder(const QString &dir);
    void setFileName(const QString &name);
    void selectFile(const QString &path);

    QStringList selectedPaths() const { return m_result; }
    QStringList tags() const;
    static void tagWhenSaved(const QString &path, const QStringList &tags, int forMs = 10 * 60 * 1000);
    int currentFilter() const;
    QVector<PanelChoice> choices() const;

    static QString getOpenFileName(QWidget *parent, const QString &title, const QString &dir,
                                   const QVector<PanelFilter> &filters = {});
    static QString getExistingDirectory(QWidget *parent, const QString &title, const QString &dir);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void changeEvent(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void done(int r) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    enum View { Icons, List, Columns };
    void build();
    void buildMenus();
    void publishMenus();
    void updateMenuChecks();
    void sortBy(int column, Qt::SortOrder order);
    void showViewMenu(QAbstractItemView *view, const QPoint &pos);
    void toggleHidden();
    void applyTheme();
    void go(const QString &dir, bool record = true);
    void followColumns(const QModelIndex &current);
    void setView(int view);
    void showResults(const QStringList &paths);
    void startSearch();
    void updatePlaces();
    void updateButtons();
    void activate(const QModelIndex &index);
    void choose();
    void newFolder();
    void goToFolder(const QString &start = QString());
    void setExpanded(bool on);
    void filterChanged();
    bool allowed(const QString &path, bool isDir) const;
    void watchSelection(QAbstractItemView *view);
    void fitColumns();
    QStringList selectedInView() const;
    QAbstractItemView *activeView() const;
    Qt::Edges edgesAt(const QPoint &p) const;

    Mode m_mode;
    bool m_shadowOn = true;
    bool m_multiple = false;
    bool m_directory = false;
    bool m_expanded = true;
    bool m_showingResults = false;
    int m_view = List;
    QString m_dir;
    QStringList m_back, m_fwd;
    QStringList m_result;
    QVector<PanelFilter> m_filters;
    QVector<PanelChoice> m_choices;
    QList<QWidget *> m_choiceWidgets;
    QSize m_expandedSize;
    QImage m_shadow;
    bool m_shadowActive = true;

    QWidget *m_frame = nullptr;
    class PanelHeader *m_header = nullptr;
    QWidget *m_saveRows = nullptr;
    QWidget *m_whereRow = nullptr;
    QWidget *m_toolRow = nullptr;
    QLineEdit *m_name = nullptr;
    TagField *m_tags = nullptr;
    QAbstractButton *m_disclose = nullptr;
    AquaPopup *m_where = nullptr;
    SegButton *m_nav = nullptr;
    SegButton *m_viewSeg = nullptr;
    AquaPopup *m_pathPopup = nullptr;
    SearchField *m_search = nullptr;
    QSplitter *m_split = nullptr;
    Sidebar *m_sidebar = nullptr;
    QStackedWidget *m_stack = nullptr;
    FinderIconView *m_icons = nullptr;
    FinderListView *m_list = nullptr;
    FinderColumnView *m_columns = nullptr;
    FinderModel *m_model = nullptr;
    ResultsModel *m_results = nullptr;
    PanelProxy *m_folderProxy = nullptr;
    PanelProxy *m_resultsProxy = nullptr;
    QWidget *m_accessory = nullptr;
    QHBoxLayout *m_accessoryLayout = nullptr;
    QLabel *m_filterLabel = nullptr;
    AquaPopup *m_filterPopup = nullptr;
    AquaButton *m_newFolder = nullptr;
    AquaButton *m_cancel = nullptr;
    AquaButton *m_accept = nullptr;
    QPointer<SearchJob> m_job;
    QTimer m_searchDelay;
    class QMenuBar *m_menuBar = nullptr;
    class QMenu *m_viewMenu = nullptr;
    QObject *m_menuExport = nullptr;
    QString m_menuPath;
    QAction *m_hiddenAction = nullptr;
    QList<QAction *> m_viewActions, m_sortActions;
};
