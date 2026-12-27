#include "Sidebar.h"

#include "FileOps.h"
#include "FileUtil.h"
#include "Glyphs.h"
#include "SmartFolders.h"
#include "Theme.h"
#include "Views.h"
#include "Volumes.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QDrag>
#include <QDragMoveEvent>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QSettings>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QUrl>

#include <unistd.h>

namespace {
QString key(const QModelIndex &i)
{
    const QString path = i.data(Sidebar::PathRole).toString();
    return QString::number(i.data(Sidebar::KindRole).toInt()) + QLatin1Char(':') +
           (path.isEmpty() ? i.data(Sidebar::DeviceRole).toString() : path);
}

class SidebarDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        if (index.data(Sidebar::KindRole).toInt() == Sidebar::Header)
            return QSize(100, index.data(Sidebar::FirstRole).toBool() ? 20 : 28);
        return QSize(100, Theme::snowLeopard() && Sidebar::iconSize() <= 18 ? 20 : Sidebar::iconSize() + (Theme::mojave() ? 8 : 6));
    }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        const FinderColors &c = Theme::c();
        const QRect r = opt.rect;
        const int kind = index.data(Sidebar::KindRole).toInt();
        p->save();
        if (kind == Sidebar::Header) {
            p->setFont(Theme::font(11, true));
            QRect tr(9, r.bottom() - 16, r.width() - 18, 16);
            if (c.snowLeopard) {
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(Qt::NoPen);
                p->setBrush(c.sidebarHeader);
                const QPointF t(12.5, tr.center().y() + 1);
                p->drawPolygon(QPolygonF({t + QPointF(-3.5, -2.5), t + QPointF(3.5, -2.5), t + QPointF(0, 2.5)}));
                tr.setLeft(20);
            }
            if (!c.dark) {
                p->setPen(QColor(255, 255, 255, 140));
                p->drawText(tr.translated(0, 1), Qt::AlignLeft | Qt::AlignVCenter, index.data().toString());
            }
            p->setPen(c.sidebarHeader);
            p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, index.data().toString());
            p->restore();
            return;
        }

        const bool sel = opt.state & QStyle::State_Selected;
        const bool active = opt.widget && opt.widget->window()->isActiveWindow();
        if (sel) {
            QLinearGradient g(0, r.top() + 1, 0, r.bottom());
            g.setColorAt(0, active ? c.selTop : c.selInactiveTop);
            g.setColorAt(1, active ? c.selBottom : c.selInactiveBottom);
            p->fillRect(r, g);
            p->fillRect(QRect(r.x(), r.top(), r.width(), 1), active ? c.selLineTop : c.selInactiveLineTop);
            p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), active ? c.selLineBottom : c.selInactiveLineBottom);
        } else if (opt.widget && opt.widget->property("finderDropTarget").toString() == key(index)) {
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(QPen(c.listSel, 2));
            p->setBrush(QColor(c.listSel.red(), c.listSel.green(), c.listSel.blue(), 40));
            p->drawRoundedRect(QRectF(r).adjusted(2, 1, -2, -1), 4, 4);
        }

        const int is = Sidebar::iconSize();
        const int gs = c.snowLeopard ? qMin(is, 16) : is;
        const QRectF glyphBox(c.snowLeopard ? 21 : 18, r.y() + (r.height() - gs) / 2.0, gs, gs);
        if (kind == Sidebar::Tag) {
            Glyph::tagDot(*p, glyphBox.center() + QPointF(0, 0.5), 5.5 * is / 16.0, FileUtil::tagColor(index.data(Sidebar::PathRole).toString()));
        } else if (c.snowLeopard) {
            Sidebar::colourIcon(index).paint(p, glyphBox.toRect(), Qt::AlignCenter, QIcon::Normal);
        } else {
            const auto g = Glyph::Id(index.data(Sidebar::GlyphRole).toInt());
            if (sel)
                Glyph::paintSidebar(*p, g, glyphBox, Qt::white, QColor(0, 0, 0, 60));
            else
                Glyph::paintSidebar(*p, g, glyphBox, c.sidebarIcon, c.sidebarEmboss);
        }

        const bool eject = index.data(Sidebar::EjectRole).toBool();
        const int tx = c.snowLeopard ? 21 + gs + 5 : 18 + is + 6;
        const QRect tr(tx, r.y(), r.width() - tx - (eject ? 28 : 6), r.height());
        const int px = c.snowLeopard ? (is <= 18 ? 12 : qRound(13 + (is - 18) / 3.0))
                                     : qRound(is <= 16 ? 11 + (is - 16) * 0.5 : 13 + (is - 18) / 3.0);
        p->setFont(Theme::font(px, sel));
        const QString text = p->fontMetrics().elidedText(index.data().toString(), Qt::ElideMiddle, tr.width());
        if (sel) {
            p->setPen(QColor(0, 0, 0, 70));
            p->drawText(tr.translated(0, 1), Qt::AlignLeft | Qt::AlignVCenter, text);
        }
        p->setPen(sel ? c.sidebarSelText : c.sidebarText);
        p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, text);
        if (eject)
            Glyph::paintSidebar(*p, Glyph::Eject, QRectF(r.right() - 25, r.y() + (r.height() - 16) / 2.0, 16, 16), sel ? Qt::white : c.sidebarIcon,
                                c.sidebarEmboss);
        p->restore();
    }
};

Glyph::Id glyphFor(const QString &path)
{
    if (path == QLatin1String(Sidebar::RecentsToken))
        return Glyph::SbRecents;
    if (path.endsWith(QLatin1String(".savedSearch")))
        return Glyph::SbSmartFolder;
    if (path == QDir::homePath())
        return Glyph::SbHome;
    if (path == FileUtil::applicationsPath())
        return Glyph::SbApplications;
    if (path == FileUtil::trashFilesPath())
        return Glyph::SbTrash;
    const struct {
        QStandardPaths::StandardLocation loc;
        Glyph::Id glyph;
    } map[] = {{QStandardPaths::DesktopLocation, Glyph::SbDesktop},
               {QStandardPaths::DocumentsLocation, Glyph::SbDocuments},
               {QStandardPaths::DownloadLocation, Glyph::SbDownloads},
               {QStandardPaths::MoviesLocation, Glyph::SbMovies},
               {QStandardPaths::MusicLocation, Glyph::SbMusic},
               {QStandardPaths::PicturesLocation, Glyph::SbPictures}};
    for (const auto &m : map)
        if (path == QStandardPaths::writableLocation(m.loc))
            return m.glyph;
    return Glyph::SbFolder;
}

QString gvfsDir()
{
    return QStringLiteral("/run/user/%1/gvfs").arg(getuid());
}

QStringList serverMounts()
{
    QStringList out;
    for (const QFileInfo &fi : QDir(gvfsDir()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString n = fi.fileName();
        if (n.startsWith(QLatin1String("mtp:")) || n.startsWith(QLatin1String("gphoto2:")) || n.startsWith(QLatin1String("afc:")))
            continue;
        out << fi.absoluteFilePath();
    }
    return out;
}

QString serverName(const QString &mount)
{
    const QString n = QFileInfo(mount).fileName();
    QString server, share;
    for (const QString &part : n.section(QLatin1Char(':'), 1).split(QLatin1Char(','))) {
        if (part.startsWith(QLatin1String("server=")) || part.startsWith(QLatin1String("host=")))
            server = part.section(QLatin1Char('='), 1);
        else if (part.startsWith(QLatin1String("share=")))
            share = part.section(QLatin1Char('='), 1);
    }
    if (server.isEmpty())
        return n;
    return share.isEmpty() ? server : QApplication::translate("Finder", "%1 on %2").arg(share, server);
}
}

static QList<Sidebar *> &instances()
{
    static QList<Sidebar *> list;
    return list;
}

int Sidebar::iconSize()
{
    return qBound(12, QSettings().value(QStringLiteral("Sidebar/IconSize"), 18).toInt(), 32);
}

void Sidebar::refreshAll()
{
    for (Sidebar *s : instances())
        s->rebuild();
}

Sidebar::Sidebar(QWidget *parent)
    : QListView(parent)
    , m_model(new QStandardItemModel(this))
{
    instances() << this;
    connect(this, &QObject::destroyed, [this] { instances().removeAll(this); });
    setModel(m_model);
    setItemDelegate(new SidebarDelegate(this));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::NoFocus);
    setSelectionMode(SingleSelection);
    setEditTriggers(NoEditTriggers);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(ScrollPerPixel);
    auto *sbTimer = new QTimer(this);
    sbTimer->setSingleShot(true);
    sbTimer->setInterval(900);
    connect(sbTimer, &QTimer::timeout, this, [this] {
        setProperty("_overlay_scrolling", false);
        viewport()->update();
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this, sbTimer] {
        setProperty("_overlay_scrolling", true);
        viewport()->update();
        sbTimer->start();
    });
    setUniformItemSizes(false);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    setDropIndicatorShown(false);
    setDragDropMode(DropOnly);
    viewport()->setAutoFillBackground(false);
    setMinimumWidth(120);
    rebuild();

    connect(&Volumes::instance(), &Volumes::changed, this, &Sidebar::rebuild);
    m_devicePoll.setInterval(3000);
    connect(&m_devicePoll, &QTimer::timeout, this, &Sidebar::rebuildDevices);
    m_devicePoll.start();
    m_spring.setSingleShot(true);
    connect(&m_spring, &QTimer::timeout, this, [this] {
        const QModelIndex i = m_springIndex;
        m_springIndex = QModelIndex();
        if (!i.isValid())
            return;
        selectionModel()->select(i, QItemSelectionModel::ClearAndSelect);
        m_selectedKey = key(i);
        activate(i);
        window()->raise();
        window()->activateWindow();
    });
    applyTheme();
}

void Sidebar::springAt(const QModelIndex &index)
{
    const int k = index.data(KindRole).toInt();
    const QString path = index.data(PathRole).toString();
    const bool springs = index.isValid() && (k == Place || k == Device) && !path.isEmpty() &&
                         path != QLatin1String(RecentsToken) && FileUtil::prefs().springLoading;
    if (springs && QPersistentModelIndex(index) == m_springIndex)
        return;
    m_springIndex = springs ? QPersistentModelIndex(index) : QPersistentModelIndex();
    if (springs)
        m_spring.start(FileUtil::prefs().springDelay);
    else
        m_spring.stop();
}

void Sidebar::applyTheme()
{
    ViewKit::styleScrollBars(this);
    const bool overlay = Theme::styleSheet().contains(QStringLiteral("background:transparent;"));
    setVerticalScrollBarPolicy(overlay ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    if (m_builtDesign != Theme::design())
        rebuild();
    viewport()->update();
}

QStringList Sidebar::favorites() const
{
    QStringList def = {QString::fromLatin1(RecentsToken)};
    auto add = [&](const QString &p) {
        if (!p.isEmpty() && QFileInfo(p).isDir() && !def.contains(p))
            def << p;
    };
    add(FileUtil::applicationsPath());
    add(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    add(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    add(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    add(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    add(QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    add(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    add(QDir::homePath());
    return QSettings().value(QStringLiteral("Sidebar/Favorites"), def).toStringList();
}

void Sidebar::saveFavorites(const QStringList &f)
{
    QSettings().setValue(QStringLiteral("Sidebar/Favorites"), f);
    rebuild();
}

void Sidebar::addFavorite(const QString &path)
{
    QStringList f = favorites();
    if (!f.contains(path)) {
        f << path;
        saveFavorites(f);
    }
}

void Sidebar::removeFavorite(const QString &path)
{
    QStringList f = favorites();
    if (f.removeAll(path))
        saveFavorites(f);
}

QStandardItem *Sidebar::header(const QString &title, bool first)
{
    auto *it = new QStandardItem(Theme::mojave() ? title : title.toUpper());
    it->setData(Header, KindRole);
    it->setData(first, FirstRole);
    it->setFlags(Qt::ItemIsEnabled);
    return it;
}

QIcon Sidebar::colourIcon(const QModelIndex &index)
{
    const QString path = index.data(PathRole).toString();
    const auto g = Glyph::Id(index.data(GlyphRole).toInt());
    switch (g) {
    case Glyph::SbDrive:
        return FileUtil::themeIcon(QStringLiteral("drive-harddisk"), QStringLiteral("drive-harddisk"));
    case Glyph::SbRemovable:
        return FileUtil::themeIcon(QStringLiteral("drive-removable-media"), QStringLiteral("drive-harddisk"));
    case Glyph::SbDiskImage:
        return FileUtil::themeIcon(QStringLiteral("media-optical"), QStringLiteral("drive-harddisk"));
    case Glyph::SbPhone:
        return FileUtil::themeIcon(QStringLiteral("phone"), QStringLiteral("drive-removable-media"));
    case Glyph::SbNetwork:
        return FileUtil::themeIcon(QStringLiteral("network-server"), QStringLiteral("network-workgroup"));
    default:
        break;
    }
    if (SmartQuery::isSmartFolder(path))
        return FileUtil::themeIcon(QStringLiteral("folder-saved-search"), QStringLiteral("system-search"));
    if (path == QDir::homePath())
        return FileUtil::themeIcon(QStringLiteral("user-home"), QStringLiteral("folder"));
    return FileUtil::icon(QFileInfo(path));
}

static QStringList snowLeopardSearches()
{
    const QString dir = SmartQuery::folder() + QStringLiteral("/.Search For");
    QDir().mkpath(dir);
    struct S { const char *name; const char *kind; int days; };
    static const S searches[] = {{QT_TRANSLATE_NOOP("Finder", "Today"), "", 1},
                                 {QT_TRANSLATE_NOOP("Finder", "Yesterday"), "", 2},
                                 {QT_TRANSLATE_NOOP("Finder", "Past Week"), "", 7},
                                 {QT_TRANSLATE_NOOP("Finder", "All Images"), "image", 0},
                                 {QT_TRANSLATE_NOOP("Finder", "All Movies"), "movie", 0},
                                 {QT_TRANSLATE_NOOP("Finder", "All Documents"), "document", 0}};
    QStringList out;
    for (const S &x : searches) {
        const QString path = dir + QLatin1Char('/') + QLatin1String(x.name) + QStringLiteral(".savedSearch");
        if (!QFileInfo::exists(path)) {
            SmartQuery q;
            q.name = QApplication::translate("Finder", x.name);
            q.kind = QLatin1String(x.kind);
            q.modifiedDays = x.days;
            q.save(path);
        }
        out << path;
    }
    return out;
}

void Sidebar::rebuildSnowLeopard()
{
    QSettings s;
    const bool showRoot = s.value(QStringLiteral("Sidebar/ShowRootDisk"), true).toBool();
    const bool showExternal = s.value(QStringLiteral("Sidebar/ShowExternal"), true).toBool();
    const bool showServers = s.value(QStringLiteral("Sidebar/ShowServers"), true).toBool();
    m_deviceSignature.clear();
    auto place = [this](const QString &path, Kind kind, Glyph::Id glyph, const QString &name) {
        auto *it = new QStandardItem(name);
        it->setData(kind, KindRole);
        it->setData(path, PathRole);
        it->setData(int(glyph), GlyphRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
        m_model->appendRow(it);
        return it;
    };

    const QList<Volume> volumes = showExternal ? Volumes::instance().list() : QList<Volume>();
    if (showRoot || !volumes.isEmpty())
        m_model->appendRow(header(tr("Devices"), true));
    if (showRoot)
        place(QStringLiteral("/"), Device, Glyph::SbDrive, FileUtil::rootDiskName());
    for (const Volume &v : volumes) {
        QStandardItem *it = place(v.mountPoint, Device,
                                  v.phone ? Glyph::SbPhone : !v.image.isEmpty() ? Glyph::SbDiskImage
                                                           : v.removable || v.optical ? Glyph::SbRemovable
                                                                                      : Glyph::SbDrive,
                                  v.name);
        it->setData(v.device, DeviceRole);
        it->setData(!v.mountPoint.isEmpty() || v.removable || v.optical, EjectRole);
    }

    const QStringList servers = showServers ? serverMounts() : QStringList();
    if (!servers.isEmpty())
        m_model->appendRow(header(tr("Shared"), false));
    for (const QString &mount : servers) {
        place(mount, Device, Glyph::SbNetwork, serverName(mount))->setData(true, EjectRole);
        m_deviceSignature << mount;
    }

    m_model->appendRow(header(tr("Places"), m_model->rowCount() == 0));
    for (const QString &p : favorites()) {
        if (p == QLatin1String(RecentsToken))
            continue;
        const bool smart = SmartQuery::isSmartFolder(p);
        if (!smart && !QFileInfo(p).isDir())
            continue;
        QString name = smart ? SmartQuery::load(p).name : FileUtil::displayName(QFileInfo(p));
        if (p == FileUtil::applicationsPath())
            name = tr("Applications");
        place(p, Place, glyphFor(p), name);
    }

    m_model->appendRow(header(tr("Search For"), false));
    for (const QString &p : snowLeopardSearches())
        place(p, Place, glyphFor(p), SmartQuery::load(p).name);
}

void Sidebar::rebuild()
{
    m_model->clear();
    m_builtDesign = Theme::design();
    if (Theme::snowLeopard()) {
        rebuildSnowLeopard();
        restoreSelection();
        return;
    }
    m_model->appendRow(header(tr("Favorites"), true));
    for (const QString &p : favorites()) {
        const bool recents = p == QLatin1String(RecentsToken);
        const bool smart = SmartQuery::isSmartFolder(p);
        if (!recents && !smart && !QFileInfo(p).isDir())
            continue;
        QString name = recents ? (Theme::mojave() ? tr("Recents") : tr("All My Files")) : smart ? SmartQuery::load(p).name : FileUtil::displayName(QFileInfo(p));
        if (p == FileUtil::applicationsPath())
            name = tr("Applications");
        auto *it = new QStandardItem(name);
        it->setData(Place, KindRole);
        it->setData(p, PathRole);
        it->setData(int(glyphFor(p)), GlyphRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
        m_model->appendRow(it);
    }

    QSettings s;
    const bool showRoot = s.value(QStringLiteral("Sidebar/ShowRootDisk"), true).toBool();
    const bool showExternal = s.value(QStringLiteral("Sidebar/ShowExternal"), true).toBool();
    const bool showServers = s.value(QStringLiteral("Sidebar/ShowServers"), true).toBool();
    const bool showTags = !Theme::mountainLion() && s.value(QStringLiteral("Sidebar/ShowTags"), true).toBool();
    m_deviceSignature.clear();
    const QList<Volume> volumes = showExternal ? Volumes::instance().list() : QList<Volume>();
    if (showRoot || !volumes.isEmpty())
        m_model->appendRow(header(tr("Devices"), false));
    if (showRoot) {
        auto *root = new QStandardItem(FileUtil::rootDiskName());
        root->setData(Device, KindRole);
        root->setData(QStringLiteral("/"), PathRole);
        root->setData(int(Glyph::SbDrive), GlyphRole);
        root->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
        m_model->appendRow(root);
    }
    for (const Volume &v : volumes) {
        auto *it = new QStandardItem(v.name);
        it->setData(Device, KindRole);
        it->setData(v.mountPoint, PathRole);
        it->setData(v.device, DeviceRole);
        it->setData(int(v.phone ? Glyph::SbPhone
                        : !v.image.isEmpty() ? Glyph::SbDiskImage
                        : v.removable || v.optical ? Glyph::SbRemovable
                                                   : Glyph::SbDrive),
                    GlyphRole);
        if (!v.image.isEmpty())
            it->setToolTip(v.image);
        it->setData(!v.mountPoint.isEmpty() || v.removable || v.optical, EjectRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
        m_model->appendRow(it);
    }

    const QStringList servers = showServers ? serverMounts() : QStringList();
    if (!servers.isEmpty())
        m_model->appendRow(header(tr("Shared"), false));
    for (const QString &mount : servers) {
        auto *it = new QStandardItem(serverName(mount));
        it->setData(Device, KindRole);
        it->setData(mount, PathRole);
        it->setData(int(Glyph::SbNetwork), GlyphRole);
        it->setData(true, EjectRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
        m_model->appendRow(it);
        m_deviceSignature << mount;
    }

    if (showTags)
        m_model->appendRow(header(tr("Tags"), false));
    for (const FileUtil::TagDef &t : showTags ? FileUtil::tagDefs() : QVector<FileUtil::TagDef>()) {
        auto *it = new QStandardItem(QApplication::translate("Finder", t.name.toUtf8().constData()));
        it->setData(Tag, KindRole);
        it->setData(t.name, PathRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        m_model->appendRow(it);
    }

    restoreSelection();
}

void Sidebar::restoreSelection()
{
    if (!m_selectedKey.isEmpty()) {
        for (int r = 0; r < m_model->rowCount(); ++r) {
            const QModelIndex i = m_model->index(r, 0);
            if (key(i) == m_selectedKey) {
                selectionModel()->select(i, QItemSelectionModel::ClearAndSelect);
                break;
            }
        }
    }
}

void Sidebar::rebuildDevices()
{
    QStringList sig;
    if (QSettings().value(QStringLiteral("Sidebar/ShowServers"), true).toBool())
        sig << serverMounts();
    if (sig != m_deviceSignature)
        rebuild();
}

void Sidebar::selectPath(const QString &path)
{
    selectionModel()->clearSelection();
    m_selectedKey.clear();
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const QModelIndex i = m_model->index(r, 0);
        const int k = i.data(KindRole).toInt();
        if ((k == Place || k == Device) && i.data(PathRole).toString() == path) {
            selectionModel()->select(i, QItemSelectionModel::ClearAndSelect);
            m_selectedKey = key(i);
            return;
        }
    }
}

void Sidebar::selectTag(const QString &tag)
{
    selectionModel()->clearSelection();
    m_selectedKey.clear();
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const QModelIndex i = m_model->index(r, 0);
        if (i.data(KindRole).toInt() == Tag && i.data(PathRole).toString() == tag) {
            selectionModel()->select(i, QItemSelectionModel::ClearAndSelect);
            m_selectedKey = key(i);
        }
    }
}

void Sidebar::paintEvent(QPaintEvent *e)
{
    {
        QPainter p(viewport());
        const FinderColors &c = Theme::c();
        if (c.mojave && Theme::isActive(this) && window()->testAttribute(Qt::WA_TranslucentBackground)) {
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.fillRect(viewport()->rect(), c.dark ? QColor(38, 38, 40, 185) : QColor(236, 236, 236, 185));
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        } else {
            QLinearGradient g(0, 0, 0, viewport()->height());
            g.setColorAt(0, c.sidebarTop);
            g.setColorAt(1, c.sidebarBottom);
            p.fillRect(viewport()->rect(), g);
        }
    }
    QListView::paintEvent(e);
    if (verticalScrollBarPolicy() == Qt::ScrollBarAlwaysOff && verticalScrollBar()->maximum() > 0) {
        const bool hoverNearEdge = underMouse() &&
                                   viewport()->mapFromGlobal(QCursor::pos()).x() >= viewport()->width() - 16;
        if (property("_overlay_scrolling").toBool() || hoverNearEdge) {
            QScrollBar *sb = verticalScrollBar();
            const qreal range = sb->maximum() + sb->pageStep();
            const qreal h = qMax<qreal>(28.0, viewport()->height() * (sb->pageStep() / qMax<qreal>(1.0, range)));
            const qreal maxY = qMax<qreal>(0.0, viewport()->height() - h - 4.0);
            const qreal y = 2.0 + maxY * (sb->value() / qMax<qreal>(1.0, sb->maximum()));
            QPainter p(viewport());
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(Theme::c().dark ? QColor(255, 255, 255, 115) : QColor(0, 0, 0, 100));
            p.drawRoundedRect(QRectF(viewport()->width() - 7.0, y, 4.5, h), 2.25, 2.25);
        }
    }
    if (m_dropLine >= 0) {
        QPainter p(viewport());
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor blue = Theme::c().listSel;
        p.setPen(QPen(blue, 2));
        p.drawLine(QPointF(14, m_dropLine), QPointF(viewport()->width() - 6, m_dropLine));
        p.setBrush(Theme::c().sidebarTop);
        p.drawEllipse(QPointF(10, m_dropLine), 3.5, 3.5);
    }
}

void Sidebar::changeEvent(QEvent *e)
{
    QListView::changeEvent(e);
    if (e->type() == QEvent::ActivationChange)
        viewport()->update();
}

QRect Sidebar::ejectRect(const QRect &row) const
{
    return QRect(row.right() - 27, row.y(), 22, row.height());
}

void Sidebar::eject(const QModelIndex &index)
{
    const QString device = index.data(DeviceRole).toString();
    if (!device.isEmpty()) {
        Volumes::instance().eject(device, window());
        return;
    }
    QProcess::startDetached(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-u"), index.data(PathRole).toString()});
    QTimer::singleShot(1500, this, &Sidebar::rebuildDevices);
}

void Sidebar::withFolder(const QModelIndex &index, std::function<void(const QString &)> then)
{
    const QString path = index.data(PathRole).toString();
    const QString device = index.data(DeviceRole).toString();
    if (!path.isEmpty() || device.isEmpty()) {
        then(path);
        return;
    }
    setCursor(Qt::BusyCursor);
    QPointer<Sidebar> self(this);
    Volumes::instance().mount(device, window(), [self, then](const QString &where) {
        if (!self)
            return;
        self->unsetCursor();
        if (!where.isEmpty())
            then(where);
    });
}

void Sidebar::activate(const QModelIndex &index)
{
    const int k = index.data(KindRole).toInt();
    const QString path = index.data(PathRole).toString();
    if (k == Tag)
        emit tagActivated(path);
    else if (k == Place)
        emit placeActivated(path);
    else if (k == Device)
        withFolder(index, [this](const QString &where) { emit placeActivated(where); });
}

static const char kFavoriteMime[] = "application/x-mavernix-favorite";

bool Sidebar::favoriteGap(const QPoint &pos, bool betweenOnly, QString *before, int *lineY) const
{
    QRect last;
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const QModelIndex i = m_model->index(r, 0);
        if (i.data(KindRole).toInt() != Place)
            continue;
        const QRect rect = visualRect(i);
        if (betweenOnly && pos.y() > rect.top() + 5 && pos.y() < rect.bottom() - 5 && rect.contains(pos))
            return false;
        if (pos.y() < rect.center().y()) {
            *before = i.data(PathRole).toString();
            *lineY = rect.top();
            return true;
        }
        last = rect;
    }
    if (last.isNull() || pos.y() > last.bottom() + 12)
        return false;
    before->clear();
    *lineY = last.bottom() + 1;
    return true;
}

void Sidebar::placeFavorite(const QString &path, const QString &before)
{
    QStringList f = favorites();
    f.removeAll(path);
    int at = before.isEmpty() ? f.size() : f.indexOf(before);
    if (at < 0)
        at = f.size();
    f.insert(at, path);
    saveFavorites(f);
}

void Sidebar::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton) || !m_pressed.isValid() || m_pressed.data(KindRole).toInt() != Place ||
        (e->pos() - m_pressPos).manhattanLength() < QApplication::startDragDistance())
        return;
    const QString path = m_pressed.data(PathRole).toString();
    const QRect row = visualRect(m_pressed);
    auto *md = new QMimeData;
    md->setData(QString::fromLatin1(kFavoriteMime), path.toUtf8());
    auto *drag = new QDrag(this);
    drag->setMimeData(md);
    drag->setPixmap(viewport()->grab(row));
    drag->setHotSpot(m_pressPos - row.topLeft());
    m_pressed = QModelIndex();
    m_selectedKey = m_keyBeforePress;
    selectionModel()->clearSelection();
    for (int r = 0; r < m_model->rowCount(); ++r)
        if (key(m_model->index(r, 0)) == m_selectedKey)
            selectionModel()->select(m_model->index(r, 0), QItemSelectionModel::ClearAndSelect);
    drag->exec(Qt::MoveAction);
}

void Sidebar::mousePressEvent(QMouseEvent *e)
{
    const QModelIndex i = indexAt(e->pos());
    m_pressed = i;
    m_pressPos = e->pos();
    m_keyBeforePress = m_selectedKey;
    if (i.isValid() && i.data(EjectRole).toBool() && ejectRect(visualRect(i)).contains(e->pos())) {
        eject(i);
        m_pressed = QModelIndex();
        return;
    }
    if (!i.isValid() || i.data(KindRole).toInt() == Header)
        return;
    if (e->button() == Qt::LeftButton) {
        selectionModel()->select(i, QItemSelectionModel::ClearAndSelect);
        m_selectedKey = key(i);
    }
}

void Sidebar::mouseReleaseEvent(QMouseEvent *e)
{
    const QModelIndex i = indexAt(e->pos());
    if (e->button() == Qt::LeftButton && i.isValid() && i == m_pressed)
        activate(i);
    else if (e->button() == Qt::MiddleButton && i.isValid() && i == m_pressed && i.data(KindRole).toInt() != Tag &&
             i.data(PathRole).toString() != QLatin1String(RecentsToken))
        withFolder(i, [this](const QString &where) { emit openInNewTab(where); });
    m_pressed = QModelIndex();
}

void Sidebar::contextMenuEvent(QContextMenuEvent *e)
{
    const QModelIndex i = indexAt(e->pos());
    if (!i.isValid())
        return;
    const int k = i.data(KindRole).toInt();
    const QString path = i.data(PathRole).toString();
    QMenu menu(this);
    if (k == Place || k == Device) {
        const QPersistentModelIndex pi(i);
        if (k == Device && path.isEmpty() && !i.data(DeviceRole).toString().isEmpty())
            menu.addAction(tr("Mount “%1”").arg(i.data().toString()), this, [this, pi] {
                withFolder(pi, [](const QString &) {});
            });
        if (path != QLatin1String(RecentsToken))
            menu.addAction(tr("Open in New Tab"), this, [this, pi] {
                withFolder(pi, [this](const QString &where) { emit openInNewTab(where); });
            });
        if (k == Place && SmartQuery::isSmartFolder(path))
            menu.addAction(tr("Edit Smart Folder…"), this, [this, path] {
                auto *dlg = new SmartFolderDialog(SmartQuery::load(path), QString(), window());
                dlg->setWindowTitle(tr("Edit Smart Folder"));
                dlg->setFile(path);
                connect(dlg, &SmartFolderDialog::saved, this, [path](const QString &, bool) { Sidebar::refreshAll(); });
                dlg->show();
            });
        if (k == Place)
            menu.addAction(tr("Remove from Sidebar"), this, [this, path] { removeFavorite(path); });
        if (i.data(EjectRole).toBool())
            menu.addAction(tr("Eject “%1”").arg(i.data().toString()), this, [this, pi] { eject(pi); });
    }
    if (!menu.isEmpty())
        menu.exec(e->globalPos());
}

static QStringList localPaths(const QMimeData *md)
{
    QStringList out;
    for (const QUrl &u : md->urls())
        if (u.isLocalFile())
            out << u.toLocalFile();
    return out;
}

void Sidebar::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasFormat(QString::fromLatin1(kFavoriteMime))) {
        e->acceptProposedAction();
        return;
    }
    if (localPaths(e->mimeData()).isEmpty())
        return e->ignore();
    e->acceptProposedAction();
}

void Sidebar::dragMoveEvent(QDragMoveEvent *e)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPoint pos = e->position().toPoint();
#else
    const QPoint pos = e->pos();
#endif
    auto showLine = [this](int y) {
        if (y != m_dropLine) {
            m_dropLine = y;
            viewport()->update();
        }
    };
    if (e->mimeData()->hasFormat(QString::fromLatin1(kFavoriteMime))) {
        int y;
        if (favoriteGap(pos, false, &m_dropBefore, &y)) {
            showLine(y);
            e->setDropAction(Qt::MoveAction);
            e->accept();
        } else {
            showLine(-1);
            e->ignore();
        }
        return;
    }
    const QStringList dragged = localPaths(e->mimeData());
    int y;
    if (!dragged.isEmpty() && QFileInfo(dragged.first()).isDir() && favoriteGap(pos, true, &m_dropBefore, &y)) {
        springAt(QModelIndex());
        setProperty("finderDropTarget", QString());
        showLine(y);
        e->setDropAction(Qt::LinkAction);
        e->accept();
        return;
    }
    showLine(-1);
    const QModelIndex i = indexAt(pos);
    springAt(i);
    const int k = i.data(KindRole).toInt();
    const QString path = i.data(PathRole).toString();
    QString target;
    if (i.isValid() && (k == Place || k == Device) && path != QLatin1String(RecentsToken) && QFileInfo(path).isDir() &&
        QFileInfo(path).isWritable())
        target = key(i);
    if (property("finderDropTarget").toString() != target) {
        setProperty("finderDropTarget", target);
        viewport()->update();
    }
    const bool folders = !localPaths(e->mimeData()).isEmpty() && QFileInfo(localPaths(e->mimeData()).first()).isDir();
    if (!target.isEmpty()) {
        e->setDropAction(FileOps::sameDevice(localPaths(e->mimeData()).first(), path) ? Qt::MoveAction : Qt::CopyAction);
        e->accept();
    } else if (folders && (!i.isValid() || k == Header || k == Place)) {
        e->setDropAction(Qt::LinkAction);
        e->accept();
    } else {
        e->ignore();
    }
}

void Sidebar::dragLeaveEvent(QDragLeaveEvent *)
{
    springAt(QModelIndex());
    m_dropLine = -1;
    setProperty("finderDropTarget", QString());
    viewport()->update();
}

void Sidebar::dropEvent(QDropEvent *e)
{
    springAt(QModelIndex());
    const QString target = property("finderDropTarget").toString();
    const bool gap = m_dropLine >= 0;
    m_dropLine = -1;
    setProperty("finderDropTarget", QString());
    viewport()->update();
    if (e->mimeData()->hasFormat(QString::fromLatin1(kFavoriteMime))) {
        if (gap)
            placeFavorite(QString::fromUtf8(e->mimeData()->data(QString::fromLatin1(kFavoriteMime))), m_dropBefore);
        e->setDropAction(Qt::MoveAction);
        e->accept();
        return;
    }
    const QStringList paths = localPaths(e->mimeData());
    if (gap) {
        QString before = m_dropBefore;
        for (int n = paths.size() - 1; n >= 0; --n)
            if (QFileInfo(paths[n]).isDir()) {
                placeFavorite(paths[n], before);
                before = paths[n];
            }
        e->setDropAction(Qt::LinkAction);
        e->accept();
        return;
    }
    if (paths.isEmpty())
        return;
    if (!target.isEmpty()) {
        const QString dir = target.mid(target.indexOf(QLatin1Char(':')) + 1);
        const bool move = FileOps::sameDevice(paths.first(), dir);
        e->setDropAction(move ? Qt::MoveAction : Qt::CopyAction);
        e->accept();
        emit dropped(paths, dir, move);
        return;
    }
    for (const QString &p : paths)
        if (QFileInfo(p).isDir())
            addFavorite(p);
    e->setDropAction(Qt::LinkAction);
    e->accept();
}
