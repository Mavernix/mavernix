#include "Engine.h"
#include "MpvEngine.h"
#ifdef HAVE_QT_MULTIMEDIA
#include "QtEngine.h"
#endif

#include <QLocale>

QString Track::label() const
{
    QString lang;
    if (!this->lang.isEmpty()) {
        const QLocale l(this->lang);
        lang = l.language() != QLocale::C ? QLocale::languageToString(l.language()) : this->lang;
    }
    if (!title.isEmpty() && !lang.isEmpty() && !title.contains(lang, Qt::CaseInsensitive))
        return QStringLiteral("%1 — %2").arg(lang, title);
    if (!title.isEmpty())
        return title;
    if (!lang.isEmpty())
        return lang;
    return QObject::tr("Track %1").arg(id);
}

Engine *Engine::create(QObject *parent, QString *error)
{
    QString why;
    if (qEnvironmentVariableIntValue("MAVERNIX_QT_NO_MPV") == 0 && Mpv::available(&why)) {
        auto *e = new MpvEngine(parent);
        if (e->ok())
            return e;
        delete e;
        why = QObject::tr("libmpv could not start.");
    }
#ifdef HAVE_QT_MULTIMEDIA
    Q_UNUSED(error)
    return new QtEngine(parent);
#else
    if (error)
        *error = why;
    return nullptr;
#endif
}

QString Engine::backendName()
{
    if (qEnvironmentVariableIntValue("MAVERNIX_QT_NO_MPV") == 0 && Mpv::available())
        return QStringLiteral("libmpv");
    return QStringLiteral("Qt Multimedia");
}

void Engine::setPosition_(double s)
{
    if (qFuzzyCompare(s + 1, m_position + 1))
        return;
    m_position = s;
    emit positionChanged(s);
}

void Engine::setDuration_(double s)
{
    if (qFuzzyCompare(s + 1, m_duration + 1))
        return;
    m_duration = s;
    emit durationChanged(s);
}

void Engine::setPaused_(bool p)
{
    if (p == m_paused)
        return;
    m_paused = p;
    emit pausedChanged(p);
}

void Engine::setSpeed_(double s)
{
    if (qFuzzyCompare(s, m_speed))
        return;
    m_speed = s;
    emit speedChanged(s);
}

void Engine::setVolume_(double v, bool m)
{
    if (qFuzzyCompare(v + 1, m_volume + 1) && m == m_muted)
        return;
    m_volume = v;
    m_muted = m;
    emit volumeChanged(v, m);
}

void Engine::setVideoSize_(const QSize &s)
{
    if (s == m_videoSize)
        return;
    m_videoSize = s;
    emit videoSizeChanged(s);
}

void Engine::setTitle_(const QString &t)
{
    if (t == m_title)
        return;
    m_title = t;
    emit titleChanged(t);
}
