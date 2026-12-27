#include "Models.h"

#include "FileUtil.h"

#include <QApplication>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileSystemModel>
#include <QMimeData>
#include <QPointer>
#include <QThreadPool>
#include <QStack>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>

#include <algorithm>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QAbstractFileIconProvider>
using IconProviderBase = QAbstractFileIconProvider;
#else
#include <QFileIconProvider>
using IconProviderBase = QFileIconProvider;
#endif

namespace {
class NullIconProvider : public IconProviderBase {
public:
    QIcon icon(IconType) const override { return QIcon(); }
    QIcon icon(const QFileInfo &) const override { return QIcon(); }
    QString type(const QFileInfo &fi) const override { return fi.isDir() ? QStringLiteral("Folder") : QStringLiteral("File"); }
};
}

static QString headerTitle(int section)
{
    switch (section) {
    case Col::Name: return QApplication::translate("Finder", "Name");
    case Col::Size: return QApplication::translate("Finder", "Size");
    case Col::Kind: return QApplication::translate("Finder", "Kind");
    case Col::Date: return QApplication::translate("Finder", "Date Modified");
    }
    return QString();
}

static QVariant initialOrder(int section)
{
    return int(section == Col::Date || section == Col::Size ? Qt::DescendingOrder : Qt::AscendingOrder);
}

FolderSizes &FolderSizes::instance()
{
    static FolderSizes *f = new FolderSizes;
    return *f;
}

FolderSizes::FolderSizes()
    : m_pool(new QThreadPool(this))
{
    m_pool->setMaxThreadCount(2);
    m_clock.start();
}

qint64 FolderSizes::known(const QString &dir) const
{
    return m_cache.value(dir).bytes;
}

void FolderSizes::markStale()
{
    for (Entry &e : m_cache)
        e.at = -1000000;
}

void FolderSizes::clear()
{
    m_generation.fetchAndAddRelaxed(1);
    m_cache.clear();
    m_pending.clear();
}

qint64 FolderSizes::size(const QString &dir)
{
    const auto it = m_cache.constFind(dir);
    const bool have = it != m_cache.constEnd();
    if ((have && m_clock.elapsed() - it->at < 60000) || m_pending.contains(dir))
        return have ? it->bytes : -1;
    m_pending.insert(dir);
    const int generation = m_generation.loadRelaxed();
    QPointer<FolderSizes> self(this);
    m_pool->start([this, self, dir, generation] {
        static const QStringList skip = {QStringLiteral("/proc"), QStringLiteral("/sys"), QStringLiteral("/dev"),
                                         QStringLiteral("/run")};
        qint64 total = 0;
        QStack<QString> dirs;
        dirs.push(dir);
        while (!dirs.isEmpty() && self && m_generation.loadRelaxed() == generation) {
            QDirIterator it(dirs.pop(), QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            while (it.hasNext()) {
                const QString p = it.next();
                const QFileInfo fi = it.fileInfo();
                if (fi.isSymLink())
                    continue;
                if (fi.isDir()) {
                    if (!skip.contains(p))
                        dirs.push(p);
                } else {
                    total += fi.size();
                }
            }
        }
        if (!self || m_generation.loadRelaxed() != generation)
            return;
        QMetaObject::invokeMethod(self, [self, dir, total, generation] {
            if (!self || self->m_generation.loadRelaxed() != generation)
                return;
            self->m_pending.remove(dir);
            Entry &e = self->m_cache[dir];
            const bool changed = e.bytes != total;
            e.bytes = total;
            e.at = self->m_clock.elapsed();
            if (changed)
                emit self->ready(dir);
        }, Qt::QueuedConnection);
    });
    return have ? it->bytes : -1;
}

static qint64 sortSize(const QFileInfo &fi)
{
    if (!fi.isDir())
        return fi.size();
    return FileUtil::prefs().calculateSizes ? FolderSizes::instance().known(fi.absoluteFilePath()) : -1;
}

QVariant fileCellData(const QFileInfo &fi, int column, int role, const QStringList &tags)
{
    if (role == Roles::IsDir)
        return fi.isDir();
    if (role == Roles::Tags)
        return tags;
    if (role == Roles::Path)
        return fi.absoluteFilePath();
    if (role == Roles::Date)
        return fi.lastModified();
    if (role == Roles::Hidden)
        return fi.fileName().startsWith(QLatin1Char('.')) || FileUtil::isListedHidden(fi.absoluteFilePath());
    switch (column) {
    case Col::Name:
        if (role == Qt::DisplayRole)
            return FileUtil::displayName(fi);
        if (role == Qt::EditRole)
            return fi.fileName();
        if (role == Qt::DecorationRole)
            return FileUtil::icon(fi);
        break;
    case Col::Size:
        if (role == Qt::DisplayRole) {
            if (!fi.isDir())
                return FileUtil::sizeString(fi.size());
            if (!FileUtil::prefs().calculateSizes || fi.isSymLink())
                return QStringLiteral("--");
            const qint64 bytes = FolderSizes::instance().size(fi.absoluteFilePath());
            return bytes < 0 ? QStringLiteral("--") : FileUtil::sizeString(bytes);
        }
        if (role == Qt::TextAlignmentRole)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        break;
    case Col::Kind:
        if (role == Qt::DisplayRole)
            return FileUtil::kind(fi);
        break;
    case Col::Date:
        if (role == Qt::DisplayRole)
            return FileUtil::dateString(fi.lastModified());
        break;
    }
    return QVariant();
}

bool fileLessThan(const QFileInfo &a, const QFileInfo &b, int column, const QCollator &collator)
{
    auto byName = [&] { return collator.compare(FileUtil::displayName(a), FileUtil::displayName(b)) < 0; };
    switch (column) {
    case Col::Size: {
        const qint64 sa = sortSize(a);
        const qint64 sb = sortSize(b);
        return sa != sb ? sa < sb : byName();
    }
    case Col::Kind: {
        const int k = collator.compare(FileUtil::kind(a), FileUtil::kind(b));
        return k != 0 ? k < 0 : byName();
    }
    case Col::Date: {
        const QDateTime da = a.lastModified(), db = b.lastModified();
        return da != db ? da < db : byName();
    }
    default:
        return byName();
    }
}

FinderModel::FinderModel(QObject *parent)
    : QSortFilterProxyModel(parent)
    , m_fs(new QFileSystemModel(this))
{
    static NullIconProvider provider;
    m_fs->setIconProvider(&provider);
    m_fs->setReadOnly(false);
    m_fs->setOption(QFileSystemModel::DontUseCustomDirectoryIcons, true);
    m_fs->setResolveSymlinks(false);
    setShowHidden(false);
    m_collator.setNumericMode(true);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    setSourceModel(m_fs);
    setDynamicSortFilter(true);
    setRecursiveFilteringEnabled(false);
    connect(m_fs, &QFileSystemModel::directoryLoaded, this, [this] { m_tags.clear(); });
    m_resort.setSingleShot(true);
    m_resort.setInterval(400);
    connect(&m_resort, &QTimer::timeout, this, [this] { invalidate(); });
    connect(&FolderSizes::instance(), &FolderSizes::ready, this, [this](const QString &dir) {
        const QModelIndex i = indexForPath(dir);
        if (!i.isValid())
            return;
        const QModelIndex cell = i.sibling(i.row(), Col::Size);
        emit dataChanged(cell, cell, {Qt::DisplayRole});
        if (sortColumn() == Col::Size && !m_resort.isActive())
            m_resort.start();
    });
}

void FinderModel::setShowHidden(bool show)
{
    const bool changed = m_showHidden != show;
    m_showHidden = show;
    QDir::Filters f = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::AllDirs | QDir::Hidden;
    if (show)
        f |= QDir::System;
    m_fs->setFilter(f);
    if (changed)
        invalidateFilter();
}

static bool hasHiddenPart(const QString &path)
{
    if (path.isEmpty())
        return false;
    if (path.contains(QLatin1String("/.")))
        return true;
    QString cur = QDir::cleanPath(path);
    while (cur.size() > 1) {
        if (FileUtil::isListedHidden(cur))
            return true;
        const int slash = cur.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0)
            break;
        cur.truncate(slash);
    }
    return false;
}

void FinderModel::setOpenPath(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    if (clean == m_openPath)
        return;
    const bool refilter = hasHiddenPart(clean) || hasHiddenPart(m_openPath);
    m_openPath = clean;
    if (refilter && !m_showHidden)
        invalidateFilter();
}

void FinderModel::refreshTags()
{
    m_tags.clear();
    emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {Roles::Tags});
}

QModelIndex FinderModel::indexForPath(const QString &path) const
{
    return mapFromSource(m_fs->index(path));
}

QString FinderModel::path(const QModelIndex &index) const
{
    return m_fs->filePath(mapToSource(index));
}

QFileInfo FinderModel::info(const QModelIndex &index) const
{
    return m_fs->fileInfo(mapToSource(index));
}

QVariant FinderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();
    switch (role) {
    case Qt::DisplayRole:
    case Qt::EditRole:
    case Qt::DecorationRole:
    case Qt::TextAlignmentRole:
    case Roles::IsDir:
    case Roles::Date:
    case Roles::Hidden:
    case Roles::Tags: {
        const QFileInfo fi = info(index);
        QStringList t;
        if (role == Roles::Tags) {
            const QString p = fi.absoluteFilePath();
            auto it = m_tags.constFind(p);
            if (it == m_tags.constEnd())
                it = m_tags.insert(p, FileUtil::tags(p));
            t = *it;
        }
        return fileCellData(fi, index.column(), role, t);
    }
    default:
        return QSortFilterProxyModel::data(index, role);
    }
}

QVariant FinderModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o == Qt::Horizontal && role == Qt::DisplayRole)
        return headerTitle(section);
    if (o == Qt::Horizontal && role == Qt::InitialSortOrderRole)
        return initialOrder(section);
    return QSortFilterProxyModel::headerData(section, o, role);
}

bool FinderModel::hasChildren(const QModelIndex &parent) const
{
    return m_fs->hasChildren(mapToSource(parent));
}

bool FinderModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const QFileInfo a = m_fs->fileInfo(left), b = m_fs->fileInfo(right);
    if (FileUtil::prefs().foldersFirst && a.isDir() != b.isDir())
        return (sortOrder() == Qt::AscendingOrder) == a.isDir();
    return fileLessThan(a, b, left.column(), m_collator);
}

bool FinderModel::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const QModelIndex child = m_fs->index(row, 0, parent);
    const QString name = m_fs->fileName(child);
    if (name == QLatin1String(".hidden"))
        return false;
    if (!m_showHidden) {
        const bool dotted = name.startsWith(QLatin1Char('.'));
        if (dotted || FileUtil::hiddenNames(m_fs->filePath(parent)).contains(name)) {
            const QString childPath = m_fs->filePath(child);
            return !m_openPath.isEmpty() && (m_openPath == childPath || m_openPath.startsWith(childPath + QLatin1Char('/')));
        }
    }
    if (!FileUtil::isDesktopFile(name))
        return true;
    if (!m_fs->filePath(parent).endsWith(QLatin1String("/applications")))
        return true;
    if (name == QLatin1String("mavernix-startup-disk.desktop"))
        return m_showHidden;
    const FileUtil::DesktopEntry e = FileUtil::desktopEntry(m_fs->filePath(child));
    return m_showHidden || (e.valid && !e.noDisplay);
}

ResultsModel::ResultsModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    m_collator.setNumericMode(true);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    connect(&FolderSizes::instance(), &FolderSizes::ready, this, [this](const QString &dir) {
        for (int r = 0; r < m_rows.size(); ++r)
            if (m_rows[r].absoluteFilePath() == dir) {
                const QModelIndex cell = index(r, Col::Size);
                emit dataChanged(cell, cell, {Qt::DisplayRole});
            }
    });
}

void ResultsModel::clear()
{
    beginResetModel();
    m_rows.clear();
    endResetModel();
}

void ResultsModel::append(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    beginInsertRows(QModelIndex(), m_rows.size(), m_rows.size() + paths.size() - 1);
    for (const QString &p : paths)
        m_rows.append(QFileInfo(p));
    endInsertRows();
}

void ResultsModel::sync(const QStringList &paths)
{
    const QSet<QString> want(paths.begin(), paths.end());
    QSet<QString> have;
    for (int r = m_rows.size() - 1; r >= 0; --r) {
        const QString p = m_rows[r].absoluteFilePath();
        if (want.contains(p)) {
            m_rows[r].refresh();
            have.insert(p);
            continue;
        }
        beginRemoveRows(QModelIndex(), r, r);
        m_rows.removeAt(r);
        endRemoveRows();
    }
    if (!m_rows.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, Col::Count - 1));
    QStringList added;
    for (const QString &p : paths)
        if (!have.contains(p))
            added << p;
    append(added);
    if (m_sortColumn >= 0 && !added.isEmpty())
        sort(m_sortColumn, m_order);
}

QStringList ResultsModel::paths() const
{
    QStringList out;
    for (const QFileInfo &fi : m_rows)
        out << fi.absoluteFilePath();
    return out;
}

int ResultsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int ResultsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : Col::Count;
}

QVariant ResultsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return QVariant();
    const QFileInfo &fi = m_rows.at(index.row());
    return fileCellData(fi, index.column(), role,
                        role == Roles::Tags ? FileUtil::tags(fi.absoluteFilePath()) : QStringList());
}

QVariant ResultsModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o == Qt::Horizontal && role == Qt::DisplayRole)
        return headerTitle(section);
    if (o == Qt::Horizontal && role == Qt::InitialSortOrderRole)
        return initialOrder(section);
    return QVariant();
}

Qt::ItemFlags ResultsModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemNeverHasChildren;
}

void ResultsModel::sort(int column, Qt::SortOrder order)
{
    m_sortColumn = column;
    m_order = order;
    emit layoutAboutToBeChanged();
    const QModelIndexList before = persistentIndexList();
    QStringList beforePaths;
    for (const QModelIndex &i : before)
        beforePaths << m_rows.value(i.row()).absoluteFilePath();
    std::stable_sort(m_rows.begin(), m_rows.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        if (FileUtil::prefs().foldersFirst && a.isDir() != b.isDir())
            return a.isDir();
        return order == Qt::AscendingOrder ? fileLessThan(a, b, column, m_collator)
                                           : fileLessThan(b, a, column, m_collator);
    });
    QHash<QString, int> rowOf;
    for (int i = 0; i < m_rows.size(); ++i)
        rowOf.insert(m_rows[i].absoluteFilePath(), i);
    QModelIndexList after;
    for (int i = 0; i < before.size(); ++i)
        after << index(rowOf.value(beforePaths[i], 0), before[i].column());
    changePersistentIndexList(before, after);
    emit layoutChanged();
}

QStringList ResultsModel::mimeTypes() const
{
    return {QStringLiteral("text/uri-list")};
}

QMimeData *ResultsModel::mimeData(const QModelIndexList &indexes) const
{
    QList<QUrl> urls;
    for (const QModelIndex &i : indexes)
        if (i.column() == 0)
            urls << QUrl::fromLocalFile(path(i.row()));
    auto *md = new QMimeData;
    md->setUrls(urls);
    return md;
}

SearchJob::SearchJob(const QString &root, const QString &query, Kind kind, bool includeHidden, QObject *parent)
    : QThread(parent)
    , m_root(root)
    , m_query(query)
    , m_kind(kind)
    , m_hidden(includeHidden)
{
}

SearchJob::SearchJob(const QString &root, Match match, bool includeHidden, QObject *parent)
    : QThread(parent)
    , m_root(root)
    , m_match(std::move(match))
    , m_kind(ByName)
    , m_hidden(includeHidden)
{
}

void SearchJob::run()
{
    static const QStringList skip = {QStringLiteral("/proc"), QStringLiteral("/sys"), QStringLiteral("/dev"),
                                     QStringLiteral("/run"), QStringLiteral("/snap")};
    const int limit = 4000;
    int total = 0;
    QStringList batch;
    QElapsedTimer flush;
    flush.start();
    QStack<QString> dirs;
    dirs.push(m_root);
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (m_hidden)
        filters |= QDir::Hidden;
    while (!dirs.isEmpty() && !m_cancel.loadRelaxed() && total < limit) {
        QDirIterator it(dirs.pop(), filters);
        while (it.hasNext() && !m_cancel.loadRelaxed()) {
            const QString p = it.next();
            const QFileInfo fi = it.fileInfo();
            if (fi.isDir() && !fi.isSymLink() && !skip.contains(p))
                dirs.push(p);
            bool match;
            if (m_match)
                match = m_match(p, fi);
            else if (m_kind == ByName)
                match = fi.fileName().contains(m_query, Qt::CaseInsensitive) ||
                        (FileUtil::isDesktopFile(p) && FileUtil::desktopEntry(p).name.contains(m_query, Qt::CaseInsensitive));
            else
                match = FileUtil::tags(p).contains(m_query, Qt::CaseInsensitive);
            if (match) {
                batch << p;
                if (++total >= limit)
                    break;
            }
            if (!batch.isEmpty() && (batch.size() >= 200 || flush.elapsed() > 150)) {
                emit found(batch);
                batch.clear();
                flush.restart();
            }
        }
    }
    if (!batch.isEmpty() && !m_cancel.loadRelaxed())
        emit found(batch);
}

QStringList recentFiles(int limit)
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
            QStringLiteral("/recently-used.xbel"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    struct Entry {
        QString path;
        QDateTime when;
    };
    QVector<Entry> entries;
    QXmlStreamReader xml(&f);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != QLatin1String("bookmark"))
            continue;
        const QXmlStreamAttributes a = xml.attributes();
        const QUrl url(a.value(QLatin1String("href")).toString());
        if (!url.isLocalFile())
            continue;
        const QString p = url.toLocalFile();
        if (!QFileInfo::exists(p) || QFileInfo(p).isDir())
            continue;
        QString stamp = a.value(QLatin1String("visited")).toString();
        if (stamp.isEmpty())
            stamp = a.value(QLatin1String("modified")).toString();
        entries.append({p, QDateTime::fromString(stamp, Qt::ISODate)});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.when > b.when; });
    QStringList out;
    for (const Entry &e : entries) {
        if (!out.contains(e.path))
            out << e.path;
        if (out.size() >= limit)
            break;
    }
    return out;
}
