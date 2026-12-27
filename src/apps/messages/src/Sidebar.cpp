#include "Sidebar.h"
#include "Chrome.h"
#include "Client.h"
#include "Images.h"
#include "Markdown.h"
#include "Store.h"
#include "Style.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

namespace {
class SwitchStrip : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        const Palette &c = Style::c();
        QPainter p(this);
        p.fillRect(rect(), c.listBg);
        p.setPen(QPen(c.listLine, 1));
        p.drawLine(QPointF(0, height() - 0.5), QPointF(width(), height() - 0.5));
    }
};
}

Sidebar::Sidebar(QWidget *parent)
    : QAbstractScrollArea(parent)
    , m_switch(new Segmented({tr("Messages"), tr("Servers")}, new SwitchStrip(this)))
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    viewport()->setMouseTracking(true);
    viewport()->setAutoFillBackground(false);
    setViewportMargins(0, m_headerH, 0, 0);
    connect(m_switch, &Segmented::currentChanged, this, [this](int i) { setMode(i == 0 ? DMs : Servers); });

    m_rebuild.setSingleShot(true);
    m_rebuild.setInterval(30);
    connect(&m_rebuild, &QTimer::timeout, this, &Sidebar::rebuild);
    m_prefetch.setInterval(400);
    connect(&m_prefetch, &QTimer::timeout, this, [this] {
        while (!m_prefetchQueue.isEmpty()) {
            const QString id = m_prefetchQueue.takeFirst();
            if (!Store::instance().historyLoaded(id)) {
                Client::instance().loadHistory(id);
                return;
            }
        }
        m_prefetch.stop();
    });

    Store &st = Store::instance();
    auto later = [this] { m_rebuild.start(); };
    connect(&st, &Store::readyChanged, this, later);
    connect(&st, &Store::guildsChanged, this, later);
    connect(&st, &Store::channelsChanged, this, later);
    connect(&st, &Store::readStateChanged, this, later);
    connect(&st, &Store::messagesReset, this, [this] { viewport()->update(); });
    connect(&st, &Store::messageAdded, this, later);
    connect(&st, &Store::messageRemoved, this, [this] { viewport()->update(); });
    connect(&st, &Store::messageUpdated, this, [this] { viewport()->update(); });
    connect(&st, &Store::presenceChanged, this, [this] { viewport()->update(); });
    connect(&st, &Store::typingChanged, this, [this] { viewport()->update(); });
    connect(&Images::instance(), &Images::loaded, this, [this] { viewport()->update(); });
    connect(&Style::instance(), &Style::changed, this, [this] { viewport()->update(); update(); });
    rebuild();
}

void Sidebar::setMode(Mode m)
{
    if (m == Channels && m_guild.isEmpty())
        m = Servers;
    m_mode = m;
    m_switch->setCurrent(m == DMs ? 0 : 1);
    verticalScrollBar()->setValue(0);
    rebuild();
    emit modeChanged(m);
}

void Sidebar::openGuild(const QString &guildId)
{
    m_guild = guildId;
    setMode(Channels);
}

void Sidebar::setCurrentChannel(const QString &id)
{
    m_current = id;
    const Channel c = Store::instance().channel(id);
    if (ChannelType::isPrivate(c.type)) {
        if (m_mode != DMs)
            setMode(DMs);
    } else if (!c.guildId.isEmpty() && (m_mode != Channels || m_guild != c.guildId)) {
        m_guild = c.guildId;
        setMode(Channels);
    }
    viewport()->update();
    for (const Row &r : m_rows) {
        if (r.id == id && (r.kind == Conversation || r.kind == ChannelRow)) {
            const int top = verticalScrollBar()->value();
            if (r.y < top)
                verticalScrollBar()->setValue(r.y);
            else if (r.y + r.h > top + viewport()->height())
                verticalScrollBar()->setValue(r.y + r.h - viewport()->height());
        }
    }
}

void Sidebar::setFilter(const QString &text)
{
    m_filter = text.trimmed();
    rebuild();
}

void Sidebar::updateDots()
{
    const Store &st = Store::instance();
    m_switch->setDot(0, st.totalUnreadDMs() > 0);
    bool guildUnread = false;
    for (const QString &g : st.orderedGuilds())
        if (st.guildMentions(g) > 0 || st.guildUnread(g)) {
            guildUnread = true;
            break;
        }
    m_switch->setDot(1, guildUnread);
}

void Sidebar::rebuild()
{
    const Store &st = Store::instance();
    m_rows.clear();
    auto match = [this](const QString &s) { return m_filter.isEmpty() || s.contains(m_filter, Qt::CaseInsensitive); };
    if (m_mode == DMs) {
        for (const QString &id : st.privateChannels()) {
            if (!match(st.channelTitle(id)))
                continue;
            m_rows.append({Conversation, id, 0, 0, QString()});
        }
    } else if (m_mode == Servers) {
        for (const Store::Folder &f : st.folders()) {
            QVector<Row> inFolder;
            for (const QString &g : f.guildIds)
                if (match(st.guild(g).name))
                    inFolder.append({Guild, g, 0, 0, QString()});
            if (inFolder.isEmpty())
                continue;
            if (!f.name.isEmpty())
                m_rows.append({FolderHeader, QString(), 0, 0, f.name});
            m_rows += inFolder;
        }
    } else {
        m_rows.append({BackRow, m_guild, 0, 0, QString()});
        QString pendingCategory;
        for (const QString &id : st.guildChannels(m_guild)) {
            const Channel c = st.channel(id);
            if (c.type == ChannelType::Category) {
                pendingCategory = id;
                continue;
            }
            if (!match(c.name))
                continue;
            if (!pendingCategory.isEmpty()) {
                m_rows.append({Category, pendingCategory, 0, 0, QString()});
                pendingCategory.clear();
            }
            m_rows.append({ChannelRow, id, 0, 0, QString()});
        }
    }
    updateDots();
    relayout();
}

void Sidebar::relayout()
{
    int y = 0;
    for (Row &r : m_rows) {
        switch (r.kind) {
        case Conversation:
        case Guild:
            r.h = 62;
            break;
        case FolderHeader:
            r.h = 26;
            break;
        case Category:
            r.h = 26;
            break;
        case ChannelRow:
            r.h = ChannelType::isThread(Store::instance().channel(r.id).type) ? 24 : 28;
            break;
        case BackRow:
            r.h = 44;
            break;
        }
        r.y = y;
        y += r.h;
    }
    m_contentH = y;
    verticalScrollBar()->setRange(0, qMax(0, m_contentH - viewport()->height()));
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setSingleStep(31);
    viewport()->update();
}

void Sidebar::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    m_switch->parentWidget()->setGeometry(0, 0, width(), m_headerH);
    m_switch->setGeometry(12, 6, width() - 24, 22);
    relayout();
}

bool Sidebar::viewportEvent(QEvent *e)
{
    return QAbstractScrollArea::viewportEvent(e);
}

int Sidebar::rowAt(int y) const
{
    const int cy = y + verticalScrollBar()->value();
    for (int i = 0; i < m_rows.size(); ++i)
        if (cy >= m_rows[i].y && cy < m_rows[i].y + m_rows[i].h)
            return i;
    return -1;
}

QString Sidebar::preview(const QString &channelId) const
{
    const Store &st = Store::instance();
    const QStringList typing = st.typing(channelId);
    if (!typing.isEmpty())
        return tr("%1 is typing…").arg(st.displayName(typing.first(), st.channel(channelId).guildId));
    const QVector<Message> &msgs = st.messages(channelId);
    if (msgs.isEmpty())
        return QString();
    const Message &m = msgs.last();
    QString text = Markdown::toPlain(m.content, m.guildId);
    if (text.isEmpty() && !m.attachments.isEmpty())
        text = m.attachments.first().isImage() ? tr("Image") : tr("Attachment: %1").arg(m.attachments.first().filename);
    if (text.isEmpty() && !m.stickers.isEmpty())
        text = tr("Sticker: %1").arg(m.stickers.first().name);
    if (text.isEmpty() && !m.embeds.isEmpty())
        text = m.embeds.first().title.isEmpty() ? m.embeds.first().description : m.embeds.first().title;
    if (st.channel(channelId).type == ChannelType::GroupDM && m.authorId != st.me().id)
        text = st.displayName(m.authorId) + QStringLiteral(": ") + text;
    if (m.authorId == st.me().id && !text.isEmpty())
        text = tr("You: %1").arg(text);
    return text;
}

QString Sidebar::timeLabel(const QString &channelId) const
{
    const Channel c = Store::instance().channel(channelId);
    if (c.lastMessageId.isEmpty())
        return QString();
    const QDateTime t = Snowflake::time(c.lastMessageId).toLocalTime();
    const QDate today = QDate::currentDate();
    const QLocale loc;
    if (t.date() == today)
        return Style::timeText(t.time());
    if (t.date() == today.addDays(-1))
        return tr("Yesterday");
    if (t.date() > today.addDays(-7))
        return loc.dayName(t.date().dayOfWeek(), QLocale::LongFormat);
    return loc.toString(t.date(), QLocale::ShortFormat);
}

void Sidebar::queuePrefetch(const QString &channelId)
{
    if (m_prefetched.contains(channelId) || Store::instance().historyLoaded(channelId)
        || Store::instance().channel(channelId).lastMessageId.isEmpty())
        return;
    m_prefetched.insert(channelId);
    m_prefetchQueue << channelId;
    if (!m_prefetch.isActive())
        m_prefetch.start();
}

void Sidebar::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), c.listBg);
    const int top = verticalScrollBar()->value();
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &r = m_rows[i];
        if (r.y + r.h < top || r.y > top + viewport()->height())
            continue;
        const bool sel = (r.kind == Conversation || r.kind == ChannelRow) && r.id == m_current;
        paintRow(p, r, r.y - top, sel || (r.kind == Guild && i == m_hover && false));
    }
    if (m_mode != Channels) {
        p.setPen(QPen(c.listLine, 1));
        for (int y = m_contentH - top + 62; y < viewport()->height(); y += 62)
            p.drawLine(QPointF(0, y - 0.5), QPointF(width(), y - 0.5));
    }
    if (m_rows.isEmpty()) {
        p.setPen(c.listPreview);
        p.setFont(Style::font(12));
        QString text;
        if (!Client::instance().signedIn())
            text = QString();
        else if (!Store::instance().ready() && !Client::instance().demo())
            text = tr("Loading…");
        else if (!m_filter.isEmpty())
            text = tr("No Results");
        else
            text = m_mode == DMs ? tr("No Conversations") : tr("No Servers");
        p.drawText(QRect(0, 20, viewport()->width(), 30), Qt::AlignCenter, text);
    }
}

static void drawBadge(QPainter &p, const QPointF &rightCentre, int count)
{
    const QString t = count > 99 ? QStringLiteral("99+") : QString::number(count);
    p.setFont(Style::font(10.5, true));
    const qreal w = qMax(18.0, QFontMetricsF(p.font()).horizontalAdvance(t) + 10);
    const QRectF r(rightCentre.x() - w, rightCentre.y() - 8, w, 16);
    p.setPen(Qt::NoPen);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, Style::c().badge.lighter(115));
    g.setColorAt(1, Style::c().badge);
    p.setBrush(g);
    p.drawRoundedRect(r, 8, 8);
    p.setPen(Qt::white);
    p.drawText(r, Qt::AlignCenter, t);
}

static QImage guildIcon(const QString &guildId, int px, qreal dpr)
{
    const QString url = Images::guildIconUrl(guildId, 128);
    QImage src = url.isEmpty() || url.startsWith(QLatin1String("demo:")) ? QImage() : Images::instance().get(url);
    const QString name = Store::instance().guild(guildId).name;
    if (src.isNull()) {
        QColor bg = QColor::fromHsl(int(qHash(guildId) % 360), 90, 120);
        if (url.startsWith(QLatin1String("demo:")))
            bg = QColor(url.mid(5));
        return Images::initials(name, px, dpr, bg);
    }
    QImage out(QSize(px, px) * dpr, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, px, px), px * 0.22, px * 0.22);
    p.setClipPath(clip);
    p.drawImage(QRectF(0, 0, px, px), src);
    return out;
}

void Sidebar::paintRow(QPainter &p, const Row &r, int y, bool selected)
{
    const Palette &c = Style::c();
    const Store &st = Store::instance();
    const qreal dpr = devicePixelRatioF();
    const int w = viewport()->width();
    p.setRenderHint(QPainter::Antialiasing);
    const QRect rr(0, y, w, r.h);

    if (selected) {
        QLinearGradient g(rr.topLeft(), rr.bottomLeft());
        g.setColorAt(0, c.listSelTop);
        g.setColorAt(1, c.listSelBottom);
        p.fillRect(rr, g);
        p.fillRect(QRect(0, y, w, 1), c.listSelLine);
        p.fillRect(QRect(0, y + r.h - 1, w, 1), c.listSelLine);
    }

    if (r.kind == Conversation || r.kind == Guild) {
        if (!selected) {
            p.setPen(QPen(c.listLine, 1));
            p.drawLine(QPointF(0, y + r.h - 0.5), QPointF(w, y + r.h - 0.5));
        }
        const QRect av(16, y + 11, 40, 40);
        QString name, prev, time;
        bool unread = false, muted = false;
        int mentions = 0;
        if (r.kind == Conversation) {
            const Channel ch = st.channel(r.id);
            name = st.channelTitle(r.id);
            if (ch.type == ChannelType::DM) {
                p.drawImage(av, Images::avatar(ch.recipientIds.value(0), QString(), 40, dpr));
                Glyphs::statusDot(p, QPointF(av.right() - 2, av.bottom() - 2), 5, st.status(ch.recipientIds.value(0)),
                                  selected ? c.listSelBottom : c.listBg);
            } else {
                const QString icon = Images::channelIconUrl(r.id);
                const QImage img = icon.isEmpty() ? QImage() : Images::instance().get(icon);
                if (!img.isNull()) {
                    QPainterPath clip;
                    clip.addRoundedRect(QRectF(av), 5, 5);
                    p.save();
                    p.setClipPath(clip);
                    p.drawImage(av, img);
                    p.restore();
                } else {
                    p.drawImage(QRect(av.left(), av.top(), 28, 28), Images::avatar(ch.recipientIds.value(0), QString(), 28, dpr));
                    p.drawImage(QRect(av.left() + 12, av.top() + 12, 28, 28),
                                Images::avatar(ch.recipientIds.value(1, st.me().id), QString(), 28, dpr));
                }
            }
            prev = preview(r.id);
            time = timeLabel(r.id);
            unread = st.isUnread(r.id);
            muted = st.isMuted(r.id);
            if (prev.isEmpty())
                queuePrefetch(r.id);
        } else {
            const ::Guild g = st.guild(r.id);
            name = g.name;
            p.drawImage(av, guildIcon(r.id, 40, dpr));
            unread = st.guildUnread(r.id);
            mentions = st.guildMentions(r.id);
            muted = st.guildMuted(r.id);
            int textCount = 0;
            for (const QString &cid : g.channelIds)
                if (ChannelType::isTextLike(st.channel(cid).type) && !ChannelType::isThread(st.channel(cid).type))
                    ++textCount;
            prev = g.unavailable ? tr("Unavailable right now") : (textCount == 1 ? tr("1 channel") : tr("%1 channels").arg(textCount));
            if (muted)
                prev += tr(" · Muted");
        }
        if (unread && !muted) {
            p.setPen(Qt::NoPen);
            QRadialGradient dg(QPointF(7, y + 29), 5);
            dg.setColorAt(0, c.unreadDot.lighter(130));
            dg.setColorAt(1, c.unreadDot);
            p.setBrush(dg);
            p.drawEllipse(QPointF(8, y + 31), 4, 4);
        }
        const int tx = av.right() + 10;
        p.setFont(Style::font(11));
        const int tw = time.isEmpty() ? 0 : QFontMetrics(p.font()).horizontalAdvance(time);
        if (!time.isEmpty()) {
            p.setPen(selected ? c.listSelTime : c.listTime);
            p.drawText(QRect(w - 10 - tw, y + 9, tw, 16), Qt::AlignRight | Qt::AlignVCenter, time);
        }
        int right = w - 10 - tw - 6;
        if (mentions > 0) {
            drawBadge(p, QPointF(w - 10, y + 17), mentions);
            right = w - 40;
        }
        p.setFont(Style::font(12.5, true));
        QColor nameCol = selected ? c.listSelText : c.listName;
        if (muted)
            nameCol.setAlpha(140);
        p.setPen(nameCol);
        p.drawText(QRect(tx, y + 8, right - tx, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(p.font()).elidedText(name, Qt::ElideRight, right - tx));
        p.setFont(Style::font(11.5));
        p.setPen(selected ? c.listSelText.lighter(Style::dark() ? 80 : 300) : c.listPreview);
        const QFontMetrics fm(p.font());
        const int pw = w - tx - 10;
        QString line1 = prev, line2;
        if (fm.horizontalAdvance(prev) > pw) {
            int cut = prev.size();
            while (cut > 0 && fm.horizontalAdvance(prev.left(cut)) > pw)
                cut = prev.lastIndexOf(QLatin1Char(' '), cut - 1);
            if (cut <= 0)
                cut = int(prev.size() * pw / qMax(1, fm.horizontalAdvance(prev)));
            line1 = prev.left(cut);
            line2 = fm.elidedText(prev.mid(cut).trimmed(), Qt::ElideRight, pw);
        }
        p.drawText(QRect(tx, y + 26, pw, 15), Qt::AlignLeft | Qt::AlignVCenter, line1);
        p.drawText(QRect(tx, y + 40, pw, 15), Qt::AlignLeft | Qt::AlignVCenter, line2);
        return;
    }

    if (r.kind == FolderHeader || r.kind == Category) {
        p.setFont(Style::font(10.5, true));
        p.setPen(c.listHeader);
        const QString text = r.kind == FolderHeader ? r.label : st.channel(r.id).name;
        const bool muted = r.kind == Category && st.isMuted(r.id);
        if (r.kind == FolderHeader)
            Glyphs::paint(p, Glyphs::Folder, QRectF(10, y + 7, 13, 13), c.listHeader);
        QColor col = c.listHeader;
        if (muted)
            col.setAlpha(120);
        p.setPen(col);
        p.drawText(QRect(r.kind == FolderHeader ? 28 : 12, y + 8, w - 24, 16), Qt::AlignLeft | Qt::AlignVCenter, text.toUpper());
        return;
    }

    if (r.kind == BackRow) {
        const ::Guild g = st.guild(r.id);
        p.setPen(QPen(c.listLine, 1));
        p.drawLine(QPointF(0, y + r.h - 0.5), QPointF(w, y + r.h - 0.5));
        Glyphs::paint(p, Glyphs::Back, QRectF(8, y + 14, 16, 16), c.listTime);
        p.drawImage(QRect(28, y + 8, 28, 28), guildIcon(r.id, 28, dpr));
        p.setFont(Style::font(13, true));
        p.setPen(c.listName);
        p.drawText(QRect(64, y, w - 72, r.h), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(p.font()).elidedText(g.name, Qt::ElideRight, w - 72));
        return;
    }

    const Channel ch = st.channel(r.id);
    const bool thread = ChannelType::isThread(ch.type);
    const bool voice = ch.type == ChannelType::GuildVoice || ch.type == ChannelType::Stage;
    const bool unread = st.isUnread(r.id);
    const bool muted = st.isMuted(r.id);
    const int mentions = st.mentionCount(r.id);
    QColor col = selected ? c.listSelText : (unread && !muted ? c.listName : c.listPreview);
    if (muted)
        col.setAlpha(110);
    const int indent = thread ? 30 : 12;
    Glyphs::Id g = Glyphs::Hash;
    if (thread)
        g = Glyphs::Thread;
    else if (voice)
        g = Glyphs::Speaker;
    else if (ch.type == ChannelType::Announcement)
        g = Glyphs::Megaphone;
    else if (ch.type == ChannelType::Forum || ch.type == ChannelType::Media)
        g = Glyphs::Forum;
    else if (!(st.permissions(r.id) & Perm::SendMessages))
        g = Glyphs::Lock;
    Glyphs::paint(p, g, QRectF(indent, y + (r.h - 14) / 2.0, 14, 14), col);
    if (unread && !muted && !selected) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.unreadDot);
        p.drawEllipse(QPointF(5, y + r.h / 2.0), 3, 3);
    }
    p.setFont(Style::font(thread ? 12 : 12.5, unread && !muted));
    p.setPen(col);
    const int right = mentions > 0 ? w - 36 : w - 10;
    const int tx = indent + 20;
    p.drawText(QRect(tx, y, right - tx, r.h), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(p.font()).elidedText(ch.name, Qt::ElideRight, right - tx));
    if (mentions > 0)
        drawBadge(p, QPointF(w - 10, y + r.h / 2.0), mentions);
}

void Sidebar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const int i = rowAt(int(e->position().y()));
    if (i < 0)
        return;
    const Row r = m_rows[i];
    switch (r.kind) {
    case Conversation:
    case ChannelRow: {
        const Channel ch = Store::instance().channel(r.id);
        if (ch.type == ChannelType::Forum || ch.type == ChannelType::Media) {
            break;
        }
        m_current = r.id;
        viewport()->update();
        emit channelActivated(r.id);
        break;
    }
    case Guild:
        openGuild(r.id);
        break;
    case BackRow:
        setMode(Servers);
        break;
    default:
        break;
    }
}

void Sidebar::mouseMoveEvent(QMouseEvent *e)
{
    const int i = rowAt(int(e->position().y()));
    if (i != m_hover) {
        m_hover = i;
        const bool clickable = i >= 0 && m_rows[i].kind != FolderHeader && m_rows[i].kind != Category;
        viewport()->setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (i >= 0 && m_rows[i].kind == ChannelRow) {
            const Channel ch = Store::instance().channel(m_rows[i].id);
            QString tip = ch.topic;
            if (ch.type == ChannelType::GuildVoice || ch.type == ChannelType::Stage)
                tip = tr("Voice channel — you can read and send its text chat here; voice calls aren't supported.");
            viewport()->setToolTip(tip);
        } else {
            viewport()->setToolTip(QString());
        }
    }
}

void Sidebar::leaveEvent(QEvent *)
{
    m_hover = -1;
}

void Sidebar::contextMenuEvent(QContextMenuEvent *e)
{
    const int i = rowAt(viewport()->mapFrom(this, e->pos()).y());
    if (i < 0)
        return;
    const Row r = m_rows[i];
    Store &st = Store::instance();
    Client &cl = Client::instance();
    QMenu menu(this);
    menu.setStyleSheet(Style::instance().menuStyleSheet());
    auto markRead = [&st, &cl](const QString &cid) {
        const Channel ch = st.channel(cid);
        if (!ch.lastMessageId.isEmpty())
            cl.ack(cid, ch.lastMessageId);
    };
    if (r.kind == Conversation || r.kind == ChannelRow) {
        menu.addAction(tr("Mark as Read"), this, [=] { markRead(r.id); });
        const bool muted = st.isMuted(r.id);
        menu.addAction(muted ? tr("Unmute Conversation") : tr("Mute Conversation"), this,
                       [=, &cl, &st] { cl.setMuted(st.channel(r.id).guildId, r.id, !muted); });
        menu.addSeparator();
        if (r.kind == ChannelRow) {
            const QString gid = st.channel(r.id).guildId;
            menu.addAction(tr("Copy Link"), this, [=] {
                QApplication::clipboard()->setText(QStringLiteral("https://discord.com/channels/%1/%2").arg(gid, r.id));
            });
        } else {
            menu.addAction(tr("Close Conversation"), this, [=, &cl] { cl.closeDM(r.id); });
        }
        menu.addAction(tr("Copy ID"), this, [=] { QApplication::clipboard()->setText(r.id); });
    } else if (r.kind == Guild || r.kind == BackRow) {
        menu.addAction(tr("Mark Server as Read"), this, [=, &st] {
            for (const QString &cid : st.guild(r.id).channelIds)
                if (st.isUnread(cid) || st.mentionCount(cid))
                    markRead(cid);
        });
        const bool muted = st.guildMuted(r.id);
        menu.addAction(muted ? tr("Unmute Server") : tr("Mute Server"), this, [=, &cl] { cl.setMuted(r.id, QString(), !muted); });
        menu.addSeparator();
        menu.addAction(tr("Copy ID"), this, [=] { QApplication::clipboard()->setText(r.id); });
        menu.addAction(tr("Leave Server…"), this, [=, &cl] { cl.leaveGuild(r.id); });
    } else {
        return;
    }
    menu.exec(e->globalPos());
}

void Sidebar::selectNext(int delta)
{
    QStringList ids;
    for (const Row &r : m_rows)
        if (r.kind == Conversation || r.kind == ChannelRow)
            ids << r.id;
    if (ids.isEmpty())
        return;
    int i = ids.indexOf(m_current);
    i = i < 0 ? 0 : qBound(0, i + delta, int(ids.size()) - 1);
    m_current = ids[i];
    setCurrentChannel(m_current);
    emit channelActivated(m_current);
}

void Sidebar::activateFirstMatch()
{
    for (const Row &r : m_rows) {
        if (r.kind == Conversation || r.kind == ChannelRow) {
            m_current = r.id;
            viewport()->update();
            emit channelActivated(r.id);
            return;
        }
        if (r.kind == Guild) {
            openGuild(r.id);
            return;
        }
    }
}
