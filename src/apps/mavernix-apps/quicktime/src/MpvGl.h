#pragma once

#include <QOpenGLWidget>

class MpvEngine;
struct mpv_render_context;

class MpvGlSurface : public QOpenGLWidget {
    Q_OBJECT
public:
    MpvGlSurface(MpvEngine *engine, QWidget *parent);
    ~MpvGlSurface() override;

signals:
    void failed();

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    Q_INVOKABLE void frameReady();
    MpvEngine *m_engine;
    mpv_render_context *m_ctx = nullptr;
};
