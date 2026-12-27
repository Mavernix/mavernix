#include "EmojiPicker.h"
#include "Images.h"
#include "Store.h"
#include "Style.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWheelEvent>

static const int kCell = 32;

const QVector<QPair<QString, QString>> &EmojiPicker::unicodeList()
{
    static const QVector<QPair<QString, QString>> list = {
        {QStringLiteral("grinning"), QStringLiteral("😀")}, {QStringLiteral("smiley"), QStringLiteral("😃")},
        {QStringLiteral("smile"), QStringLiteral("😄")}, {QStringLiteral("grin"), QStringLiteral("😁")},
        {QStringLiteral("laughing"), QStringLiteral("😆")}, {QStringLiteral("sweat_smile"), QStringLiteral("😅")},
        {QStringLiteral("joy"), QStringLiteral("😂")}, {QStringLiteral("rofl"), QStringLiteral("🤣")},
        {QStringLiteral("slight_smile"), QStringLiteral("🙂")}, {QStringLiteral("upside_down"), QStringLiteral("🙃")},
        {QStringLiteral("wink"), QStringLiteral("😉")}, {QStringLiteral("blush"), QStringLiteral("😊")},
        {QStringLiteral("innocent"), QStringLiteral("😇")}, {QStringLiteral("heart_eyes"), QStringLiteral("😍")},
        {QStringLiteral("star_struck"), QStringLiteral("🤩")}, {QStringLiteral("kissing_heart"), QStringLiteral("😘")},
        {QStringLiteral("yum"), QStringLiteral("😋")}, {QStringLiteral("stuck_out_tongue"), QStringLiteral("😛")},
        {QStringLiteral("stuck_out_tongue_winking_eye"), QStringLiteral("😜")}, {QStringLiteral("zany_face"), QStringLiteral("🤪")},
        {QStringLiteral("hugging"), QStringLiteral("🤗")}, {QStringLiteral("thinking"), QStringLiteral("🤔")},
        {QStringLiteral("shushing_face"), QStringLiteral("🤫")}, {QStringLiteral("zipper_mouth"), QStringLiteral("🤐")},
        {QStringLiteral("raised_eyebrow"), QStringLiteral("🤨")}, {QStringLiteral("neutral_face"), QStringLiteral("😐")},
        {QStringLiteral("expressionless"), QStringLiteral("😑")}, {QStringLiteral("no_mouth"), QStringLiteral("😶")},
        {QStringLiteral("smirk"), QStringLiteral("😏")}, {QStringLiteral("unamused"), QStringLiteral("😒")},
        {QStringLiteral("rolling_eyes"), QStringLiteral("🙄")}, {QStringLiteral("grimacing"), QStringLiteral("😬")},
        {QStringLiteral("relieved"), QStringLiteral("😌")}, {QStringLiteral("pensive"), QStringLiteral("😔")},
        {QStringLiteral("sleepy"), QStringLiteral("😪")}, {QStringLiteral("sleeping"), QStringLiteral("😴")},
        {QStringLiteral("mask"), QStringLiteral("😷")}, {QStringLiteral("nauseated_face"), QStringLiteral("🤢")},
        {QStringLiteral("hot_face"), QStringLiteral("🥵")}, {QStringLiteral("cold_face"), QStringLiteral("🥶")},
        {QStringLiteral("dizzy_face"), QStringLiteral("😵")}, {QStringLiteral("exploding_head"), QStringLiteral("🤯")},
        {QStringLiteral("cowboy"), QStringLiteral("🤠")}, {QStringLiteral("partying_face"), QStringLiteral("🥳")},
        {QStringLiteral("sunglasses"), QStringLiteral("😎")}, {QStringLiteral("nerd"), QStringLiteral("🤓")},
        {QStringLiteral("confused"), QStringLiteral("😕")}, {QStringLiteral("worried"), QStringLiteral("😟")},
        {QStringLiteral("slight_frown"), QStringLiteral("🙁")}, {QStringLiteral("open_mouth"), QStringLiteral("😮")},
        {QStringLiteral("astonished"), QStringLiteral("😲")}, {QStringLiteral("flushed"), QStringLiteral("😳")},
        {QStringLiteral("pleading_face"), QStringLiteral("🥺")}, {QStringLiteral("fearful"), QStringLiteral("😨")},
        {QStringLiteral("cry"), QStringLiteral("😢")}, {QStringLiteral("sob"), QStringLiteral("😭")},
        {QStringLiteral("scream"), QStringLiteral("😱")}, {QStringLiteral("confounded"), QStringLiteral("😖")},
        {QStringLiteral("disappointed"), QStringLiteral("😞")}, {QStringLiteral("sweat"), QStringLiteral("😓")},
        {QStringLiteral("weary"), QStringLiteral("😩")}, {QStringLiteral("tired_face"), QStringLiteral("😫")},
        {QStringLiteral("yawning_face"), QStringLiteral("🥱")}, {QStringLiteral("triumph"), QStringLiteral("😤")},
        {QStringLiteral("rage"), QStringLiteral("😡")}, {QStringLiteral("angry"), QStringLiteral("😠")},
        {QStringLiteral("skull"), QStringLiteral("💀")}, {QStringLiteral("poop"), QStringLiteral("💩")},
        {QStringLiteral("clown"), QStringLiteral("🤡")}, {QStringLiteral("ghost"), QStringLiteral("👻")},
        {QStringLiteral("alien"), QStringLiteral("👽")}, {QStringLiteral("robot"), QStringLiteral("🤖")},
        {QStringLiteral("smiley_cat"), QStringLiteral("😺")}, {QStringLiteral("see_no_evil"), QStringLiteral("🙈")},
        {QStringLiteral("wave"), QStringLiteral("👋")}, {QStringLiteral("raised_hand"), QStringLiteral("✋")},
        {QStringLiteral("ok_hand"), QStringLiteral("👌")}, {QStringLiteral("pinched_fingers"), QStringLiteral("🤌")},
        {QStringLiteral("v"), QStringLiteral("✌️")}, {QStringLiteral("crossed_fingers"), QStringLiteral("🤞")},
        {QStringLiteral("metal"), QStringLiteral("🤘")}, {QStringLiteral("call_me"), QStringLiteral("🤙")},
        {QStringLiteral("point_left"), QStringLiteral("👈")}, {QStringLiteral("point_right"), QStringLiteral("👉")},
        {QStringLiteral("point_up"), QStringLiteral("☝️")}, {QStringLiteral("point_down"), QStringLiteral("👇")},
        {QStringLiteral("thumbsup"), QStringLiteral("👍")}, {QStringLiteral("thumbsdown"), QStringLiteral("👎")},
        {QStringLiteral("fist"), QStringLiteral("✊")}, {QStringLiteral("punch"), QStringLiteral("👊")},
        {QStringLiteral("clap"), QStringLiteral("👏")}, {QStringLiteral("raised_hands"), QStringLiteral("🙌")},
        {QStringLiteral("open_hands"), QStringLiteral("👐")}, {QStringLiteral("handshake"), QStringLiteral("🤝")},
        {QStringLiteral("pray"), QStringLiteral("🙏")}, {QStringLiteral("muscle"), QStringLiteral("💪")},
        {QStringLiteral("eyes"), QStringLiteral("👀")}, {QStringLiteral("brain"), QStringLiteral("🧠")},
        {QStringLiteral("facepalm"), QStringLiteral("🤦")}, {QStringLiteral("shrug"), QStringLiteral("🤷")},
        {QStringLiteral("heart"), QStringLiteral("❤️")}, {QStringLiteral("orange_heart"), QStringLiteral("🧡")},
        {QStringLiteral("yellow_heart"), QStringLiteral("💛")}, {QStringLiteral("green_heart"), QStringLiteral("💚")},
        {QStringLiteral("blue_heart"), QStringLiteral("💙")}, {QStringLiteral("purple_heart"), QStringLiteral("💜")},
        {QStringLiteral("black_heart"), QStringLiteral("🖤")}, {QStringLiteral("white_heart"), QStringLiteral("🤍")},
        {QStringLiteral("broken_heart"), QStringLiteral("💔")}, {QStringLiteral("sparkling_heart"), QStringLiteral("💖")},
        {QStringLiteral("two_hearts"), QStringLiteral("💕")}, {QStringLiteral("100"), QStringLiteral("💯")},
        {QStringLiteral("fire"), QStringLiteral("🔥")}, {QStringLiteral("sparkles"), QStringLiteral("✨")},
        {QStringLiteral("star"), QStringLiteral("⭐")}, {QStringLiteral("zap"), QStringLiteral("⚡")},
        {QStringLiteral("boom"), QStringLiteral("💥")}, {QStringLiteral("tada"), QStringLiteral("🎉")},
        {QStringLiteral("confetti_ball"), QStringLiteral("🎊")}, {QStringLiteral("gift"), QStringLiteral("🎁")},
        {QStringLiteral("trophy"), QStringLiteral("🏆")}, {QStringLiteral("white_check_mark"), QStringLiteral("✅")},
        {QStringLiteral("x"), QStringLiteral("❌")}, {QStringLiteral("warning"), QStringLiteral("⚠️")},
        {QStringLiteral("question"), QStringLiteral("❓")}, {QStringLiteral("exclamation"), QStringLiteral("❗")},
        {QStringLiteral("zzz"), QStringLiteral("💤")}, {QStringLiteral("speech_balloon"), QStringLiteral("💬")},
        {QStringLiteral("dog"), QStringLiteral("🐶")}, {QStringLiteral("cat"), QStringLiteral("🐱")},
        {QStringLiteral("fox"), QStringLiteral("🦊")}, {QStringLiteral("bear"), QStringLiteral("🐻")},
        {QStringLiteral("panda_face"), QStringLiteral("🐼")}, {QStringLiteral("frog"), QStringLiteral("🐸")},
        {QStringLiteral("monkey"), QStringLiteral("🐒")}, {QStringLiteral("penguin"), QStringLiteral("🐧")},
        {QStringLiteral("turtle"), QStringLiteral("🐢")}, {QStringLiteral("snake"), QStringLiteral("🐍")},
        {QStringLiteral("unicorn"), QStringLiteral("🦄")}, {QStringLiteral("bee"), QStringLiteral("🐝")},
        {QStringLiteral("butterfly"), QStringLiteral("🦋")}, {QStringLiteral("rose"), QStringLiteral("🌹")},
        {QStringLiteral("sunflower"), QStringLiteral("🌻")}, {QStringLiteral("evergreen_tree"), QStringLiteral("🌲")},
        {QStringLiteral("sunny"), QStringLiteral("☀️")}, {QStringLiteral("rainbow"), QStringLiteral("🌈")},
        {QStringLiteral("snowflake"), QStringLiteral("❄️")}, {QStringLiteral("ocean"), QStringLiteral("🌊")},
        {QStringLiteral("apple"), QStringLiteral("🍎")}, {QStringLiteral("banana"), QStringLiteral("🍌")},
        {QStringLiteral("avocado"), QStringLiteral("🥑")}, {QStringLiteral("pizza"), QStringLiteral("🍕")},
        {QStringLiteral("hamburger"), QStringLiteral("🍔")}, {QStringLiteral("fries"), QStringLiteral("🍟")},
        {QStringLiteral("taco"), QStringLiteral("🌮")}, {QStringLiteral("cookie"), QStringLiteral("🍪")},
        {QStringLiteral("cake"), QStringLiteral("🎂")}, {QStringLiteral("coffee"), QStringLiteral("☕")},
        {QStringLiteral("beer"), QStringLiteral("🍺")}, {QStringLiteral("popcorn"), QStringLiteral("🍿")},
        {QStringLiteral("soccer"), QStringLiteral("⚽")}, {QStringLiteral("basketball"), QStringLiteral("🏀")},
        {QStringLiteral("video_game"), QStringLiteral("🎮")}, {QStringLiteral("joystick"), QStringLiteral("🕹️")},
        {QStringLiteral("game_die"), QStringLiteral("🎲")}, {QStringLiteral("musical_note"), QStringLiteral("🎵")},
        {QStringLiteral("headphones"), QStringLiteral("🎧")}, {QStringLiteral("art"), QStringLiteral("🎨")},
        {QStringLiteral("rocket"), QStringLiteral("🚀")}, {QStringLiteral("car"), QStringLiteral("🚗")},
        {QStringLiteral("airplane"), QStringLiteral("✈️")}, {QStringLiteral("house"), QStringLiteral("🏠")},
        {QStringLiteral("computer"), QStringLiteral("💻")}, {QStringLiteral("iphone"), QStringLiteral("📱")},
        {QStringLiteral("camera"), QStringLiteral("📷")}, {QStringLiteral("bulb"), QStringLiteral("💡")},
        {QStringLiteral("money_with_wings"), QStringLiteral("💸")}, {QStringLiteral("gem"), QStringLiteral("💎")},
        {QStringLiteral("hammer"), QStringLiteral("🔨")}, {QStringLiteral("wrench"), QStringLiteral("🔧")},
        {QStringLiteral("lock"), QStringLiteral("🔒")}, {QStringLiteral("key"), QStringLiteral("🔑")},
        {QStringLiteral("bell"), QStringLiteral("🔔")}, {QStringLiteral("pushpin"), QStringLiteral("📌")},
        {QStringLiteral("memo"), QStringLiteral("📝")}, {QStringLiteral("books"), QStringLiteral("📚")},
        {QStringLiteral("hourglass"), QStringLiteral("⌛")}, {QStringLiteral("alarm_clock"), QStringLiteral("⏰")},
        {QStringLiteral("crown"), QStringLiteral("👑")}, {QStringLiteral("moyai"), QStringLiteral("🗿")},
    };
    return list;
}

QString EmojiPicker::lookup(const QString &shortcode)
{
    for (const auto &e : unicodeList())
        if (e.first == shortcode)
            return e.second;
    return QString();
}

EmojiPicker::EmojiPicker(const QString &guildId, QWidget *parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
    , m_guild(guildId)
    , m_search(new QLineEdit(this))
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setMouseTracking(true);
    resize(8 * kCell + 16 + 4, 320);
    m_search->setPlaceholderText(tr("Search emoji"));
    m_search->setGeometry(10, 9, width() - 20, 22);
    m_search->setStyleSheet(QStringLiteral("QLineEdit { border: 1px solid %1; border-radius: 11px; padding: 0 8px; background: %2; color: %3; }")
                                .arg(Style::c().fieldBorder.name(), Style::c().fieldFill.name(), Style::c().fieldText.name()));
    connect(m_search, &QLineEdit::textChanged, this, &EmojiPicker::refilter);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (!m_shown.isEmpty()) {
            emit picked(m_shown.first().pick);
            close();
        }
    });

    const Store &st = Store::instance();
    QStringList guilds = st.orderedGuilds();
    if (!guildId.isEmpty()) {
        guilds.removeAll(guildId);
        guilds.prepend(guildId);
    }
    for (const auto &e : unicodeList())
        m_all.append({{e.first, e.second, QString(), false}, tr("Emoji")});
    for (const QString &g : guilds)
        for (const Emoji &e : st.guild(g).emojis)
            m_all.append({{e.name, QString(), e.id, e.animated}, st.guild(g).name});
    refilter();
    connect(&Images::instance(), &Images::loaded, this, [this] { update(); });
}

void EmojiPicker::popup(const QPoint &bottomCentre)
{
    QPoint pos(bottomCentre.x() - width() / 2, bottomCentre.y() - height());
    if (QScreen *s = screen()) {
        const QRect avail = s->availableGeometry();
        pos.setX(qBound(avail.left(), pos.x(), avail.right() - width()));
        pos.setY(qMax(avail.top(), pos.y()));
    }
    move(pos);
    show();
    m_search->setFocus();
}

void EmojiPicker::refilter()
{
    const QString q = m_search->text().trimmed().remove(QLatin1Char(':'));
    m_shown.clear();
    for (const Cell &c : m_all)
        if (q.isEmpty() || c.pick.name.contains(q, Qt::CaseInsensitive))
            m_shown << c;
    m_scroll = 0;
    const int cols = gridRect().width() / kCell;
    int y = 0, col = 0;
    QString section;
    for (const Cell &c : m_shown) {
        if (c.section != section) {
            if (col)
                y += kCell;
            y += 18;
            col = 0;
            section = c.section;
        }
        if (++col == cols) {
            col = 0;
            y += kCell;
        }
    }
    m_contentH = y + (col ? kCell : 0);
    update();
}

int EmojiPicker::cellAt(const QPoint &pt) const
{
    const QRect g = gridRect();
    if (!g.contains(pt))
        return -1;
    const int cols = g.width() / kCell;
    int y = -m_scroll, col = 0;
    QString section;
    for (int i = 0; i < m_shown.size(); ++i) {
        if (m_shown[i].section != section) {
            if (col)
                y += kCell;
            y += 18;
            col = 0;
            section = m_shown[i].section;
        }
        const QRect r(g.left() + col * kCell, g.top() + y, kCell, kCell);
        if (r.contains(pt))
            return i;
        if (++col == cols) {
            col = 0;
            y += kCell;
        }
    }
    return -1;
}

void EmojiPicker::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(1, 1, -1, -1);
    p.setPen(QPen(Style::dark() ? QColor(0x10, 0x10, 0x10) : QColor(0xb0, 0xb0, 0xb0), 1));
    p.setBrush(Style::dark() ? QColor(0x30, 0x30, 0x32, 250) : QColor(0xf6, 0xf6, 0xf6, 252));
    p.drawRoundedRect(body, 8, 8);

    const QRect g = gridRect();
    p.setClipRect(g);
    const int cols = g.width() / kCell;
    int y = -m_scroll, col = 0;
    QString section;
    QFont emojiFont = Style::font(20);
    const qreal dpr = devicePixelRatioF();
    for (int i = 0; i < m_shown.size(); ++i) {
        const Cell &cell = m_shown[i];
        if (cell.section != section) {
            if (col)
                y += kCell;
            col = 0;
            section = cell.section;
            p.setFont(Style::font(10.5, true));
            p.setPen(c.listHeader);
            p.drawText(QRect(g.left() + 2, g.top() + y, g.width(), 18), Qt::AlignLeft | Qt::AlignVCenter, section.toUpper());
            y += 18;
        }
        const QRect r(g.left() + col * kCell, g.top() + y, kCell, kCell);
        if (r.bottom() >= g.top() && r.top() <= g.bottom()) {
            if (i == m_hover) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0x3d, 0x7f, 0xd8, 70));
                p.drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 5, 5);
            }
            if (!cell.pick.id.isEmpty()) {
                const QImage img = Images::instance().get(Images::emojiUrl(cell.pick.id, false, 48));
                if (!img.isNull())
                    p.drawImage(QRectF(r).adjusted(5, 5, -5, -5), img);
            } else {
                p.setFont(emojiFont);
                p.setPen(c.fieldText);
                p.drawText(r, Qt::AlignCenter, cell.pick.unicode);
            }
        }
        if (++col == cols) {
            col = 0;
            y += kCell;
        }
    }
    Q_UNUSED(dpr)
    p.setClipping(false);
    if (m_hover >= 0 && m_hover < m_shown.size()) {
        p.setFont(Style::font(11));
        p.setPen(c.listPreview);
    }
}

void EmojiPicker::mousePressEvent(QMouseEvent *e)
{
    if (!rect().contains(e->position().toPoint())) {
        close();
        return;
    }
    const int i = cellAt(e->position().toPoint());
    if (i >= 0) {
        emit picked(m_shown[i].pick);
        close();
    }
}

void EmojiPicker::mouseMoveEvent(QMouseEvent *e)
{
    const int i = cellAt(e->position().toPoint());
    if (i != m_hover) {
        m_hover = i;
        setToolTip(i >= 0 ? QStringLiteral(":%1:").arg(m_shown[i].pick.name) : QString());
        update();
    }
}

void EmojiPicker::wheelEvent(QWheelEvent *e)
{
    m_scroll = qBound(0, m_scroll - e->angleDelta().y() / 3, qMax(0, m_contentH - gridRect().height()));
    update();
}

void EmojiPicker::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)
        close();
    else
        QWidget::keyPressEvent(e);
}
