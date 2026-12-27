#pragma once

#include "Engine.h"

#include <QPointer>
#include <QWidget>

class QAudioOutput;
class QMediaPlayer;
class QVideoSink;

class ImageSurface : public QWidget {
    Q_OBJECT
public:
    explicit ImageSurface(QWidget *parent);
    void setFrame(const QImage &image);
    QImage frame() const { return m_frame; }
    void setFill(bool fill);
    void setTransform(int rotation, bool flipH, bool flipV);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QImage m_frame;
    bool m_fill = false;
    int m_rotation = 0;
    bool m_flipH = false, m_flipV = false;
};

class QtEngine : public Engine {
    Q_OBJECT
public:
    explicit QtEngine(QObject *parent);

    QWidget *createSurface(QWidget *parent) override;
    void open(const QUrl &url) override;
    void setPaused(bool paused) override;
    void seek(double seconds, bool exact) override;
    void frameStep(bool forward) override;
    void setSpeed(double speed) override;
    void setVolume(double volume) override;
    void setMuted(bool muted) override;
    void setLoop(bool loop) override;
    void selectTrack(const QString &type, int id) override;
    void setRotation(int degrees) override;
    void setFlip(bool horizontal, bool vertical) override;
    void setFill(bool fill) override;
    QImage snapshot() override;
    MediaInfo info() const override;

private:
    void readTracks();

    QMediaPlayer *m_player;
    QAudioOutput *m_audio;
    QVideoSink *m_sink;
    QPointer<ImageSurface> m_surface;
    QImage m_last;
    int m_rotation = 0;
    bool m_flipH = false, m_flipV = false, m_fill = false;
};
