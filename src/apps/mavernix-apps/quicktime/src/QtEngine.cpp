#include "QtEngine.h"

#include <QAudioOutput>
#include <QFileInfo>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QPainter>
#include <QVideoFrame>
#include <QVideoSink>

ImageSurface::ImageSurface(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
}

void ImageSurface::setFrame(const QImage &image)
{
    m_frame = image;
    update();
}

void ImageSurface::setFill(bool fill)
{
    m_fill = fill;
    update();
}

void ImageSurface::setTransform(int rotation, bool flipH, bool flipV)
{
    m_rotation = rotation;
    m_flipH = flipH;
    m_flipV = flipV;
    update();
}

void ImageSurface::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    if (m_frame.isNull())
        return;
    QImage img = m_frame;
    if (m_rotation)
        img = img.transformed(QTransform().rotate(m_rotation));
    if (m_flipH || m_flipV)
        img = img.mirrored(m_flipH, m_flipV);
    QSizeF s = img.size();
    s.scale(size(), m_fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    const QRectF r(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(r, img);
}

QtEngine::QtEngine(QObject *parent)
    : Engine(parent)
    , m_player(new QMediaPlayer(this))
    , m_audio(new QAudioOutput(this))
    , m_sink(new QVideoSink(this))
{
    m_player->setAudioOutput(m_audio);
    m_player->setVideoSink(m_sink);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f) {
        m_last = f.toImage();
        if (m_surface)
            m_surface->setFrame(m_last);
        if (!m_last.isNull() && m_last.size() != m_videoSize) {
            QSize s = m_last.size();
            if (m_rotation % 180)
                s.transpose();
            setVideoSize_(s);
        }
    });
    connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64 ms) { setPosition_(ms / 1000.0); });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 ms) { setDuration_(ms / 1000.0); });
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState s) { setPaused_(s != QMediaPlayer::PlayingState); });
    connect(m_player, &QMediaPlayer::playbackRateChanged, this, [this](qreal r) { setSpeed_(r); });
    connect(m_audio, &QAudioOutput::volumeChanged, this, [this](float v) { setVolume_(v * 100, m_muted); });
    connect(m_audio, &QAudioOutput::mutedChanged, this, [this](bool m) { setVolume_(m_volume, m); });
    connect(m_player, &QMediaPlayer::tracksChanged, this, &QtEngine::readTracks);
    connect(m_player, &QMediaPlayer::metaDataChanged, this, [this] {
        const QString t = m_player->metaData().stringValue(QMediaMetaData::Title);
        setTitle_(t.isEmpty() ? QFileInfo(m_url.path()).fileName() : t);
        const QSize res = m_player->metaData().value(QMediaMetaData::Resolution).toSize();
        if (res.isValid() && m_videoSize.isEmpty())
            setVideoSize_(res);
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        if (s == QMediaPlayer::LoadedMedia && !m_loaded) {
            m_loaded = true;
            readTracks();
            emit fileLoaded();
        } else if (s == QMediaPlayer::EndOfMedia) {
            emit endReached();
        } else if (s == QMediaPlayer::InvalidMedia) {
            emit errorOccurred(tr("The file isn’t a movie or sound file that can be opened."));
        }
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &msg) {
        emit errorOccurred(msg + QLatin1Char('\n') + tr("Install libmpv to play every format (Debian and Ubuntu: libmpv2; Fedora: mpv-libs; Arch: mpv)."));
    });
}

QWidget *QtEngine::createSurface(QWidget *parent)
{
    m_surface = new ImageSurface(parent);
    m_surface->setFrame(m_last);
    m_surface->setFill(m_fill);
    m_surface->setTransform(m_rotation, m_flipH, m_flipV);
    return m_surface;
}

void QtEngine::open(const QUrl &url)
{
    m_url = url;
    m_loaded = false;
    setTitle_(QFileInfo(url.path()).fileName());
    m_player->setSource(url);
    m_player->pause();
}

void QtEngine::setPaused(bool paused)
{
    if (paused) {
        m_player->pause();
    } else {
        if (m_duration > 0 && m_position >= m_duration - 0.05)
            m_player->setPosition(0);
        m_player->play();
    }
}

void QtEngine::seek(double seconds, bool)
{
    m_player->setPosition(qint64(qMax(0.0, seconds) * 1000));
}

void QtEngine::frameStep(bool forward)
{
    m_player->pause();
    seek(m_position + (forward ? 1 : -1) / 30.0, true);
}

void QtEngine::setSpeed(double speed)
{
    m_player->setPlaybackRate(speed);
}

void QtEngine::setVolume(double volume)
{
    m_audio->setVolume(float(qBound(0.0, volume, 100.0) / 100));
}

void QtEngine::setMuted(bool muted)
{
    m_audio->setMuted(muted);
}

void QtEngine::setLoop(bool loop)
{
    m_loop = loop;
    m_player->setLoops(loop ? QMediaPlayer::Infinite : 1);
}

void QtEngine::selectTrack(const QString &type, int id)
{
    if (type == QLatin1String("audio"))
        m_player->setActiveAudioTrack(id);
    else if (type == QLatin1String("sub"))
        m_player->setActiveSubtitleTrack(id);
    else
        m_player->setActiveVideoTrack(id);
    readTracks();
}

void QtEngine::setRotation(int degrees)
{
    m_rotation = ((degrees % 360) + 360) % 360;
    if (m_surface)
        m_surface->setTransform(m_rotation, m_flipH, m_flipV);
    if (!m_last.isNull()) {
        QSize s = m_last.size();
        if (m_rotation % 180)
            s.transpose();
        setVideoSize_(s);
    }
}

void QtEngine::setFlip(bool horizontal, bool vertical)
{
    m_flipH = horizontal;
    m_flipV = vertical;
    if (m_surface)
        m_surface->setTransform(m_rotation, m_flipH, m_flipV);
}

void QtEngine::setFill(bool fill)
{
    m_fill = fill;
    if (m_surface)
        m_surface->setFill(fill);
}

QImage QtEngine::snapshot()
{
    return m_last;
}

void QtEngine::readTracks()
{
    QList<Track> list;
    auto add = [&](const QString &type, const QList<QMediaMetaData> &md, int active) {
        for (int i = 0; i < md.size(); ++i) {
            Track t;
            t.id = i;
            t.type = type;
            t.title = md[i].stringValue(QMediaMetaData::Title);
            t.lang = md[i].stringValue(QMediaMetaData::Language);
            t.selected = i == active;
            list << t;
        }
    };
    add(QStringLiteral("video"), m_player->videoTracks(), m_player->activeVideoTrack());
    add(QStringLiteral("audio"), m_player->audioTracks(), m_player->activeAudioTrack());
    add(QStringLiteral("sub"), m_player->subtitleTracks(), m_player->activeSubtitleTrack());
    m_tracks = list;
    emit tracksChanged();
}

MediaInfo QtEngine::info() const
{
    MediaInfo i;
    i.source = m_url.isLocalFile() ? m_url.toLocalFile() : m_url.toString();
    const QMediaMetaData md = m_player->metaData();
    QStringList video{md.stringValue(QMediaMetaData::VideoCodec)};
    if (!m_videoSize.isEmpty())
        video << QStringLiteral("%1 × %2").arg(m_videoSize.width()).arg(m_videoSize.height());
    if (hasVideo())
        i.streams << video.join(QStringLiteral(", "));
    const QString audio = md.stringValue(QMediaMetaData::AudioCodec);
    if (!audio.isEmpty())
        i.streams << audio;
    i.format = i.streams.join(QLatin1Char('\n'));
    i.fps = md.value(QMediaMetaData::VideoFrameRate).toDouble();
    if (m_url.isLocalFile())
        i.dataSize = QFileInfo(m_url.toLocalFile()).size();
    i.dataRate = md.value(QMediaMetaData::VideoBitRate).toDouble() + md.value(QMediaMetaData::AudioBitRate).toDouble();
    if (i.dataRate <= 0 && i.dataSize > 0 && m_duration > 0)
        i.dataRate = i.dataSize * 8.0 / m_duration;
    i.normalSize = m_videoSize;
    return i;
}
