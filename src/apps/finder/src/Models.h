#pragma once

#include <QAbstractTableModel>
#include <QAtomicInt>
#include <QCollator>
#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <QFileInfo>
#include <QSortFilterProxyModel>
#include <QThread>

#include <functional>

class QFileSystemModel;

namespace Roles {
constexpr int Path = Qt::UserRole + 1;
constexpr int IsDir = Qt::UserRole + 50;
constexpr int Tags = Qt::UserRole + 51;
constexpr int Date = Qt::UserRole + 52;
constexpr int Hidden = Qt::UserRole + 53;
}

namespace Col {
enum { Name = 0, Size = 1, Kind = 2, Date = 3, Count = 4 };
}

class FolderSizes : public QObject {
    Q_OBJECT
public:
    static FolderSizes &instance();
    qint64 size(const QString &dir);
    qint64 known(const QString &dir) const;
    void clear();
    void markStale();

signals:
    void ready(const QString &dir);

private:
    FolderSizes();
    struct Entry {
        qint64 bytes = -1;
        qint64 at = 0;
    };
    QHash<QString, Entry> m_cache;
    QSet<QString> m_pending;
    QAtomicInt m_generation{0};
    class QThreadPool *m_pool;
    QElapsedTimer m_clock;
};

QVariant fileCellData(const QFileInfo &fi, int column, int role, const QStringList &tags);
bool fileLessThan(const QFileInfo &a, const QFileInfo &b, int column, const QCollator &collator);

class FinderModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit FinderModel(QObject *parent = nullptr);

    QFileSystemModel *fs() const { return m_fs; }
    QModelIndex indexForPath(const QString &path) const;
    QString path(const QModelIndex &index) const;
    QFileInfo info(const QModelIndex &index) const;

    void setShowHidden(bool show);
    void setOpenPath(const QString &path);
    void refilter() { invalidateFilter(); }
    bool showHidden() const { return m_showHidden; }
    void refreshTags();

    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    bool hasChildren(const QModelIndex &parent = QModelIndex()) const override;

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    QFileSystemModel *m_fs;
    QCollator m_collator;
    bool m_showHidden = false;
    QString m_openPath;
    mutable QHash<QString, QStringList> m_tags;
    QTimer m_resort;
};

class ResultsModel : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit ResultsModel(QObject *parent = nullptr);

    void clear();
    void append(const QStringList &paths);
    void sync(const QStringList &paths);
    QStringList paths() const;
    QString path(int row) const { return m_rows.value(row).absoluteFilePath(); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    void sort(int column, Qt::SortOrder order) override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction | Qt::MoveAction | Qt::LinkAction; }

private:
    QVector<QFileInfo> m_rows;
    QCollator m_collator;
    int m_sortColumn = -1;
    Qt::SortOrder m_order = Qt::AscendingOrder;
};

class SearchJob : public QThread {
    Q_OBJECT
public:
    enum Kind { ByName, ByTag };
    SearchJob(const QString &root, const QString &query, Kind kind, bool includeHidden, QObject *parent = nullptr);
    using Match = std::function<bool(const QString &path, const QFileInfo &fi)>;
    SearchJob(const QString &root, Match match, bool includeHidden, QObject *parent = nullptr);
    void cancel() { m_cancel.storeRelaxed(1); }

signals:
    void found(const QStringList &paths);

protected:
    void run() override;

private:
    QString m_root, m_query;
    Match m_match;
    Kind m_kind;
    bool m_hidden;
    QAtomicInt m_cancel{0};
};

QStringList recentFiles(int limit = 400);
