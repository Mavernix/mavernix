#pragma once

#include <QImage>
#include <QList>
#include <QObject>
#include <QSize>
#include <QString>
#include <QUrl>

class QWidget;

struct Track {
    int id = 0;
    QString type;
    QString title;
    QString lang;
    QString codec;
    bool selected = false;
    bool external = false;
    QString label() const;
};

struct Chapter {
    QString title;
    double time = 0;
};

struct MediaInfo {
    QString source;
    QString format;
    QStringList streams;
    double fps = 0;
    qint64 dataSize = -1;
    double dataRate = 0;
    QSize normalSize;
};

class Engine : public QObject {
    Q_OBJECT
public:
    static Engine *create(QObject *parent, QString *error);
    static QString backendName();

    virtual QWidget *createSurface(QWidget *parent) = 0;
    virtual void open(const QUrl &url) = 0;
    virtual void setPaused(bool paused) = 0;
    virtual void seek(double seconds, bool exact) = 0;
    virtual void frameStep(bool forward) = 0;
    virtual void setSpeed(double speed) = 0;
    virtual void setVolume(double volume) = 0;
    virtual void setMuted(bool muted) = 0;
    virtual void setLoop(bool loop) = 0;
    virtual void selectTrack(const QString &type, int id) = 0;
    virtual void addSubtitle(const QString &path) { Q_UNUSED(path) }
    virtual void setChapter(int index) { Q_UNUSED(index) }
    virtual void setRotation(int degrees) { Q_UNUSED(degrees) }
    virtual void setFlip(bool horizontal, bool vertical) { Q_UNUSED(horizontal) Q_UNUSED(vertical) }
    virtual void setFill(bool fill) { Q_UNUSED(fill) }
    virtual void setSubtitleDelay(double seconds) { Q_UNUSED(seconds) }
    virtual void setAudioDelay(double seconds) { Q_UNUSED(seconds) }
    virtual QImage snapshot() = 0;
    virtual MediaInfo info() const = 0;
    virtual bool canFrameStepBack() const { return false; }
    virtual bool hasRichTracks() const { return false; }

    bool paused() const { return m_paused; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    double speed() const { return m_speed; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    bool loop() const { return m_loop; }
    QSize videoSize() const { return m_videoSize; }
    bool hasVideo() const { return m_videoSize.width() > 0; }
    bool loaded() const { return m_loaded; }
    QString title() const { return m_title; }
    QUrl url() const { return m_url; }
    QList<Track> tracks() const { return m_tracks; }
    QList<Chapter> chapters() const { return m_chapters; }

signals:
    void positionChanged(double seconds);
    void durationChanged(double seconds);
    void pausedChanged(bool paused);
    void speedChanged(double speed);
    void volumeChanged(double volume, bool muted);
    void videoSizeChanged(const QSize &size);
    void tracksChanged();
    void chaptersChanged();
    void titleChanged(const QString &title);
    void fileLoaded();
    void endReached();
    void errorOccurred(const QString &message);
    void surfaceFailed();

protected:
    using QObject::QObject;
    void setPosition_(double s);
    void setDuration_(double s);
    void setPaused_(bool p);
    void setSpeed_(double s);
    void setVolume_(double v, bool m);
    void setVideoSize_(const QSize &s);
    void setTitle_(const QString &t);

    bool m_paused = true;
    double m_position = 0;
    double m_duration = 0;
    double m_speed = 1;
    double m_volume = 100;
    bool m_muted = false;
    bool m_loop = false;
    bool m_loaded = false;
    QSize m_videoSize;
    QString m_title;
    QUrl m_url;
    QList<Track> m_tracks;
    QList<Chapter> m_chapters;
};
