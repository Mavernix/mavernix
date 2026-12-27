#pragma once

#include "Engine.h"

#include <QImage>
#include <QPointer>
#include <QWidget>

struct mpv_handle;
struct mpv_render_context;

namespace Mpv {
bool available(QString *error = nullptr);
}

class MpvEngine : public Engine {
    Q_OBJECT
public:
    explicit MpvEngine(QObject *parent);
    ~MpvEngine() override;
    bool ok() const { return m_mpv; }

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
    void addSubtitle(const QString &path) override;
    void setChapter(int index) override;
    void setRotation(int degrees) override;
    void setFlip(bool horizontal, bool vertical) override;
    void setFill(bool fill) override;
    void setSubtitleDelay(double seconds) override;
    void setAudioDelay(double seconds) override;
    QImage snapshot() override;
    MediaInfo info() const override;
    bool canFrameStepBack() const override { return true; }
    bool hasRichTracks() const override { return true; }

    mpv_handle *handle() const { return m_mpv; }
    void addSurface(QObject *s) { m_surfaces << s; }
    void setRenderReady();

private:
    void drain();
    void command(const QStringList &args);
    void setProperty(const char *name, const QString &value);
    QString property(const char *name) const;
    void readTracks();
    void readChapters();

    mpv_handle *m_mpv = nullptr;
    bool m_flipH = false, m_flipV = false;
    QList<QPointer<QObject>> m_surfaces;
    bool m_noGl = false;
    bool m_renderReady = false;
    QUrl m_pending;
    int m_dw = 0, m_dh = 0;
    bool m_silent = false;
};

class MpvSoftwareSurface : public QWidget {
    Q_OBJECT
public:
    MpvSoftwareSurface(MpvEngine *engine, QWidget *parent);
    ~MpvSoftwareSurface() override;
    QImage frame() const { return m_frame; }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    Q_INVOKABLE void frameReady();
    mpv_render_context *m_ctx = nullptr;
    QImage m_frame;
    bool m_dirty = true;
};
