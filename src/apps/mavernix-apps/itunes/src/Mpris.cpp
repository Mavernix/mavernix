#include "Mpris.h"

#ifdef HAVE_DBUS
#include "Library.h"
#include "Player.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QUrl>

static const QString kMprisPath = QStringLiteral("/org/mpris/MediaPlayer2");
static const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");

MprisService::MprisService(QObject *parent)
    : QObject(parent)
{
    new MprisRootAdaptor(this);
    auto *playerAdaptor = new MprisPlayerAdaptor(this);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    m_serviceName = QStringLiteral("org.mpris.MediaPlayer2.mavernix_itunes");
    if (!bus.registerService(m_serviceName)) {
        m_serviceName = QStringLiteral("org.mpris.MediaPlayer2.mavernix_itunes.instance%1")
                            .arg(QCoreApplication::applicationPid());
        if (!bus.registerService(m_serviceName)) {
            m_serviceName.clear();
            return;
        }
    }
    bus.registerObject(kMprisPath, this, QDBusConnection::ExportAdaptors);

    Player &p = Player::instance();
    connect(&p, &Player::currentChanged, this, [this, playerAdaptor](int) {
        emitPropertiesChanged({
            {QStringLiteral("Metadata"), playerAdaptor->metadata()},
            {QStringLiteral("PlaybackStatus"), playerAdaptor->playbackStatus()},
            {QStringLiteral("CanGoNext"), playerAdaptor->canGoNext()},
            {QStringLiteral("CanGoPrevious"), playerAdaptor->canGoPrevious()},
            {QStringLiteral("CanPlay"), playerAdaptor->canPlay()},
            {QStringLiteral("CanPause"), playerAdaptor->canPause()},
            {QStringLiteral("CanSeek"), playerAdaptor->canSeek()},
        });
    });
    connect(&p, &Player::stateChanged, this, [this, playerAdaptor](bool) {
        emitPropertiesChanged({
            {QStringLiteral("PlaybackStatus"), playerAdaptor->playbackStatus()},
            {QStringLiteral("CanPause"), playerAdaptor->canPause()},
        });
    });
    connect(&p, &Player::durationChanged, this, [this, playerAdaptor](qint64) {
        emitPropertiesChanged({{QStringLiteral("Metadata"), playerAdaptor->metadata()}});
    });
    connect(&p, &Player::modesChanged, this, [this, playerAdaptor]() {
        emitPropertiesChanged({
            {QStringLiteral("LoopStatus"), playerAdaptor->loopStatus()},
            {QStringLiteral("Shuffle"), playerAdaptor->shuffle()},
        });
    });
    connect(&p, &Player::volumeChanged, this, [this, playerAdaptor](float) {
        emitPropertiesChanged({{QStringLiteral("Volume"), playerAdaptor->volume()}});
    });
}

MprisService::~MprisService()
{
    if (!m_serviceName.isEmpty()) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterObject(kMprisPath);
        bus.unregisterService(m_serviceName);
    }
}

void MprisService::emitPropertiesChanged(const QVariantMap &changed)
{
    if (m_serviceName.isEmpty() || changed.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createSignal(
        kMprisPath,
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"));
    msg << kPlayerIface << changed << QStringList();
    QDBusConnection::sessionBus().send(msg);
}

MprisRootAdaptor::MprisRootAdaptor(MprisService *parent)
    : QDBusAbstractAdaptor(parent)
    , m_service(parent)
{
}

QStringList MprisRootAdaptor::supportedUriSchemes() const
{
    return {QStringLiteral("file")};
}

QStringList MprisRootAdaptor::supportedMimeTypes() const
{
    return {
        QStringLiteral("audio/mpeg"),
        QStringLiteral("audio/mp4"),
        QStringLiteral("audio/flac"),
        QStringLiteral("audio/ogg"),
        QStringLiteral("audio/wav"),
        QStringLiteral("audio/x-wav"),
        QStringLiteral("audio/aac"),
    };
}

void MprisRootAdaptor::Raise()
{
    emit m_service->raiseRequested();
}

void MprisRootAdaptor::Quit()
{
    QCoreApplication::quit();
}

MprisPlayerAdaptor::MprisPlayerAdaptor(MprisService *parent)
    : QDBusAbstractAdaptor(parent)
    , m_service(parent)
{
}

QString MprisPlayerAdaptor::playbackStatus() const
{
    const Player &p = Player::instance();
    if (p.current() <= 0)
        return QStringLiteral("Stopped");
    return p.isPlaying() ? QStringLiteral("Playing") : QStringLiteral("Paused");
}

QString MprisPlayerAdaptor::loopStatus() const
{
    switch (Player::instance().repeat()) {
    case Player::RepeatOne:
        return QStringLiteral("Track");
    case Player::RepeatAll:
        return QStringLiteral("Playlist");
    case Player::RepeatOff:
    default:
        return QStringLiteral("None");
    }
}

void MprisPlayerAdaptor::setLoopStatus(const QString &status)
{
    if (status == QLatin1String("Track"))
        Player::instance().setRepeat(Player::RepeatOne);
    else if (status == QLatin1String("Playlist"))
        Player::instance().setRepeat(Player::RepeatAll);
    else
        Player::instance().setRepeat(Player::RepeatOff);
}

bool MprisPlayerAdaptor::shuffle() const
{
    return Player::instance().shuffle();
}

void MprisPlayerAdaptor::setShuffle(bool on)
{
    Player::instance().setShuffle(on);
}

QVariantMap MprisPlayerAdaptor::metadata() const
{
    QVariantMap m;
    const Player &p = Player::instance();
    const int id = p.current();
    if (id <= 0)
        return m;
    m.insert(QStringLiteral("mpris:trackid"),
             QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/mavernix/iTunes/Track/%1").arg(id))));
    const qint64 durMs = p.duration();
    if (durMs > 0)
        m.insert(QStringLiteral("mpris:length"), qlonglong(durMs) * 1000);
    if (const Track *t = Library::instance().track(id)) {
        m.insert(QStringLiteral("xesam:title"), t->displayTitle());
        if (!t->displayArtist().isEmpty())
            m.insert(QStringLiteral("xesam:artist"), QStringList{t->displayArtist()});
        if (!t->album.isEmpty())
            m.insert(QStringLiteral("xesam:album"), t->album);
        if (!t->albumArtist.isEmpty())
            m.insert(QStringLiteral("xesam:albumArtist"), QStringList{t->albumArtist});
        if (t->trackNo > 0)
            m.insert(QStringLiteral("xesam:trackNumber"), t->trackNo);
        if (!t->genre.isEmpty())
            m.insert(QStringLiteral("xesam:genre"), QStringList{t->genre});
        if (!t->path.isEmpty() && !t->isRemote())
            m.insert(QStringLiteral("xesam:url"), QUrl::fromLocalFile(t->path).toString());
        if (!t->artworkUrl.isEmpty())
            m.insert(QStringLiteral("mpris:artUrl"), t->artworkUrl);
    }
    return m;
}

double MprisPlayerAdaptor::volume() const
{
    return double(Player::instance().volume());
}

void MprisPlayerAdaptor::setVolume(double v)
{
    Player::instance().setVolume(float(v));
}

qlonglong MprisPlayerAdaptor::position() const
{
    return qlonglong(Player::instance().position()) * 1000;
}

bool MprisPlayerAdaptor::canGoNext() const
{
    return Player::instance().current() > 0;
}

bool MprisPlayerAdaptor::canGoPrevious() const
{
    return Player::instance().current() > 0;
}

bool MprisPlayerAdaptor::canPlay() const
{
    return Player::instance().current() > 0 || !Library::instance().allIds().isEmpty();
}

bool MprisPlayerAdaptor::canPause() const
{
    return Player::instance().current() > 0;
}

bool MprisPlayerAdaptor::canSeek() const
{
    return Player::instance().current() > 0 && Player::instance().duration() > 0;
}

void MprisPlayerAdaptor::Next()
{
    Player::instance().next();
}

void MprisPlayerAdaptor::Previous()
{
    Player::instance().previous();
}

void MprisPlayerAdaptor::Pause()
{
    if (Player::instance().isPlaying())
        Player::instance().playPause();
}

void MprisPlayerAdaptor::PlayPause()
{
    Player &p = Player::instance();
    if (p.current() <= 0) {
        const QVector<int> ids = Library::instance().allIds();
        if (!ids.isEmpty())
            p.play(ids, 0);
        return;
    }
    p.playPause();
}

void MprisPlayerAdaptor::Stop()
{
    Player::instance().stop();
}

void MprisPlayerAdaptor::Play()
{
    Player &p = Player::instance();
    if (p.current() <= 0) {
        const QVector<int> ids = Library::instance().allIds();
        if (!ids.isEmpty())
            p.play(ids, 0);
        return;
    }
    if (!p.isPlaying())
        p.playPause();
}

void MprisPlayerAdaptor::Seek(qlonglong Offset)
{
    Player &p = Player::instance();
    if (p.current() <= 0)
        return;
    const qint64 dur = p.duration();
    const qint64 target = qBound(qint64(0), p.position() + Offset / 1000, dur > 0 ? dur : p.position() + Offset / 1000);
    p.seek(target);
    emit Seeked(target * 1000);
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &TrackId, qlonglong Position)
{
    Player &p = Player::instance();
    const int id = p.current();
    if (id <= 0 || Position < 0)
        return;
    const QString expected = QStringLiteral("/org/mavernix/iTunes/Track/%1").arg(id);
    if (TrackId.path() != expected)
        return;
    const qint64 target = Position / 1000;
    p.seek(target);
    emit Seeked(target * 1000);
}

void MprisPlayerAdaptor::OpenUri(const QString &Uri)
{
    const QUrl url(Uri);
    if (url.isLocalFile())
        Library::instance().add({url.toLocalFile()});
}
#endif
