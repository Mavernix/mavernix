#pragma once

#include <QImage>
#include <QObject>
#include <QRectF>
#include <QTimer>

class QAudioOutput;
class QMediaPlayer;
class QPainter;
class QVideoSink;

class MediaPreview : public QObject {
    Q_OBJECT
public:
    explicit MediaPreview(QObject *parent = nullptr);
    ~MediaPreview() override;

    static bool isAudio(const QString &path);
    static bool isVideo(const QString &path);
    static bool isMedia(const QString &path) { return isAudio(path) || isVideo(path); }

    void setSource(const QString &path);
    QString source() const { return m_path; }
    void play();
    void pause();
    void toggle();
    void stop();
    void seek(qint64 ms);
    qreal volume() const;
    void setVolume(qreal v);
    bool muted() const;
    void setMuted(bool on);

    bool playing() const;
    bool started() const { return m_started; }
    qint64 position() const;
    qint64 duration() const;
    QImage frame() const { return m_frame; }
    QString error() const { return m_error; }

signals:
    void changed();
    void firstFrame(const QSize &size);

private:
    QMediaPlayer *m_player;
    QAudioOutput *m_audio;
    QVideoSink *m_sink;
    QString m_path;
    QImage m_frame;
    QString m_error;
    bool m_started = false;
    bool m_gotFrame = false;
    QTimer m_tick;
};

namespace MediaControls {
void paintBar(QPainter &p, const QRectF &bar, const MediaPreview &m);
enum Hit { Nothing, PlayPause, Scrub, Mute, Volume };
Hit hitBar(const QRectF &bar, const QPointF &pos, qreal *fraction);
qreal scrubFraction(const QRectF &bar, qreal x);
qreal volumeFraction(const QRectF &bar, qreal x);
void paintPlayButton(QPainter &p, const QPointF &centre, qreal radius, const MediaPreview *m);
QString timeText(qint64 ms);
}
