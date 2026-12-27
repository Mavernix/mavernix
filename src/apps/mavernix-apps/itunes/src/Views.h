#pragma once

#include <QAbstractTableModel>
#include <QListView>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <QElapsedTimer>
#include <QHash>
#include <QTimer>
#include <QVector>
#include <QWidget>

class QSlider;
class QStandardItemModel;
namespace Aqua {
class Segmented;
}

class TrackModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { Playing, Name, Time, Artist, Album, Genre, Rating, Plays, Year, TrackNo, Composer, Added, LastPlayed, Kind, BitRate, Size,
                  AlbumArt, ColumnCount };
    static constexpr int IdRole = Qt::UserRole + 1;

    explicit TrackModel(QObject *parent = nullptr);
    void setSource(const QVector<int> &ids, bool ordered);
    void setFilter(const QString &text);
    void setFilterField(int field) { m_field = field; rebuild(); }
    void setAlbumMode(bool on);
    bool albumMode() const { return m_albumMode; }
    QVector<int> ids() const { return m_rows; }
    int idAt(int row) const { return m_disp.value(row); }
    int rowOf(int id) const { return id ? int(m_disp.indexOf(id)) : -1; }
    void setMinAlbumRows(int n);
    int sortColumn() const { return m_sortColumn; }
    Qt::SortOrder sortOrder() const { return m_order; }
    QPair<int, int> albumSpan(int row) const;
    static QString columnName(int c);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &idx, int role) const override;
    bool setData(const QModelIndex &idx, const QVariant &value, int role) override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &idx) const override;
    void sort(int column, Qt::SortOrder order) override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction; }

private:
    void rebuild();
    QVector<int> m_source, m_rows, m_disp;
    int m_minRows = 8;
    QVector<QPair<int, int>> m_spans;
    bool m_ordered = false;
    bool m_albumMode = false;
    QString m_filter;
    int m_field = 0;
    int m_sortColumn = Artist;
    Qt::SortOrder m_order = Qt::AscendingOrder;
};

class TrackDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override;
    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override;
    bool editorEvent(QEvent *e, QAbstractItemModel *model, const QStyleOptionViewItem &opt, const QModelIndex &idx) override;
};

class TrackView : public QTreeView {
    Q_OBJECT
public:
    explicit TrackView(TrackModel *model, QWidget *parent = nullptr);
    QVector<int> selectedIds() const;
    void selectId(int id, bool scroll = true);
    void saveColumns(const QString &key) const;
    void restoreColumns(const QString &key);

signals:
    void activatedId(int id);

protected:
    void drawRow(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    TrackModel *m_model;
};

class GridView : public QWidget {
    Q_OBJECT
public:
    enum Group { Albums, Artists, Genres, Composers };
    explicit GridView(QWidget *parent = nullptr);
    void setTracks(const QVector<int> &ids);
    QVector<int> selectedIds() const;
    void setGroup(Group g);
    void setBarVisible(bool on);
    void setNewestFirst(bool on);

signals:
    void play(const QVector<int> &ids);
    void albumClicked(const QVector<int> &ids);

private:
    void rebuild();
    bool m_newest = false;
    QWidget *m_bar = nullptr;
    QVector<int> m_ids;
    Group m_group = Albums;
    QListView *m_view;
    QStandardItemModel *m_model;
    Aqua::Segmented *m_groups;
    QSlider *m_size;
};

class AlbumPanel : public QWidget {
    Q_OBJECT
public:
    explicit AlbumPanel(QWidget *parent = nullptr);
    void setAlbum(const QVector<int> &ids);
    const QVector<int> &ids() const { return m_ids; }

    void setLight(bool on) { m_light = on; update(); }

signals:
    void play(const QVector<int> &ids, int index);
    void closed();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    bool m_light = false;
    QVector<int> m_ids;
    QVector<QRectF> m_rows;
    QRectF m_close, m_play, m_shuffle;
    int m_selected = -1;
};

class CoverFlow : public QWidget {
    Q_OBJECT
public:
    explicit CoverFlow(QWidget *parent = nullptr);
    void setTracks(const QVector<int> &ids);
    void showTrack(int id);

signals:
    void albumClicked(int firstTrack);
    void albumActivated(int firstTrack);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    struct Cover {
        int first;
        QString key, album, artist;
    };
    struct Slot {
        int index;
        QPolygonF quad;
    };
    void stepTo(int index, bool notify = true);
    void glideTo(qreal target);
    void tick();
    QImage card(int index, int size);
    QRectF trackRect() const;
    QRectF knobRect() const;
    void dragKnob(qreal x);

    QList<Cover> m_covers;
    int m_current = 0;
    qreal m_pos = 0, m_target = 0, m_vel = 0;
    QTimer m_tick;
    QElapsedTimer m_clock;
    QHash<QString, QImage> m_cards;
    QPixmap m_bgCache;
    QVector<Slot> m_slots;
    int m_wheel = 0;
    bool m_dragging = false;
    qreal m_dragGrab = 0;
};
