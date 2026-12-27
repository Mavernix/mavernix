#include "ChatView.h"
#include "Chrome.h"
#include "Client.h"
#include "EmojiPicker.h"
#include "Images.h"
#include "Markdown.h"
#include "Panels.h"
#include "Store.h"
#include "Style.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHelpEvent>
#include <QLocale>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextDocument>
#include <QToolTip>
#include <QUrl>
#include <cmath>

namespace {
const int kAvatar = 30;
const int kSide = 10;
const int kGap = 9;
const int kPadX = 11;
const int kPadY = 4;

class ChatDocument : public QTextDocument {
public:
    QStringList pending;

protected:
    QVariant loadResource(int type, const QUrl &name) override
    {
        if (type == QTextDocument::ImageResource && name.scheme().startsWith(QLatin1String("http"))) {
            const QImage img = Images::instance().get(name.toString());
            if (img.isNull()) {
                if (!pending.contains(name.toString()))
                    pending << name.toString();
                QImage blank(1, 1, QImage::Format_ARGB32_Premultiplied);
                blank.fill(Qt::transparent);
                return blank;
            }
            return img;
        }
        return QTextDocument::loadResource(type, name);
    }
};

QString humanSize(qint64 b)
{
    if (b < 1024)
        return QStringLiteral("%1 bytes").arg(b);
    if (b < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(b / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(b / (1024.0 * 1024.0), 0, 'f', 1);
}

QSize fitInto(int w, int h, int maxW, int maxH)
{
    if (w <= 0 || h <= 0)
        return QSize(qMin(maxW, 240), qMin(maxH, 180));
    const qreal s = qMin(1.0, qMin(qreal(maxW) / w, qreal(maxH) / h));
    return QSize(qMax(40, int(w * s)), qMax(30, int(h * s)));
}

QFont emojiFont(qreal px)
{
    return Style::font(px);
}
}

struct ChatView::Doc {
    ChatDocument doc;
    bool jumbo = false;
    bool spoiler = false;
};

ChatView::ChatView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    verticalScrollBar()->setSingleStep(24);

    m_relayout.setSingleShot(true);
    m_relayout.setInterval(0);
    connect(&m_relayout, &QTimer::timeout, this, [this] { rebuild(m_stick, false); });
    m_typingAnim.setInterval(380);
    connect(&m_typingAnim, &QTimer::timeout, this, [this] {
        m_typingPhase = (m_typingPhase + 1) % 3;
        viewport()->update();
    });
    m_ack.setSingleShot(true);
    m_ack.setInterval(500);
    connect(&m_ack, &QTimer::timeout, this, &ChatView::maybeAck);
    m_flashTimer.setInterval(40);
    connect(&m_flashTimer, &QTimer::timeout, this, [this] {
        if (QDateTime::currentMSecsSinceEpoch() > m_flashUntil) {
            m_flashTimer.stop();
            m_flash.clear();
        }
        viewport()->update();
    });

    Store &st = Store::instance();
    connect(&st, &Store::messagesReset, this, [this](const QString &cid) {
        if (cid != m_channel)
            return;
        const bool older = m_loadingOlder;
        m_loadingOlder = false;
        rebuild(!older, older);
        if (!m_pendingJump.isEmpty()) {
            const QString id = m_pendingJump;
            m_pendingJump.clear();
            jumpTo(id);
        }
        m_ack.start();
    });
    connect(&st, &Store::messageAdded, this, [this](const QString &cid, const QString &mid) {
        if (cid != m_channel)
            return;
        const Message *m = Store::instance().message(cid, mid);
        const bool mine = m && m->authorId == Store::instance().me().id;
        rebuild(m_stick || mine, false);
        m_ack.start();
    });
    auto changed = [this](const QString &cid, const QString &mid) {
        if (cid != m_channel)
            return;
        m_docs.remove(mid);
        rebuild(m_stick, false);
    };
    connect(&st, &Store::messageUpdated, this, changed);
    connect(&st, &Store::messageRemoved, this, changed);
    connect(&st, &Store::typingChanged, this, [this](const QString &cid) {
        if (cid == m_channel)
            rebuild(m_stick, false);
    });
    connect(&st, &Store::membersChanged, this, [this](const QString &gid) {
        if (Store::instance().channel(m_channel).guildId == gid)
            m_relayout.start();
    });
    connect(&Style::instance(), &Style::changed, this, [this] {
        m_docs.clear();
        rebuild(m_stick, false);
    });
    connect(&Images::instance(), &Images::loaded, this, &ChatView::docImageLoaded);
}

ChatView::~ChatView() = default;

void ChatView::setChannel(const QString &channelId)
{
    if (channelId == m_channel)
        return;
    m_channel = channelId;
    m_docs.clear();
    m_revealed.clear();
    m_loadingOlder = false;
    m_stick = true;
    m_flash.clear();
    Store &st = Store::instance();
    m_divider.clear();
    if (st.isUnread(channelId)) {
        const QString marker = st.readMarker(channelId);
        for (const Message &m : st.messages(channelId))
            if (Snowflake::less(marker, m.id) && m.authorId != st.me().id) {
                m_divider = m.id;
                break;
            }
        if (m_divider.isEmpty())
            m_divider = QStringLiteral("pending:") + marker;
    }
    if (!st.historyLoaded(channelId))
        Client::instance().loadHistory(channelId);
    rebuild(true, false);
    m_ack.start();
}

void ChatView::scrollToBottom()
{
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    m_stick = true;
}

QString ChatView::lastOwnMessage() const
{
    const Store &st = Store::instance();
    const QVector<Message> &msgs = st.messages(m_channel);
    for (int i = msgs.size() - 1; i >= 0; --i)
        if (msgs[i].authorId == st.me().id && !msgs[i].pending && !msgs[i].isSystem())
            return msgs[i].id;
    return QString();
}

const Message *ChatView::messageFor(const Item &it) const
{
    return Store::instance().message(m_channel, it.id);
}

QString ChatView::dateHeader(const QDateTime &t) const
{
    const QLocale loc;
    const QDate today = QDate::currentDate();
    const QString time = Style::timeText(t.time());
    if (t.date() == today)
        return tr("Today %1").arg(time);
    if (t.date() == today.addDays(-1))
        return tr("Yesterday %1").arg(time);
    if (t.date() > today.addDays(-7))
        return loc.dayName(t.date().dayOfWeek()) + QLatin1Char(' ') + time;
    return loc.toString(t.date(), QStringLiteral("MMM d, yyyy")) + QStringLiteral(", ") + time;
}

static QString systemText(const Message &m)
{
    const Store &st = Store::instance();
    const QString who = st.displayName(m.authorId, m.guildId);
    const QString other = m.mentions.isEmpty() ? QString() : st.displayName(m.mentions.first(), m.guildId);
    switch (m.type) {
    case 1:
        return QObject::tr("%1 added %2 to the conversation.").arg(who, other);
    case 2:
        return other.isEmpty() || other == who ? QObject::tr("%1 left the conversation.").arg(who)
                                               : QObject::tr("%1 removed %2 from the conversation.").arg(who, other);
    case 3:
        return QObject::tr("%1 started a call.").arg(who);
    case 4:
        return QObject::tr("%1 named the conversation “%2”.").arg(who, m.content);
    case 5:
        return QObject::tr("%1 changed the conversation's picture.").arg(who);
    case 6:
        return QObject::tr("%1 pinned a message.").arg(who);
    case 7:
        return QObject::tr("%1 joined the server.").arg(who);
    case 8:
    case 9:
    case 10:
    case 11:
        return QObject::tr("%1 boosted the server!").arg(who);
    case 12:
        return QObject::tr("%1 followed a channel here.").arg(who);
    case 18:
        return QObject::tr("%1 started a thread: %2").arg(who, m.content);
    case 24:
        return QObject::tr("AutoMod blocked a message.");
    case 46:
        return QObject::tr("A poll has closed.");
    default:
        return m.content.isEmpty() ? QObject::tr("%1 did something Messages can't show yet.").arg(who) : Markdown::toPlain(m.content, m.guildId);
    }
}

void ChatView::rebuild(bool keepBottom, bool keepAnchor)
{
    const int oldFromBottom = m_contentH - verticalScrollBar()->value();
    const int oldValue = verticalScrollBar()->value();
    m_items.clear();
    const Store &st = Store::instance();
    if (m_channel.isEmpty()) {
        m_contentH = 0;
        verticalScrollBar()->setRange(0, 0);
        viewport()->update();
        return;
    }
    const Channel ch = st.channel(m_channel);
    const bool group = !ch.guildId.isEmpty() || ch.type == ChannelType::GroupDM;
    const QVector<Message> &msgs = st.messages(m_channel);

    if (!st.historyLoaded(m_channel)) {
        Item it;
        it.kind = Item::Loading;
        m_items << it;
    } else {
        if (st.historyComplete(m_channel)) {
            Item h;
            h.kind = Item::Header;
            const QString name = ChannelType::isPrivate(ch.type) ? st.channelTitle(m_channel) : QStringLiteral("#") + ch.name;
            h.text = tr("Discord with %1").arg(name);
            h.id = QStringLiteral("top");
            m_items << h;
        } else {
            Item it;
            it.kind = Item::Loading;
            m_items << it;
        }
        QDateTime prevTime;
        QString prevAuthor;
        bool prevWasMsg = false;
        for (const Message &m : msgs) {
            bool header = false;
            if (!prevTime.isValid() || prevTime.secsTo(m.timestamp) > 15 * 60) {
                Item h;
                h.kind = Item::Header;
                h.text = dateHeader(m.timestamp);
                m_items << h;
                header = true;
            }
            prevTime = m.timestamp;
            if (m.id == m_divider || (m_divider.startsWith(QLatin1String("pending:")) && Snowflake::less(m_divider.mid(8), m.id)
                                      && m.authorId != st.me().id)) {
                m_divider = m.id;
                Item d;
                d.kind = Item::Divider;
                m_items << d;
                header = true;
            }
            if (m.isSystem()) {
                Item s;
                s.kind = Item::System;
                s.id = m.id;
                s.text = systemText(m);
                m_items << s;
                prevWasMsg = false;
                continue;
            }
            Item it;
            it.kind = Item::Msg;
            it.id = m.id;
            it.authorId = m.authorId;
            it.own = m.authorId == st.me().id;
            it.showName = group && !it.own && (header || !prevWasMsg || prevAuthor != m.authorId);
            const int rc = st.roleColor(m.authorId, ch.guildId);
            it.nameColor = Style::nameColor(m.authorId, rc);
            if (m.pending)
                it.footer = m.failed ? tr("Not Delivered") : tr("Sending…");
            const QString ref = m.refMessageId;
            if (!m.interactionName.isEmpty()) {
                it.replyText = tr("%1 used /%2").arg(st.displayName(m.interactionUser, ch.guildId), m.interactionName);
            } else if (m.type == 19) {
                const Message *r = st.message(m_channel, ref);
                if (r) {
                    QString t = Markdown::toPlain(r->content, r->guildId);
                    if (t.isEmpty())
                        t = r->attachments.isEmpty() ? tr("Click to see the message") : tr("Attachment");
                    it.replyText = st.displayName(r->authorId, ch.guildId) + QStringLiteral(": ") + t;
                } else {
                    it.replyText = tr("Original message was deleted");
                }
            }
            m_items << it;
            prevAuthor = m.authorId;
            prevWasMsg = true;
        }
        for (int i = m_items.size() - 1; i >= 0; --i) {
            if (m_items[i].kind != Item::Msg)
                continue;
            if (m_items[i].own && m_items[i].footer.isEmpty() && ch.type == ChannelType::DM)
                m_items[i].footer = tr("Delivered");
            break;
        }
        const QStringList typing = st.typing(m_channel);
        if (!typing.isEmpty()) {
            Item t;
            t.kind = Item::Typing;
            t.authorId = typing.first();
            if (group) {
                QStringList names;
                for (const QString &u : typing)
                    names << st.displayName(u, ch.guildId);
                t.text = names.size() == 1 ? tr("%1 is typing…").arg(names.first())
                       : names.size() <= 3 ? tr("%1 are typing…").arg(names.join(QStringLiteral(", ")))
                                           : tr("Several people are typing…");
            }
            m_items << t;
            if (!m_typingAnim.isActive())
                m_typingAnim.start();
        } else {
            m_typingAnim.stop();
        }
    }
    layoutItems();
    QScrollBar *sb = verticalScrollBar();
    if (keepAnchor)
        sb->setValue(m_contentH - oldFromBottom);
    else if (keepBottom)
        sb->setValue(sb->maximum());
    else
        sb->setValue(oldValue);
    m_stick = sb->value() >= sb->maximum() - 4;
    viewport()->update();
    QTimer::singleShot(0, this, &ChatView::maybeLoadOlder);
}

std::shared_ptr<ChatView::Doc> ChatView::docFor(const Message &m, const QColor &text)
{
    auto it = m_docs.find(m.id);
    if (it != m_docs.end())
        return *it;
    QString content = m.content;
    if (m.embeds.size() == 1 && (m.embeds[0].type == QLatin1String("image") || m.embeds[0].type == QLatin1String("gifv"))
        && content.trimmed() == m.embeds[0].url)
        content.clear();
    const bool revealed = m_revealed.contains(m.id);
    Markdown::Result r = Markdown::toHtml(content, m.guildId, revealed, text.name());
    QString html = content.trimmed().isEmpty() ? QString() : r.html;
    if (!m.pollQuestion.isEmpty()) {
        QString poll = QStringLiteral("<b>📊 %1</b>").arg(m.pollQuestion.toHtmlEscaped());
        for (const QString &a : m.pollAnswers)
            poll += QStringLiteral("<br>&nbsp;&nbsp;◦ ") + a.toHtmlEscaped();
        html += (html.isEmpty() ? QString() : QStringLiteral("<br>")) + QStringLiteral("<span style=\"color:%1\">%2</span>").arg(text.name(), poll);
    }
    if (html.isEmpty()) {
        m_docs.insert(m.id, nullptr);
        return nullptr;
    }
    if (m.edited.isValid()) {
        QColor ec = text;
        ec.setAlpha(130);
        html += QStringLiteral(" <span style=\"color:%1; font-size:%2px\">(edited)</span>").arg(ec.name(QColor::HexArgb)).arg(Style::instance().textSize() - 3);
    }
    auto d = std::make_shared<Doc>();
    d->jumbo = r.jumbo && m.attachments.isEmpty();
    d->spoiler = r.hasSpoiler;
    d->doc.setDocumentMargin(0);
    QFont f = emojiFont(Style::instance().textSize());
    d->doc.setDefaultFont(f);
    d->doc.setHtml(html);
    m_docs.insert(m.id, d);
    return d;
}

std::shared_ptr<ChatView::Doc> ChatView::embedDoc(const Message &m, int index, const Embed &e)
{
    const QString key = m.id + QStringLiteral("/embed/") + QString::number(index);
    auto it = m_docs.find(key);
    if (it != m_docs.end())
        return *it;
    const Palette &pal = Style::c();
    const int base = Style::instance().textSize();
    QString html;
    auto add = [&html](const QString &s) {
        if (!html.isEmpty())
            html += QStringLiteral("<br>");
        html += s;
    };
    if (!e.providerName.isEmpty())
        add(QStringLiteral("<span style=\"font-size:%1px; color:%2\">%3</span>").arg(base - 3).arg(pal.chatInfo.name(), e.providerName.toHtmlEscaped()));
    if (!e.authorName.isEmpty())
        add(QStringLiteral("<span style=\"font-size:%1px; font-weight:bold; color:%2\">%3</span>").arg(base - 2).arg(pal.embedText.name(), e.authorName.toHtmlEscaped()));
    if (!e.title.isEmpty()) {
        const QString t = Markdown::toHtml(e.title, m.guildId, true, pal.embedTitle.name()).html;
        add(e.url.isEmpty() ? QStringLiteral("<b>%1</b>").arg(t)
                            : QStringLiteral("<a href=\"%1\" style=\"text-decoration:none\"><b>%2</b></a>").arg(e.url.toHtmlEscaped(), t));
    }
    if (!e.description.isEmpty())
        add(Markdown::toHtml(e.description, m.guildId, true, pal.embedText.name()).html);
    for (const Embed::Field &fd : e.fields) {
        add(QStringLiteral("<span style=\"font-weight:bold; color:%1\">%2</span><br>%3")
                .arg(pal.embedText.name(), fd.name.toHtmlEscaped(), Markdown::toHtml(fd.value, m.guildId, true, pal.embedText.name()).html));
    }
    if (!e.footer.isEmpty())
        add(QStringLiteral("<span style=\"font-size:%1px; color:%2\">%3</span>").arg(base - 3).arg(pal.chatInfo.name(), e.footer.toHtmlEscaped()));
    if (html.isEmpty()) {
        m_docs.insert(key, nullptr);
        return nullptr;
    }
    auto d = std::make_shared<Doc>();
    d->doc.setDocumentMargin(0);
    d->doc.setDefaultFont(emojiFont(base - 1));
    d->doc.setHtml(html);
    m_docs.insert(key, d);
    return d;
}

void ChatView::layoutItems()
{
    const int w = viewport()->width();
    m_lastWidth = w;
    int y = 6;
    for (Item &it : m_items) {
        layoutItem(it, w);
        it.y = y;
        y += it.h;
    }
    m_contentH = y + 8;
    QScrollBar *sb = verticalScrollBar();
    sb->setRange(0, qMax(0, m_contentH - viewport()->height()));
    sb->setPageStep(viewport()->height());
}

void ChatView::layoutItem(Item &it, int W)
{
    const Store &st = Store::instance();
    switch (it.kind) {
    case Item::Header:
        it.h = 26;
        return;
    case Item::Divider:
        it.h = 24;
        return;
    case Item::System:
        it.h = 24;
        return;
    case Item::Loading:
        it.h = 34;
        return;
    case Item::Typing:
        it.bubble = QRect(kSide + kAvatar + kGap, 4, 52, 30);
        it.avatar = QRect(kSide, it.bubble.bottom() - kAvatar + 1, kAvatar, kAvatar);
        it.h = 4 + 30 + (it.text.isEmpty() ? 6 : 20);
        return;
    case Item::Msg:
        break;
    }
    const Message *mp = messageFor(it);
    if (!mp) {
        it.h = 0;
        return;
    }
    const Message &m = *mp;
    const int maxW = qBound(150, int(W * 0.62), 520);
    const bool own = it.own;
    auto leftFor = [&](int width) { return own ? W - kSide - kAvatar - kGap - width : kSide + kAvatar + kGap; };
    int y = 3;
    it.parts.clear();
    it.reactions.clear();
    it.bubble = QRect();
    it.textRect = QRect();
    it.nameRect = QRect();
    it.replyRect = QRect();
    it.footerRect = QRect();
    it.failRect = QRect();

    if (it.showName) {
        it.nameRect = QRect(leftFor(maxW) + 6, y, maxW, 15);
        y += 15;
    }
    if (!it.replyText.isEmpty()) {
        it.replyRect = QRect(leftFor(maxW) + (own ? 0 : 4), y, maxW, 16);
        y += 17;
    }

    const Style::Bubble colors = own ? Style::instance().ownBubble() : Style::instance().bubbleFor(m.authorId, st.roleColor(m.authorId, m.guildId));
    it.doc = docFor(m, colors.text);
    if (it.doc) {
        QTextDocument &d = it.doc->doc;
        const int maxText = maxW - 2 * kPadX;
        d.setTextWidth(maxText);
        const int ideal = qMin(maxText, int(std::ceil(d.idealWidth())) + 1);
        d.setTextWidth(ideal);
        const QSize ts(ideal, int(std::ceil(d.size().height())));
        if (it.doc->jumbo) {
            it.textRect = QRect(leftFor(ts.width()), y, ts.width(), ts.height());
            it.bubble = it.textRect;
            y += ts.height() + 2;
        } else {
            const int bw = qMax(ts.width() + 2 * kPadX, 34);
            const int bh = qMax(ts.height() + 2 * kPadY, 22);
            it.bubble = QRect(leftFor(bw), y, bw, bh);
            it.textRect = QRect(it.bubble.left() + (bw - ts.width()) / 2, y + (bh - ts.height()) / 2, ts.width(), ts.height());
            y += bh + 4;
        }
    }

    int index = 0;
    for (const Attachment &a : m.attachments) {
        Part pt;
        pt.index = index++;
        if (a.isImage() || a.isVideo()) {
            pt.type = Part::Image;
            const QSize s = fitInto(a.width, a.height, qMin(maxW, 320), 300);
            pt.w = s.width();
            pt.h = s.height();
            const qreal dpr = devicePixelRatioF();
            const QString src = a.proxyUrl.isEmpty() ? a.url : a.proxyUrl;
            pt.url = a.isVideo() ? Images::thumbUrl(src + (src.contains(QLatin1Char('?')) ? QStringLiteral("&format=jpeg") : QStringLiteral("?format=jpeg")),
                                                    int(pt.w * dpr), int(pt.h * dpr))
                                 : Images::thumbUrl(src, int(pt.w * dpr), int(pt.h * dpr));
            pt.open = a.url;
            pt.spoiler = a.spoiler;
            pt.play = a.isVideo();
            pt.gif = a.filename.endsWith(QLatin1String(".gif"), Qt::CaseInsensitive);
            pt.rect = QRect(leftFor(pt.w), y, pt.w, pt.h);
        } else {
            pt.type = Part::File;
            pt.label = a.filename;
            pt.sub = humanSize(a.size);
            pt.open = a.url;
            pt.rect = QRect(leftFor(250), y, 250, 46);
        }
        y += pt.rect.height() + 4;
        it.parts << pt;
    }
    for (const Sticker &s : m.stickers) {
        Part pt;
        pt.type = Part::Sticker;
        pt.label = s.name;
        if (s.format != 3)
            pt.url = Images::stickerUrl(s.id, s.format);
        pt.rect = QRect(leftFor(140), y, 140, 140);
        y += 144;
        it.parts << pt;
    }
    for (int i = 0; i < m.embeds.size(); ++i) {
        const Embed &e = m.embeds[i];
        Part pt;
        pt.index = i;
        if (e.type == QLatin1String("image") || e.type == QLatin1String("gifv")) {
            pt.type = Part::Image;
            const QString src = e.thumbnailUrl.isEmpty() ? e.imageUrl : e.thumbnailUrl;
            const int ow = e.thumbnailUrl.isEmpty() ? e.imageW : e.thumbW;
            const int oh = e.thumbnailUrl.isEmpty() ? e.imageH : e.thumbH;
            const QSize s = fitInto(ow, oh, qMin(maxW, 320), 300);
            pt.w = s.width();
            pt.h = s.height();
            pt.url = src;
            pt.open = e.url;
            pt.gif = e.type == QLatin1String("gifv");
            pt.rect = QRect(leftFor(pt.w), y, pt.w, pt.h);
            y += pt.h + 4;
            it.parts << pt;
            continue;
        }
        if (!Prefs::linkPreviews())
            continue;
        pt.type = Part::Embed;
        pt.bar = e.color >= 0 ? QColor::fromRgb(QRgb(e.color)) : Style::c().embedBorder;
        pt.open = e.url;
        const int cardW = qMin(maxW, 432);
        const bool bigImage = !e.imageUrl.isEmpty() || (e.type == QLatin1String("video") && !e.thumbnailUrl.isEmpty())
                           || (e.type == QLatin1String("article") && !e.thumbnailUrl.isEmpty());
        const bool sideThumb = !bigImage && !e.thumbnailUrl.isEmpty();
        pt.doc = embedDoc(m, i, e);
        int cy = 10;
        const int textW = cardW - 24 - (sideThumb ? 72 : 0);
        int textH = 0;
        if (pt.doc) {
            pt.doc->doc.setTextWidth(textW);
            textH = int(std::ceil(pt.doc->doc.size().height()));
            pt.docRect = QRect(14, cy, textW, textH);
            cy += textH + 8;
        }
        if (sideThumb) {
            pt.thumb = e.thumbnailUrl;
            pt.thumbRect = QRect(cardW - 10 - 64, 10, 64, 64);
            cy = qMax(cy, 10 + 64 + 8);
        }
        if (bigImage) {
            pt.image = e.imageUrl.isEmpty() ? e.thumbnailUrl : e.imageUrl;
            const int iw = e.imageUrl.isEmpty() ? e.thumbW : e.imageW;
            const int ih = e.imageUrl.isEmpty() ? e.thumbH : e.imageH;
            const QSize s = fitInto(iw, ih, cardW - 24, 240);
            pt.imageRect = QRect(14, cy, s.width(), s.height());
            pt.play = e.type == QLatin1String("video");
            if (pt.play && !e.url.isEmpty())
                pt.open = e.url;
            cy += s.height() + 10;
        }
        pt.rect = QRect(leftFor(cardW), y, cardW, cy);
        y += cy + 4;
        it.parts << pt;
    }

    if (!m.reactions.isEmpty()) {
        const QFont f = Style::font(11.5, true);
        const QFontMetrics fm(f);
        QVector<QPair<QRect, Reaction>> row;
        int x = 0, rowW = 0;
        int ry = y;
        auto flush = [&] {
            const int left = leftFor(rowW);
            for (auto &r : row)
                it.reactions.append({r.first.translated(left, 0), r.second});
            row.clear();
        };
        for (const Reaction &r : m.reactions) {
            const int pw = 8 + 18 + 4 + fm.horizontalAdvance(QString::number(r.count)) + 9;
            if (x > 0 && x + pw > maxW) {
                flush();
                ry += 26;
                x = 0;
            }
            row.append({QRect(x, ry, pw, 22), r});
            x += pw + 4;
            rowW = x - 4;
        }
        flush();
        y = ry + 26;
    }

    if (!it.footer.isEmpty()) {
        it.footerRect = QRect(leftFor(maxW), y - 2, maxW, 14);
        y += 13;
    }
    if (m.failed) {
        const QRect anchor = it.bubble.isValid() ? it.bubble : (it.parts.isEmpty() ? QRect() : it.parts.first().rect);
        it.failRect = QRect(anchor.left() - 24, anchor.center().y() - 9, 18, 18);
    }
    QRect anchor = it.bubble;
    if (!anchor.isValid() && !it.parts.isEmpty())
        anchor = it.parts.first().rect;
    if (!anchor.isValid())
        anchor = QRect(0, y - 24, 1, 24);
    it.avatar = QRect(own ? W - kSide - kAvatar : kSide, qMax(it.nameRect.isValid() ? it.nameRect.bottom() : 0, anchor.bottom() - kAvatar + 1),
                      kAvatar, kAvatar);
    it.h = qMax(y, it.avatar.bottom() + 1) + 4;
}

void ChatView::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    if (viewport()->width() != m_lastWidth) {
        const bool stick = m_stick;
        const int fromBottom = m_contentH - verticalScrollBar()->value();
        layoutItems();
        verticalScrollBar()->setValue(stick ? verticalScrollBar()->maximum() : m_contentH - fromBottom);
    } else {
        verticalScrollBar()->setRange(0, qMax(0, m_contentH - viewport()->height()));
        verticalScrollBar()->setPageStep(viewport()->height());
        if (m_stick)
            verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    }
}

void ChatView::showEvent(QShowEvent *e)
{
    QAbstractScrollArea::showEvent(e);
    m_ack.start();
}

void ChatView::scrollContentsBy(int, int)
{
    QScrollBar *sb = verticalScrollBar();
    m_stick = sb->value() >= sb->maximum() - 4;
    viewport()->update();
    maybeLoadOlder();
    if (m_stick)
        m_ack.start();
}

void ChatView::maybeLoadOlder()
{
    const Store &st = Store::instance();
    if (m_channel.isEmpty() || m_loadingOlder || !st.historyLoaded(m_channel) || st.historyComplete(m_channel))
        return;
    if (verticalScrollBar()->value() > 400)
        return;
    const QVector<Message> &msgs = st.messages(m_channel);
    QString oldest;
    for (const Message &m : msgs)
        if (!m.pending) {
            oldest = m.id;
            break;
        }
    if (oldest.isEmpty())
        return;
    m_loadingOlder = true;
    Client::instance().loadHistory(m_channel, oldest);
}

void ChatView::maybeAck()
{
    if (m_channel.isEmpty() || !isVisible() || !window()->isActiveWindow() || !m_stick)
        return;
    const QVector<Message> &msgs = Store::instance().messages(m_channel);
    for (int i = msgs.size() - 1; i >= 0; --i) {
        if (!msgs[i].pending) {
            Client::instance().ack(m_channel, msgs[i].id);
            break;
        }
    }
}

void ChatView::jumpTo(const QString &messageId)
{
    for (const Item &it : m_items) {
        if (it.id == messageId) {
            verticalScrollBar()->setValue(it.y + it.h / 2 - viewport()->height() / 2);
            m_flash = messageId;
            m_flashUntil = QDateTime::currentMSecsSinceEpoch() + 1600;
            m_flashTimer.start();
            return;
        }
    }
    m_pendingJump = messageId;
    Client::instance().loadAround(m_channel, messageId);
}

void ChatView::docImageLoaded(const QString &url)
{
    bool touched = false;
    const QImage img = Images::instance().get(url);
    for (auto it = m_docs.begin(); it != m_docs.end(); ++it) {
        Doc *d = it->get();
        if (d && d->doc.pending.contains(url)) {
            d->doc.pending.removeAll(url);
            d->doc.addResource(QTextDocument::ImageResource, QUrl(url), img);
            d->doc.markContentsDirty(0, d->doc.characterCount());
            touched = true;
        }
    }
    Q_UNUSED(touched)
    viewport()->update();
}

void ChatView::paintBubble(QPainter &p, const QRectF &r, bool own, const QColor &top, const QColor &bottom, const QColor &border, bool tail)
{
    const qreal rad = qMin(r.height() / 2.0, 15.0);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    if (tail) {
        QPainterPath t;
        const qreal b = r.bottom();
        if (!own) {
            const qreal l = r.left();
            t.moveTo(l + 1.5, b - 13);
            t.cubicTo(l + 1.5, b - 4, l - 1.5, b - 0.8, l - 5.5, b);
            t.cubicTo(l + 0.5, b + 0.6, l + 5.5, b - 1, l + 9, b - 3.5);
            t.lineTo(l + 9, b - 13);
            t.closeSubpath();
        } else {
            const qreal rr = r.right();
            t.moveTo(rr - 1.5, b - 13);
            t.cubicTo(rr - 1.5, b - 4, rr + 1.5, b - 0.8, rr + 5.5, b);
            t.cubicTo(rr - 0.5, b + 0.6, rr - 5.5, b - 1, rr - 9, b - 3.5);
            t.lineTo(rr - 9, b - 13);
            t.closeSubpath();
        }
        path = path.united(t);
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, Style::dark() ? 50 : 14));
    p.drawPath(path.translated(0, 1));
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, top);
    g.setColorAt(1, bottom);
    p.setBrush(g);
    p.drawPath(path);
    p.setClipPath(path);
    QLinearGradient gloss(r.topLeft(), QPointF(r.left(), r.top() + r.height() * 0.55));
    gloss.setColorAt(0, QColor(255, 255, 255, Style::dark() ? 40 : 90));
    gloss.setColorAt(1, QColor(255, 255, 255, 0));
    p.setBrush(gloss);
    p.drawRect(r.adjusted(-6, 0, 6, 0));
    p.setPen(QPen(QColor(255, 255, 255, Style::dark() ? 35 : 120), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path.translated(0, 1));
    p.setClipping(false);
    p.setPen(QPen(border, 1));
    p.drawPath(path);
    p.restore();
}

void ChatView::paintImage(QPainter &p, const QRect &r, const QString &url, bool spoiler, bool revealed, qreal radius)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(r), radius, radius);
    p.setClipPath(clip);
    const QImage img = url.isEmpty() ? QImage() : Images::instance().get(url);
    if (img.isNull()) {
        p.fillRect(r, Style::dark() ? QColor(0x33, 0x33, 0x36) : QColor(0xe4, 0xe4, 0xe6));
    } else {
        const QSizeF s = QSizeF(img.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
        const QRectF src((img.width() - img.width() * r.width() / s.width()) / 2, (img.height() - img.height() * r.height() / s.height()) / 2,
                         img.width() * r.width() / s.width(), img.height() * r.height() / s.height());
        p.drawImage(QRectF(r), img, src);
    }
    if (spoiler && !revealed) {
        p.fillRect(r, QColor(20, 20, 22, 235));
        p.setPen(Qt::white);
        p.setFont(Style::font(11, true));
        p.drawText(r, Qt::AlignCenter, tr("SPOILER"));
    }
    p.setClipping(false);
    p.setPen(QPen(QColor(0, 0, 0, 45), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

void ChatView::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    QPainter p(viewport());
    QLinearGradient bg(0, 0, 0, viewport()->height());
    bg.setColorAt(0, c.chatTop);
    bg.setColorAt(1, c.chatBottom);
    p.fillRect(viewport()->rect(), bg);
    if (m_channel.isEmpty()) {
        p.setPen(c.chatInfo);
        p.setFont(Style::font(13));
        p.drawText(viewport()->rect(), Qt::AlignCenter, tr("No Conversation Selected"));
        return;
    }
    const int top = verticalScrollBar()->value();
    for (const Item &it : m_items) {
        const int y = it.y - top;
        if (y + it.h < 0 || y > viewport()->height())
            continue;
        paintItem(p, it, y);
    }
}

void ChatView::paintItem(QPainter &p, const Item &it, int y)
{
    const Palette &c = Style::c();
    const Store &st = Store::instance();
    const int W = viewport()->width();
    const qreal dpr = devicePixelRatioF();
    p.setRenderHint(QPainter::Antialiasing);

    switch (it.kind) {
    case Item::Header: {
        p.setFont(Style::font(11));
        p.setPen(c.chatInfo);
        if (it.id == QLatin1String("top")) {
            p.setFont(Style::font(11, true));
        }
        p.drawText(QRect(0, y + 4, W, 18), Qt::AlignCenter, it.text);
        return;
    }
    case Item::Divider: {
        const QColor red = c.failed;
        p.setFont(Style::font(10, true));
        const QString t = tr("NEW MESSAGES");
        const int tw = QFontMetrics(p.font()).horizontalAdvance(t) + 12;
        p.setPen(QPen(red, 1));
        p.drawLine(QPointF(14, y + 12.5), QPointF(W - tw - 18, y + 12.5));
        p.setPen(red);
        p.drawText(QRect(W - tw - 14, y + 4, tw, 17), Qt::AlignCenter, t);
        return;
    }
    case Item::System: {
        p.setFont(Style::font(11));
        p.setPen(c.chatInfo);
        p.drawText(QRect(20, y + 4, W - 40, 17), Qt::AlignCenter,
                   QFontMetrics(p.font()).elidedText(it.text, Qt::ElideRight, W - 40));
        return;
    }
    case Item::Loading: {
        p.setFont(Style::font(11));
        p.setPen(c.chatInfo);
        p.drawText(QRect(0, y, W, it.h), Qt::AlignCenter, tr("Loading Messages…"));
        return;
    }
    case Item::Typing: {
        const Style::Bubble b = Style::instance().bubbleFor(it.authorId, st.roleColor(it.authorId, st.channel(m_channel).guildId));
        p.drawImage(it.avatar.translated(0, y), Images::avatar(it.authorId, st.channel(m_channel).guildId, kAvatar, dpr));
        const QRectF br = QRectF(it.bubble.translated(0, y)).adjusted(0.5, 0.5, -0.5, -0.5);
        paintBubble(p, br, false, b.top, b.bottom, b.border, true);
        for (int i = 0; i < 3; ++i) {
            QColor dot = b.text;
            dot.setAlpha(i == m_typingPhase ? 190 : 80);
            p.setPen(Qt::NoPen);
            p.setBrush(dot);
            p.drawEllipse(QPointF(br.left() + 15 + i * 11, br.center().y()), 3.6, 3.6);
        }
        if (!it.text.isEmpty()) {
            p.setFont(Style::font(10.5));
            p.setPen(c.chatInfo);
            p.drawText(QRect(it.bubble.left() + 4, y + it.bubble.bottom() + 3, W, 14), Qt::AlignLeft | Qt::AlignVCenter, it.text);
        }
        return;
    }
    case Item::Msg:
        break;
    }

    const Message *mp = messageFor(it);
    if (!mp)
        return;
    const Message &m = *mp;
    const QString gid = st.channel(m_channel).guildId;
    const Style::Bubble b = it.own ? Style::instance().ownBubble() : Style::instance().bubbleFor(m.authorId, st.roleColor(m.authorId, gid));
    const qreal opacity = m.pending && !m.failed ? 0.6 : 1.0;
    p.setOpacity(opacity);

    p.drawImage(it.avatar.translated(0, y), Images::avatar(m.authorId, gid, kAvatar, dpr));
    if (it.nameRect.isValid()) {
        p.setFont(Style::font(11, true));
        p.setPen(it.nameColor);
        QString name = st.displayName(m.authorId, gid);
        if (st.user(m.authorId).bot)
            name += QStringLiteral("  ·  BOT");
        p.drawText(it.nameRect.translated(0, y), Qt::AlignLeft | Qt::AlignVCenter, name);
    }
    if (it.replyRect.isValid()) {
        p.setFont(Style::font(11));
        p.setPen(c.chatInfo);
        const QRect rr = it.replyRect.translated(0, y);
        const QString t = QStringLiteral("↩︎ ") + it.replyText;
        const QString el = QFontMetrics(p.font()).elidedText(t, Qt::ElideRight, rr.width());
        p.drawText(rr, (it.own ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, el);
    }
    if (it.doc) {
        const QRect br = it.bubble.translated(0, y);
        if (!it.doc->jumbo)
            paintBubble(p, QRectF(br).adjusted(0.5, 0.5, -0.5, -0.5), it.own, b.top, b.bottom, b.border, true);
        if (m_flash == m.id) {
            const qreal left = qMax<qint64>(0, m_flashUntil - QDateTime::currentMSecsSinceEpoch()) / 1600.0;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 214, 10, int(150 * left)));
            p.drawRoundedRect(QRectF(br).adjusted(-3, -3, 3, 3), 14, 14);
        }
        p.save();
        p.translate(it.textRect.topLeft() + QPoint(0, y));
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.palette.setColor(QPalette::Text, b.text);
        it.doc->doc.documentLayout()->draw(&p, ctx);
        p.restore();
    }
    for (const Part &pt : it.parts) {
        const QRect r = pt.rect.translated(0, y);
        const QString key = m.id + QLatin1Char('/') + QString::number(pt.index);
        switch (pt.type) {
        case Part::Image:
            paintImage(p, r, pt.url, pt.spoiler, m_revealed.contains(key), 12);
            if (pt.play || pt.gif) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0, 0, 0, 130));
                if (pt.play) {
                    p.drawEllipse(QPointF(r.center()), 20, 20);
                    p.setBrush(Qt::white);
                    QPolygonF tri({QPointF(r.center().x() - 6, r.center().y() - 9), QPointF(r.center().x() - 6, r.center().y() + 9),
                                   QPointF(r.center().x() + 10, r.center().y())});
                    p.drawPolygon(tri);
                } else {
                    const QRectF tag(r.left() + 6, r.top() + 6, 30, 16);
                    p.drawRoundedRect(tag, 4, 4);
                    p.setPen(Qt::white);
                    p.setFont(Style::font(10, true));
                    p.drawText(tag, Qt::AlignCenter, QStringLiteral("GIF"));
                }
            }
            break;
        case Part::Sticker: {
            const QImage img = pt.url.isEmpty() ? QImage() : Images::instance().get(pt.url);
            if (!img.isNull()) {
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                const QSizeF s = QSizeF(img.size()).scaled(r.size(), Qt::KeepAspectRatio);
                p.drawImage(QRectF(r.left() + (r.width() - s.width()) / 2, r.top() + (r.height() - s.height()) / 2, s.width(), s.height()), img);
            } else {
                p.setPen(c.chatInfo);
                p.setFont(Style::font(11));
                p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, tr("Sticker\n%1").arg(pt.label));
            }
            break;
        }
        case Part::File: {
            paintBubble(p, QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), it.own, b.top, b.bottom, b.border, false);
            const QRectF ic(r.left() + 10, r.top() + 8, 24, 30);
            p.setPen(QPen(QColor(0, 0, 0, 90), 1));
            p.setBrush(QColor(255, 255, 255, 230));
            QPainterPath doc;
            doc.moveTo(ic.topLeft());
            doc.lineTo(ic.right() - 7, ic.top());
            doc.lineTo(ic.right(), ic.top() + 7);
            doc.lineTo(ic.bottomRight());
            doc.lineTo(ic.bottomLeft());
            doc.closeSubpath();
            p.drawPath(doc);
            p.drawLine(QPointF(ic.right() - 7, ic.top()), QPointF(ic.right() - 7, ic.top() + 7));
            p.drawLine(QPointF(ic.right() - 7, ic.top() + 7), QPointF(ic.right(), ic.top() + 7));
            p.setPen(b.text);
            p.setFont(Style::font(12, true));
            const int tx = r.left() + 44;
            p.drawText(QRect(tx, r.top() + 6, r.width() - 54, 17), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(p.font()).elidedText(pt.label, Qt::ElideMiddle, r.width() - 54));
            QColor sub = b.text;
            sub.setAlpha(150);
            p.setPen(sub);
            p.setFont(Style::font(11));
            p.drawText(QRect(tx, r.top() + 23, r.width() - 54, 15), Qt::AlignLeft | Qt::AlignVCenter, pt.sub);
            break;
        }
        case Part::Embed: {
            p.setPen(QPen(c.embedBorder, 1));
            p.setBrush(c.embedBg);
            p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
            QPainterPath clip;
            clip.addRoundedRect(QRectF(r), 9, 9);
            p.save();
            p.setClipPath(clip);
            p.fillRect(QRect(r.left(), r.top(), 4, r.height()), pt.bar);
            p.restore();
            if (pt.doc) {
                p.save();
                p.translate(r.topLeft() + pt.docRect.topLeft());
                QAbstractTextDocumentLayout::PaintContext ctx;
                ctx.palette.setColor(QPalette::Text, c.embedText);
                pt.doc->doc.documentLayout()->draw(&p, ctx);
                p.restore();
            }
            if (!pt.thumb.isEmpty())
                paintImage(p, pt.thumbRect.translated(r.topLeft()), pt.thumb, false, true, 6);
            if (!pt.image.isEmpty()) {
                const QRect ir = pt.imageRect.translated(r.topLeft());
                paintImage(p, ir, pt.image, false, true, 6);
                if (pt.play) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(0, 0, 0, 140));
                    p.drawEllipse(QPointF(ir.center()), 20, 20);
                    p.setBrush(Qt::white);
                    p.drawPolygon(QPolygonF({QPointF(ir.center().x() - 6, ir.center().y() - 9), QPointF(ir.center().x() - 6, ir.center().y() + 9),
                                             QPointF(ir.center().x() + 10, ir.center().y())}));
                }
            }
            break;
        }
        }
    }
    for (const auto &rx : it.reactions) {
        const QRectF r = QRectF(rx.first.translated(0, y)).adjusted(0.5, 0.5, -0.5, -0.5);
        const Reaction &re = rx.second;
        p.setPen(QPen(re.me ? c.reactionMineBorder : c.reactionBorder, 1));
        p.setBrush(re.me ? c.reactionMineBg : c.reactionBg);
        p.drawRoundedRect(r, 11, 11);
        const QRectF er(r.left() + 7, r.top() + 2, 18, 18);
        if (!re.emojiId.isEmpty()) {
            const QImage img = Images::instance().get(Images::emojiUrl(re.emojiId, re.animated, 48));
            if (!img.isNull()) {
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(er, img);
            }
        } else {
            p.setFont(emojiFont(13));
            p.setPen(c.reactionText);
            p.drawText(er, Qt::AlignCenter, re.emojiName);
        }
        p.setFont(Style::font(11.5, true));
        p.setPen(re.me ? c.reactionMineBorder.darker(Style::dark() ? 60 : 130) : c.reactionText);
        p.drawText(QRectF(er.right() + 3, r.top(), r.right() - er.right() - 6, r.height()), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::number(re.count));
    }
    p.setOpacity(1.0);
    if (it.footerRect.isValid()) {
        p.setFont(Style::font(10.5, m.failed));
        p.setPen(m.failed ? c.failed : c.chatInfo);
        p.drawText(it.footerRect.translated(0, y), (it.own ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                   m.failed ? tr("Not Delivered — click ! to try again") : it.footer);
    }
    if (it.failRect.isValid()) {
        const QRectF fr = it.failRect.translated(0, y);
        p.setPen(Qt::NoPen);
        p.setBrush(c.failed);
        p.drawEllipse(fr);
        p.setPen(Qt::white);
        p.setFont(Style::font(12, true));
        p.drawText(fr, Qt::AlignCenter, QStringLiteral("!"));
    }
}

int ChatView::itemAt(int contentY) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (contentY >= m_items[i].y && contentY < m_items[i].y + m_items[i].h)
            return i;
    return -1;
}

QString ChatView::anchorAt(const Item &it, const QPoint &local) const
{
    if (it.doc && it.textRect.contains(local))
        return it.doc->doc.documentLayout()->anchorAt(QPointF(local - it.textRect.topLeft()));
    for (const Part &pt : it.parts) {
        if (pt.type == Part::Embed && pt.doc && pt.rect.contains(local)) {
            const QPoint in = local - pt.rect.topLeft() - pt.docRect.topLeft();
            const QString a = pt.doc->doc.documentLayout()->anchorAt(QPointF(in));
            if (!a.isEmpty())
                return a;
        }
    }
    return QString();
}

void ChatView::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const int i = itemAt(int(e->position().y()) + verticalScrollBar()->value());
    m_pressItem = i;
    if (i < 0)
        return;
    const Item &it = m_items[i];
    const QPoint local = e->position().toPoint() + QPoint(0, verticalScrollBar()->value() - it.y);
    m_pressAnchor = anchorAt(it, local);
}

void ChatView::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const int i = itemAt(int(e->position().y()) + verticalScrollBar()->value());
    if (i < 0 || i != m_pressItem)
        return;
    const Item it = m_items[i];
    const QPoint local = e->position().toPoint() + QPoint(0, verticalScrollBar()->value() - it.y);
    handleClick(it, local, e->globalPosition().toPoint());
}

void ChatView::handleClick(const Item &it, const QPoint &local, const QPoint &global)
{
    if (it.kind == Item::Typing && it.avatar.contains(local)) {
        emit userClicked(it.authorId, global);
        return;
    }
    if (it.kind != Item::Msg)
        return;
    const Message *m = messageFor(it);
    if (!m)
        return;
    if (it.avatar.contains(local) || (it.nameRect.isValid() && it.nameRect.contains(local))) {
        emit userClicked(m->authorId, global);
        return;
    }
    if (it.failRect.contains(local)) {
        Client::instance().retry(m_channel, m->nonce);
        return;
    }
    if (it.replyRect.contains(local) && !m->refMessageId.isEmpty()) {
        jumpTo(m->refMessageId);
        return;
    }
    const QString a = anchorAt(it, local);
    if (!a.isEmpty() && a == m_pressAnchor) {
        if (a.startsWith(QLatin1String("spoiler:"))) {
            m_revealed.insert(m->id);
            m_docs.remove(m->id);
            rebuild(m_stick, false);
        } else if (a.startsWith(QLatin1String("user:"))) {
            emit userClicked(a.mid(5), global);
        } else if (a.startsWith(QLatin1String("channel:"))) {
            emit channelClicked(a.mid(8));
        } else if (a.startsWith(QLatin1String("http"))) {
            const QUrl u(a);
            const QStringList path = u.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
            if (u.host().endsWith(QLatin1String("discord.com")) && path.size() >= 3 && path[0] == QLatin1String("channels")
                && Store::instance().hasChannel(path[2])) {
                emit channelClicked(path[2]);
                if (path.size() >= 4)
                    QTimer::singleShot(50, this, [this, id = path[3]] { jumpTo(id); });
            } else {
                QDesktopServices::openUrl(u);
            }
        }
        return;
    }
    for (const Part &pt : it.parts) {
        if (!pt.rect.contains(local))
            continue;
        const QString key = m->id + QLatin1Char('/') + QString::number(pt.index);
        if (pt.spoiler && !m_revealed.contains(key)) {
            m_revealed.insert(key);
            viewport()->update();
            return;
        }
        if (pt.type == Part::Image && !pt.play && !pt.gif && !pt.open.isEmpty() && !pt.open.startsWith(QLatin1String("file:"))) {
            emit imageOpened(pt.url, pt.open);
        } else if (pt.type == Part::Image && pt.open.startsWith(QLatin1String("file:"))) {
            emit imageOpened(pt.open, pt.open);
        } else if (!pt.open.isEmpty()) {
            QDesktopServices::openUrl(QUrl(pt.open));
        }
        return;
    }
    for (const auto &rx : it.reactions) {
        if (rx.first.contains(local)) {
            Client::instance().react(m_channel, m->id, rx.second, !rx.second.me);
            return;
        }
    }
}

void ChatView::mouseMoveEvent(QMouseEvent *e)
{
    const int i = itemAt(int(e->position().y()) + verticalScrollBar()->value());
    bool hand = false;
    if (i >= 0 && m_items[i].kind == Item::Msg) {
        const Item &it = m_items[i];
        const QPoint local = e->position().toPoint() + QPoint(0, verticalScrollBar()->value() - it.y);
        hand = it.avatar.contains(local) || it.failRect.contains(local) || (it.replyRect.isValid() && it.replyRect.contains(local))
            || !anchorAt(it, local).isEmpty();
        for (const Part &pt : it.parts)
            hand = hand || (pt.rect.contains(local) && pt.type != Part::Embed) || (pt.type == Part::Embed && !pt.open.isEmpty() && pt.rect.contains(local));
        for (const auto &rx : it.reactions)
            hand = hand || rx.first.contains(local);
    }
    viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

bool ChatView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *h = static_cast<QHelpEvent *>(e);
        const int i = itemAt(h->pos().y() + verticalScrollBar()->value());
        if (i >= 0 && m_items[i].kind == Item::Msg) {
            const Item &it = m_items[i];
            const QPoint local = h->pos() + QPoint(0, verticalScrollBar()->value() - it.y);
            const Message *m = messageFor(it);
            if (m) {
                for (const auto &rx : it.reactions) {
                    if (rx.first.contains(local)) {
                        QToolTip::showText(h->globalPos(), (rx.second.count == 1 ? tr(":%1: — 1 reaction").arg(rx.second.emojiName) : tr(":%1: — %2 reactions").arg(rx.second.emojiName).arg(rx.second.count)), this);
                        return true;
                    }
                }
                const QString a = anchorAt(it, local);
                if (a.startsWith(QLatin1String("http"))) {
                    QToolTip::showText(h->globalPos(), a, this);
                    return true;
                }
                bool inside = it.bubble.contains(local);
                for (const Part &pt : it.parts)
                    inside = inside || pt.rect.contains(local);
                if (inside) {
                    QString tip = QLocale().toString(m->timestamp.date(), QStringLiteral("dddd, MMMM d, yyyy")) + QStringLiteral("  ") + Style::timeText(m->timestamp.time());
                    if (m->edited.isValid())
                        tip += QLatin1Char('\n') + tr("Edited %1").arg(QLocale().toString(m->edited, QStringLiteral("MMM d, h:mm AP")));
                    QToolTip::showText(h->globalPos(), tip, this);
                    return true;
                }
            }
        }
        QToolTip::hideText();
        return true;
    }
    return QAbstractScrollArea::viewportEvent(e);
}

void ChatView::saveImage(const QString &url)
{
    QString name = QUrl(url).fileName();
    if (name.isEmpty())
        name = QStringLiteral("image.png");
    const QString path = QFileDialog::getSaveFileName(this, tr("Save Image"),
                                                      QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QLatin1Char('/') + name);
    if (path.isEmpty())
        return;
    static QNetworkAccessManager *net = new QNetworkAccessManager(qApp);
    QNetworkReply *r = net->get(QNetworkRequest(QUrl(url)));
    connect(r, &QNetworkReply::finished, this, [r, path] {
        r->deleteLater();
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(r->readAll());
    });
}

void ChatView::contextMenuEvent(QContextMenuEvent *e)
{
    const QPoint vp = viewport()->mapFrom(this, e->pos());
    const int i = itemAt(vp.y() + verticalScrollBar()->value());
    if (i < 0 || m_items[i].kind != Item::Msg)
        return;
    const Item it = m_items[i];
    const QPoint local = vp + QPoint(0, verticalScrollBar()->value() - it.y);
    const Message *mp = messageFor(it);
    if (!mp)
        return;
    const Message m = *mp;
    Store &st = Store::instance();
    Client &cl = Client::instance();
    const Channel ch = st.channel(m_channel);
    const bool mine = m.authorId == st.me().id;
    const bool manage = ch.guildId.isEmpty() ? false : st.can(m_channel, Perm::ManageMessages);
    QMenu menu(this);
    menu.setStyleSheet(Style::instance().menuStyleSheet());
    if (m.pending) {
        if (m.failed) {
            menu.addAction(tr("Try Again"), this, [this, m] { Client::instance().retry(m_channel, m.nonce); });
            menu.addAction(tr("Delete"), this, [this, m] { Store::instance().removeMessage(m_channel, m.id); });
            menu.exec(e->globalPos());
        }
        return;
    }
    if (st.can(m_channel, Perm::SendMessages))
        menu.addAction(tr("Reply"), this, [this, id = m.id] { emit replyRequested(id); });
    if (mine)
        menu.addAction(tr("Edit"), this, [this, id = m.id] { emit editRequested(id); });

    QMenu *react = menu.addMenu(tr("Add Reaction"));
    react->setStyleSheet(Style::instance().menuStyleSheet());
    for (const QString &e : {QStringLiteral("👍"), QStringLiteral("❤️"), QStringLiteral("😂"), QStringLiteral("😮"), QStringLiteral("😢"),
                             QStringLiteral("🙏"), QStringLiteral("🔥"), QStringLiteral("🎉")}) {
        react->addAction(e, this, [this, id = m.id, e] {
            Reaction r;
            r.emojiName = e;
            Client::instance().react(m_channel, id, r, true);
        });
    }
    react->addSeparator();
    react->addAction(tr("Other…"), this, [this, id = m.id, gid = ch.guildId, g = e->globalPos()] {
        auto *picker = new EmojiPicker(gid, this);
        connect(picker, &EmojiPicker::picked, this, [this, id](const EmojiPicker::Pick &p) {
            Reaction r;
            r.emojiName = p.unicode.isEmpty() ? p.name : p.unicode;
            r.emojiId = p.id;
            r.animated = p.animated;
            Client::instance().react(m_channel, id, r, true);
        });
        picker->popup(g);
    });
    menu.addSeparator();
    for (const Part &pt : it.parts) {
        if (pt.rect.contains(local) && pt.type == Part::Image) {
            menu.addAction(tr("Open Image"), this, [this, pt] { emit imageOpened(pt.url, pt.open); });
            menu.addAction(tr("Open in Browser"), this, [pt] { QDesktopServices::openUrl(QUrl(pt.open)); });
            menu.addAction(tr("Save Image As…"), this, [this, pt] { saveImage(pt.open); });
            menu.addAction(tr("Copy Image Address"), this, [pt] { QApplication::clipboard()->setText(pt.open); });
            menu.addSeparator();
        } else if (pt.rect.contains(local) && pt.type == Part::File) {
            menu.addAction(tr("Download"), this, [pt] { QDesktopServices::openUrl(QUrl(pt.open)); });
            menu.addAction(tr("Copy Link"), this, [pt] { QApplication::clipboard()->setText(pt.open); });
            menu.addSeparator();
        }
    }
    const QString anchor = anchorAt(it, local);
    if (anchor.startsWith(QLatin1String("http"))) {
        menu.addAction(tr("Open Link"), this, [anchor] { QDesktopServices::openUrl(QUrl(anchor)); });
        menu.addAction(tr("Copy Link"), this, [anchor] { QApplication::clipboard()->setText(anchor); });
        menu.addSeparator();
    }
    if (!m.content.isEmpty())
        menu.addAction(tr("Copy Text"), this, [m] { QApplication::clipboard()->setText(m.content); });
    menu.addAction(tr("Copy Message Link"), this, [this, m, ch] {
        QApplication::clipboard()->setText(QStringLiteral("https://discord.com/channels/%1/%2/%3")
                                               .arg(ch.guildId.isEmpty() ? QStringLiteral("@me") : ch.guildId, m_channel, m.id));
    });
    menu.addAction(tr("Copy ID"), this, [m] { QApplication::clipboard()->setText(m.id); });
    menu.addSeparator();
    if (ch.guildId.isEmpty() || manage)
        menu.addAction(m.pinned ? tr("Unpin Message") : tr("Pin Message"), this,
                       [this, m] { Client::instance().setPinned(m_channel, m.id, !m.pinned); });
    if (!ch.guildId.isEmpty() && !ChannelType::isThread(ch.type) && m.threadId.isEmpty() && st.can(m_channel, Perm::SendMessages))
        menu.addAction(tr("Create Thread…"), this, [this, id = m.id] { emit threadRequested(id); });
    if (!m.threadId.isEmpty())
        menu.addAction(tr("Open Thread “%1”").arg(m.threadName), this, [this, t = m.threadId] { emit channelClicked(t); });
    menu.addAction(tr("Mark Unread"), this, [this, m] {
        Client::instance().markUnread(m_channel, m.id);
        m_divider = m.id;
        rebuild(m_stick, false);
    });
    menu.addAction(tr("Show Profile"), this, [this, m, g = e->globalPos()] { emit userClicked(m.authorId, g); });
    if (mine || manage) {
        menu.addSeparator();
        menu.addAction(tr("Delete Message"), this, [this, id = m.id, &cl] { cl.deleteMessage(m_channel, id); });
    }
    menu.exec(e->globalPos());
}
