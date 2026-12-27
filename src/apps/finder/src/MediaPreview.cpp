#include "MediaPreview.h"

#include "AlbumArt.h"
#include "Theme.h"

#include <QAudioOutput>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QMimeDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>

MediaPreview::MediaPreview(QObject *parent)
    : QObject(parent)
    , m_player(new QMediaPlayer(this))
    , m_audio(new QAudioOutput(this))
    , m_sink(new QVideoSink(this))
{
    m_player->setAudioOutput(m_audio);
    QSettings settings;
    m_audio->setVolume(float(qBound(0.0, settings.value(QStringLiteral("Preview/Volume"), 1.0).toDouble(), 1.0)));
    m_audio->setMuted(settings.value(QStringLiteral("Preview/Muted"), false).toBool());
    m_player->setVideoSink(m_sink);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f) {
        const QImage img = f.toImage();
        if (img.isNull())
            return;
        m_frame = img;
        if (!m_gotFrame) {
            m_gotFrame = true;
            emit firstFrame(img.size());
        }
        emit changed();
    });
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState s) {
        if (s == QMediaPlayer::PlayingState) {
            m_started = true;
            m_tick.start();
        } else {
            m_tick.stop();
        }
        emit changed();
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, &MediaPreview::changed);
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        if (s == QMediaPlayer::EndOfMedia) {
            m_player->setPosition(0);
            m_player->pause();
        }
        emit changed();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &text) {
        m_error = text;
        emit changed();
    });
    m_tick.setInterval(100);
    connect(&m_tick, &QTimer::timeout, this, &MediaPreview::changed);
}

MediaPreview::~MediaPreview()
{
    m_player->stop();
}

static QMimeType mimeOf(const QString &path)
{
    static const QMimeDatabase db;
    return db.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
}

bool MediaPreview::isAudio(const QString &path)
{
    return QFileInfo(path).isFile() && (mimeOf(path).name().startsWith(QLatin1String("audio/")) || AlbumArt::isMusic(path));
}

bool MediaPreview::isVideo(const QString &path)
{
    return QFileInfo(path).isFile() && mimeOf(path).name().startsWith(QLatin1String("video/"));
}

void MediaPreview::setSource(const QString &path)
{
    if (path == m_path)
        return;
    m_player->stop();
    m_path = path;
    m_frame = QImage();
    m_error.clear();
    m_started = false;
    m_gotFrame = false;
    m_player->setSource(path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path));
    emit changed();
}

void MediaPreview::play()
{
    if (!m_path.isEmpty())
        m_player->play();
}

void MediaPreview::pause()
{
    m_player->pause();
}

void MediaPreview::toggle()
{
    playing() ? pause() : play();
}

void MediaPreview::stop()
{
    m_player->stop();
    m_started = false;
    emit changed();
}

void MediaPreview::seek(qint64 ms)
{
    m_player->setPosition(qBound<qint64>(0, ms, qMax<qint64>(0, duration())));
    emit changed();
}

qreal MediaPreview::volume() const
{
    return m_audio->volume();
}

void MediaPreview::setVolume(qreal v)
{
    v = qBound(0.0, v, 1.0);
    m_audio->setVolume(float(v));
    if (v > 0 && m_audio->isMuted())
        setMuted(false);
    QSettings().setValue(QStringLiteral("Preview/Volume"), v);
    emit changed();
}

bool MediaPreview::muted() const
{
    return m_audio->isMuted();
}

void MediaPreview::setMuted(bool on)
{
    m_audio->setMuted(on);
    QSettings().setValue(QStringLiteral("Preview/Muted"), on);
    emit changed();
}

bool MediaPreview::playing() const
{
    return m_player->playbackState() == QMediaPlayer::PlayingState;
}

qint64 MediaPreview::position() const
{
    return m_player->position();
}

qint64 MediaPreview::duration() const
{
    return m_player->duration();
}

namespace MediaControls {
QString timeText(qint64 ms)
{
    const qint64 s = qMax<qint64>(0, ms / 1000);
    if (s >= 3600)
        return QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

namespace {
struct Layout {
    QRectF button, elapsed, track, left, speaker, volume;
};

Layout layoutOf(const QRectF &bar)
{
    Layout l;
    const qreal h = bar.height();
    l.button = QRectF(bar.left() + 10, bar.top(), h, h);
    l.elapsed = QRectF(l.button.right() + 6, bar.top(), 44, h);
    const qreal volW = qBound(40.0, bar.width() * 0.14, 70.0);
    l.volume = QRectF(bar.right() - 12 - volW, bar.center().y() - 2, volW, 4);
    l.speaker = QRectF(l.volume.left() - 6 - 18, bar.top(), 18, h);
    l.left = QRectF(l.speaker.left() - 10 - 46, bar.top(), 46, h);
    l.track = QRectF(l.elapsed.right() + 6, bar.center().y() - 3, l.left.left() - 6 - l.elapsed.right() - 6, 6);
    return l;
}

void speakerGlyph(QPainter &p, const QRectF &r, qreal volume, bool muted, const QColor &c)
{
    const QPointF m = r.center();
    QPainterPath body;
    body.moveTo(m.x() - 7, m.y() - 2.5);
    body.lineTo(m.x() - 4, m.y() - 2.5);
    body.lineTo(m.x() + 0, m.y() - 6);
    body.lineTo(m.x() + 0, m.y() + 6);
    body.lineTo(m.x() - 4, m.y() + 2.5);
    body.lineTo(m.x() - 7, m.y() + 2.5);
    body.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(body);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::RoundCap));
    if (muted || volume <= 0) {
        p.drawLine(QPointF(m.x() + 3, m.y() - 3), QPointF(m.x() + 8, m.y() + 3));
        p.drawLine(QPointF(m.x() + 8, m.y() - 3), QPointF(m.x() + 3, m.y() + 3));
        return;
    }
    const int waves = volume > 0.66 ? 3 : volume > 0.33 ? 2 : 1;
    for (int i = 0; i < waves; ++i) {
        const qreal rr = 3.5 + i * 3;
        p.drawArc(QRectF(m.x() - rr + 0.5, m.y() - rr, 2 * rr, 2 * rr), -45 * 16, 90 * 16);
    }
}

void playGlyph(QPainter &p, const QRectF &r, bool playing, const QColor &c)
{
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    const QPointF m = r.center();
    const qreal s = qMin(r.width(), r.height()) * 0.36;
    if (playing) {
        p.drawRoundedRect(QRectF(m.x() - s * 0.8, m.y() - s, s * 0.55, 2 * s), 1, 1);
        p.drawRoundedRect(QRectF(m.x() + s * 0.25, m.y() - s, s * 0.55, 2 * s), 1, 1);
    } else {
        QPainterPath tri;
        tri.moveTo(m.x() - s * 0.7, m.y() - s);
        tri.lineTo(m.x() + s * 1.0, m.y());
        tri.lineTo(m.x() - s * 0.7, m.y() + s);
        tri.closeSubpath();
        p.drawPath(tri);
    }
}
}

void paintBar(QPainter &p, const QRectF &bar, const MediaPreview &m)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(255, 255, 255, 40), 1));
    p.setBrush(QColor(20, 20, 22, 205));
    p.drawRoundedRect(bar.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
    const Layout l = layoutOf(bar);
    playGlyph(p, l.button, m.playing(), QColor(240, 240, 240));

    const qint64 pos = m.position(), dur = m.duration();
    p.setFont(Theme::font(11));
    p.setPen(QColor(225, 225, 225));
    p.drawText(l.elapsed, Qt::AlignRight | Qt::AlignVCenter, timeText(pos));
    p.drawText(l.left, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("-") + timeText(dur - pos));

    p.setPen(QPen(QColor(0, 0, 0, 160), 1));
    p.setBrush(QColor(60, 60, 64));
    p.drawRoundedRect(l.track, 3, 3);
    if (dur > 0 && l.track.width() > 8) {
        const qreal f = qBound(0.0, qreal(pos) / dur, 1.0);
        QRectF played = l.track;
        played.setWidth(qMax(6.0, l.track.width() * f));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(200, 200, 204));
        p.drawRoundedRect(played, 3, 3);
        const QPointF k(l.track.left() + l.track.width() * f, l.track.center().y());
        p.setPen(QPen(QColor(0, 0, 0, 120), 1));
        p.setBrush(QColor(250, 250, 250));
        p.drawEllipse(k, 5.5, 5.5);
    }

    const qreal vol = m.muted() ? 0.0 : m.volume();
    speakerGlyph(p, l.speaker, m.volume(), m.muted(), QColor(225, 225, 225));
    p.setPen(QPen(QColor(0, 0, 0, 160), 1));
    p.setBrush(QColor(60, 60, 64));
    p.drawRoundedRect(l.volume, 2, 2);
    QRectF level = l.volume;
    level.setWidth(qMax(4.0, l.volume.width() * vol));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(200, 200, 204));
    if (vol > 0)
        p.drawRoundedRect(level, 2, 2);
    p.setPen(QPen(QColor(0, 0, 0, 120), 1));
    p.setBrush(QColor(250, 250, 250));
    p.drawEllipse(QPointF(l.volume.left() + l.volume.width() * vol, l.volume.center().y()), 4.5, 4.5);
    p.restore();
}

Hit hitBar(const QRectF &bar, const QPointF &pos, qreal *fraction)
{
    if (!bar.contains(pos))
        return Nothing;
    const Layout l = layoutOf(bar);
    if (l.button.adjusted(-6, 0, 4, 0).contains(pos))
        return PlayPause;
    const QRectF grab = l.track.adjusted(-6, -10, 6, 10);
    if (grab.contains(pos)) {
        if (fraction)
            *fraction = qBound(0.0, (pos.x() - l.track.left()) / qMax(1.0, l.track.width()), 1.0);
        return Scrub;
    }
    if (l.speaker.adjusted(-2, 0, 2, 0).contains(pos))
        return Mute;
    if (l.volume.adjusted(-6, -12, 8, 12).contains(pos)) {
        if (fraction)
            *fraction = qBound(0.0, (pos.x() - l.volume.left()) / qMax(1.0, l.volume.width()), 1.0);
        return Volume;
    }
    return Nothing;
}

qreal scrubFraction(const QRectF &bar, qreal x)
{
    const QRectF t = layoutOf(bar).track;
    return qBound(0.0, (x - t.left()) / qMax(1.0, t.width()), 1.0);
}

qreal volumeFraction(const QRectF &bar, qreal x)
{
    const QRectF v = layoutOf(bar).volume;
    return qBound(0.0, (x - v.left()) / qMax(1.0, v.width()), 1.0);
}

void paintPlayButton(QPainter &p, const QPointF &centre, qreal radius, const MediaPreview *m)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool playing = m && m->playing();
    p.setPen(QPen(QColor(255, 255, 255, 220), 1.5));
    p.setBrush(QColor(0, 0, 0, 120));
    p.drawEllipse(centre, radius, radius);
    if (m && m->started() && m->duration() > 0) {
        const qreal f = qBound(0.0, qreal(m->position()) / m->duration(), 1.0);
        p.setPen(QPen(QColor(255, 255, 255), 3, Qt::SolidLine, Qt::FlatCap));
        p.setBrush(Qt::NoBrush);
        const QRectF ring(centre.x() - radius + 3, centre.y() - radius + 3, 2 * radius - 6, 2 * radius - 6);
        p.drawArc(ring, 90 * 16, int(-f * 360 * 16));
    }
    playGlyph(p, QRectF(centre.x() - radius, centre.y() - radius, 2 * radius, 2 * radius), playing, Qt::white);
    p.restore();
}
}
