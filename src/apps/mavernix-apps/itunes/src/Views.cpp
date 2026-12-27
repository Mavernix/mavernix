#include "Views.h"
#include "Library.h"
#include "Player.h"

#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLocale>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QSettings>
#include <QSlider>
#include <QStandardItemModel>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using namespace Aqua;

static const int RatingRole = Qt::UserRole + 2;

TrackModel::TrackModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    QSettings s;
    m_sortColumn = s.value(QStringLiteral("SortColumn"), int(Artist)).toInt();
    m_order = Qt::SortOrder(s.value(QStringLiteral("SortOrder"), int(Qt::AscendingOrder)).toInt());
    connect(&Library::instance(), &Library::trackChanged, this, [this](int id) {
        const int r = rowOf(id);
        if (r >= 0)
            emit dataChanged(index(r, 0), index(r, ColumnCount - 1));
    });
    connect(&Player::instance(), &Player::currentChanged, this, [this] {
        if (!m_disp.isEmpty())
            emit dataChanged(index(0, Playing), index(int(m_disp.size()) - 1, Playing));
    });
}

QString TrackModel::columnName(int c)
{
    switch (c) {
    case Name: return tr("Name");
    case Time: return tr("Time");
    case Artist: return tr("Artist");
    case Album: return tr("Album");
    case Genre: return tr("Genre");
    case Rating: return tr("Rating");
    case Plays: return tr("Plays");
    case Year: return tr("Year");
    case TrackNo: return tr("Track #");
    case Composer: return tr("Composer");
    case Added: return tr("Date Added");
    case LastPlayed: return tr("Last Played");
    case Kind: return tr("Kind");
    case BitRate: return tr("Bit Rate");
    case Size: return tr("Size");
    case AlbumArt: return tr("Album by Artist");
    }
    return QString();
}

void TrackModel::setSource(const QVector<int> &ids, bool ordered)
{
    m_source = ids;
    m_ordered = ordered;
    if (ordered)
        m_sortColumn = -1;
    else if (m_sortColumn < 0)
        m_sortColumn = Artist;
    rebuild();
}

void TrackModel::setFilter(const QString &text)
{
    m_filter = text.trimmed();
    rebuild();
}

void TrackModel::setAlbumMode(bool on)
{
    m_albumMode = on;
    rebuild();
}

static QString sortKey(const QString &s)
{
    QString k = s.toLower();
    if (k.startsWith(QLatin1String("the ")))
        k = k.mid(4);
    return k;
}

void TrackModel::rebuild()
{
    beginResetModel();
    const Library &lib = Library::instance();
    m_rows.clear();
    const QStringList words = m_filter.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (int id : m_source) {
        const Track *t = lib.track(id);
        if (!t)
            continue;
        bool ok = true;
        for (const QString &w : words) {
            const bool hit = m_field == 1   ? t->artist.contains(w, Qt::CaseInsensitive) || t->albumArtist.contains(w, Qt::CaseInsensitive)
                             : m_field == 2 ? t->album.contains(w, Qt::CaseInsensitive)
                             : m_field == 3 ? t->composer.contains(w, Qt::CaseInsensitive)
                             : m_field == 4 ? t->displayTitle().contains(w, Qt::CaseInsensitive)
                                            : t->displayTitle().contains(w, Qt::CaseInsensitive) || t->artist.contains(w, Qt::CaseInsensitive)
                                                  || t->album.contains(w, Qt::CaseInsensitive) || t->composer.contains(w, Qt::CaseInsensitive)
                                                  || t->albumArtist.contains(w, Qt::CaseInsensitive) || t->genre.contains(w, Qt::CaseInsensitive);
            if (!hit) {
                ok = false;
                break;
            }
        }
        if (ok)
            m_rows << id;
    }
    auto byAlbum = [&lib](int a, int b) {
        const Track &x = *lib.track(a), &y = *lib.track(b);
        const int c1 = sortKey(x.album).localeAwareCompare(sortKey(y.album));
        if (c1)
            return c1 < 0;
        if (x.discNo != y.discNo)
            return x.discNo < y.discNo;
        if (x.trackNo != y.trackNo)
            return x.trackNo < y.trackNo;
        return x.displayTitle().localeAwareCompare(y.displayTitle()) < 0;
    };
    auto byArtist = [&lib, byAlbum](int a, int b) {
        const int c = sortKey(lib.track(a)->displayArtist()).localeAwareCompare(sortKey(lib.track(b)->displayArtist()));
        return c ? c < 0 : byAlbum(a, b);
    };
    if (m_albumMode) {
        std::stable_sort(m_rows.begin(), m_rows.end(), byArtist);
        if (m_order == Qt::DescendingOrder && m_sortColumn == Artist)
            std::reverse(m_rows.begin(), m_rows.end());
    } else if (m_sortColumn >= 0) {
        const int col = m_sortColumn;
        auto less = [&](int a, int b) {
            const Track &x = *lib.track(a), &y = *lib.track(b);
            auto cmp = [](const QString &p, const QString &q) { return sortKey(p).localeAwareCompare(sortKey(q)); };
            int c = 0;
            switch (col) {
            case Name: c = cmp(x.displayTitle(), y.displayTitle()); break;
            case Time: c = x.duration < y.duration ? -1 : x.duration > y.duration; break;
            case Artist: return byArtist(a, b);
            case Album: return byAlbum(a, b);
            case Genre: c = cmp(x.genre, y.genre); break;
            case Rating: c = x.rating - y.rating; break;
            case Plays: c = x.plays - y.plays; break;
            case Year: c = x.year - y.year; break;
            case TrackNo: c = x.trackNo - y.trackNo; break;
            case Composer: c = cmp(x.composer, y.composer); break;
            case Added: c = x.added < y.added ? -1 : x.added > y.added; break;
            case LastPlayed: c = x.lastPlayed < y.lastPlayed ? -1 : x.lastPlayed > y.lastPlayed; break;
            case Kind: c = x.kind().localeAwareCompare(y.kind()); break;
            case BitRate: c = x.bitrate - y.bitrate; break;
            case Size: c = x.size < y.size ? -1 : x.size > y.size; break;
            default: break;
            }
            return c ? c < 0 : byArtist(a, b);
        };
        std::stable_sort(m_rows.begin(), m_rows.end(), less);
        if (m_order == Qt::DescendingOrder)
            std::reverse(m_rows.begin(), m_rows.end());
    }
    m_disp.clear();
    m_spans.clear();
    for (int i = 0; i < m_rows.size();) {
        const QString key = lib.track(m_rows[i])->albumKey();
        int j = i + 1;
        while (j < m_rows.size() && lib.track(m_rows[j])->albumKey() == key)
            ++j;
        const int start = int(m_disp.size());
        for (int k = i; k < j; ++k)
            m_disp << m_rows[k];
        if (m_albumMode)
            while (m_disp.size() - start < m_minRows)
                m_disp << 0;
        const int n = int(m_disp.size()) - start;
        for (int k = 0; k < n; ++k)
            m_spans << qMakePair(start, n);
        i = j;
    }
    endResetModel();
}

void TrackModel::setMinAlbumRows(int n)
{
    if (n == m_minRows)
        return;
    m_minRows = n;
    if (m_albumMode)
        rebuild();
}

QPair<int, int> TrackModel::albumSpan(int row) const
{
    return m_spans.value(row, qMakePair(row, 1));
}

int TrackModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_disp.size());
}

int TrackModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

static QString duration(qint64 ms)
{
    if (ms <= 0)
        return QString();
    const qint64 s = (ms + 500) / 1000;
    if (s >= 3600)
        return QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QVariant TrackModel::data(const QModelIndex &idx, int role) const
{
    const Track *t = Library::instance().track(m_disp.value(idx.row()));
    if (!t)
        return QVariant();
    const int c = idx.column();
    if (role == IdRole)
        return t->id;
    if (role == RatingRole)
        return t->rating;
    if (role == Qt::CheckStateRole && c == Name)
        return t->checked ? Qt::Checked : Qt::Unchecked;
    if (role == Qt::TextAlignmentRole) {
        if (c == Time || c == Plays || c == BitRate || c == Size || c == Year || c == TrackNo)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        return int(Qt::AlignLeft | Qt::AlignVCenter);
    }
    if (role == Qt::ForegroundRole && !t->checked)
        return QColor(Theme::c().secondaryText);
    if (role != Qt::DisplayRole && role != Qt::ToolTipRole)
        return QVariant();
    const QLocale l;
    switch (c) {
    case Name: return t->displayTitle();
    case Time: return duration(t->duration);
    case Artist: return t->artist;
    case Album: return t->album;
    case Genre: return t->genre;
    case Plays: return t->plays ? QString::number(t->plays) : QString();
    case Year: return t->year ? QString::number(t->year) : QString();
    case TrackNo:
        return t->trackNo ? (t->trackCount ? tr("%1 of %2").arg(t->trackNo).arg(t->trackCount) : QString::number(t->trackNo)) : QString();
    case Composer: return t->composer;
    case Added: return t->added.isValid() ? l.toString(t->added, QLocale::ShortFormat) : QString();
    case LastPlayed: return t->lastPlayed.isValid() ? l.toString(t->lastPlayed, QLocale::ShortFormat) : QString();
    case Kind: return t->kind();
    case BitRate: return t->bitrate ? tr("%1 kbps").arg(t->bitrate) : QString();
    case Size: return l.formattedDataSize(t->size, 1, QLocale::DataSizeTraditionalFormat);
    default: return QVariant();
    }
}

bool TrackModel::setData(const QModelIndex &idx, const QVariant &value, int role)
{
    if (role == Qt::CheckStateRole && idx.column() == Name) {
        Library::instance().setChecked(m_disp.value(idx.row()), value.toInt() == Qt::Checked);
        return true;
    }
    return false;
}

QVariant TrackModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal)
        return QVariant();
    if (role == Qt::DisplayRole)
        return section == Playing ? QString() : columnName(section);
    if (role == Qt::TextAlignmentRole && (section == Time || section == Plays || section == BitRate || section == Size))
        return int(Qt::AlignRight | Qt::AlignVCenter);
    return QVariant();
}

Qt::ItemFlags TrackModel::flags(const QModelIndex &idx) const
{
    if (!m_disp.value(idx.row()))
        return Qt::ItemIsEnabled;
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
    if (idx.column() == Name)
        f |= Qt::ItemIsUserCheckable;
    return f;
}

void TrackModel::sort(int column, Qt::SortOrder order)
{
    if (column == Playing || column == AlbumArt)
        return;
    m_sortColumn = column;
    m_order = order;
    if (!m_ordered) {
        QSettings s;
        s.setValue(QStringLiteral("SortColumn"), column);
        s.setValue(QStringLiteral("SortOrder"), int(order));
    }
    rebuild();
}

QStringList TrackModel::mimeTypes() const
{
    return {QStringLiteral("application/x-mavernix-itunes-tracks"), QStringLiteral("text/uri-list")};
}

QMimeData *TrackModel::mimeData(const QModelIndexList &indexes) const
{
    auto *md = new QMimeData;
    QStringList ids;
    QList<QUrl> urls;
    QSet<int> seen;
    for (const QModelIndex &i : indexes) {
        const int id = m_disp.value(i.row());
        if (!id || seen.contains(id))
            continue;
        seen.insert(id);
        ids << QString::number(id);
        if (const Track *t = Library::instance().track(id))
            urls << QUrl::fromLocalFile(t->path);
    }
    md->setData(QStringLiteral("application/x-mavernix-itunes-tracks"), ids.join(QLatin1Char(',')).toLatin1());
    md->setUrls(urls);
    return md;
}

static void speakerGlyph(QPainter &p, const QRectF &r, const QColor &c, bool playing)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF at(r.center().x() - 5, r.center().y());
    QPainterPath s;
    s.moveTo(at.x(), at.y() - 2);
    s.lineTo(at.x() + 2.5, at.y() - 2);
    s.lineTo(at.x() + 5.5, at.y() - 4.5);
    s.lineTo(at.x() + 5.5, at.y() + 4.5);
    s.lineTo(at.x() + 2.5, at.y() + 2);
    s.lineTo(at.x(), at.y() + 2);
    s.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(s);
    p.setPen(QPen(c, 1, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < (playing ? 3 : 1); ++i) {
        const qreal rr = 2.5 + i * 2.3;
        p.drawArc(QRectF(at.x() + 6 - rr, at.y() - rr, 2 * rr, 2 * rr), -55 * 16, 110 * 16);
    }
    p.restore();
}

static void stars(QPainter &p, const QRectF &r, int rating, const QColor &c, bool dots)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const int n = rating / 20;
    for (int i = 0; i < 5; ++i) {
        const QPointF ctr(r.left() + 7 + i * 11, r.center().y());
        if (i < n) {
            QPainterPath star;
            for (int k = 0; k < 10; ++k) {
                const qreal rad = k % 2 ? 2.2 : 5;
                const qreal a = -M_PI / 2 + k * M_PI / 5;
                const QPointF pt = ctr + QPointF(std::cos(a) * rad, std::sin(a) * rad);
                if (k == 0)
                    star.moveTo(pt);
                else
                    star.lineTo(pt);
            }
            star.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(star);
        } else if (dots) {
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(ctr, 1.2, 1.2);
        }
    }
    p.restore();
}

void TrackDelegate::paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const
{
    QStyleOptionViewItem o(opt);
    initStyleOption(&o, idx);
    o.state &= ~QStyle::State_HasFocus;
    const bool sel = o.state & QStyle::State_Selected;
    const bool active = o.state & QStyle::State_Active;
    const QColor fg = sel && active ? Theme::c().listSelText : Theme::c().listText;
    const int c = idx.column();
    const auto *model = qobject_cast<const TrackModel *>(idx.model());

    if (c == TrackModel::AlbumArt && model) {
        const QPair<int, int> span = model->albumSpan(idx.row());
        p->save();
        p->setClipRect(o.rect);
        p->fillRect(o.rect, Theme::c().listBase);
        const int rowH = o.rect.height();
        const QRect block(o.rect.left(), o.rect.top() - (idx.row() - span.first) * rowH, o.rect.width(), span.second * rowH);
        if (const Track *t = Library::instance().track(model->idAt(span.first))) {
            const int size = qMin(block.width() - 16, block.height() - 16 - 44);
            if (size > 8) {
                const QRect art(block.left() + (block.width() - size) / 2, block.top() + 8, size, size);
                p->drawPixmap(art, Library::instance().artwork(*t, int(size * p->device()->devicePixelRatioF())));
                p->setPen(QColor(0, 0, 0, 60));
                p->drawRect(art.adjusted(0, 0, -1, -1));
                const QRect cap(block.left() + 4, art.bottom() + 5, block.width() - 8, 15);
                QFont bold = o.font;
                bold.setBold(true);
                p->setFont(bold);
                p->setPen(Theme::c().listText);
                const QString album = t->album.isEmpty() ? tr("Unknown Album") : t->album;
                p->drawText(cap, Qt::AlignHCenter | Qt::AlignVCenter, QFontMetrics(bold).elidedText(album, Qt::ElideRight, cap.width()));
                p->setFont(o.font);
                p->setPen(Theme::dark() ? QColor(160, 160, 160) : QColor(110, 110, 110));
                const QString artist = !t->albumArtist.isEmpty() ? t->albumArtist : (t->artist.isEmpty() ? tr("Unknown Artist") : t->artist);
                p->drawText(cap.translated(0, 14), Qt::AlignHCenter | Qt::AlignVCenter, o.fontMetrics.elidedText(artist, Qt::ElideRight, cap.width()));
                p->setPen(Qt::NoPen);
                p->setBrush(Theme::dark() ? QColor(120, 120, 120) : QColor(170, 170, 170));
                const qreal cy = cap.top() + 33;
                for (int k = 0; k < 5; ++k)
                    p->drawEllipse(QPointF(block.left() + block.width() / 2.0 + (k - 2) * 10, cy), 1.2, 1.2);
            }
        }
        p->restore();
        return;
    }
    if (model && !model->idAt(idx.row())) {
        o.state &= ~QStyle::State_Selected;
        QStyle *style = o.widget ? o.widget->style() : QApplication::style();
        style->drawPrimitive(QStyle::PE_PanelItemViewItem, &o, p, o.widget);
        return;
    }
    QStyle *style = o.widget ? o.widget->style() : QApplication::style();
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &o, p, o.widget);
    if (c == TrackModel::Playing) {
        if (Player::instance().current() == idx.data(TrackModel::IdRole).toInt())
            speakerGlyph(*p, o.rect, sel && active ? fg : (Theme::dark() ? QColor(150, 180, 230) : QColor(30, 30, 30)), Player::instance().isPlaying());
        else if (model) {
            const int n = model->albumMode() ? idx.row() - model->albumSpan(idx.row()).first + 1 : idx.row() + 1;
            p->setFont(o.font);
            p->setPen(sel && active ? fg : (Theme::dark() ? QColor(170, 170, 170) : QColor(60, 60, 60)));
            p->drawText(o.rect.adjusted(2, 0, -6, 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(n));
        }
        return;
    }
    if (c == TrackModel::Rating) {
        const bool hover = o.state & QStyle::State_MouseOver;
        stars(*p, QRectF(o.rect).adjusted(2, 0, 0, 0), idx.data(RatingRole).toInt(), sel && active ? fg : Theme::c().listText, sel || hover);
        return;
    }
    QRect textRect = o.rect.adjusted(4, 0, -4, 0);
    if (c == TrackModel::Name) {
        const QRectF box(o.rect.left() + 4.5, o.rect.center().y() - 4.5, 9, 9);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        QLinearGradient bg(box.topLeft(), box.bottomLeft());
        bg.setColorAt(0, Theme::dark() ? QColor(90, 90, 90) : QColor(255, 255, 255));
        bg.setColorAt(1, Theme::dark() ? QColor(60, 60, 60) : QColor(222, 222, 222));
        p->setBrush(bg);
        p->setPen(QPen(sel && active ? QColor(30, 60, 120) : (Theme::dark() ? QColor(30, 30, 30) : QColor(120, 120, 120)), 1));
        p->drawRoundedRect(box, 1.5, 1.5);
        if (idx.data(Qt::CheckStateRole).toInt() == Qt::Checked) {
            QPainterPath tick;
            tick.moveTo(box.left() + 2, box.center().y());
            tick.lineTo(box.left() + 4, box.bottom() - 2);
            tick.lineTo(box.right() - 1.5, box.top() + 1.5);
            p->setBrush(Qt::NoBrush);
            p->setPen(QPen(Theme::dark() ? QColor(230, 230, 230) : QColor(25, 25, 25), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawPath(tick);
        }
        p->restore();
        textRect.setLeft(o.rect.left() + 18);
    }
    p->setFont(o.font);
    QColor col = fg;
    if (!(sel && active)) {
        const QVariant f = idx.data(Qt::ForegroundRole);
        if (f.isValid())
            col = f.value<QColor>();
    }
    p->setPen(col);
    p->drawText(textRect, idx.data(Qt::TextAlignmentRole).toInt(), o.fontMetrics.elidedText(o.text, Qt::ElideRight, textRect.width()));
}

QSize TrackDelegate::sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const
{
    QSize s = QStyledItemDelegate::sizeHint(opt, idx);
    s.setHeight(18);
    return s;
}

bool TrackDelegate::editorEvent(QEvent *e, QAbstractItemModel *model, const QStyleOptionViewItem &opt, const QModelIndex &idx)
{
    if (e->type() != QEvent::MouseButtonPress)
        return false;
    auto *me = static_cast<QMouseEvent *>(e);
    if (me->button() != Qt::LeftButton)
        return false;
    const int id = idx.data(TrackModel::IdRole).toInt();
    if (idx.column() == TrackModel::Rating) {
        const qreal x = me->position().x() - opt.rect.left() - 2;
        const int n = x < 3 ? 0 : qBound(1, int(x / 11) + 1, 5);
        Library::instance().setRating(id, n * 20);
        return false;
    }
    if (idx.column() == TrackModel::Name && me->position().x() < opt.rect.left() + 17) {
        model->setData(idx, idx.data(Qt::CheckStateRole).toInt() == Qt::Checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
        return true;
    }
    return false;
}

TrackView::TrackView(TrackModel *model, QWidget *parent)
    : QTreeView(parent)
    , m_model(model)
{
    setModel(model);
    setItemDelegate(new TrackDelegate(this));
    setRootIsDecorated(false);
    setUniformRowHeights(true);
    setAlternatingRowColors(true);
    setFrameShape(QFrame::NoFrame);
    setSelectionMode(ExtendedSelection);
    setSelectionBehavior(SelectRows);
    setDragEnabled(true);
    setDragDropMode(DragOnly);
    setSortingEnabled(true);
    setMouseTracking(true);
    setAllColumnsShowFocus(true);
    setFont(Theme::font(11));
    setEditTriggers(NoEditTriggers);
    header()->setSectionsMovable(true);
    header()->setStretchLastSection(true);
    header()->setSortIndicatorShown(true);
    header()->setSectionResizeMode(TrackModel::Playing, QHeaderView::Fixed);
    header()->resizeSection(TrackModel::Playing, 34);
    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    const int widths[] = {34, 230, 50, 160, 170, 90, 70, 44, 50, 70, 130, 130, 130, 120, 70, 70, 150};
    for (int i = 0; i < TrackModel::ColumnCount; ++i)
        header()->resizeSection(i, widths[i]);
    for (int i = TrackModel::Year; i < TrackModel::ColumnCount; ++i)
        setColumnHidden(i, true);
    header()->moveSection(header()->visualIndex(TrackModel::AlbumArt), 0);
    connect(header(), &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QMenu menu(this);
        for (int i = TrackModel::Name + 1; i < TrackModel::AlbumArt; ++i) {
            QAction *a = menu.addAction(TrackModel::columnName(i));
            a->setCheckable(true);
            a->setChecked(!isColumnHidden(i));
            connect(a, &QAction::toggled, this, [this, i](bool on) { setColumnHidden(i, !on); });
        }
        menu.exec(header()->mapToGlobal(pos));
    });
    connect(header(), &QHeaderView::sectionResized, this, [this](int section, int, int w) {
        if (section == TrackModel::AlbumArt)
            m_model->setMinAlbumRows(qMax(2, (w + 17 + 44) / 18));
    });
    connect(this, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &idx) {
        if (!idx.data(TrackModel::IdRole).toInt())
            return;
        if (idx.column() != TrackModel::Rating && idx.column() != TrackModel::AlbumArt)
            emit activatedId(idx.data(TrackModel::IdRole).toInt());
    });
    if (model->sortColumn() >= 0)
        header()->setSortIndicator(model->sortColumn(), model->sortOrder());
}

void TrackView::drawRow(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const
{
    QTreeView::drawRow(p, opt, idx);
    if (!m_model->albumMode())
        return;
    const QPair<int, int> span = m_model->albumSpan(idx.row());
    if (idx.row() == span.first + span.second - 1)
        p->fillRect(QRect(opt.rect.left(), opt.rect.bottom(), viewport()->width(), 1), Theme::c().grid.isValid() ? Theme::c().grid : QColor(200, 200, 200));
}

void TrackView::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && currentIndex().isValid()) {
        emit activatedId(currentIndex().data(TrackModel::IdRole).toInt());
        return;
    }
    QTreeView::keyPressEvent(e);
}

QVector<int> TrackView::selectedIds() const
{
    QVector<int> out;
    QModelIndexList rows = selectionModel()->selectedRows(TrackModel::Name);
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
    for (const QModelIndex &i : rows)
        out << i.data(TrackModel::IdRole).toInt();
    return out;
}

void TrackView::selectId(int id, bool scroll)
{
    const int r = m_model->rowOf(id);
    if (r < 0)
        return;
    const QModelIndex idx = m_model->index(r, TrackModel::Name);
    selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    if (scroll)
        scrollTo(idx, PositionAtCenter);
}

void TrackView::saveColumns(const QString &key) const
{
    QSettings().setValue(key, header()->saveState());
}

void TrackView::restoreColumns(const QString &key)
{
    header()->restoreState(QSettings().value(key).toByteArray());
    setColumnHidden(TrackModel::AlbumArt, !m_model->albumMode());
}

static const int IdsRole = Qt::UserRole + 10;
static const int SubtitleRole = Qt::UserRole + 11;
static const int FirstRole = Qt::UserRole + 12;

class GridDelegate : public QStyledItemDelegate {
public:
    QSlider *size = nullptr;
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        const int s = size->value();
        if (Theme::mojave())
            return QSize(s + 56, s + 58);
        return QSize(s + 28, s + 52);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const int s = size->value();
        const QRect cell = opt.rect;
        const bool v11 = Theme::mavericks() && !Theme::mojave();
        const bool v12 = Theme::mojave();
        const QRect art(cell.left() + (cell.width() - s) / 2, cell.top() + (v12 ? 0 : v11 ? 3 : 10), s, s);
        const Track *t = Library::instance().track(idx.data(FirstRole).toInt());
        p->setPen(Qt::NoPen);
        for (int i = 3; i > 0; --i) {
            p->setBrush(QColor(0, 0, 0, 18));
            p->drawRect(art.adjusted(-i + 1, -i + 2, i - 1, i));
        }
        if (t)
            p->drawPixmap(art, Library::instance().artwork(*t, s * 2));
        const bool sel = opt.state & QStyle::State_Selected;
        if (sel) {
            p->setPen(QPen(Theme::dark() ? QColor(120, 160, 230) : QColor(56, 117, 215), 3));
            p->setBrush(Qt::NoBrush);
            p->drawRoundedRect(QRectF(art).adjusted(-2.5, -2.5, 2.5, 2.5), 2, 2);
        }
        const bool mav = Theme::mavericks();
        const QRect t1 = mav ? QRect(art.left(), art.bottom() + 5, s, 16) : QRect(cell.left() + 4, art.bottom() + 6, cell.width() - 8, 15);
        const Qt::Alignment al = (mav ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignTop;
        p->setFont(Theme::font(v12 ? 13 : mav ? 12 : 11, !mav));
        p->setPen(Theme::c().listText);
        p->drawText(v12 ? t1.translated(0, 3) : t1, al, QFontMetrics(p->font()).elidedText(idx.data().toString(), Qt::ElideRight, t1.width()));
        p->setFont(Theme::font(v12 ? 13 : 11));
        p->setPen(Theme::c().secondaryText);
        p->drawText(t1.translated(0, v12 ? 20 : mav ? 15 : 14), al,
                    QFontMetrics(p->font()).elidedText(idx.data(SubtitleRole).toString(), Qt::ElideRight, t1.width()));
        p->restore();
    }
};

GridView::GridView(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *bar = m_bar = new QWidget;
    bar->setFixedHeight(24);
    bar->setAutoFillBackground(true);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(8, 1, 10, 1);
    m_groups = new Segmented(Segmented::SelectOne, Segmented::SmallSquare);
    m_groups->addSegment(tr("Albums"), 64);
    m_groups->addSegment(tr("Artists"), 64);
    m_groups->addSegment(tr("Genres"), 64);
    m_groups->addSegment(tr("Composers"), 74);
    m_groups->setSelected(0);
    m_size = new QSlider(Qt::Horizontal);
    m_size->setRange(80, 240);
    m_size->setFixedWidth(100);
    const bool v11 = Theme::mavericks() && !Theme::mojave();
    m_size->setValue(QSettings().value(QStringLiteral("GridSize"), v11 ? 158 : Theme::mojave() ? 188 : 128).toInt());
    bl->addStretch();
    bl->addWidget(m_groups);
    bl->addStretch();
    bl->addWidget(m_size);
    v->addWidget(bar);
    auto *line = new QWidget;
    line->setFixedHeight(1);
    line->setAutoFillBackground(true);
    QPalette lp = line->palette();
    lp.setColor(QPalette::Window, Theme::c().headerLine);
    line->setPalette(lp);
    v->addWidget(line);

    m_model = new QStandardItemModel(this);
    m_view = new QListView;
    m_view->setModel(m_model);
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setMovement(QListView::Static);
    m_view->setUniformItemSizes(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setSpacing(Theme::mojave() ? 13 : 6);
    if (v11 && !Theme::dark()) {
        QPalette vp = m_view->palette();
        vp.setColor(QPalette::Base, QColor(249, 248, 249));
        m_view->setPalette(vp);
    }
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto *d = new GridDelegate(m_view);
    d->size = m_size;
    m_view->setItemDelegate(d);
    v->addWidget(m_view, 1);

    auto paintBar = [bar, line] {
        QPalette p = bar->palette();
        QLinearGradient g(0, 0, 0, 24);
        g.setColorAt(0, Theme::c().headerTop);
        g.setColorAt(1, Theme::c().headerBottom);
        p.setBrush(QPalette::Window, g);
        bar->setPalette(p);
        QPalette lp = line->palette();
        lp.setColor(QPalette::Window, Theme::c().headerLine);
        line->setPalette(lp);
    };
    paintBar();
    connect(&Theme::instance(), &Theme::changed, this, paintBar);
    connect(m_groups, &Segmented::clicked, this, [this](int s) {
        m_group = Group(s);
        rebuild();
    });
    connect(m_size, &QSlider::valueChanged, this, [this](int s) {
        QSettings().setValue(QStringLiteral("GridSize"), s);
        m_view->doItemsLayout();
    });
    connect(m_view, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &idx) {
        QVector<int> ids;
        for (const QVariant &v2 : idx.data(IdsRole).toList())
            ids << v2.toInt();
        emit play(ids);
    });
    connect(m_view, &QAbstractItemView::clicked, this, [this](const QModelIndex &idx) {
        QVector<int> ids;
        for (const QVariant &v2 : idx.data(IdsRole).toList())
            ids << v2.toInt();
        emit albumClicked(ids);
    });
}

void GridView::setNewestFirst(bool on)
{
    if (on == m_newest)
        return;
    m_newest = on;
    rebuild();
}

void GridView::setGroup(Group g)
{
    if (g == m_group)
        return;
    m_group = g;
    m_groups->setSelected(int(g));
    rebuild();
}

void GridView::setBarVisible(bool on)
{
    m_bar->setVisible(on);
    if (QWidget *line = m_bar->parentWidget()->layout()->itemAt(1)->widget())
        line->setVisible(on);
}

AlbumPanel::AlbumPanel(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(330);
    connect(&Player::instance(), &Player::currentChanged, this, qOverload<>(&QWidget::update));
}

void AlbumPanel::setAlbum(const QVector<int> &ids)
{
    const Library &lib = Library::instance();
    m_ids = ids;
    std::stable_sort(m_ids.begin(), m_ids.end(), [&lib](int a, int b) {
        const Track *x = lib.track(a), *y = lib.track(b);
        if (!x || !y)
            return false;
        if (x->discNo != y->discNo)
            return x->discNo < y->discNo;
        return x->trackNo < y->trackNo;
    });
    m_selected = -1;
    update();
}

static QString minutes(qint64 ms)
{
    const qint64 s = ms / 1000;
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

void AlbumPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool lt = m_light && !Theme::dark();
    const QColor ground = lt ? QColor(243, 243, 243) : QColor(30, 30, 30);
    const QColor groundClear(ground.red(), ground.green(), ground.blue(), 0);
    const QColor ink = lt ? QColor(20, 20, 20) : QColor(236, 236, 236);
    const QColor soft = lt ? QColor(110, 110, 110) : QColor(140, 140, 140);
    const QColor ctrl = lt ? QColor(70, 70, 70) : QColor(200, 200, 200);
    const QColor nameInk = lt ? QColor(20, 20, 20) : QColor(232, 232, 232);
    const QColor numInk = lt ? QColor(120, 120, 120) : QColor(130, 130, 130);
    p.fillRect(rect(), ground);
    if (lt)
        p.fillRect(QRect(0, 0, width(), 1), QColor(160, 160, 160));
    const Library &lib = Library::instance();
    const Track *first = m_ids.isEmpty() ? nullptr : lib.track(m_ids.first());
    if (!first)
        return;
    const int side = height() - 50;
    const QRect art(width() - side - 50, 30, side, side);
    p.drawPixmap(art, Library::instance().artwork(*first, side * 2));
    QLinearGradient fade(art.left(), 0, art.left() + side / 3.0, 0);
    fade.setColorAt(0, ground);
    fade.setColorAt(1, groundClear);
    p.fillRect(art.adjusted(-1, 0, 0, 0), fade);
    QLinearGradient fadeDown(0, art.bottom() - side / 4.0, 0, art.bottom() + 1);
    fadeDown.setColorAt(0, groundClear);
    fadeDown.setColorAt(1, ground);
    p.fillRect(art.adjusted(-1, 0, 0, 1), fadeDown);

    m_close = QRectF(14, 12, 17, 17);
    p.setPen(Qt::NoPen);
    p.setBrush(lt ? QColor(150, 150, 150) : QColor(220, 220, 220));
    p.drawEllipse(m_close);
    p.setPen(QPen(ground, 1.8));
    const QPointF c = m_close.center();
    p.drawLine(c + QPointF(-3.5, -3.5), c + QPointF(3.5, 3.5));
    p.drawLine(c + QPointF(3.5, -3.5), c + QPointF(-3.5, 3.5));

    QFont tf = Theme::font(20);
    p.setFont(tf);
    p.setPen(ink);
    const QString title = first->album.isEmpty() ? tr("Unknown Album") : first->album;
    const int tw = qMin(QFontMetrics(tf).horizontalAdvance(title), art.left() - 200);
    p.drawText(QRect(46, 30, tw + 12, 28), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(tf).elidedText(title, Qt::ElideRight, tw + 8));
    qreal x = 46 + tw + 18;
    m_play = QRectF(x, 36, 14, 16);
    p.setPen(Qt::NoPen);
    p.setBrush(ctrl);
    p.drawPolygon(QPolygonF{QPointF(x + 2, 38), QPointF(x + 13, 44), QPointF(x + 2, 50)});
    x += 22;
    m_shuffle = QRectF(x, 36, 20, 16);
    QPen sp(ctrl, 1.5);
    p.setPen(sp);
    p.setBrush(Qt::NoBrush);
    QPainterPath a, b;
    a.moveTo(x, 40);
    a.cubicTo(x + 8, 40, x + 9, 49, x + 17, 49);
    b.moveTo(x, 49);
    b.cubicTo(x + 8, 49, x + 9, 40, x + 17, 40);
    p.drawPath(a);
    p.drawPath(b);
    p.setPen(Qt::NoPen);
    p.setBrush(ctrl);
    p.drawPolygon(QPolygonF{QPointF(x + 16, 37), QPointF(x + 20, 40), QPointF(x + 16, 43)});
    p.drawPolygon(QPolygonF{QPointF(x + 16, 46), QPointF(x + 20, 49), QPointF(x + 16, 52)});
    QString sub = first->displayArtist();
    if (first->year > 0)
        sub += QStringLiteral(" (%1)").arg(first->year);
    p.setFont(Theme::font(14));
    p.setPen(soft);
    p.drawText(QRect(46, 58, art.left() - 60, 18), Qt::AlignLeft | Qt::AlignVCenter, sub);

    m_rows.clear();
    const int perCol = qMax(6, int((m_ids.size() + 1) / 2));
    const int colW = (art.left() - 46 - 40) / 2;
    const int playing = Player::instance().current();
    QFont rf = Theme::font(13);
    for (int i = 0; i < m_ids.size(); ++i) {
        const Track *t = lib.track(m_ids[i]);
        if (!t)
            continue;
        const int col = m_ids.size() > 6 ? i / perCol : 0;
        const int row = m_ids.size() > 6 ? i % perCol : i;
        const QRectF r(32 + col * (colW + 40), 92 + row * 23, colW + 14, 23);
        m_rows << r;
        if (i == m_selected) {
            p.setPen(Qt::NoPen);
            p.setBrush(lt ? QColor(56, 117, 215) : QColor(70, 70, 70));
            p.drawRect(r);
        }
        const bool picked = i == m_selected && lt;
        p.setFont(rf);
        p.setPen(picked ? Qt::white : numInk);
        if (m_ids[i] == playing) {
            p.setBrush(ctrl);
            p.setPen(Qt::NoPen);
            const QPointF sc(r.left() + 18, r.center().y());
            p.drawRect(QRectF(sc.x() - 4, sc.y() - 2, 3, 4));
            p.drawPolygon(QPolygonF{sc + QPointF(-1, -2), sc + QPointF(3, -5), sc + QPointF(3, 5), sc + QPointF(-1, 2)});
        } else {
            p.drawText(QRectF(r.left(), r.top(), 22, r.height()), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(t->trackNo > 0 ? t->trackNo : i + 1));
        }
        p.setPen(picked ? Qt::white : nameInk);
        const QRectF name(r.left() + 32, r.top(), r.width() - 32 - 46, r.height());
        p.drawText(name, Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(rf).elidedText(t->displayTitle(), Qt::ElideRight, int(name.width())));
        p.setPen(picked ? Qt::white : numInk);
        p.drawText(QRectF(r.right() - 46, r.top(), 40, r.height()), Qt::AlignRight | Qt::AlignVCenter, minutes(t->duration));
    }
}

void AlbumPanel::mousePressEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    if (m_close.contains(pos)) {
        emit closed();
        return;
    }
    if (m_play.contains(pos)) {
        emit play(m_ids, 0);
        return;
    }
    if (m_shuffle.contains(pos)) {
        Player::instance().setShuffle(true);
        emit play(m_ids, 0);
        return;
    }
    m_selected = -1;
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].contains(pos))
            m_selected = i;
    update();
}

void AlbumPanel::mouseDoubleClickEvent(QMouseEvent *e)
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].contains(e->position()))
            emit play(m_ids, i);
}

void GridView::setTracks(const QVector<int> &ids)
{
    m_ids = ids;
    rebuild();
}

void GridView::rebuild()
{
    m_model->clear();
    const Library &lib = Library::instance();
    QHash<QString, QStandardItem *> groups;
    QList<QStandardItem *> order;
    QVector<int> sorted = m_ids;
    std::stable_sort(sorted.begin(), sorted.end(), [&lib](int a, int b) {
        const Track &x = *lib.track(a), &y = *lib.track(b);
        if (x.discNo != y.discNo)
            return x.discNo < y.discNo;
        return x.trackNo < y.trackNo;
    });
    for (int id : sorted) {
        const Track *t = lib.track(id);
        if (!t)
            continue;
        QString key, title, sub;
        switch (m_group) {
        case Albums:
            key = t->albumKey();
            title = t->album.isEmpty() ? tr("Unknown Album") : t->album;
            sub = t->displayArtist();
            break;
        case Artists:
            key = t->displayArtist().toLower();
            title = t->displayArtist().isEmpty() ? tr("Unknown Artist") : t->displayArtist();
            break;
        case Genres:
            key = t->genre.toLower();
            title = t->genre.isEmpty() ? tr("Unknown Genre") : t->genre;
            break;
        case Composers:
            key = t->composer.toLower();
            title = t->composer.isEmpty() ? tr("Unknown Composer") : t->composer;
            break;
        }
        QStandardItem *it = groups.value(key);
        if (!it) {
            it = new QStandardItem(title);
            it->setData(sub, SubtitleRole);
            it->setData(id, FirstRole);
            groups.insert(key, it);
            order << it;
        }
        QVariantList l = it->data(IdsRole).toList();
        l << id;
        it->setData(l, IdsRole);
    }
    if (m_newest) {
        auto newest = [&lib](QStandardItem *it) {
            QDateTime d;
            for (const QVariant &v : it->data(IdsRole).toList())
                if (const Track *t = lib.track(v.toInt()); t && t->added > d)
                    d = t->added;
            return d;
        };
        std::stable_sort(order.begin(), order.end(), [&newest](QStandardItem *a, QStandardItem *b) { return newest(a) > newest(b); });
    } else
    std::sort(order.begin(), order.end(), [this](QStandardItem *a, QStandardItem *b) {
        if (m_group == Albums) {
            const int c = sortKey(a->data(SubtitleRole).toString()).localeAwareCompare(sortKey(b->data(SubtitleRole).toString()));
            if (c)
                return c < 0;
        }
        return sortKey(a->text()).localeAwareCompare(sortKey(b->text())) < 0;
    });
    for (QStandardItem *it : order) {
        if (m_group != Albums) {
            const int n = int(it->data(IdsRole).toList().size());
            it->setData(n == 1 ? tr("1 song") : tr("%1 songs").arg(n), SubtitleRole);
        }
        m_model->appendRow(it);
    }
}

QVector<int> GridView::selectedIds() const
{
    QVector<int> out;
    for (const QModelIndex &idx : m_view->selectionModel()->selectedIndexes())
        for (const QVariant &v : idx.data(IdsRole).toList())
            out << v.toInt();
    return out;
}

namespace {
const qreal kSideAngle = 66.0;
const qreal kFirstGap = 0.80;
const qreal kSpacing = 0.22;
const qreal kSideDepth = 0.55;
const qreal kFocal = 2.4;
const qreal kReflection = 0.58;
const qreal kStiffness = 10.5;
}

CoverFlow::CoverFlow(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(150);
    setAttribute(Qt::WA_OpaquePaintEvent);
    m_tick.setInterval(16);
    m_tick.setTimerType(Qt::PreciseTimer);
    connect(&m_tick, &QTimer::timeout, this, &CoverFlow::tick);
    connect(&Library::instance(), &Library::artworkReady, this, [this] {
        m_cards.clear();
        update();
    });
}

void CoverFlow::setTracks(const QVector<int> &ids)
{
    const QString was = m_covers.value(m_current).key;
    m_covers.clear();
    QSet<QString> seen;
    for (int id : ids) {
        const Track *t = Library::instance().track(id);
        if (!t || seen.contains(t->albumKey()))
            continue;
        seen.insert(t->albumKey());
        m_covers << Cover{id, t->albumKey(), t->album.isEmpty() ? tr("Unknown Album") : t->album, t->displayArtist()};
    }
    m_cards.clear();
    m_current = qBound(0, m_current, qMax(0, int(m_covers.size()) - 1));
    for (int i = 0; i < m_covers.size(); ++i)
        if (m_covers[i].key == was)
            m_current = i;
    m_pos = m_target = m_current;
    m_vel = 0;
    m_tick.stop();
    update();
}

void CoverFlow::showTrack(int id)
{
    const Track *t = Library::instance().track(id);
    if (!t)
        return;
    for (int i = 0; i < m_covers.size(); ++i)
        if (m_covers[i].key == t->albumKey()) {
            stepTo(i, false);
            return;
        }
}

void CoverFlow::stepTo(int index, bool notify)
{
    if (m_covers.isEmpty())
        return;
    m_current = qBound(0, index, int(m_covers.size()) - 1);
    if (!m_dragging)
        glideTo(m_current);
    if (notify)
        emit albumClicked(m_covers[m_current].first);
    update();
}

void CoverFlow::glideTo(qreal target)
{
    m_target = target;
    if (!m_tick.isActive()) {
        m_clock.restart();
        m_tick.start();
    }
}

void CoverFlow::tick()
{
    qreal dt = qMin<qreal>(m_clock.restart() / 1000.0, 0.05);
    const qreal w = kStiffness;
    while (dt > 0) {
        const qreal h = qMin<qreal>(dt, 0.004);
        const qreal accel = w * w * (m_target - m_pos) - 2 * w * m_vel;
        m_vel += accel * h;
        m_pos += m_vel * h;
        dt -= h;
    }
    if (std::abs(m_target - m_pos) < 0.0005 && std::abs(m_vel) < 0.005) {
        m_pos = m_target;
        m_vel = 0;
        m_tick.stop();
    }
    update();
}

QImage CoverFlow::card(int index, int size)
{
    const Cover &c = m_covers[index];
    const QString key = c.key + QLatin1Char('@') + QString::number(size);
    auto it = m_cards.constFind(key);
    if (it != m_cards.constEnd())
        return *it;
    const qreal dpr = qMin(devicePixelRatioF(), 1.25);
    const int reflect = int(size * kReflection);
    QImage img(QSize(size, size + reflect) * dpr, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(dpr);
    img.fill(Qt::transparent);
    const Track *t = Library::instance().track(c.first);
    const QPixmap art = t ? Library::instance().artwork(*t, int(size * dpr)) : Library::placeholder(int(size * dpr));
    QPainter p(&img);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawPixmap(QRectF(0, 0, size, size), art, QRectF(art.rect()));
    p.save();
    p.translate(0, 2 * size);
    p.scale(1, -1);
    p.setOpacity(0.46);
    p.drawPixmap(QRectF(0, 0, size, size), art, QRectF(art.rect()));
    p.restore();
    p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    QLinearGradient fade(0, size, 0, size + reflect);
    fade.setColorAt(0, QColor(0, 0, 0, 200));
    fade.setColorAt(0.65, QColor(0, 0, 0, 48));
    fade.setColorAt(1, QColor(0, 0, 0, 0));
    p.fillRect(QRectF(0, size, size, reflect), fade);
    p.end();
    if (m_cards.size() > 160)
        m_cards.clear();
    m_cards.insert(key, img);
    return img;
}

QRectF CoverFlow::trackRect() const
{
    const qreal w = qBound(120.0, width() * 0.5, 520.0);
    return QRectF((width() - w) / 2.0, height() - 22.5, w, 13);
}

QRectF CoverFlow::knobRect() const
{
    const int n = int(m_covers.size());
    const QRectF t = trackRect();
    const qreal w = qMax(36.0, t.width() * qMin(1.0, 9.0 / qMax(1, n)));
    const qreal f = n > 1 ? qBound(0.0, m_pos / (n - 1), 1.0) : 0;
    return QRectF(t.left() + (t.width() - w) * f, t.top(), w, t.height());
}

void CoverFlow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (m_bgCache.size() != size()) {
        m_bgCache = QPixmap(size());
        QPainter bp(&m_bgCache);
        QLinearGradient bg(0, 0, 0, height());
        bg.setColorAt(0, QColor(18, 18, 20));
        bg.setColorAt(0.55, QColor(8, 8, 9));
        bg.setColorAt(1, QColor(2, 2, 3));
        bp.fillRect(rect(), bg);
        QRadialGradient glow(QPointF(width() / 2.0, height() * 0.56), qMax(width(), height()) * 0.45);
        glow.setColorAt(0, QColor(42, 44, 48, 110));
        glow.setColorAt(1, QColor(0, 0, 0, 0));
        bp.fillRect(rect(), glow);
        bp.fillRect(QRect(0, height() - 1, width(), 1), QColor(0, 0, 0));
    }
    p.drawPixmap(0, 0, m_bgCache);
    m_slots.clear();
    const int n = int(m_covers.size());
    if (n == 0)
        return;

    const bool scroller = n > 1;
    const qreal textRoom = 42 + (scroller ? 26 : 0);
    const int size = int(qBound(56.0, (height() - (scroller ? 38.0 : 22.0)) * 0.72, 340.0));
    const int texSize = qMin(size, 220);
    const qreal texReflect = texSize * kReflection;
    const qreal floorY = qMin(height() - (scroller ? 36.0 : 18.0), qMax(size + 12.0, height() * 0.73));
    const qreal half = size / 2.0, reflect = size * kReflection;
    const qreal midY = floorY - half;
    const qreal cx = width() / 2.0;
    const qreal focal = kFocal * size;
    const int lo = qMax(0, int(std::floor(m_pos)) - 9);
    const int hi = qMin(n - 1, int(std::ceil(m_pos)) + 9);
    QVector<int> order;
    for (int i = lo; i <= hi; ++i)
        order << i;
    std::sort(order.begin(), order.end(), [this](int a, int b) { return std::abs(a - m_pos) > std::abs(b - m_pos); });

    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPolygonF source({QPointF(0, 0), QPointF(texSize, 0), QPointF(texSize, texSize + texReflect), QPointF(0, texSize + texReflect)});
    for (int i : order) {
        const qreal d = i - m_pos;
        const qreal t = qBound(-1.0, d, 1.0);
        const qreal side = std::abs(t);
        const qreal xc = (t * kFirstGap + (std::abs(d) > 1 ? (d - t) * kSpacing : 0)) * size;
        const qreal zc = side * kSideDepth * size;
        const qreal theta = qDegreesToRadians(t * kSideAngle);
        auto project = [&](qreal lx, qreal y) {
            const qreal x = xc + lx * std::cos(theta);
            const qreal z = zc - lx * std::sin(theta);
            const qreal k = focal / (focal + z);
            return QPointF(cx + x * k, midY + y * k);
        };
        const QPolygonF quad({project(-half, -half), project(half, -half), project(half, half + reflect), project(-half, half + reflect)});
        if (quad.boundingRect().right() < -50 || quad.boundingRect().left() > width() + 50)
            continue;
        const QImage img = card(i, texSize);
        QTransform tr;
        if (!QTransform::quadToQuad(source, quad, tr))
            continue;
        p.setTransform(tr);
        if (std::abs(d) > 1.2)
            p.setOpacity(qMax(0.45, 1.0 - (std::abs(d) - 1.2) * 0.07));
        p.drawImage(QRectF(0, 0, texSize, texSize + texReflect), img);
        p.setOpacity(1.0);
        p.resetTransform();
        m_slots.prepend({i, QPolygonF({project(-half, -half), project(half, -half), project(half, half), project(-half, half)})});
    }

    const Cover &cur = m_covers[qBound(0, qRound(m_pos), n - 1)];
    const int ty = int(height() - textRoom + 4);
    p.setFont(Theme::font(12, true));
    p.setPen(QColor(236, 236, 236));
    p.drawText(QRect(20, ty, width() - 40, 18), Qt::AlignCenter, QFontMetrics(p.font()).elidedText(cur.album, Qt::ElideRight, width() - 40));
    p.setFont(Theme::font(11));
    p.setPen(QColor(150, 150, 152));
    p.drawText(QRect(20, ty + 18, width() - 40, 16), Qt::AlignCenter, QFontMetrics(p.font()).elidedText(cur.artist, Qt::ElideRight, width() - 40));

    if (scroller) {
        const QRectF track = trackRect().adjusted(0.5, 0.5, -0.5, -0.5);
        QLinearGradient tg(track.topLeft(), track.bottomLeft());
        tg.setColorAt(0, QColor(8, 8, 8));
        tg.setColorAt(1, QColor(28, 28, 29));
        p.setPen(QPen(QColor(64, 64, 66), 1));
        p.setBrush(tg);
        p.drawRoundedRect(track, track.height() / 2, track.height() / 2);
        const QRectF knob = knobRect().adjusted(1.5, 1.5, -1.5, -1.5);
        QLinearGradient kg(knob.topLeft(), knob.bottomLeft());
        kg.setColorAt(0, QColor(m_dragging ? 150 : 128, m_dragging ? 150 : 128, m_dragging ? 152 : 130));
        kg.setColorAt(1, QColor(m_dragging ? 98 : 80, m_dragging ? 98 : 80, m_dragging ? 100 : 82));
        p.setPen(QPen(QColor(0, 0, 0, 200), 1));
        p.setBrush(kg);
        p.drawRoundedRect(knob, knob.height() / 2, knob.height() / 2);
    }
}

void CoverFlow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_bgCache = QPixmap();
    m_cards.clear();
}

void CoverFlow::dragKnob(qreal x)
{
    const int n = int(m_covers.size());
    if (n < 2)
        return;
    const QRectF t = trackRect();
    const qreal w = knobRect().width();
    const qreal f = qBound(0.0, (x - m_dragGrab - t.left()) / qMax(1.0, t.width() - w), 1.0);
    glideTo(f * (n - 1));
    const int i = qRound(f * (n - 1));
    if (i != m_current)
        stepTo(i);
}

void CoverFlow::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    const QPointF pos = e->position();
    if (m_covers.size() > 1 && trackRect().adjusted(0, -4, 0, 4).contains(pos)) {
        const QRectF knob = knobRect();
        m_dragging = true;
        m_dragGrab = knob.contains(QPointF(pos.x(), knob.center().y())) ? pos.x() - knob.left() : knob.width() / 2;
        dragKnob(pos.x());
        update();
        return;
    }
    for (const Slot &s : m_slots)
        if (s.quad.containsPoint(pos, Qt::OddEvenFill)) {
            stepTo(s.index);
            return;
        }
}

void CoverFlow::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging)
        dragKnob(e->position().x());
}

void CoverFlow::mouseReleaseEvent(QMouseEvent *)
{
    if (!m_dragging)
        return;
    m_dragging = false;
    glideTo(m_current);
    update();
}

void CoverFlow::mouseDoubleClickEvent(QMouseEvent *e)
{
    for (const Slot &s : m_slots)
        if (s.quad.containsPoint(e->position(), Qt::OddEvenFill) && s.index == m_current) {
            emit albumActivated(m_covers[s.index].first);
            return;
        }
}

void CoverFlow::wheelEvent(QWheelEvent *e)
{
    const QPoint d = e->angleDelta();
    m_wheel += std::abs(d.x()) > std::abs(d.y()) ? -d.x() : -d.y();
    while (std::abs(m_wheel) >= 120) {
        const int step = m_wheel > 0 ? 1 : -1;
        m_wheel -= step * 120;
        stepTo(m_current + step);
    }
    e->accept();
}

void CoverFlow::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right) {
        stepTo(m_current + (e->key() == Qt::Key_Left ? -1 : 1));
        return;
    }
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !m_covers.isEmpty()) {
        emit albumActivated(m_covers[m_current].first);
        return;
    }
    QWidget::keyPressEvent(e);
}
