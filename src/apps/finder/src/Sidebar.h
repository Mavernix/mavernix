#pragma once

#include <QIcon>
#include <QListView>
#include <QTimer>

class QStandardItem;
class QStandardItemModel;

class Sidebar : public QListView {
    Q_OBJECT
public:
    enum Kind { Header, Place, Device, Tag };
    enum Role {
        KindRole = Qt::UserRole + 1,
        PathRole,
        GlyphRole,
        EjectRole,
        FirstRole,
        DeviceRole,
    };
    static constexpr const char *RecentsToken = "recents:";

    explicit Sidebar(QWidget *parent = nullptr);
    void applyTheme();
    void selectPath(const QString &path);
    void selectTag(const QString &tag);
    void addFavorite(const QString &path);
    void rebuild();
    static void refreshAll();
    static int iconSize();
    void removeFavorite(const QString &path);
    static QIcon colourIcon(const QModelIndex &index);

signals:
    void placeActivated(const QString &path);
    void tagActivated(const QString &tag);
    void openInNewTab(const QString &path);
    void dropped(const QStringList &paths, const QString &dir, bool move);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    void rebuildDevices();
    void rebuildSnowLeopard();
    int m_builtDesign = -1;
    void restoreSelection();
    QStringList favorites() const;
    void saveFavorites(const QStringList &f);
    QStandardItem *header(const QString &title, bool first);
    QRect ejectRect(const QRect &row) const;
    void eject(const QModelIndex &index);
    void withFolder(const QModelIndex &index, std::function<void(const QString &)> then);
    void activate(const QModelIndex &index);

    QStandardItemModel *m_model;
    QTimer m_devicePoll;
    QStringList m_deviceSignature;
    QString m_selectedKey;
    QPersistentModelIndex m_pressed;
    QPoint m_pressPos;
    QString m_keyBeforePress;
    bool favoriteGap(const QPoint &pos, bool betweenOnly, QString *before, int *lineY) const;
    void placeFavorite(const QString &path, const QString &before);
    int m_dropLine = -1;
    QString m_dropBefore;
    void springAt(const QModelIndex &index);
    QTimer m_spring;
    QPersistentModelIndex m_springIndex;
};
