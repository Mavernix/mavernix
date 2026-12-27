#include "MpvEngine.h"
#include "MpvApi.h"

#include "mpv/render.h"
#ifdef HAVE_MPV_GL
#include "MpvGl.h"
#endif

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QPainter>
#include <QPointer>
#include <QTemporaryDir>

#include <vector>

Api &mpvApi()
{
    static Api a;
    static bool tried = false;
    if (tried)
        return a;
    tried = true;
    static QLibrary lib;
    const QString custom = qEnvironmentVariable("MAVERNIX_LIBMPV");
    bool ok = false;
    if (!custom.isEmpty()) {
        lib.setFileName(custom);
        ok = lib.load();
    }
    for (int v : {2, 1}) {
        if (ok)
            break;
        lib.setFileNameAndVersion(QStringLiteral("mpv"), v);
        ok = lib.load();
    }
    if (!ok) {
        lib.setFileName(QStringLiteral("mpv"));
        ok = lib.load();
    }
    if (!ok) {
        a.error = QObject::tr("libmpv is not installed (%1).").arg(lib.errorString());
        return a;
    }
    bool all = true;
    auto get = [&](auto &fn, const char *name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
        all = all && fn;
    };
    get(a.create, "mpv_create");
    get(a.initialize, "mpv_initialize");
    get(a.terminate_destroy, "mpv_terminate_destroy");
    get(a.set_option_string, "mpv_set_option_string");
    get(a.command, "mpv_command");
    get(a.command_async, "mpv_command_async");
    get(a.set_property_string, "mpv_set_property_string");
    get(a.set_property_async, "mpv_set_property_async");
    get(a.get_property_string, "mpv_get_property_string");
    get(a.observe_property, "mpv_observe_property");
    get(a.wait_event, "mpv_wait_event");
    get(a.set_wakeup_callback, "mpv_set_wakeup_callback");
    get(a.free, "mpv_free");
    get(a.error_string, "mpv_error_string");
    get(a.client_api_version, "mpv_client_api_version");
    get(a.render_create, "mpv_render_context_create");
    get(a.render, "mpv_render_context_render");
    get(a.render_set_update_callback, "mpv_render_context_set_update_callback");
    get(a.render_update, "mpv_render_context_update");
    get(a.render_free, "mpv_render_context_free");
    if (!all) {
        a.error = QObject::tr("libmpv is too old: QuickTime Player needs libmpv 0.29 or later.");
        return a;
    }
    a.loaded = true;
    return a;
}

namespace {
Api &api() { return mpvApi(); }

enum Prop { TimePos = 1, Duration, Pause, DWidth, DHeight, TrackList, ChapterList, MediaTitle, Speed, Volume, Mute, EofReached, VideoRotate };

QString codecName(const QString &c)
{
    static const QHash<QString, QString> names{
        {QStringLiteral("h264"), QStringLiteral("H.264")},
        {QStringLiteral("hevc"), QStringLiteral("HEVC")},
        {QStringLiteral("av1"), QStringLiteral("AV1")},
        {QStringLiteral("vp8"), QStringLiteral("VP8")},
        {QStringLiteral("vp9"), QStringLiteral("VP9")},
        {QStringLiteral("mpeg4"), QStringLiteral("MPEG-4 Video")},
        {QStringLiteral("mpeg2video"), QStringLiteral("MPEG-2 Video")},
        {QStringLiteral("mpeg1video"), QStringLiteral("MPEG-1 Video")},
        {QStringLiteral("prores"), QStringLiteral("Apple ProRes")},
        {QStringLiteral("mjpeg"), QStringLiteral("Photo - JPEG")},
        {QStringLiteral("theora"), QStringLiteral("Theora")},
        {QStringLiteral("wmv3"), QStringLiteral("Windows Media Video 9")},
        {QStringLiteral("vc1"), QStringLiteral("VC-1")},
        {QStringLiteral("dnxhd"), QStringLiteral("Avid DNxHD")},
        {QStringLiteral("aac"), QStringLiteral("AAC")},
        {QStringLiteral("mp3"), QStringLiteral("MPEG Layer 3")},
        {QStringLiteral("mp3float"), QStringLiteral("MPEG Layer 3")},
        {QStringLiteral("ac3"), QStringLiteral("AC3")},
        {QStringLiteral("eac3"), QStringLiteral("Enhanced AC3")},
        {QStringLiteral("alac"), QStringLiteral("Apple Lossless")},
        {QStringLiteral("flac"), QStringLiteral("FLAC")},
        {QStringLiteral("opus"), QStringLiteral("Opus")},
        {QStringLiteral("vorbis"), QStringLiteral("Vorbis")},
        {QStringLiteral("dts"), QStringLiteral("DTS")},
        {QStringLiteral("truehd"), QStringLiteral("Dolby TrueHD")},
        {QStringLiteral("wmav2"), QStringLiteral("Windows Media Audio")},
        {QStringLiteral("subrip"), QStringLiteral("SubRip")},
        {QStringLiteral("ass"), QStringLiteral("SubStation Alpha")},
        {QStringLiteral("mov_text"), QStringLiteral("Text")},
        {QStringLiteral("hdmv_pgs_subtitle"), QStringLiteral("PGS")},
        {QStringLiteral("dvd_subtitle"), QStringLiteral("VobSub")},
        {QStringLiteral("webvtt"), QStringLiteral("WebVTT")},
    };
    if (c.startsWith(QLatin1String("pcm_")))
        return QStringLiteral("Linear PCM");
    return names.value(c, c.toUpper());
}

QString channelsName(int n)
{
    switch (n) {
    case 1:
        return QObject::tr("Mono");
    case 2:
        return QObject::tr("Stereo (L R)");
    case 6:
        return QObject::tr("5.1 (L R C LFE Ls Rs)");
    case 8:
        return QObject::tr("7.1");
    default:
        return n > 0 ? QObject::tr("%n Channels", nullptr, n) : QString();
    }
}
}

bool Mpv::available(QString *error)
{
    Api &a = api();
    if (error)
        *error = a.error;
    return a.loaded;
}

MpvEngine::MpvEngine(QObject *parent)
    : Engine(parent)
{
    Api &a = api();
    if (!a.loaded)
        return;
    m_mpv = a.create();
    if (!m_mpv)
        return;
    auto opt = [&](const char *k, const char *v) { a.set_option_string(m_mpv, k, v); };
    opt("config", "no");
    opt("terminal", "no");
    opt("msg-level", qEnvironmentVariableIsSet("MAVERNIX_QT_DEBUG") ? "all=v" : "all=error");
    if (qEnvironmentVariableIsSet("MAVERNIX_QT_DEBUG")) opt("terminal", "yes");
    opt("vo", "libmpv");
    opt("hwdec", qEnvironmentVariableIsSet("MAVERNIX_QT_HWDEC") ? qgetenv("MAVERNIX_QT_HWDEC").constData() : "auto-copy-safe");
    opt("keep-open", "yes");
    opt("idle", "yes");
    opt("input-default-bindings", "no");
    opt("input-vo-keyboard", "no");
    opt("osc", "no");
    opt("osd-level", "0");
    opt("ytdl", "yes");
    opt("sub-auto", "fuzzy");
    opt("audio-file-auto", "fuzzy");
    opt("audio-client-name", "QuickTime Player");
    opt("screenshot-format", "png");
    if (qEnvironmentVariableIsSet("MAVERNIX_QT_AO"))
        opt("ao", qgetenv("MAVERNIX_QT_AO").constData());
    opt("demuxer-max-bytes", "150MiB");
    opt("cache", "auto");
    opt("sub-font", "Helvetica Neue");
    opt("sub-font-size", "46");
    opt("sub-border-size", "2.5");
    opt("sub-shadow-offset", "1");
    if (a.initialize(m_mpv) < 0) {
        a.terminate_destroy(m_mpv);
        m_mpv = nullptr;
        return;
    }
    a.observe_property(m_mpv, TimePos, "time-pos", MPV_FORMAT_DOUBLE);
    a.observe_property(m_mpv, Duration, "duration", MPV_FORMAT_DOUBLE);
    a.observe_property(m_mpv, Pause, "pause", MPV_FORMAT_FLAG);
    a.observe_property(m_mpv, DWidth, "dwidth", MPV_FORMAT_INT64);
    a.observe_property(m_mpv, DHeight, "dheight", MPV_FORMAT_INT64);
    a.observe_property(m_mpv, TrackList, "track-list", MPV_FORMAT_NONE);
    a.observe_property(m_mpv, ChapterList, "chapter-list", MPV_FORMAT_NONE);
    a.observe_property(m_mpv, MediaTitle, "media-title", MPV_FORMAT_STRING);
    a.observe_property(m_mpv, Speed, "speed", MPV_FORMAT_DOUBLE);
    a.observe_property(m_mpv, Volume, "volume", MPV_FORMAT_DOUBLE);
    a.observe_property(m_mpv, Mute, "mute", MPV_FORMAT_FLAG);
    a.observe_property(m_mpv, EofReached, "eof-reached", MPV_FORMAT_FLAG);
    a.set_wakeup_callback(
        m_mpv,
        [](void *self) { QMetaObject::invokeMethod(static_cast<MpvEngine *>(self), [self] { static_cast<MpvEngine *>(self)->drain(); }, Qt::QueuedConnection); },
        this);
}

MpvEngine::~MpvEngine()
{
    if (!m_mpv)
        return;
    for (const QPointer<QObject> &o : m_surfaces)
        delete o.data();
    api().set_wakeup_callback(m_mpv, nullptr, nullptr);
    api().terminate_destroy(m_mpv);
}

void MpvEngine::drain()
{
    if (!m_mpv)
        return;
    Api &a = api();
    for (;;) {
        mpv_event *e = a.wait_event(m_mpv, 0);
        if (!e || e->event_id == MPV_EVENT_NONE)
            break;
        if (qEnvironmentVariableIsSet("MAVERNIX_QT_DEBUG")) qWarning("ev %d %llu", int(e->event_id), (unsigned long long)e->reply_userdata);
        switch (e->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE: {
            auto *p = static_cast<mpv_event_property *>(e->data);
            const bool has = p->format != MPV_FORMAT_NONE && p->data;
            switch (e->reply_userdata) {
            case TimePos:
                setPosition_(has ? *static_cast<double *>(p->data) : 0);
                break;
            case Duration:
                setDuration_(has ? *static_cast<double *>(p->data) : 0);
                break;
            case Pause:
                setPaused_(has && *static_cast<int *>(p->data));
                break;
            case DWidth:
            case DHeight: {
                const int v = has ? int(*static_cast<int64_t *>(p->data)) : 0;
                (e->reply_userdata == DWidth ? m_dw : m_dh) = v;
                setVideoSize_(m_dw > 0 && m_dh > 0 ? QSize(m_dw, m_dh) : QSize());
                break;
            }
            case TrackList:
                readTracks();
                break;
            case ChapterList:
                readChapters();
                break;
            case MediaTitle:
                setTitle_(has ? QString::fromUtf8(*static_cast<char **>(p->data)) : QString());
                break;
            case Speed:
                if (has)
                    setSpeed_(*static_cast<double *>(p->data));
                break;
            case Volume:
                if (has)
                    setVolume_(*static_cast<double *>(p->data), m_muted);
                break;
            case Mute:
                if (has)
                    setVolume_(m_volume, *static_cast<int *>(p->data));
                break;
            case EofReached:
                if (has && *static_cast<int *>(p->data))
                    emit endReached();
                break;
            }
            break;
        }
        case MPV_EVENT_FILE_LOADED:
            m_loaded = true;
            readTracks();
            readChapters();
            emit fileLoaded();
            break;
        case MPV_EVENT_END_FILE: {
            auto *end = static_cast<mpv_event_end_file *>(e->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR && end->error == MPV_ERROR_AO_INIT_FAILED && !m_silent) {
                m_silent = true;
                setProperty("ao", QStringLiteral("null"));
                open(m_url);
                break;
            }
            if (end->reason == MPV_END_FILE_REASON_ERROR)
                emit errorOccurred(end->error == MPV_ERROR_UNKNOWN_FORMAT || end->error == MPV_ERROR_NOTHING_TO_PLAY
                                       ? tr("The file isn’t a movie or sound file that can be opened.")
                                       : QString::fromUtf8(a.error_string(end->error)));
            break;
        }
        default:
            break;
        }
    }
}

void MpvEngine::command(const QStringList &args)
{
    if (!m_mpv)
        return;
    std::vector<QByteArray> bytes;
    bytes.reserve(args.size());
    for (const QString &s : args)
        bytes.push_back(s.toUtf8());
    std::vector<const char *> argv;
    for (const QByteArray &b : bytes)
        argv.push_back(b.constData());
    argv.push_back(nullptr);
    api().command(m_mpv, argv.data());
}

void MpvEngine::setProperty(const char *name, const QString &value)
{
    if (m_mpv)
        api().set_property_string(m_mpv, name, value.toUtf8().constData());
}

QString MpvEngine::property(const char *name) const
{
    if (!m_mpv)
        return QString();
    char *s = api().get_property_string(m_mpv, name);
    if (!s)
        return QString();
    const QString v = QString::fromUtf8(s);
    api().free(s);
    return v;
}

void MpvEngine::readTracks()
{
    QList<Track> list;
    const QJsonArray arr = QJsonDocument::fromJson(property("track-list").toUtf8()).array();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Track t;
        t.id = o.value(QLatin1String("id")).toInt();
        t.type = o.value(QLatin1String("type")).toString();
        t.title = o.value(QLatin1String("title")).toString();
        t.lang = o.value(QLatin1String("lang")).toString();
        t.codec = o.value(QLatin1String("codec")).toString();
        t.selected = o.value(QLatin1String("selected")).toBool();
        t.external = o.value(QLatin1String("external")).toBool();
        if (t.external && t.title.isEmpty())
            t.title = QFileInfo(o.value(QLatin1String("external-filename")).toString()).fileName();
        if (o.value(QLatin1String("image")).toBool() && t.type == QLatin1String("video") && arr.size() > 1)
            continue;
        list << t;
    }
    m_tracks = list;
    emit tracksChanged();
}

void MpvEngine::readChapters()
{
    QList<Chapter> list;
    const QJsonArray arr = QJsonDocument::fromJson(property("chapter-list").toUtf8()).array();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        list << Chapter{o.value(QLatin1String("title")).toString(), o.value(QLatin1String("time")).toDouble()};
    }
    m_chapters = list;
    emit chaptersChanged();
}

void MpvEngine::setRenderReady()
{
    m_renderReady = true;
    if (!m_pending.isEmpty()) {
        const QUrl u = m_pending;
        m_pending = QUrl();
        open(u);
    }
}

void MpvEngine::open(const QUrl &url)
{
    m_url = url;
    m_loaded = false;
    if (!m_renderReady) {
        m_pending = url;
        return;
    }
    command({QStringLiteral("loadfile"), url.isLocalFile() ? url.toLocalFile() : url.toString()});
}

void MpvEngine::setPaused(bool paused)
{
    if (!paused && m_duration > 0 && m_position >= m_duration - 0.05)
        seek(0, true);
    setProperty("pause", paused ? QStringLiteral("yes") : QStringLiteral("no"));
}

void MpvEngine::seek(double seconds, bool exact)
{
    command({QStringLiteral("seek"), QString::number(qMax(0.0, seconds), 'f', 3), exact ? QStringLiteral("absolute+exact") : QStringLiteral("absolute+keyframes")});
}

void MpvEngine::frameStep(bool forward)
{
    command({forward ? QStringLiteral("frame-step") : QStringLiteral("frame-back-step")});
}

void MpvEngine::setSpeed(double speed)
{
    setProperty("speed", QString::number(qBound(0.01, speed, 100.0), 'f', 3));
}

void MpvEngine::setVolume(double volume)
{
    setProperty("volume", QString::number(qBound(0.0, volume, 100.0), 'f', 1));
}

void MpvEngine::setMuted(bool muted)
{
    setProperty("mute", muted ? QStringLiteral("yes") : QStringLiteral("no"));
}

void MpvEngine::setLoop(bool loop)
{
    m_loop = loop;
    setProperty("loop-file", loop ? QStringLiteral("inf") : QStringLiteral("no"));
}

void MpvEngine::selectTrack(const QString &type, int id)
{
    const char *prop = type == QLatin1String("video") ? "vid" : type == QLatin1String("audio") ? "aid" : "sid";
    setProperty(prop, id < 0 ? QStringLiteral("no") : QString::number(id));
}

void MpvEngine::addSubtitle(const QString &path)
{
    command({QStringLiteral("sub-add"), path, QStringLiteral("select")});
}

void MpvEngine::setChapter(int index)
{
    setProperty("chapter", QString::number(index));
}

void MpvEngine::setRotation(int degrees)
{
    setProperty("video-rotate", QString::number(((degrees % 360) + 360) % 360));
}

void MpvEngine::setFlip(bool horizontal, bool vertical)
{
    m_flipH = horizontal;
    m_flipV = vertical;
    QStringList vf;
    if (horizontal)
        vf << QStringLiteral("lavfi-hflip");
    if (vertical)
        vf << QStringLiteral("lavfi-vflip");
    setProperty("vf", vf.join(QLatin1Char(',')));
}

void MpvEngine::setFill(bool fill)
{
    setProperty("panscan", fill ? QStringLiteral("1.0") : QStringLiteral("0.0"));
}

void MpvEngine::setSubtitleDelay(double seconds)
{
    setProperty("sub-delay", QString::number(seconds, 'f', 3));
}

void MpvEngine::setAudioDelay(double seconds)
{
    setProperty("audio-delay", QString::number(seconds, 'f', 3));
}

QImage MpvEngine::snapshot()
{
    QTemporaryDir dir;
    if (!dir.isValid())
        return QImage();
    const QString path = dir.filePath(QStringLiteral("frame.png"));
    command({QStringLiteral("screenshot-to-file"), path, QStringLiteral("video")});
    return QImage(path);
}

MediaInfo MpvEngine::info() const
{
    MediaInfo i;
    i.source = m_url.isLocalFile() ? m_url.toLocalFile() : m_url.toString();
    for (const Track &t : m_tracks) {
        if (!t.selected)
            continue;
        QStringList parts{codecName(t.codec)};
        if (t.type == QLatin1String("video")) {
            if (!m_videoSize.isEmpty())
                parts << QStringLiteral("%1 × %2").arg(m_videoSize.width()).arg(m_videoSize.height());
            parts << tr("Millions");
        } else if (t.type == QLatin1String("audio")) {
            const QJsonArray arr = QJsonDocument::fromJson(property("track-list").toUtf8()).array();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                if (o.value(QLatin1String("id")).toInt() != t.id || o.value(QLatin1String("type")).toString() != t.type)
                    continue;
                const QString ch = channelsName(o.value(QLatin1String("demux-channel-count")).toInt());
                if (!ch.isEmpty())
                    parts << ch;
                const int rate = o.value(QLatin1String("demux-samplerate")).toInt();
                if (rate > 0)
                    parts << QStringLiteral("%1 kHz").arg(QLocale().toString(rate / 1000.0, 'g', 4));
            }
        } else {
            continue;
        }
        i.streams << parts.join(QStringLiteral(", "));
    }
    i.format = i.streams.join(QLatin1Char('\n'));
    i.fps = property("container-fps").toDouble();
    if (i.fps <= 0)
        i.fps = property("estimated-vf-fps").toDouble();
    i.dataSize = property("file-size").toLongLong();
    if (i.dataSize <= 0 && m_url.isLocalFile())
        i.dataSize = QFileInfo(m_url.toLocalFile()).size();
    i.dataRate = property("video-bitrate").toDouble() + property("audio-bitrate").toDouble();
    if (i.dataRate <= 0 && i.dataSize > 0 && m_duration > 0)
        i.dataRate = i.dataSize * 8.0 / m_duration;
    i.normalSize = QSize(property("width").toInt(), property("height").toInt());
    if (i.normalSize.isEmpty())
        i.normalSize = m_videoSize;
    return i;
}

QWidget *MpvEngine::createSurface(QWidget *parent)
{
#ifdef HAVE_MPV_GL
    if (!m_noGl && QGuiApplication::platformName() != QLatin1String("offscreen") && qEnvironmentVariableIntValue("MAVERNIX_QT_SOFTWARE") == 0) {
        auto *g = new MpvGlSurface(this, parent);
        addSurface(g);
        connect(g, &MpvGlSurface::failed, this, [this] {
            m_noGl = true;
            emit surfaceFailed();
        });
        return g;
    }
#endif
    auto *s = new MpvSoftwareSurface(this, parent);
    addSurface(s);
    return s;
}

MpvSoftwareSurface::MpvSoftwareSurface(MpvEngine *engine, QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    if (!engine->handle())
        return;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    if (api().render_create(&m_ctx, engine->handle(), params) < 0) {
        m_ctx = nullptr;
        return;
    }
    api().render_set_update_callback(
        m_ctx, [](void *self) { QMetaObject::invokeMethod(static_cast<MpvSoftwareSurface *>(self), "frameReady", Qt::QueuedConnection); }, this);
    engine->setRenderReady();
}

MpvSoftwareSurface::~MpvSoftwareSurface()
{
    if (m_ctx) {
        api().render_set_update_callback(m_ctx, nullptr, nullptr);
        api().render_free(m_ctx);
    }
}

void MpvSoftwareSurface::frameReady()
{
    if (m_ctx && (api().render_update(m_ctx) & MPV_RENDER_UPDATE_FRAME)) {
        m_dirty = true;
        if (isVisible()) {
            update();
        } else {
            QImage tiny(16, 16, QImage::Format_RGBX8888);
            int sz[2] = {16, 16};
            size_t stride = size_t(tiny.bytesPerLine());
            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_SW_SIZE, sz},
                {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char *>("rgb0")},
                {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                {MPV_RENDER_PARAM_SW_POINTER, tiny.bits()},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };
            api().render(m_ctx, params);
        }
    }
}

void MpvSoftwareSurface::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const qreal dpr = devicePixelRatioF();
    const QSize px = (QSizeF(size()) * dpr).toSize();
    if (!m_ctx || px.isEmpty()) {
        p.fillRect(rect(), Qt::black);
        return;
    }
    if (m_frame.size() != px) {
        m_frame = QImage(px, QImage::Format_RGBX8888);
        m_dirty = true;
    }
    if (m_dirty) {
        int sz[2] = {px.width(), px.height()};
        size_t stride = size_t(m_frame.bytesPerLine());
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_SW_SIZE, sz},
            {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char *>("rgb0")},
            {MPV_RENDER_PARAM_SW_STRIDE, &stride},
            {MPV_RENDER_PARAM_SW_POINTER, m_frame.bits()},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        if (api().render(m_ctx, params) < 0) {
            m_frame.fill(Qt::black);
        } else {
            const int h = m_frame.height(), w = m_frame.width();
            for (int y = 0; y < h; ++y) {
                auto *px = reinterpret_cast<quint32 *>(m_frame.scanLine(y));
                for (int x = 0; x < w; ++x)
#if Q_BYTE_ORDER == Q_LITTLE_ENDIAN
                    px[x] |= 0xff000000u;
#else
                    px[x] |= 0x000000ffu;
#endif
            }
        }
        m_dirty = false;
    }
    m_frame.setDevicePixelRatio(dpr);
    p.drawImage(QPointF(0, 0), m_frame);
}
