#include "MpvGl.h"
#include "MpvApi.h"
#include "MpvEngine.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>

MpvGlSurface::MpvGlSurface(MpvEngine *engine, QWidget *parent)
    : QOpenGLWidget(parent)
    , m_engine(engine)
{
    setMouseTracking(true);
}

MpvGlSurface::~MpvGlSurface()
{
    if (!m_ctx)
        return;
    makeCurrent();
    mpvApi().render_set_update_callback(m_ctx, nullptr, nullptr);
    mpvApi().render_free(m_ctx);
    doneCurrent();
}

void MpvGlSurface::initializeGL()
{
    if (!m_engine->handle() || !context() || !context()->isValid()) {
        QMetaObject::invokeMethod(this, &MpvGlSurface::failed, Qt::QueuedConnection);
        return;
    }
    struct {
        void *(*get_proc_address)(void *ctx, const char *name);
        void *get_proc_address_ctx;
        const char *extra_exts;
    } gl{
        [](void *, const char *name) -> void * {
            QOpenGLContext *c = QOpenGLContext::currentContext();
            return c ? reinterpret_cast<void *>(c->getProcAddress(name)) : nullptr;
        },
        nullptr,
        nullptr,
    };
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    if (mpvApi().render_create(&m_ctx, m_engine->handle(), params) < 0) {
        m_ctx = nullptr;
        QMetaObject::invokeMethod(this, &MpvGlSurface::failed, Qt::QueuedConnection);
        return;
    }
    mpvApi().render_set_update_callback(
        m_ctx, [](void *self) { QMetaObject::invokeMethod(static_cast<MpvGlSurface *>(self), "frameReady", Qt::QueuedConnection); }, this);
    m_engine->setRenderReady();
}

void MpvGlSurface::frameReady()
{
    if (m_ctx && (mpvApi().render_update(m_ctx) & MPV_RENDER_UPDATE_FRAME))
        update();
}

void MpvGlSurface::paintGL()
{
    if (!m_ctx) {
        QOpenGLContext::currentContext()->functions()->glClearColor(0, 0, 0, 1);
        QOpenGLContext::currentContext()->functions()->glClear(0x00004000);
        return;
    }
    const qreal dpr = devicePixelRatioF();
    mpv_opengl_fbo fbo{int(defaultFramebufferObject()), int(width() * dpr), int(height() * dpr), 0};
    int flip = 1;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flip},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpvApi().render(m_ctx, params);
}
