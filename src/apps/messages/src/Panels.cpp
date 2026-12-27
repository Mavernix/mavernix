#include "Panels.h"
#include "Chrome.h"
#include "Client.h"
#include "Images.h"
#include "Markdown.h"
#include "Store.h"
#include "Style.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QSlider>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

bool Prefs::notifications()
{
    return QSettings().value(QStringLiteral("Notifications"), true).toBool();
}
bool Prefs::sounds()
{
    return QSettings().value(QStringLiteral("Sounds"), true).toBool();
}
bool Prefs::linkPreviews()
{
    return QSettings().value(QStringLiteral("LinkPreviews"), true).toBool();
}

namespace {
struct Row {
    enum Kind { Header, Person, Pin, Empty } kind = Person;
    QString id, text, sub;
    QColor color;
    int h = 0, y = 0;
};

class RowList : public QAbstractScrollArea {
public:
    QVector<Row> rows;
    QString guildId;
    std::function<void(const Row &, const QPoint &)> clicked;
    std::function<void(const Row &, const QPoint &)> menu;

    explicit RowList(QWidget *parent)
        : QAbstractScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        viewport()->setMouseTracking(true);
        connect(&Images::instance(), &Images::loaded, viewport(), [this] { viewport()->update(); });
    }
    void relayout()
    {
        int y = 0;
        for (Row &r : rows) {
            r.y = y;
            r.h = r.kind == Row::Header ? 24 : r.kind == Row::Pin ? 58 : r.kind == Row::Empty ? 60 : (r.sub.isEmpty() ? 34 : 42);
            y += r.h;
        }
        verticalScrollBar()->setRange(0, qMax(0, y - viewport()->height()));
        verticalScrollBar()->setPageStep(viewport()->height());
        verticalScrollBar()->setSingleStep(30);
        viewport()->update();
    }
    int rowAt(int y) const
    {
        y += verticalScrollBar()->value();
        for (int i = 0; i < rows.size(); ++i)
            if (y >= rows[i].y && y < rows[i].y + rows[i].h)
                return i;
        return -1;
    }

protected:
    void resizeEvent(QResizeEvent *e) override
    {
        QAbstractScrollArea::resizeEvent(e);
        relayout();
    }
    void scrollContentsBy(int, int) override { viewport()->update(); }
    void mousePressEvent(QMouseEvent *e) override
    {
        const int i = rowAt(int(e->position().y()));
        if (i >= 0 && e->button() == Qt::LeftButton && clicked)
            clicked(rows[i], e->globalPosition().toPoint());
    }
    void contextMenuEvent(QContextMenuEvent *e) override
    {
        const int i = rowAt(viewport()->mapFrom(this, e->pos()).y());
        if (i >= 0 && menu)
            menu(rows[i], e->globalPos());
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const int i = rowAt(int(e->position().y()));
        viewport()->setCursor(i >= 0 && rows[i].kind != Row::Header && rows[i].kind != Row::Empty ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }
    void paintEvent(QPaintEvent *) override
    {
        const Palette &c = Style::c();
        const Store &st = Store::instance();
        QPainter p(viewport());
        p.fillRect(viewport()->rect(), c.listBg);
        p.setRenderHint(QPainter::Antialiasing);
        const int top = verticalScrollBar()->value();
        const int w = viewport()->width();
        const qreal dpr = devicePixelRatioF();
        for (const Row &r : rows) {
            const int y = r.y - top;
            if (y + r.h < 0 || y > viewport()->height())
                continue;
            switch (r.kind) {
            case Row::Header:
                p.setFont(Style::font(10.5, true));
                p.setPen(c.listHeader);
                p.drawText(QRect(12, y + 4, w - 24, 18), Qt::AlignLeft | Qt::AlignVCenter, r.text.toUpper());
                break;
            case Row::Empty:
                p.setFont(Style::font(12));
                p.setPen(c.listPreview);
                p.drawText(QRect(12, y, w - 24, r.h), Qt::AlignCenter | Qt::TextWordWrap, r.text);
                break;
            case Row::Person: {
                const int av = r.sub.isEmpty() ? 24 : 30;
                const QRect ar(12, y + (r.h - av) / 2, av, av);
                const QString status = st.status(r.id);
                QImage img = Images::avatar(r.id, guildId, av, dpr);
                if (status == QLatin1String("offline"))
                    p.setOpacity(0.55);
                p.drawImage(ar, img);
                p.setOpacity(1);
                Glyphs::statusDot(p, QPointF(ar.right() - 1, ar.bottom() - 1), 4.5, status, c.listBg);
                p.setFont(Style::font(12.5, true));
                QColor nc = r.color.isValid() ? r.color : c.listName;
                if (status == QLatin1String("offline"))
                    nc.setAlpha(150);
                p.setPen(nc);
                const int tx = ar.right() + 10;
                if (r.sub.isEmpty()) {
                    p.drawText(QRect(tx, y, w - tx - 8, r.h), Qt::AlignLeft | Qt::AlignVCenter,
                               QFontMetrics(p.font()).elidedText(r.text, Qt::ElideRight, w - tx - 8));
                } else {
                    p.drawText(QRect(tx, y + 5, w - tx - 8, 17), Qt::AlignLeft | Qt::AlignVCenter,
                               QFontMetrics(p.font()).elidedText(r.text, Qt::ElideRight, w - tx - 8));
                    p.setFont(Style::font(11));
                    p.setPen(c.listPreview);
                    p.drawText(QRect(tx, y + 22, w - tx - 8, 15), Qt::AlignLeft | Qt::AlignVCenter,
                               QFontMetrics(p.font()).elidedText(r.sub, Qt::ElideRight, w - tx - 8));
                }
                break;
            }
            case Row::Pin: {
                p.setPen(QPen(c.listLine, 1));
                p.drawLine(QPointF(0, y + r.h - 0.5), QPointF(w, y + r.h - 0.5));
                p.setFont(Style::font(11.5, true));
                p.setPen(r.color.isValid() ? r.color : c.listName);
                p.drawText(QRect(12, y + 5, w - 24, 16), Qt::AlignLeft | Qt::AlignVCenter, r.text);
                p.setFont(Style::font(11));
                p.setPen(c.listPreview);
                p.drawText(QRect(12, y + 5, w - 24, 16), Qt::AlignRight | Qt::AlignVCenter, r.color.isValid() ? QString() : QString());
                p.setPen(c.listName);
                QFontMetrics fm(p.font());
                p.drawText(QRect(12, y + 22, w - 24, 32), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                           fm.elidedText(r.sub, Qt::ElideRight, (w - 24) * 2 - 20));
                break;
            }
            }
        }
    }
};
}

class DetailsPanel::List : public RowList {
public:
    using RowList::RowList;
};

DetailsPanel::DetailsPanel(QWidget *parent)
    : QWidget(parent)
    , m_tabs(new Segmented({tr("People"), tr("Pinned")}, this))
    , m_list(new List(this))
{
    setFixedWidth(240);
    connect(m_tabs, &Segmented::currentChanged, this, [this](int i) { setTab(i == 0 ? Members : Pins); });
    m_list->clicked = [this](const Row &r, const QPoint &g) {
        if (r.kind == Row::Person)
            emit userClicked(r.id, g);
        else if (r.kind == Row::Pin)
            emit pinClicked(r.id);
    };
    Store &st = Store::instance();
    connect(&st, &Store::membersChanged, this, [this](const QString &g) {
        if (m_tab == Members && Store::instance().channel(m_channel).guildId == g)
            reload();
    });
    connect(&st, &Store::presenceChanged, this, [this] {
        if (m_tab == Members && isVisible())
            reload();
    });
    connect(&st, &Store::pinsChanged, this, [this](const QString &cid) {
        if (cid == m_channel && m_tab == Pins)
            setTab(Pins);
    });
}

void DetailsPanel::resizeEvent(QResizeEvent *)
{
    m_tabs->setGeometry(14, 8, width() - 28, 22);
    m_list->setGeometry(1, 38, width() - 1, height() - 38);
}

void DetailsPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Style::c().listBg);
    p.setPen(QPen(Style::c().divider, 1));
    p.drawLine(QPointF(0.5, 0), QPointF(0.5, height()));
    p.setPen(QPen(Style::c().listLine, 1));
    p.drawLine(QPointF(0, 37.5), QPointF(width(), 37.5));
}

void DetailsPanel::setChannel(const QString &channelId)
{
    m_channel = channelId;
    m_pins.clear();
    if (isVisible())
        setTab(m_tab);
}

void DetailsPanel::setTab(Tab t)
{
    m_tab = t;
    m_tabs->setCurrent(t == Members ? 0 : 1);
    if (t == Pins && !m_channel.isEmpty()) {
        const QString cid = m_channel;
        Client::instance().pins(cid, [this, cid](const QVector<Message> &pins) {
            if (cid != m_channel)
                return;
            m_pins = pins;
            reload();
        });
    }
    reload();
}

void DetailsPanel::reload()
{
    const Store &st = Store::instance();
    const Channel ch = st.channel(m_channel);
    m_list->rows.clear();
    m_list->guildId = ch.guildId;
    auto person = [&](const QString &id) {
        Row r;
        r.kind = Row::Person;
        r.id = id;
        r.text = st.displayName(id, ch.guildId);
        r.sub = st.activity(id);
        const int rc = st.roleColor(id, ch.guildId);
        if (rc)
            r.color = QColor::fromRgb(QRgb(rc));
        return r;
    };
    if (m_tab == Members) {
        if (ChannelType::isPrivate(ch.type)) {
            m_list->rows.append({Row::Header, QString(), tr("In this conversation"), QString(), QColor(), 0, 0});
            m_list->rows << person(st.me().id);
            for (const QString &id : ch.recipientIds)
                m_list->rows << person(id);
        } else {
            const QVector<Store::ListRow> list = st.memberList(ch.guildId);
            if (!list.isEmpty()) {
                for (const Store::ListRow &lr : list) {
                    if (!lr.groupId.isEmpty()) {
                        QString name = lr.groupId == QLatin1String("online") ? tr("Online")
                                     : lr.groupId == QLatin1String("offline") ? tr("Offline")
                                                                               : QString();
                        for (const Role &role : st.guild(ch.guildId).roles)
                            if (role.id == lr.groupId)
                                name = role.name;
                        m_list->rows.append({Row::Header, QString(), QStringLiteral("%1 — %2").arg(name).arg(lr.count), QString(), QColor(), 0, 0});
                    } else {
                        m_list->rows << person(lr.userId);
                    }
                }
            } else {
                QStringList ids;
                for (const Message &m : st.messages(m_channel))
                    if (!ids.contains(m.authorId))
                        ids << m.authorId;
                for (auto it = st.members(ch.guildId).begin(); it != st.members(ch.guildId).end(); ++it)
                    if (!ids.contains(it.key()))
                        ids << it.key();
                QStringList online, offline;
                for (const QString &id : ids)
                    (st.status(id) == QLatin1String("offline") ? offline : online) << id;
                if (!online.isEmpty())
                    m_list->rows.append({Row::Header, QString(), tr("Online — %1").arg(online.size()), QString(), QColor(), 0, 0});
                for (const QString &id : online)
                    m_list->rows << person(id);
                if (!offline.isEmpty())
                    m_list->rows.append({Row::Header, QString(), tr("Offline — %1").arg(offline.size()), QString(), QColor(), 0, 0});
                for (const QString &id : offline)
                    m_list->rows << person(id);
            }
        }
    } else {
        if (m_pins.isEmpty())
            m_list->rows.append({Row::Empty, QString(), tr("No pinned messages here yet."), QString(), QColor(), 0, 0});
        for (const Message &m : m_pins) {
            Row r;
            r.kind = Row::Pin;
            r.id = m.id;
            r.text = st.displayName(m.authorId, ch.guildId) + QStringLiteral("  ·  ") + QLocale().toString(m.timestamp.date(), QLocale::ShortFormat);
            r.sub = Markdown::toPlain(m.content, ch.guildId);
            if (r.sub.isEmpty() && !m.attachments.isEmpty())
                r.sub = tr("Attachment: %1").arg(m.attachments.first().filename);
            m_list->rows << r;
        }
    }
    m_list->relayout();
}

ProfileCard::ProfileCard(const QString &userId, const QString &guildId, QWidget *parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
    , m_user(userId)
    , m_guild(guildId)
    , m_bio(new QLabel(this))
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    const Store &st = Store::instance();
    const User u = st.user(userId);
    const Palette &c = Style::c();

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(18, 96, 18, 16);
    lay->setSpacing(4);
    auto *name = new QLabel(st.displayName(userId, guildId), this);
    name->setFont(Style::font(16, true));
    auto *handle = new QLabel(u.tag() + (u.bot ? tr("  ·  BOT") : QString()), this);
    handle->setFont(Style::font(12));
    handle->setStyleSheet(QStringLiteral("color: %1").arg(c.listPreview.name()));
    lay->addWidget(name);
    lay->addWidget(handle);
    const QString act = st.activity(userId);
    if (!act.isEmpty()) {
        auto *a = new QLabel(act, this);
        a->setWordWrap(true);
        a->setFont(Style::font(12));
        lay->addWidget(a);
    }
    if (!guildId.isEmpty()) {
        QStringList roles;
        const Member m = st.member(guildId, userId);
        for (const Role &r : st.guild(guildId).roles)
            if (m.roles.contains(r.id))
                roles << QStringLiteral("<span style=\"color:%1\">●</span> %2")
                             .arg(r.color ? QColor::fromRgb(QRgb(r.color)).name() : c.listPreview.name(), r.name.toHtmlEscaped());
        if (!roles.isEmpty()) {
            auto *rl = new QLabel(QStringLiteral("<b>%1</b><br>%2").arg(tr("ROLES"), roles.join(QStringLiteral("&nbsp;&nbsp; "))), this);
            rl->setWordWrap(true);
            rl->setFont(Style::font(11.5));
            rl->setContentsMargins(0, 6, 0, 0);
            lay->addWidget(rl);
        }
    }
    m_bio->setWordWrap(true);
    m_bio->setFont(Style::font(12));
    m_bio->setTextFormat(Qt::RichText);
    m_bio->setOpenExternalLinks(true);
    m_bio->hide();
    lay->addWidget(m_bio);
    lay->addSpacing(8);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    if (userId != st.me().id) {
        auto *msg = new QPushButton(tr("Message"), this);
        msg->setDefault(true);
        connect(msg, &QPushButton::clicked, this, [this] {
            emit messageRequested(m_user);
            close();
        });
        buttons->addWidget(msg);
        const int rel = st.relationship(userId);
        auto *friendBtn = new QPushButton(rel == Relationship::Friend ? tr("Remove Buddy")
                                          : rel == Relationship::Incoming ? tr("Accept Request")
                                          : rel == Relationship::Outgoing ? tr("Request Sent")
                                                                          : tr("Add Buddy"),
                                          this);
        friendBtn->setEnabled(rel != Relationship::Outgoing && !u.bot);
        connect(friendBtn, &QPushButton::clicked, this, [this, rel, u] {
            if (rel == Relationship::Friend)
                Client::instance().removeRelationship(m_user);
            else if (rel == Relationship::Incoming)
                Client::instance().acceptFriend(m_user);
            else
                Client::instance().addFriend(u.username, [](const QString &) {});
            close();
        });
        buttons->addWidget(friendBtn);
    }
    auto *more = new QPushButton(QStringLiteral("…"), this);
    more->setFixedWidth(34);
    connect(more, &QPushButton::clicked, this, [this, more, u] {
        QMenu menu(this);
        menu.setStyleSheet(Style::instance().menuStyleSheet());
        menu.addAction(tr("Copy Username"), this, [u] { QApplication::clipboard()->setText(u.username); });
        menu.addAction(tr("Copy ID"), this, [this] { QApplication::clipboard()->setText(m_user); });
        if (m_user != Store::instance().me().id)
            menu.addAction(tr("Block"), this, [this] {
                Client::instance().block(m_user);
                close();
            });
        menu.exec(more->mapToGlobal(QPoint(0, more->height())));
    });
    buttons->addWidget(more);
    lay->addLayout(buttons);
    setFixedWidth(300);
    adjustSize();

    QPointer<ProfileCard> self(this);
    Client::instance().profile(userId, guildId, [self](const QJsonObject &o) {
        if (!self)
            return;
        const QString bio = o.value(QLatin1String("user_profile")).toObject().value(QLatin1String("bio")).toString(
            o.value(QLatin1String("user")).toObject().value(QLatin1String("bio")).toString());
        const int mutual = o.value(QLatin1String("mutual_guilds")).toArray().size();
        QString html;
        if (!bio.isEmpty())
            html += QStringLiteral("<b>%1</b><br>%2").arg(tr("ABOUT ME"), Markdown::toHtml(bio, self->m_guild, true, Style::c().listName.name()).html);
        if (mutual > 0)
            html += (html.isEmpty() ? QString() : QStringLiteral("<br><br>")) + (mutual == 1 ? tr("1 mutual server") : tr("%1 mutual servers").arg(mutual));
        if (!html.isEmpty()) {
            self->m_bio->setText(html);
            self->m_bio->show();
            self->adjustSize();
        }
    });
    connect(&Images::instance(), &Images::loaded, this, [this] { update(); });
}

void ProfileCard::popup(const QPoint &at)
{
    QPoint pos = at + QPoint(10, -40);
    if (QScreen *s = QApplication::screenAt(at)) {
        const QRect a = s->availableGeometry();
        pos.setX(qBound(a.left(), pos.x(), a.right() - width()));
        pos.setY(qBound(a.top(), pos.y(), a.bottom() - height()));
    }
    move(pos);
    show();
}

void ProfileCard::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    const Store &st = Store::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clip;
    clip.addRoundedRect(r, 10, 10);
    p.setPen(QPen(Style::dark() ? QColor(0x10, 0x10, 0x10) : QColor(0xa8, 0xa8, 0xa8), 1));
    p.setBrush(c.listBg);
    p.drawPath(clip);
    p.save();
    p.setClipPath(clip);
    const QColor band = Style::nameColor(m_user, st.roleColor(m_user, m_guild));
    QLinearGradient g(0, 0, 0, 52);
    g.setColorAt(0, band.lighter(130));
    g.setColorAt(1, band);
    p.fillRect(QRectF(0, 0, width(), 52), g);
    p.restore();
    const QRect av(18, 22, 64, 64);
    p.setPen(Qt::NoPen);
    p.setBrush(c.listBg);
    p.drawRoundedRect(QRectF(av).adjusted(-4, -4, 4, 4), 12, 12);
    p.drawImage(av, Images::avatar(m_user, m_guild, 64, devicePixelRatioF()));
    Glyphs::statusDot(p, QPointF(av.right() - 2, av.bottom() - 2), 8, st.status(m_user), c.listBg);
}

class BuddyList::View : public RowList {
public:
    using RowList::RowList;
    void reload()
    {
        const Store &st = Store::instance();
        rows.clear();
        QStringList online, offline, incoming, outgoing;
        for (auto it = st.relationships().begin(); it != st.relationships().end(); ++it) {
            switch (it.value()) {
            case Relationship::Friend:
                (st.status(it.key()) == QLatin1String("offline") ? offline : online) << it.key();
                break;
            case Relationship::Incoming:
                incoming << it.key();
                break;
            case Relationship::Outgoing:
                outgoing << it.key();
                break;
            default:
                break;
            }
        }
        auto byName = [&st](QStringList &l) {
            std::sort(l.begin(), l.end(), [&st](const QString &a, const QString &b) {
                return st.displayName(a).compare(st.displayName(b), Qt::CaseInsensitive) < 0;
            });
        };
        byName(online);
        byName(offline);
        auto add = [this, &st](const QString &header, const QStringList &ids, const QString &sub) {
            if (ids.isEmpty())
                return;
            rows.append({Row::Header, QString(), QStringLiteral("%1 (%2)").arg(header).arg(ids.size()), QString(), QColor(), 0, 0});
            for (const QString &id : ids) {
                Row r;
                r.kind = Row::Person;
                r.id = id;
                r.text = st.displayName(id);
                r.sub = sub.isEmpty() ? st.activity(id) : sub;
                if (r.sub.isEmpty())
                    r.sub = st.user(id).username;
                rows << r;
            }
        };
        add(QObject::tr("Requests"), incoming, QObject::tr("Wants to be your buddy — right-click to accept"));
        add(QObject::tr("Online"), online, QString());
        add(QObject::tr("Offline"), offline, QString());
        add(QObject::tr("Pending"), outgoing, QObject::tr("Request sent"));
        if (rows.isEmpty())
            rows.append({Row::Empty, QString(), QObject::tr("No buddies yet. Add one below by username."), QString(), QColor(), 0, 0});
        relayout();
    }
};

BuddyList::BuddyList(QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_view(new View(this))
    , m_add(new QLineEdit(this))
{
    setWindowTitle(tr("Buddies"));
    resize(260, 480);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 8);
    lay->setSpacing(8);
    lay->addWidget(m_view, 1);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(8, 0, 8, 0);
    m_add->setPlaceholderText(tr("Add a buddy by username"));
    auto *btn = new QPushButton(tr("Add"), this);
    row->addWidget(m_add, 1);
    row->addWidget(btn);
    lay->addLayout(row);
    auto add = [this] {
        const QString name = m_add->text().trimmed();
        if (name.isEmpty())
            return;
        Client::instance().addFriend(name, [this](const QString &err) {
            if (err.isEmpty()) {
                m_add->clear();
                m_add->setPlaceholderText(tr("Request sent"));
            } else {
                m_add->setPlaceholderText(err);
                m_add->clear();
            }
        });
    };
    connect(btn, &QPushButton::clicked, this, add);
    connect(m_add, &QLineEdit::returnPressed, this, add);
    m_view->clicked = [this](const Row &r, const QPoint &) {
        if (r.kind == Row::Person && Store::instance().relationship(r.id) == Relationship::Friend)
            emit messageRequested(r.id);
    };
    m_view->menu = [this](const Row &r, const QPoint &g) {
        if (r.kind != Row::Person)
            return;
        const int rel = Store::instance().relationship(r.id);
        QMenu menu(this);
        menu.setStyleSheet(Style::instance().menuStyleSheet());
        if (rel == Relationship::Incoming) {
            menu.addAction(tr("Accept"), this, [id = r.id] { Client::instance().acceptFriend(id); });
            menu.addAction(tr("Ignore"), this, [id = r.id] { Client::instance().removeRelationship(id); });
        } else if (rel == Relationship::Outgoing) {
            menu.addAction(tr("Cancel Request"), this, [id = r.id] { Client::instance().removeRelationship(id); });
        } else {
            menu.addAction(tr("Send Message"), this, [this, id = r.id] { emit messageRequested(id); });
            menu.addAction(tr("Remove Buddy"), this, [id = r.id] { Client::instance().removeRelationship(id); });
        }
        menu.exec(g);
    };
    connect(&Store::instance(), &Store::relationshipsChanged, this, [this] { m_view->reload(); });
    connect(&Store::instance(), &Store::presenceChanged, this, [this] { m_view->reload(); });
    m_view->reload();
}

void BuddyList::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Style::c().composerBg);
}

ImageViewer::ImageViewer(const QString &preview, const QString &original, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_preview(preview)
    , m_original(original)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QUrl(original).fileName());
    resize(720, 560);
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->addStretch();
    auto *open = new QPushButton(tr("Open in Browser"), this);
    connect(open, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl(m_original)); });
    lay->addWidget(open, 0, Qt::AlignBottom);
    Images::instance().get(m_original);
    connect(&Images::instance(), &Images::loaded, this, [this] { update(); });
}

void ImageViewer::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0x1c, 0x1c, 0x1e));
    QImage img = Images::instance().get(m_original);
    if (img.isNull())
        img = Images::instance().get(m_preview);
    if (img.isNull()) {
        p.setPen(QColor(0xaa, 0xaa, 0xaa));
        p.drawText(rect(), Qt::AlignCenter, tr("Loading…"));
        return;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRect area = rect().adjusted(16, 16, -16, -56);
    QSizeF s = img.size();
    if (s.width() > area.width() || s.height() > area.height())
        s = s.scaled(area.size(), Qt::KeepAspectRatio);
    p.drawImage(QRectF(area.center().x() - s.width() / 2, area.center().y() - s.height() / 2, s.width(), s.height()), img);
}

void ImageViewer::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Space)
        close();
}

void ImageViewer::mouseDoubleClickEvent(QMouseEvent *)
{
    close();
}

SignInSheet::SignInSheet(QWidget *parent)
    : QWidget(parent)
    , m_panel(new QWidget(this))
    , m_login(new QLineEdit(m_panel))
    , m_password(new QLineEdit(m_panel))
    , m_token(new QLineEdit(m_panel))
    , m_code(new QLineEdit(m_panel))
    , m_error(new QLabel(m_panel))
    , m_title(new QLabel(m_panel))
    , m_note(new QLabel(m_panel))
    , m_go(new QPushButton(tr("Sign In"), m_panel))
    , m_switch(new QPushButton(m_panel))
    , m_remember(new QCheckBox(tr("Keep me signed in"), m_panel))
{
    m_panel->setObjectName(QStringLiteral("sheet"));
    m_panel->setFixedWidth(400);
    auto *lay = new QVBoxLayout(m_panel);
    lay->setContentsMargins(24, 22, 24, 20);
    lay->setSpacing(8);
    m_title->setText(tr("Sign in to Discord"));
    m_title->setFont(Style::font(15, true));
    lay->addWidget(m_title);
    m_note->setWordWrap(true);
    m_note->setFont(Style::font(11.5));
    m_note->setTextFormat(Qt::RichText);
    lay->addWidget(m_note);
    m_login->setPlaceholderText(tr("Email or phone number"));
    m_password->setPlaceholderText(tr("Password"));
    m_password->setEchoMode(QLineEdit::Password);
    m_token->setPlaceholderText(tr("Token"));
    m_token->setEchoMode(QLineEdit::Password);
    m_code->setPlaceholderText(tr("6-digit code from your authenticator app"));
    for (QLineEdit *e : {m_login, m_password, m_token, m_code}) {
        e->setMinimumHeight(24);
        e->setStyleSheet(QStringLiteral("QLineEdit { border: 1px solid %1; border-radius: 4px; padding: 2px 6px; }").arg(Style::c().fieldBorder.name()));
        lay->addWidget(e);
        connect(e, &QLineEdit::returnPressed, this, &SignInSheet::submit);
    }
    m_code->hide();
    m_remember->setChecked(true);
    lay->addWidget(m_remember);
    m_error->setWordWrap(true);
    m_error->setStyleSheet(QStringLiteral("color: %1").arg(Style::c().failed.name()));
    m_error->hide();
    lay->addWidget(m_error);
    auto *buttons = new QHBoxLayout;
    auto *demo = new QPushButton(tr("Try Demo"), m_panel);
    connect(demo, &QPushButton::clicked, this, &SignInSheet::demoRequested);
    buttons->addWidget(m_switch);
    buttons->addStretch();
    buttons->addWidget(demo);
    m_go->setDefault(true);
    buttons->addWidget(m_go);
    lay->addLayout(buttons);
    connect(m_go, &QPushButton::clicked, this, &SignInSheet::submit);
    connect(m_switch, &QPushButton::clicked, this, [this] { setTokenMode(!m_tokenMode); });
    setTokenMode(false);
}

void SignInSheet::setTokenMode(bool on)
{
    m_tokenMode = on;
    m_ticket.clear();
    m_login->setVisible(!on);
    m_password->setVisible(!on);
    m_code->hide();
    m_token->setVisible(on);
    m_switch->setText(on ? tr("Use Password") : tr("Use Token"));
    m_note->setText(on ? tr("Paste your account token. It stays on this computer, in Messages' settings file.")
                       : tr("Messages talks to Discord as your own account, like a browser does. Discord doesn't allow other apps to "
                            "do this and could close the account; use it at your own risk."));
    m_error->hide();
    place();
}

void SignInSheet::reset()
{
    m_password->clear();
    m_code->clear();
    m_ticket.clear();
    m_go->setEnabled(true);
    setTokenMode(m_tokenMode);
}

void SignInSheet::showError(const QString &text)
{
    m_error->setText(text);
    m_error->setVisible(!text.isEmpty());
    m_go->setEnabled(true);
    place();
}

void SignInSheet::submit()
{
    m_error->hide();
    if (m_tokenMode) {
        if (!m_token->text().trimmed().isEmpty())
            emit signedIn(m_token->text().trimmed(), m_remember->isChecked());
        return;
    }
    m_go->setEnabled(false);
    if (!m_ticket.isEmpty()) {
        Client::instance().mfaLogin(m_ticket, m_code->text().trimmed(), [this](const QString &token, const QString &err) {
            if (!token.isEmpty())
                emit signedIn(token, m_remember->isChecked());
            else
                showError(err);
        });
        return;
    }
    Client::instance().passwordLogin(m_login->text().trimmed(), m_password->text(),
                                     [this](const QString &token, const QString &ticket, const QString &err) {
                                         if (!token.isEmpty()) {
                                             emit signedIn(token, m_remember->isChecked());
                                         } else if (!ticket.isEmpty()) {
                                             m_ticket = ticket;
                                             m_code->show();
                                             m_code->setFocus();
                                             m_go->setEnabled(true);
                                             place();
                                         } else {
                                             showError(err);
                                         }
                                     });
}

void SignInSheet::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0, 0, 0, Style::dark() ? 90 : 40));
    const QRect r = m_panel->geometry();
    for (int i = 0; i < 10; ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 10));
        p.drawRoundedRect(r.adjusted(-i, -1, i, i), 6, 6);
    }
    p.fillRect(r, Style::dark() ? QColor(0x2d, 0x2d, 0x2f) : QColor(0xec, 0xec, 0xec));
}

void SignInSheet::place()
{
    m_panel->adjustSize();
    m_panel->move((width() - m_panel->width()) / 2, 0);
}

void SignInSheet::resizeEvent(QResizeEvent *)
{
    place();
}

PreferencesDialog::PreferencesDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto *tabs = new QTabWidget(this);
    auto *lay = new QVBoxLayout(this);
    lay->addWidget(tabs);

    auto *general = new QWidget;
    auto *form = new QFormLayout(general);
    form->setLabelAlignment(Qt::AlignRight);
    form->setContentsMargins(20, 16, 20, 16);
    form->setVerticalSpacing(10);
    auto *appearance = new QComboBox;
    appearance->addItems({tr("Automatic"), tr("Light"), tr("Dark")});
    appearance->setCurrentIndex(int(Style::instance().mode()));
    connect(appearance, &QComboBox::currentIndexChanged, this, [](int i) { Style::instance().setMode(Style::Mode(i)); });
    form->addRow(tr("Appearance:"), appearance);
    auto *bubbles = new QComboBox;
    bubbles->addItems({tr("A colour for each person"), tr("Their role colour"), tr("Classic grey")});
    bubbles->setCurrentIndex(int(Style::instance().bubbleColors()));
    connect(bubbles, &QComboBox::currentIndexChanged, this, [](int i) { Style::instance().setBubbleColors(Style::BubbleColors(i)); });
    form->addRow(tr("Bubble colours:"), bubbles);
    auto *size = new QSlider(Qt::Horizontal);
    size->setRange(10, 20);
    size->setValue(Style::instance().textSize());
    connect(size, &QSlider::valueChanged, this, [](int v) { Style::instance().setTextSize(v); });
    form->addRow(tr("Text size:"), size);
    auto check = [form](const QString &label, const QString &key, bool def) {
        auto *c = new QCheckBox(label);
        c->setChecked(QSettings().value(key, def).toBool());
        QObject::connect(c, &QCheckBox::toggled, c, [key](bool on) { QSettings().setValue(key, on); });
        form->addRow(QString(), c);
        return c;
    };
    check(tr("Show notifications for new messages"), QStringLiteral("Notifications"), true);
    check(tr("Play sound effects"), QStringLiteral("Sounds"), true);
    check(tr("Show link previews"), QStringLiteral("LinkPreviews"), true);
    tabs->addTab(general, tr("General"));

    auto *account = new QWidget;
    auto *af = new QFormLayout(account);
    af->setContentsMargins(20, 16, 20, 16);
    af->setVerticalSpacing(10);
    const User me = Store::instance().me();
    af->addRow(tr("Signed in as:"), new QLabel(me.id.isEmpty() ? tr("Not signed in") : QStringLiteral("%1 (%2)").arg(me.displayName(), me.username)));
    auto *status = new QComboBox;
    const QStringList keys = {QStringLiteral("online"), QStringLiteral("idle"), QStringLiteral("dnd"), QStringLiteral("invisible")};
    status->addItems({tr("Available"), tr("Away"), tr("Do Not Disturb"), tr("Invisible")});
    status->setCurrentIndex(qMax(0, keys.indexOf(Store::instance().myStatus())));
    connect(status, &QComboBox::currentIndexChanged, this, [keys](int i) { Client::instance().setStatus(keys.value(i)); });
    af->addRow(tr("Status:"), status);
    auto *out = new QPushButton(tr("Sign Out"));
    connect(out, &QPushButton::clicked, this, [this] {
        Client::instance().signOut();
        close();
    });
    af->addRow(QString(), out);
    tabs->addTab(account, tr("Account"));
    resize(440, 300);
}
