#include "Demo.h"
#include "Store.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

namespace {
qint64 g_clock = 0;

QString nextId(int minutesLater)
{
    g_clock += qint64(minutesLater) * 60000;
    return Snowflake::fromTime(QDateTime::fromMSecsSinceEpoch(g_clock).toUTC());
}

User person(const QString &id, const QString &username, const QString &display)
{
    User u;
    u.id = id;
    u.username = username;
    u.globalName = display;
    u.avatar = QStringLiteral("demo:");
    return u;
}

QString picture(const QString &name, int w, int h, int kind)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/demo");
    QDir().mkpath(dir);
    const QString path = dir + QLatin1Char('/') + name;
    if (QFile::exists(path))
        return QUrl::fromLocalFile(path).toString();
    QImage img(w, h, QImage::Format_RGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    if (kind == 0) {
        QLinearGradient sky(0, 0, 0, h);
        sky.setColorAt(0, QColor(0x2b, 0x3a, 0x7a));
        sky.setColorAt(0.45, QColor(0xf0, 0x7a, 0x5a));
        sky.setColorAt(0.62, QColor(0xfb, 0xc8, 0x6a));
        sky.setColorAt(0.63, QColor(0x2c, 0x4a, 0x78));
        sky.setColorAt(1, QColor(0x10, 0x20, 0x40));
        p.fillRect(img.rect(), sky);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xff, 0xe2, 0x9a));
        p.drawEllipse(QPointF(w * 0.5, h * 0.6), w * 0.09, w * 0.09);
        p.fillRect(QRectF(0, h * 0.63, w, h), QColor(0x18, 0x2c, 0x50, 200));
        for (int i = 0; i < 14; ++i) {
            p.setBrush(QColor(0xff, 0xd0, 0x80, 120 - i * 7));
            p.drawRoundedRect(QRectF(w * 0.5 - (w * 0.1 - i * 3), h * 0.66 + i * 9, (w * 0.2 - i * 6), 3), 1.5, 1.5);
        }
    } else {
        QLinearGradient sky(0, 0, 0, h);
        sky.setColorAt(0, QColor(0x8f, 0xc6, 0xf2));
        sky.setColorAt(1, QColor(0xe8, 0xf4, 0xfb));
        p.fillRect(img.rect(), sky);
        p.setPen(Qt::NoPen);
        QPainterPath back;
        back.moveTo(0, h * 0.7);
        back.lineTo(w * 0.25, h * 0.32);
        back.lineTo(w * 0.45, h * 0.6);
        back.lineTo(w * 0.7, h * 0.25);
        back.lineTo(w, h * 0.65);
        back.lineTo(w, h);
        back.lineTo(0, h);
        p.setBrush(QColor(0x6d, 0x7f, 0x9c));
        p.drawPath(back);
        QPainterPath snow;
        snow.moveTo(w * 0.7, h * 0.25);
        snow.lineTo(w * 0.63, h * 0.35);
        snow.lineTo(w * 0.68, h * 0.33);
        snow.lineTo(w * 0.72, h * 0.37);
        snow.lineTo(w * 0.77, h * 0.34);
        snow.closeSubpath();
        p.setBrush(Qt::white);
        p.drawPath(snow);
        QPainterPath front;
        front.moveTo(0, h * 0.85);
        front.cubicTo(w * 0.3, h * 0.65, w * 0.6, h * 0.95, w, h * 0.75);
        front.lineTo(w, h);
        front.lineTo(0, h);
        p.setBrush(QColor(0x3e, 0x7a, 0x4a));
        p.drawPath(front);
    }
    p.end();
    img.save(path);
    return QUrl::fromLocalFile(path).toString();
}

struct Builder {
    Store &st = Store::instance();
    QString channel, guild;
    QVector<QJsonObject> out;

    QJsonObject msg(const QString &author, const QString &content, int minutes = 1)
    {
        QJsonObject o;
        const QString id = nextId(minutes);
        o.insert(QStringLiteral("id"), id);
        o.insert(QStringLiteral("channel_id"), channel);
        if (!guild.isEmpty())
            o.insert(QStringLiteral("guild_id"), guild);
        const User u = st.user(author);
        QJsonObject a;
        a.insert(QStringLiteral("id"), author);
        a.insert(QStringLiteral("username"), u.username);
        a.insert(QStringLiteral("global_name"), u.globalName);
        a.insert(QStringLiteral("avatar"), u.avatar);
        o.insert(QStringLiteral("author"), a);
        o.insert(QStringLiteral("content"), content);
        o.insert(QStringLiteral("timestamp"), QDateTime::fromMSecsSinceEpoch(g_clock).toUTC().toString(Qt::ISODateWithMs));
        o.insert(QStringLiteral("type"), 0);
        return o;
    }
    QJsonObject &add(const QString &author, const QString &content, int minutes = 1)
    {
        out << msg(author, content, minutes);
        return out.last();
    }
    void reply(const QString &author, const QString &content, int toIndex, int minutes = 1)
    {
        QJsonObject o = msg(author, content, minutes);
        o.insert(QStringLiteral("type"), 19);
        QJsonObject ref;
        ref.insert(QStringLiteral("message_id"), out[toIndex].value(QLatin1String("id")));
        ref.insert(QStringLiteral("channel_id"), channel);
        o.insert(QStringLiteral("message_reference"), ref);
        out << o;
    }
    static void react(QJsonObject &o, const QString &emoji, int count, bool me)
    {
        QJsonArray arr = o.value(QLatin1String("reactions")).toArray();
        QJsonObject r, e;
        e.insert(QStringLiteral("name"), emoji);
        r.insert(QStringLiteral("emoji"), e);
        r.insert(QStringLiteral("count"), count);
        r.insert(QStringLiteral("me"), me);
        arr << r;
        o.insert(QStringLiteral("reactions"), arr);
    }
    static void attach(QJsonObject &o, const QString &url, const QString &name, int w, int h)
    {
        QJsonObject a;
        a.insert(QStringLiteral("id"), name);
        a.insert(QStringLiteral("filename"), name);
        a.insert(QStringLiteral("url"), url);
        a.insert(QStringLiteral("proxy_url"), url);
        a.insert(QStringLiteral("content_type"), name.endsWith(QLatin1String(".zip")) ? QStringLiteral("application/zip") : QStringLiteral("image/png"));
        a.insert(QStringLiteral("width"), w);
        a.insert(QStringLiteral("height"), h);
        a.insert(QStringLiteral("size"), 482133);
        o.insert(QStringLiteral("attachments"), QJsonArray{a});
    }
    void commit(const QString &lastReadIndexId = QString())
    {
        QJsonArray arr;
        for (int i = out.size() - 1; i >= 0; --i)
            arr << out[i];
        Channel c = st.channel(channel);
        c.lastMessageId = out.last().value(QLatin1String("id")).toString();
        st.putChannel(c);
        st.setHistory(channel, arr, false);
        ReadState r;
        r.lastMessageId = lastReadIndexId.isEmpty() ? c.lastMessageId : lastReadIndexId;
        st.putReadState(channel, r);
        out.clear();
    }
};

Channel channel(const QString &id, const QString &guild, int type, const QString &name, int position, const QString &parent = QString())
{
    Channel c;
    c.id = id;
    c.guildId = guild;
    c.type = type;
    c.name = name;
    c.position = position;
    c.parentId = parent;
    return c;
}
}

void Demo::populate()
{
    Store &st = Store::instance();
    st.clear();
    const QStringList ids = {QStringLiteral("100000000000000001"), QStringLiteral("200000000000000002"), QStringLiteral("300000000000000003"),
                             QStringLiteral("400000000000000004"), QStringLiteral("500000000000000005"), QStringLiteral("600000000000000006"),
                             QStringLiteral("700000000000000007")};
    const QString me = ids[0], cesar = ids[1], clint = ids[2], maya = ids[3], jun = ids[4], rosa = ids[5], bot = ids[6];
    st.setMe(person(me, QStringLiteral("alex"), QStringLiteral("Alex")));
    st.putUser(person(cesar, QStringLiteral("cesar"), QStringLiteral("cesar")));
    st.putUser(person(clint, QStringLiteral("clint"), QStringLiteral("Clint Ecker")));
    st.putUser(person(maya, QStringLiteral("maya.k"), QStringLiteral("Maya")));
    st.putUser(person(jun, QStringLiteral("junpark"), QStringLiteral("Jun")));
    st.putUser(person(rosa, QStringLiteral("rosa"), QStringLiteral("Rosa Díaz")));
    User b = person(bot, QStringLiteral("Mavernix Bot"), QString());
    b.bot = true;
    st.putUser(b);
    st.putPresence(cesar, QStringLiteral("online"));
    st.putPresence(clint, QStringLiteral("idle"));
    st.putPresence(maya, QStringLiteral("online"));
    st.putPresence(jun, QStringLiteral("dnd"));
    st.putPresence(bot, QStringLiteral("online"));
    st.setActivity(maya, QStringLiteral("Playing Alpha 1.1.2_01"));
    st.setActivity(jun, QStringLiteral("heads down, shipping"));
    for (const QString &f : {cesar, clint, maya, jun, rosa})
        st.putRelationship(f, Relationship::Friend);
    st.putRelationship(QStringLiteral("800000000000000008"), Relationship::Incoming);
    st.putUser(person(QStringLiteral("800000000000000008"), QStringLiteral("pixelpete"), QStringLiteral("Pete")));

    Guild mav;
    mav.id = QStringLiteral("900000000000000001");
    mav.name = QStringLiteral("Mavernix");
    mav.icon = QStringLiteral("demo:#3d7fd8");
    mav.ownerId = maya;
    Role everyone{mav.id, QStringLiteral("@everyone"), 0, 0, Perm::ViewChannel | Perm::SendMessages | Perm::ReadHistory | Perm::AddReactions, false};
    Role dev{QStringLiteral("910000000000000001"), QStringLiteral("Developers"), 0x2e8b57, 2, 0, true};
    Role design{QStringLiteral("910000000000000002"), QStringLiteral("Design"), 0xc2185b, 1, 0, true};
    mav.roles = {everyone, dev, design};
    st.putGuild(mav);
    Guild retro;
    retro.id = QStringLiteral("900000000000000002");
    retro.name = QStringLiteral("Retro Games Club");
    retro.icon = QStringLiteral("demo:#8e44ad");
    retro.ownerId = jun;
    retro.roles = {Role{retro.id, QStringLiteral("@everyone"), 0, 0, Perm::ViewChannel | Perm::SendMessages | Perm::ReadHistory, false}};
    st.putGuild(retro);
    Guild xbox;
    xbox.id = QStringLiteral("900000000000000003");
    xbox.name = QStringLiteral("360 Homebrew");
    xbox.icon = QStringLiteral("demo:#27ae60");
    xbox.roles = {Role{xbox.id, QStringLiteral("@everyone"), 0, 0, Perm::ViewChannel | Perm::SendMessages | Perm::ReadHistory, false}};
    st.putGuild(xbox);
    st.setGuildOrder({{QString(), 0, {mav.id, retro.id}}, {QStringLiteral("Hobbies"), 0, {xbox.id}}});
    st.putMember(mav.id, {maya, QString(), QString(), {dev.id}});
    st.putMember(mav.id, {jun, QString(), QString(), {dev.id}});
    st.putMember(mav.id, {rosa, QStringLiteral("rosa ✏️"), QString(), {design.id}});
    st.putMember(mav.id, {me, QString(), QString(), {}});
    st.putMember(mav.id, {bot, QString(), QString(), {}});

    const QString cat1 = QStringLiteral("920000000000000001"), cat2 = QStringLiteral("920000000000000002");
    st.putChannel(channel(cat1, mav.id, ChannelType::Category, QStringLiteral("Text Channels"), 0));
    st.putChannel(channel(cat2, mav.id, ChannelType::Category, QStringLiteral("Voice"), 1));
    const QString general = QStringLiteral("930000000000000001"), shots = QStringLiteral("930000000000000002"),
                  devc = QStringLiteral("930000000000000003"), news = QStringLiteral("930000000000000004"),
                  lounge = QStringLiteral("930000000000000005"), thread = QStringLiteral("930000000000000006");
    Channel g = channel(general, mav.id, ChannelType::GuildText, QStringLiteral("general"), 0, cat1);
    g.topic = QStringLiteral("Say hi. Be nice.");
    st.putChannel(g);
    st.putChannel(channel(news, mav.id, ChannelType::Announcement, QStringLiteral("announcements"), 1, cat1));
    st.putChannel(channel(shots, mav.id, ChannelType::GuildText, QStringLiteral("screenshots"), 2, cat1));
    st.putChannel(channel(devc, mav.id, ChannelType::GuildText, QStringLiteral("development"), 3, cat1));
    st.putChannel(channel(thread, mav.id, ChannelType::PublicThread, QStringLiteral("Finder dark mode"), 0, devc));
    st.putChannel(channel(lounge, mav.id, ChannelType::GuildVoice, QStringLiteral("Lounge"), 0, cat2));
    st.putChannel(channel(QStringLiteral("930000000000000011"), retro.id, ChannelType::GuildText, QStringLiteral("general"), 0));
    st.putChannel(channel(QStringLiteral("930000000000000012"), retro.id, ChannelType::GuildText, QStringLiteral("high-scores"), 1));
    st.putChannel(channel(QStringLiteral("930000000000000021"), xbox.id, ChannelType::GuildText, QStringLiteral("xdk-help"), 0));

    const QString dmCesar = QStringLiteral("940000000000000001"), dmClint = QStringLiteral("940000000000000002"),
                  dmGroup = QStringLiteral("940000000000000003"), dmMaya = QStringLiteral("940000000000000004");
    Channel c1 = channel(dmCesar, QString(), ChannelType::DM, QString(), 0);
    c1.recipientIds = {cesar};
    Channel c2 = channel(dmClint, QString(), ChannelType::DM, QString(), 0);
    c2.recipientIds = {clint};
    Channel c3 = channel(dmGroup, QString(), ChannelType::GroupDM, QStringLiteral("Weekend plans"), 0);
    c3.recipientIds = {maya, jun, rosa};
    Channel c4 = channel(dmMaya, QString(), ChannelType::DM, QString(), 0);
    c4.recipientIds = {maya};
    for (const Channel &c : {c1, c2, c3, c4})
        st.putChannel(c);

    const QDateTime today = QDateTime(QDate::currentDate(), QTime(0, 0));
    Builder b2;

    g_clock = today.addDays(-3).addSecs(15 * 3600).toMSecsSinceEpoch();
    b2.channel = dmMaya;
    b2.add(maya, QStringLiteral("did you see the new Finder build?"));
    b2.add(me, QStringLiteral("yes!! the dark mode is so good"), 2);
    b2.add(maya, QStringLiteral("rosa did the toolbar colours 🎨"));
    b2.commit();

    g_clock = today.addDays(-1).addSecs(20 * 3600).toMSecsSinceEpoch();
    b2.channel = dmGroup;
    b2.add(jun, QStringLiteral("ok who's in for saturday"));
    b2.add(rosa, QStringLiteral("me! bringing snacks"));
    QJsonObject &mm = b2.add(maya, QStringLiteral("count me in. the place on 5th?"));
    Builder::react(mm, QStringLiteral("👍"), 3, true);
    b2.add(me, QStringLiteral("I'll drive 🚗"), 3);
    b2.add(jun, QStringLiteral("legend"), 1);
    b2.commit();

    g_clock = today.addSecs(9 * 3600 + 22 * 60).toMSecsSinceEpoch();
    b2.channel = dmClint;
    b2.add(clint, QStringLiteral("Hey I'm messaging you from Messages on the Mac!"));
    b2.commit();

    g_clock = today.addSecs(9 * 3600 + 24 * 60).toMSecsSinceEpoch();
    b2.channel = dmCesar;
    b2.add(me, QStringLiteral("Is this thing on? *tap tap*"), 0);
    b2.add(cesar, QStringLiteral("ah sheeit"));
    b2.add(cesar, QStringLiteral("what's up"), 0);
    b2.add(me, QStringLiteral("Make it clean cuz I'm gonna use screenshots! 😊"));
    b2.add(cesar, QStringLiteral("of course!"));
    b2.add(me, QStringLiteral("What are you messaging me from? A Mac?"));
    b2.add(cesar, QStringLiteral("I am using my **MacBook Air**"));
    b2.add(cesar, QStringLiteral("And I can see dupes of all messages flash on my iPad and iPhone"), 0);
    QJsonObject &yeah = b2.add(me, QStringLiteral("oh yeah, I see that"));
    Builder::react(yeah, QStringLiteral("😂"), 1, false);
    b2.add(cesar, QStringLiteral("It's like a disco in here"));
    b2.commit();

    g_clock = today.addSecs(8 * 3600).toMSecsSinceEpoch();
    b2.channel = general;
    b2.guild = mav.id;
    b2.add(maya, QStringLiteral("morning everyone ☀️"));
    b2.add(jun, QStringLiteral("morning! the Messages app build is up, try it out"), 2);
    QJsonObject &rosaMsg = b2.add(rosa, QStringLiteral("the bubbles look *exactly* like Mavericks, who did this"), 1);
    Builder::react(rosaMsg, QStringLiteral("🔥"), 4, false);
    Builder::react(rosaMsg, QStringLiteral("❤️"), 2, true);
    b2.reply(me, QStringLiteral("each person gets their own colour too"), 2, 1);
    QJsonObject &pic = b2.add(maya, QStringLiteral("here's the view from the office today"), 4);
    Builder::attach(pic, picture(QStringLiteral("sunset.png"), 640, 420, 0), QStringLiteral("sunset.png"), 640, 420);
    b2.add(jun, QStringLiteral("||that's not the office, that's a beach||"), 1);
    QJsonObject &embed = b2.add(bot, QStringLiteral("New release: https://github.com/mavernix/messages/releases/tag/v1.0"), 3);
    QJsonObject e;
    e.insert(QStringLiteral("type"), QStringLiteral("rich"));
    e.insert(QStringLiteral("title"), QStringLiteral("Messages 1.0"));
    e.insert(QStringLiteral("url"), QStringLiteral("https://github.com/"));
    e.insert(QStringLiteral("description"), QStringLiteral("A Mavericks-style Discord client.\n• replies, reactions, threads\n• pins, search, buddies"));
    e.insert(QStringLiteral("color"), 0x3d7fd8);
    QJsonObject prov;
    prov.insert(QStringLiteral("name"), QStringLiteral("GitHub"));
    e.insert(QStringLiteral("provider"), prov);
    embed.insert(QStringLiteral("embeds"), QJsonArray{e});
    b2.add(rosa, QStringLiteral("<@") + me + QStringLiteral("> can you check the toolbar spacing on 1x screens?"), 5);
    b2.commit(b2.out.isEmpty() ? QString() : QString());
    {
        ReadState r;
        const QVector<Message> &ms = st.messages(general);
        r.lastMessageId = ms.size() > 1 ? ms[ms.size() - 2].id : QString();
        r.mentions = 1;
        st.putReadState(general, r);
    }

    g_clock = today.addSecs(7 * 3600).toMSecsSinceEpoch();
    b2.channel = devc;
    b2.add(jun, QStringLiteral("anyone know why the gateway closes with 4004?"));
    b2.add(maya, QStringLiteral("bad token. check you didn't paste the quotes:\n```\n\"mfa.abc...\"\n```"), 2);
    b2.add(jun, QStringLiteral("`trim()` fixed it, thanks"), 1);
    b2.commit();

    g_clock = today.addDays(-2).addSecs(13 * 3600).toMSecsSinceEpoch();
    b2.channel = shots;
    QJsonObject &mt = b2.add(rosa, QStringLiteral("new wallpaper idea"));
    Builder::attach(mt, picture(QStringLiteral("mountains.png"), 560, 360, 1), QStringLiteral("mountains.png"), 560, 360);
    b2.commit();

    g_clock = today.addDays(-1).addSecs(10 * 3600).toMSecsSinceEpoch();
    b2.channel = thread;
    b2.add(maya, QStringLiteral("thread for the dark mode polish"));
    b2.commit();

    b2.guild = retro.id;
    b2.channel = QStringLiteral("930000000000000011");
    g_clock = today.addSecs(6 * 3600).toMSecsSinceEpoch();
    b2.add(jun, QStringLiteral("tournament this friday, who's in?"));
    b2.commit(QStringLiteral("1"));

    b2.guild = xbox.id;
    b2.channel = QStringLiteral("930000000000000021");
    g_clock = today.addDays(-5).toMSecsSinceEpoch();
    b2.add(clint, QStringLiteral("XDK 21256.3 is the one you want"));
    b2.commit();

    for (const QString &c : {news, lounge, QStringLiteral("930000000000000012")})
        st.setHistory(c, QJsonArray(), false);

    st.setMyStatus(QStringLiteral("online"));
    st.setReady();
    emit st.guildsChanged();
    emit st.channelsChanged(QString());
    emit st.relationshipsChanged();

    static bool hooked = false;
    if (!hooked) {
        hooked = true;
        QObject::connect(&st, &Store::messageAdded, &st, [](const QString &cid, const QString &mid) {
            Store &s = Store::instance();
            const Message *m = s.message(cid, mid);
            if (!m || m->authorId != s.me().id)
                return;
            const Channel c = s.channel(cid);
            QString who = c.recipientIds.value(0);
            if (!c.guildId.isEmpty()) {
                const auto members = s.members(c.guildId);
                for (auto it = members.begin(); it != members.end(); ++it)
                    if (it.key() != s.me().id && !s.user(it.key()).bot) {
                        who = it.key();
                        if (QRandomGenerator::global()->bounded(2))
                            break;
                    }
            }
            if (who.isEmpty())
                return;
            static const QStringList replies = {QStringLiteral("haha nice"), QStringLiteral("100%"), QStringLiteral("wait really?"),
                                                QStringLiteral("ok sounds good 👍"), QStringLiteral("lol"), QStringLiteral("tell me more")};
            QTimer::singleShot(900, &s, [cid, who] { Store::instance().setTyping(cid, who); });
            QTimer::singleShot(3200, &s, [cid, who] {
                Store &s2 = Store::instance();
                QJsonObject o;
                const QString id = Snowflake::fromTime(QDateTime::currentDateTimeUtc());
                o.insert(QStringLiteral("id"), id);
                o.insert(QStringLiteral("channel_id"), cid);
                o.insert(QStringLiteral("guild_id"), s2.channel(cid).guildId);
                QJsonObject a;
                a.insert(QStringLiteral("id"), who);
                o.insert(QStringLiteral("author"), a);
                o.insert(QStringLiteral("content"), replies[QRandomGenerator::global()->bounded(int(replies.size()))]);
                o.insert(QStringLiteral("timestamp"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
                s2.handleDispatch(QStringLiteral("MESSAGE_CREATE"), o);
            });
        });
    }
}
