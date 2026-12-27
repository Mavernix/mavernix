#pragma once

#include "AquaWindow.h"

#include <QHash>
#include <QPointer>
#include <QVector>

class QAction;
class QLineEdit;
class QSplitter;
class QStackedWidget;
class CoverFlow;
class AlbumPanel;
class NavBar;
class GridView;
class LyricsView;
class Lcd;
class TrackModel;
class TrackView;
class Transport;
class VolumeSlider;
namespace Aqua {
class GradientButton;
class SearchField;
class Segmented;
class SourceList;
}

class ArtworkPane : public QWidget {
    Q_OBJECT
public:
    explicit ArtworkPane(QWidget *parent = nullptr);
    void setSelected(int id);
    void setPlaying(int id);
    QSize sizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return w + 20; }

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    int m_selected = 0, m_playing = 0;
    bool m_showPlaying = false;
};

class ITunesWindow : public Aqua::Window {
    Q_OBJECT
public:
    enum ViewMode { List, AlbumList, Grid, Flow };
    static ITunesWindow *instance();
    void addFiles(const QStringList &paths, bool playFirst);
    Q_INVOKABLE void devShow(const QString &what);

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    ITunesWindow();
    void buildToolbar();
    void buildBottomBar();
    void buildMenus();
    void fillSources();
    void showSource();
    void setViewMode(ViewMode m);
    void updateStatus();
    void updateModes();
    QVector<int> selectedIds() const;
    void playId(int id);
    void playPause();
    void deleteSelected();
    void newPlaylist(const QVector<int> &tracks);
    void renamePlaylist(const QString &id);
    void getInfo();
    void showInFolder();
    void showPrefs();
    void goToCurrent();

    Aqua::SourceList *m_sources;
    bool m_mav = false;
    int m_tab = 0;
    QWidget *m_side = nullptr;
    NavBar *m_nav = nullptr;
    AlbumPanel *m_album = nullptr;
    void setTab(int tab);
    void chooseSource(const QString &id);
    Aqua::SourceList *m_browse = nullptr;
    QString m_browseValue;
    bool m_fillingBrowse = false;
    void fillBrowse();
    QVector<int> baseIds() const;
    bool m_moj = false;
    int m_page = 0;
    bool m_catalog = false;
    void showCatalogSearch();
    void showLibrarySearch();
    void leaveCatalog();
    QAction *m_searchAll = nullptr;
    QWidget *m_matchPage = nullptr;
    class StorePage *m_storePage = nullptr;
    class DevicePage *m_devicePage = nullptr;
    void setPage(int page);
    QVector<int> m_history;
    int m_histPos = -1;
    bool m_walking = false;
    bool m_rebuilding = false;
    ArtworkPane *m_art;
    QSplitter *m_split, *m_flowSplit;
    QStackedWidget *m_stack;
    TrackModel *m_model;
    TrackView *m_view;
    GridView *m_grid;
    CoverFlow *m_flow;
    LyricsView *m_lyrics;
    Aqua::Segmented *m_lyricsButton;
    void setLyricsVisible(bool on);
    Transport *m_transport;
    VolumeSlider *m_volume;
    Lcd *m_lcd;
    Aqua::Segmented *m_modes;
    Aqua::SearchField *m_search;
    Aqua::GradientButton *m_shuffle, *m_repeat, *m_artButton;
    QHash<QString, QAction *> m_act;
    QString m_source = QStringLiteral("music");
    ViewMode m_mode = List;
    bool m_filling = false;
    int m_playingFrom = 0;
    QString m_playingSource;
};

class InfoPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static void open(const QVector<int> &ids, const QVector<int> &list, QWidget *parent);

private:
    InfoPanel(const QVector<int> &ids, const QVector<int> &list);
    void load();
    void apply();
    QVector<int> m_ids, m_list;
    QHash<QString, QLineEdit *> m_fields;
    QHash<QString, QString> m_original;
    QWidget *m_summary;
};
