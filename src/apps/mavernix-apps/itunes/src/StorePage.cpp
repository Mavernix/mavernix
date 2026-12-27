#include "StorePage.h"
#include "Cider.h"

#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QUrl>
#include <QUrlQuery>
#include <QContextMenuEvent>
#include <QMenu>
#include <QVBoxLayout>

using namespace Aqua;

namespace {
class TileWidget : public QWidget {
public:
    TileWidget(const QString &type, const QString &id, const QString &title, const QString &sub, QWidget *parent = nullptr)
        : QWidget(parent), m_type(type), m_id(id), m_title(title), m_sub(sub)
    {
        setFixedSize(160, 206);
        setCursor(Qt::PointingHandCursor);
        setToolTip(title + (sub.isEmpty() ? QString() : QStringLiteral(" — ") + sub)
                   + (type == QLatin1String("stations") ? QString() : tr("\nClick to play, + to add to your library, right-click for more")));
    }
    void setArt(const QPixmap &pm)
    {
        m_pm = pm;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF art(5, 0, 150, 150);
        QPainterPath clip;
        clip.addRoundedRect(art, m_type == QLatin1String("stations") ? 75 : 4, m_type == QLatin1String("stations") ? 75 : 4);
        p.save();
        p.setClipPath(clip);
        if (m_pm.isNull())
            p.fillRect(art, QColor(60, 60, 63));
        else
            p.drawPixmap(art.toRect(), m_pm);
        if (m_hover) {
            p.fillRect(art, QColor(0, 0, 0, 70));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 230));
            const QPointF c = art.center();
            p.drawEllipse(c, 18, 18);
            p.setBrush(QColor(30, 30, 30));
            p.drawPolygon(QPolygonF{c + QPointF(-5, -8), c + QPointF(9, 0), c + QPointF(-5, 8)});
            if (m_type != QLatin1String("stations")) {
                const QRectF a = addButton();
                p.setBrush(QColor(255, 255, 255, 230));
                p.drawEllipse(a);
                p.setPen(QPen(QColor(30, 30, 30), 2));
                p.drawLine(QPointF(a.center().x() - 5, a.center().y()), QPointF(a.center().x() + 5, a.center().y()));
                p.drawLine(QPointF(a.center().x(), a.center().y() - 5), QPointF(a.center().x(), a.center().y() + 5));
                p.setPen(Qt::NoPen);
            }
        }
        p.restore();
        const QColor text = Theme::c().text, sub = Theme::c().secondaryText;
        p.setFont(Theme::font(12));
        p.setPen(text);
        const QFontMetrics fm(p.font());
        p.drawText(QRect(5, 156, 150, 18), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_title, Qt::ElideRight, 150));
        p.setPen(sub);
        p.drawText(QRect(5, 174, 150, 18), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_sub, Qt::ElideRight, 150));
    }
    void enterEvent(QEnterEvent *) override
    {
        m_hover = true;
        update();
    }
    void leaveEvent(QEvent *) override
    {
        m_hover = false;
        update();
    }
    QRectF addButton() const { return QRectF(127, 6, 22, 22); }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (m_id.isEmpty())
            return;
        if (e->button() == Qt::LeftButton && m_type != QLatin1String("stations") && addButton().contains(e->position())) {
            Cider::instance().addToLibrary(m_type, m_id);
            return;
        }
        if (e->button() == Qt::LeftButton)
            Cider::instance().playItem(m_type, m_id);
    }
    void contextMenuEvent(QContextMenuEvent *e) override
    {
        if (m_id.isEmpty())
            return;
        QMenu menu(this);
        menu.addAction(tr("Play"), this, [this] { Cider::instance().playItem(m_type, m_id); });
        if (m_type != QLatin1String("stations")) {
            menu.addAction(tr("Play Next"), this, [this] { Cider::instance().playNext(m_type, m_id); });
            menu.addAction(tr("Play Later"), this, [this] { Cider::instance().playLater(m_type, m_id); });
            menu.addSeparator();
            menu.addAction(tr("Add to Library"), this, [this] { Cider::instance().addToLibrary(m_type, m_id); });
        }
        menu.exec(e->globalPos());
    }

private:
    QString m_type, m_id, m_title, m_sub;
    QPixmap m_pm;
    bool m_hover = false;
};
}

StorePage::StorePage(QWidget *parent)
    : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_net = new QNetworkAccessManager(this);
    m_body = new QWidget;
    m_body->setAutoFillBackground(true);
    m_layout = new QVBoxLayout(m_body);
    m_layout->setContentsMargins(24, 16, 24, 24);
    m_layout->setSpacing(10);
    setWidget(m_body);
    auto paint = [this] {
        QPalette pal = m_body->palette();
        pal.setColor(QPalette::Window, Theme::c().listBase);
        m_body->setPalette(pal);
    };
    paint();
    connect(&Theme::instance(), &Theme::changed, this, paint);
}

void StorePage::clear(const QString &message)
{
    ++m_serial;
    while (QLayoutItem *it = m_layout->takeAt(0)) {
        if (QWidget *w = it->widget())
            w->deleteLater();
        delete it;
    }
    if (!message.isEmpty()) {
        m_layout->addStretch(1);
        auto *l = new QLabel(message);
        l->setAlignment(Qt::AlignCenter);
        l->setWordWrap(true);
        l->setFont(Theme::font(15));
        QPalette pal = l->palette();
        pal.setColor(QPalette::WindowText, Theme::c().secondaryText);
        l->setPalette(pal);
        m_layout->addWidget(l);
        if (!Cider::instance().isConnected()) {
            auto *b = new QPushButton(tr("Open Cider to Sign In"));
            connect(b, &QPushButton::clicked, this, [] { Cider::instance().showWindow(); });
            auto *row = new QHBoxLayout;
            row->addStretch(1);
            row->addWidget(b);
            row->addStretch(1);
            m_layout->addLayout(row);
        }
        m_layout->addStretch(2);
    }
}

QVector<StorePage::Tile> StorePage::tiles(const QJsonArray &data)
{
    QVector<Tile> out;
    for (const QJsonValue &v : data) {
        const QJsonObject o = v.toObject();
        const QJsonObject a = o.value(QStringLiteral("attributes")).toObject();
        Tile t;
        t.type = o.value(QStringLiteral("type")).toString();
        t.id = o.value(QStringLiteral("id")).toString();
        t.title = a.value(QStringLiteral("name")).toString();
        t.subtitle = a.value(QStringLiteral("artistName")).toString();
        if (t.subtitle.isEmpty())
            t.subtitle = a.value(QStringLiteral("curatorName")).toString();
        if (t.subtitle.isEmpty())
            t.subtitle = t.type == QLatin1String("stations") ? tr("Radio Station") : t.type == QLatin1String("playlists") ? tr("Playlist") : QString();
        t.art = a.value(QStringLiteral("artwork")).toObject().value(QStringLiteral("url")).toString();
        t.art.replace(QStringLiteral("{w}"), QStringLiteral("300")).replace(QStringLiteral("{h}"), QStringLiteral("300"));
        t.art.replace(QStringLiteral("{f}"), QStringLiteral("jpg")).replace(QStringLiteral("{c}"), QString());
        if (t.type.startsWith(QLatin1String("library-")))
            t.type = t.type.mid(8);
        if (!t.id.isEmpty() && !t.title.isEmpty())
            out << t;
    }
    return out;
}

void StorePage::addSection(const QString &title, const QVector<Tile> &list)
{
    if (list.isEmpty())
        return;
    auto *head = new QLabel(title);
    head->setFont(Theme::font(20, true));
    QPalette pal = head->palette();
    pal.setColor(QPalette::WindowText, Theme::c().text);
    head->setPalette(pal);
    m_layout->addWidget(head);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setFixedHeight(222);
    auto *row = new QWidget;
    row->setAutoFillBackground(true);
    QPalette rp = row->palette();
    rp.setColor(QPalette::Window, Theme::c().listBase);
    row->setPalette(rp);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    for (const Tile &t : list) {
        auto *w = new TileWidget(t.type, t.id, t.title, t.subtitle);
        h->addWidget(w);
        if (t.art.isEmpty())
            continue;
        if (m_art.contains(t.art)) {
            w->setArt(m_art.value(t.art));
            continue;
        }
        QNetworkReply *r = m_net->get(QNetworkRequest(QUrl(t.art)));
        QPointer<TileWidget> tw(w);
        const QString key = t.art;
        connect(r, &QNetworkReply::finished, this, [this, r, tw, key] {
            r->deleteLater();
            QPixmap pm;
            if (r->error() == QNetworkReply::NoError && pm.loadFromData(r->readAll())) {
                m_art.insert(key, pm);
                if (tw)
                    tw->setArt(pm);
            }
        });
    }
    h->addStretch(1);
    scroll->setWidget(row);
    m_layout->addWidget(scroll);
}

void StorePage::withStorefront(const std::function<void(const QString &)> &then)
{
    if (!m_storefront.isEmpty()) {
        then(m_storefront);
        return;
    }
    const int serial = m_serial;
    Cider::instance().query(QStringLiteral("/v1/me/storefront"), [this, then, serial](const QJsonObject &o) {
        m_storefront = o.value(QStringLiteral("data")).toArray().first().toObject().value(QStringLiteral("id")).toString();
        if (m_storefront.isEmpty())
            m_storefront = QStringLiteral("us");
        if (serial == m_serial)
            then(m_storefront);
    });
}

void StorePage::showPage(Page page)
{
    m_page = page;
    if (!Cider::instance().isConnected()) {
        clear(Cider::enabled() || !Cider::command().isEmpty()
                  ? tr("Apple Music isn’t connected yet. iTunes opens Cider in the background; sign in there once, and "
                       "turn on its API (Settings › Connectivity).")
                  : tr("Apple Music plays through Cider. Install Cider, then open iTunes again."));
        return;
    }
    clear();
    const int serial = m_serial;
    auto still = [this, serial] { return serial == m_serial; };
    switch (page) {
    case ForYou:
        Cider::instance().query(QStringLiteral("/v1/me/recommendations?limit=8"), [this, still](const QJsonObject &o) {
            if (!still())
                return;
            const QJsonArray recs = o.value(QStringLiteral("data")).toArray();
            for (const QJsonValue &v : recs) {
                const QJsonObject r = v.toObject();
                const QString title = r.value(QStringLiteral("attributes")).toObject().value(QStringLiteral("title")).toObject()
                                          .value(QStringLiteral("stringForDisplay")).toString();
                addSection(title.isEmpty() ? tr("For You") : title,
                           tiles(r.value(QStringLiteral("relationships")).toObject().value(QStringLiteral("contents")).toObject()
                                     .value(QStringLiteral("data")).toArray()));
            }
            if (recs.isEmpty())
                clear(tr("Nothing here yet. Play some music in Apple Music, and recommendations appear."));
            else
                m_layout->addStretch(1);
        });
        Cider::instance().query(QStringLiteral("/v1/me/recent/played?limit=10"), [this, still](const QJsonObject &o) {
            if (still())
                addSection(tr("Recently Played"), tiles(o.value(QStringLiteral("data")).toArray()));
        });
        break;
    case Browse:
        withStorefront([this, still](const QString &sf) {
            Cider::instance().query(QStringLiteral("/v1/catalog/%1/charts?types=albums,playlists,songs&limit=20").arg(sf),
                                    [this, still](const QJsonObject &o) {
                                        if (!still())
                                            return;
                                        const QJsonObject res = o.value(QStringLiteral("results")).toObject();
                                        for (const char *k : {"albums", "playlists", "songs"}) {
                                            const QJsonObject chart = res.value(QLatin1String(k)).toArray().first().toObject();
                                            addSection(chart.value(QStringLiteral("name")).toString(),
                                                       tiles(chart.value(QStringLiteral("data")).toArray()));
                                        }
                                        m_layout->addStretch(1);
                                    });
        });
        break;
    case Radio:
        Cider::instance().query(QStringLiteral("/v1/me/recent/radio-stations?limit=20"), [this, still](const QJsonObject &o) {
            if (still())
                addSection(tr("Recently Played"), tiles(o.value(QStringLiteral("data")).toArray()));
        });
        withStorefront([this, still](const QString &sf) {
            Cider::instance().query(QStringLiteral("/v1/catalog/%1/stations?filter[featured]=apple-music-live-radio").arg(sf),
                                    [this, still](const QJsonObject &o) {
                                        if (still())
                                            addSection(tr("Live Radio"), tiles(o.value(QStringLiteral("data")).toArray()));
                                        if (still())
                                            m_layout->addStretch(1);
                                    });
        });
        break;
    case Store:
        clear(tr("Type in the search field to look through the Apple Music catalogue."));
        break;
    }
}

void StorePage::search(const QString &term)
{
    if (term.trimmed().isEmpty()) {
        showPage(m_page);
        return;
    }
    if (!Cider::instance().isConnected()) {
        clear(tr("Apple Music plays through Cider: open it and sign in to search the catalogue."));
        return;
    }
    clear();
    const int serial = m_serial;
    withStorefront([this, term, serial](const QString &sf) {
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("term"), term);
        q.addQueryItem(QStringLiteral("types"), QStringLiteral("songs,albums,playlists,stations"));
        q.addQueryItem(QStringLiteral("limit"), QStringLiteral("15"));
        Cider::instance().query(QStringLiteral("/v1/catalog/%1/search?").arg(sf) + q.toString(QUrl::FullyEncoded),
                                [this, serial](const QJsonObject &o) {
                                    if (serial != m_serial)
                                        return;
                                    const QJsonObject res = o.value(QStringLiteral("results")).toObject();
                                    addSection(tr("Songs"), tiles(res.value(QStringLiteral("songs")).toObject().value(QStringLiteral("data")).toArray()));
                                    addSection(tr("Albums"), tiles(res.value(QStringLiteral("albums")).toObject().value(QStringLiteral("data")).toArray()));
                                    addSection(tr("Playlists"), tiles(res.value(QStringLiteral("playlists")).toObject().value(QStringLiteral("data")).toArray()));
                                    addSection(tr("Radio"), tiles(res.value(QStringLiteral("stations")).toObject().value(QStringLiteral("data")).toArray()));
                                    m_layout->addStretch(1);
                                });
    });
}
