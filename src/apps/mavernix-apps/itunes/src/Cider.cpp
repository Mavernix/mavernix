#include "Cider.h"

#include <QTimer>
#include "Library.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QEventLoop>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>
#include <QThread>

#include <csignal>
#include <sys/types.h>

Cider &Cider::instance()
{
    static Cider c;
    return c;
}

bool Cider::enabled()
{
    const QVariant v = QSettings().value(QStringLiteral("Cider/Enabled"));
    if (v.isValid())
        return v.toBool();
    return !command().isEmpty();
}

bool Cider::quitWithITunes()
{
    return QSettings().value(QStringLiteral("Cider/QuitWithITunes"), true).toBool();
}

void Cider::setQuitWithITunes(bool on)
{
    QSettings().setValue(QStringLiteral("Cider/QuitWithITunes"), on);
}

void Cider::shutdown()
{
    m_probe.stop();
    m_poll.stop();
    QNetworkReply *r = post(QStringLiteral("/api/v1/playback/pause"), {});
    QEventLoop loop;
    connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer::singleShot(1200, &loop, &QEventLoop::quit);
    loop.exec();
    if (!quitWithITunes() || !m_launched)
        return;
    const QStringList cmd = QProcess::splitCommand(command());
    if (!cmd.isEmpty() && QFileInfo(cmd.first()).fileName() == QLatin1String("flatpak"))
        QProcess::execute(QStringLiteral("flatpak"), {QStringLiteral("kill"), QStringLiteral("sh.cider.Cider")});
    else if (m_pid > 0)
        ::kill(pid_t(m_pid), SIGTERM);
    const QString mark = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/mavernix-cider-display");
    QFile m(mark);
    if (m.open(QIODevice::ReadOnly)) {
        const QByteArray n = m.readAll().trimmed();
        m.close();
        if (!n.isEmpty())
            QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-f"), QStringLiteral("^Xvfb :") + QString::fromLatin1(n) + QStringLiteral(" ")});
        QFile::remove(mark);
    }
    m_launched = false;
    m_connected = false;
}

void Cider::setEnabled(bool on)
{
    QSettings().setValue(QStringLiteral("Cider/Enabled"), on);
}

QString Cider::apiBase()
{
    return QSettings().value(QStringLiteral("Cider/Api"), QStringLiteral("http://localhost:10767")).toString();
}

QString Cider::token()
{
    return QSettings().value(QStringLiteral("Cider/Token")).toString();
}

QString Cider::command()
{
    const QString saved = QSettings().value(QStringLiteral("Cider/Command")).toString();
    if (!saved.isEmpty())
        return saved;
    for (const char *bin : {"cider", "Cider", "cider2", "cider-2"}) {
        const QString path = QStandardPaths::findExecutable(QLatin1String(bin));
        if (!path.isEmpty())
            return path;
    }
    for (const QString &dir : {QDir::homePath() + QStringLiteral("/Applications"), QDir::homePath() + QStringLiteral("/AppImages"),
                               QDir::homePath() + QStringLiteral("/Downloads"), QDir::homePath() + QStringLiteral("/.local/bin")}) {
        const QStringList images = QDir(dir).entryList({QStringLiteral("[Cc]ider*.AppImage")}, QDir::Files, QDir::Time);
        if (!images.isEmpty())
            return QDir(dir).filePath(images.first());
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("flatpak")).isEmpty()
        && (QFileInfo::exists(QStringLiteral("/var/lib/flatpak/app/sh.cider.Cider"))
            || QFileInfo::exists(QDir::homePath() + QStringLiteral("/.local/share/flatpak/app/sh.cider.Cider"))))
        return QStringLiteral("flatpak run sh.cider.Cider");
    return QString();
}

Cider::Cider()
{
    m_net = new QNetworkAccessManager(this);
    m_probe.setInterval(1000);
    connect(&m_probe, &QTimer::timeout, this, &Cider::probe);
    m_poll.setInterval(1000);
    connect(&m_poll, &QTimer::timeout, this, &Cider::poll);
}

static QNetworkRequest request(const QString &path)
{
    QNetworkRequest r(QUrl(Cider::apiBase() + path));
    r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!Cider::token().isEmpty())
        r.setRawHeader("apptoken", Cider::token().toUtf8());
    r.setTransferTimeout(8000);
    return r;
}

QNetworkReply *Cider::get(const QString &path)
{
    QNetworkReply *r = m_net->get(request(path));
    connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
    return r;
}

QNetworkReply *Cider::post(const QString &path, const QJsonObject &body)
{
    QNetworkReply *r = m_net->post(request(path), QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
    return r;
}

void Cider::start()
{
    if (m_connected)
        return;
    m_probes = 0;
    if (hidden() && !m_shownToSignIn)
        rehideStray();
    emit status(tr("Connecting to Apple Music…"));
    probe();
    m_probe.start();
}

void Cider::probe()
{
    QNetworkReply *r = get(QStringLiteral("/api/v1/playback/active"));
    connect(r, &QNetworkReply::finished, this, [this, r] {
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() == QNetworkReply::NoError || code == 204 || code == 200) {
            m_probe.stop();
            m_connected = true;
            emit connectedChanged(true);
            emit status(QString());
            m_poll.start();
            reloadLibrary();
            return;
        }
        if (code == 401 || code == 403) {
            m_probe.stop();
            emit status(tr("Cider asks for an app token: add it in iTunes Preferences."));
            return;
        }
        if (!m_launched) {
            m_launched = true;
            if (!launch(hidden())) {
                m_probe.stop();
                emit status(tr("Cider isn't installed. Set its command in iTunes Preferences."));
                return;
            }
            emit status(tr("Opening Cider…"));
        }
        if (++m_probes > 60) {
            m_probe.stop();
            emit status(tr("Cider didn't answer. Turn on its API in Cider's Connectivity settings."));
        }
    });
}

bool Cider::hidden()
{
    return QSettings().value(QStringLiteral("Cider/Hide"), true).toBool();
}

static bool xvfbRunning(int n)
{
    return QProcess::execute(QStringLiteral("pgrep"), {QStringLiteral("-f"), QStringLiteral("^Xvfb :%1( |$)").arg(n)}) == 0;
}

static QList<QPair<qint64, QString>> ciderProcesses()
{
    QList<QPair<qint64, QString>> out;
    const qint64 self = QCoreApplication::applicationPid();
    for (const QString &d : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const qint64 pid = d.toLongLong(&ok);
        if (!ok || pid == self)
            continue;
        QFile cmd(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (!cmd.open(QIODevice::ReadOnly))
            continue;
        const QByteArray line = cmd.readAll();
        const QByteArray exe = line.left(line.indexOf('\0')).toLower();
        if (!exe.contains("cider") || exe.contains("mavernix"))
            continue;
        QFile env(QStringLiteral("/proc/%1/environ").arg(pid));
        QString where;
        if (env.open(QIODevice::ReadOnly))
            for (const QByteArray &kv : env.readAll().split('\0')) {
                if (kv.startsWith("WAYLAND_DISPLAY=") && kv.size() > 16)
                    where = QStringLiteral("wayland");
                else if (kv.startsWith("DISPLAY=") && where.isEmpty())
                    where = QString::fromLocal8Bit(kv.mid(8));
            }
        out << qMakePair(pid, where);
    }
    return out;
}

void Cider::rehideStray()
{
    auto bare = [](QString d) {
        const int dot = d.indexOf(QLatin1Char('.'), d.indexOf(QLatin1Char(':')));
        return dot > 0 ? d.left(dot) : d;
    };
    const QString session = bare(qEnvironmentVariable("DISPLAY"));
    bool stray = false;
    const auto procs = ciderProcesses();
    for (const auto &p : procs)
        if (p.second == QLatin1String("wayland") || (!session.isEmpty() && bare(p.second) == session))
            stray = true;
    if (!stray)
        return;
    const QStringList cmd = QProcess::splitCommand(command());
    if (!cmd.isEmpty() && QFileInfo(cmd.first()).fileName() == QLatin1String("flatpak"))
        QProcess::execute(QStringLiteral("flatpak"), {QStringLiteral("kill"), QStringLiteral("sh.cider.Cider")});
    for (const auto &p : procs)
        ::kill(pid_t(p.first), SIGTERM);
    for (int i = 0; i < 30 && !ciderProcesses().isEmpty(); ++i)
        QThread::msleep(100);
    m_connected = false;
    m_launched = false;
    m_poll.stop();
}

static QString hiddenDisplay()
{
    if (QStandardPaths::findExecutable(QStringLiteral("Xvfb")).isEmpty())
        return QString();
    for (int n = 97; n < 110; ++n) {
        const QString sock = QStringLiteral("/tmp/.X11-unix/X%1").arg(n);
        const QString lock = QStringLiteral("/tmp/.X%1-lock").arg(n);
        const QString mark = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/mavernix-cider-display");
        QFile m(mark);
        if (m.open(QIODevice::ReadOnly) && m.readAll().trimmed() == QByteArray::number(n) && QFile::exists(sock)) {
            if (xvfbRunning(n))
                return QStringLiteral(":%1").arg(n);
            QFile::remove(sock);
            QFile::remove(lock);
        }
        m.close();
        if (QFile::exists(sock) || QFile::exists(lock))
            continue;
        if (!QProcess::startDetached(QStringLiteral("Xvfb"), {QStringLiteral(":%1").arg(n), QStringLiteral("-screen"), QStringLiteral("0"),
                                                             QStringLiteral("1280x800x24"), QStringLiteral("-nolisten"), QStringLiteral("tcp")}))
            return QString();
        for (int i = 0; i < 40 && !QFile::exists(sock); ++i)
            QThread::msleep(50);
        if (m.open(QIODevice::WriteOnly))
            m.write(QByteArray::number(n));
        return QStringLiteral(":%1").arg(n);
    }
    return QString();
}

bool Cider::launch(bool hide)
{
    QStringList args = QProcess::splitCommand(command());
    if (args.isEmpty() || QFileInfo(args.first()).fileName().startsWith(QLatin1String("mavernix-itunes")))
        return false;
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString display = hide ? hiddenDisplay() : QString();
    if (!display.isEmpty()) {
        env.insert(QStringLiteral("DISPLAY"), display);
        env.remove(QStringLiteral("WAYLAND_DISPLAY"));
        env.insert(QStringLiteral("ELECTRON_OZONE_PLATFORM_HINT"), QStringLiteral("x11"));
        if (args.size() >= 3 && QFileInfo(args[0]).fileName() == QLatin1String("flatpak") && args[1] == QLatin1String("run"))
            args = args.mid(0, 2) + QStringList{QStringLiteral("--nosocket=wayland"), QStringLiteral("--socket=x11"),
                                                 QStringLiteral("--env=DISPLAY=") + display} + args.mid(2);
        else
            args << QStringLiteral("--ozone-platform=x11");
    }
    proc.setProcessEnvironment(env);
    proc.setProgram(args.takeFirst());
    proc.setArguments(args);
    qint64 pid = 0;
    if (!proc.startDetached(&pid))
        return false;
    m_pid = pid;
    return true;
}

void Cider::showWindow()
{
    const QStringList cmd = QProcess::splitCommand(command());
    if (!cmd.isEmpty() && QFileInfo(cmd.first()).fileName() == QLatin1String("flatpak"))
        QProcess::execute(QStringLiteral("flatpak"), {QStringLiteral("kill"), QStringLiteral("sh.cider.Cider")});
    else if (m_pid > 0)
        ::kill(pid_t(m_pid), SIGTERM);
    else
        QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-f"), QStringLiteral("-i"), QStringLiteral("cider")});
    QThread::msleep(800);
    m_connected = false;
    m_poll.stop();
    m_launched = true;
    m_shownToSignIn = true;
    launch(false);
    m_probes = 0;
    m_probe.start();
}

void Cider::poll()
{
    QNetworkReply *r = get(QStringLiteral("/api/v1/playback/now-playing"));
    connect(r, &QNetworkReply::finished, this, [this, r] {
        if (r->error() != QNetworkReply::NoError) {
            if (r->error() == QNetworkReply::ConnectionRefusedError) {
                m_connected = false;
                m_launched = false;
                m_poll.stop();
                emit connectedChanged(false);
            }
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        const QJsonObject info = o.value(QStringLiteral("info")).toObject();
        NowPlaying n;
        const QJsonObject pp = info.value(QStringLiteral("playParams")).toObject();
        n.id = pp.value(QStringLiteral("id")).toString();
        n.catalogId = pp.value(QStringLiteral("catalogId")).toString();
        n.name = info.value(QStringLiteral("name")).toString();
        n.artist = info.value(QStringLiteral("artistName")).toString();
        n.album = info.value(QStringLiteral("albumName")).toString();
        n.artworkUrl = info.value(QStringLiteral("artwork")).toObject().value(QStringLiteral("url")).toString();
        n.duration = qint64(info.value(QStringLiteral("durationInMillis")).toDouble());
        n.position = qint64(info.value(QStringLiteral("currentPlaybackTime")).toDouble() * 1000);
        QNetworkReply *pr = get(QStringLiteral("/api/v1/playback/is-playing"));
        connect(pr, &QNetworkReply::finished, this, [this, pr, n]() mutable {
            const QJsonObject po = QJsonDocument::fromJson(pr->readAll()).object();
            n.playing = po.value(QStringLiteral("is_playing")).toBool();
            m_now = n;
            emit nowPlayingChanged();
        });
    });
}

void Cider::play(const Track &t)
{
    if (!t.href.isEmpty()) {
        QNetworkReply *r = post(QStringLiteral("/api/v1/playback/play-item-href"), {{QStringLiteral("href"), t.href}});
        const QString catalog = t.catalogId;
        connect(r, &QNetworkReply::finished, this, [this, r, catalog] {
            if (r->error() != QNetworkReply::NoError && !catalog.isEmpty())
                post(QStringLiteral("/api/v1/playback/play-item"), {{QStringLiteral("type"), QStringLiteral("songs")}, {QStringLiteral("id"), catalog}});
        });
    } else if (!t.catalogId.isEmpty()) {
        post(QStringLiteral("/api/v1/playback/play-item"), {{QStringLiteral("type"), QStringLiteral("songs")}, {QStringLiteral("id"), t.catalogId}});
    }
    m_now = NowPlaying();
    m_now.id = t.remoteId;
    m_now.duration = t.duration;
    m_now.playing = true;
}

void Cider::playItem(const QString &type, const QString &id)
{
    post(QStringLiteral("/api/v1/playback/play-item"), {{QStringLiteral("type"), type}, {QStringLiteral("id"), id}});
    m_now.playing = true;
    emit nowPlayingChanged();
}

void Cider::playNext(const QString &type, const QString &id)
{
    post(QStringLiteral("/api/v1/playback/play-next"), {{QStringLiteral("type"), type}, {QStringLiteral("id"), id}});
}

void Cider::playLater(const QString &type, const QString &id)
{
    post(QStringLiteral("/api/v1/playback/play-later"), {{QStringLiteral("type"), type}, {QStringLiteral("id"), id}});
}

void Cider::addToLibrary(const QString &type, const QString &id)
{
    playItem(type, id);
    emit status(tr("Adding to your library…"));
    QTimer::singleShot(2000, this, [this] {
        post(QStringLiteral("/api/v1/playback/add-to-library"), {});
        QTimer::singleShot(4000, this, [this] { reloadLibrary(); });
    });
}

void Cider::playPause()
{
    post(QStringLiteral("/api/v1/playback/playpause"), {});
    m_now.playing = !m_now.playing;
    emit nowPlayingChanged();
}

void Cider::pause()
{
    post(QStringLiteral("/api/v1/playback/pause"), {});
}

void Cider::next()
{
    post(QStringLiteral("/api/v1/playback/next"), {});
}

void Cider::previous()
{
    post(QStringLiteral("/api/v1/playback/previous"), {});
}

void Cider::seek(qint64 ms)
{
    post(QStringLiteral("/api/v1/playback/seek"), {{QStringLiteral("position"), ms / 1000.0}});
    m_now.position = ms;
}

void Cider::setVolume(float v)
{
    post(QStringLiteral("/api/v1/playback/volume"), {{QStringLiteral("volume"), double(v)}});
}

void Cider::amapi(const QString &path, const std::function<void(const QJsonObject &)> &done)
{
    ++m_pending;
    QNetworkReply *r = post(QStringLiteral("/api/v1/amapi/run-v3"), {{QStringLiteral("path"), path}});
    connect(r, &QNetworkReply::finished, this, [this, r, done] {
        QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        if (o.value(QStringLiteral("data")).isObject())
            o = o.value(QStringLiteral("data")).toObject();
        if (r->error() == QNetworkReply::NoError && !o.contains(QStringLiteral("errors")))
            done(o);
        else
            m_libraryFailed = true;
        if (--m_pending == 0)
            finishLibrary();
    });
}

void Cider::query(const QString &path, const std::function<void(const QJsonObject &)> &done)
{
    QNetworkReply *r = post(QStringLiteral("/api/v1/amapi/run-v3"), {{QStringLiteral("path"), path}});
    connect(r, &QNetworkReply::finished, this, [r, done] {
        QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        if (o.value(QStringLiteral("data")).isObject())
            o = o.value(QStringLiteral("data")).toObject();
        done(r->error() == QNetworkReply::NoError ? o : QJsonObject());
    });
}

void Cider::reloadLibrary()
{
    if (!m_connected || m_pending)
        return;
    m_songs.clear();
    m_playlists.clear();
    m_playlistTracks.clear();
    m_libraryFailed = false;
    if (Library::instance().remoteIds().isEmpty())
        emit status(tr("Loading your Apple Music library…"));
    fetchSongs(QStringLiteral("/v1/me/library/songs?limit=100&include=catalog"));
    fetchPlaylists(QStringLiteral("/v1/me/library/playlists?limit=100"));
}

void Cider::fetchSongs(const QString &path)
{
    amapi(path, [this](const QJsonObject &o) {
        for (const QJsonValue &v : o.value(QStringLiteral("data")).toArray())
            m_songs << v.toObject();
        emit libraryProgress(int(m_songs.size()));
        const QString next = o.value(QStringLiteral("next")).toString();
        if (!next.isEmpty())
            fetchSongs(next + (next.contains(QLatin1Char('?')) ? QStringLiteral("&limit=100") : QStringLiteral("?limit=100")));
    });
}

void Cider::fetchPlaylists(const QString &path)
{
    amapi(path, [this](const QJsonObject &o) {
        for (const QJsonValue &v : o.value(QStringLiteral("data")).toArray()) {
            const QJsonObject p = v.toObject();
            const QString id = p.value(QStringLiteral("id")).toString();
            m_playlists << qMakePair(id, p.value(QStringLiteral("attributes")).toObject().value(QStringLiteral("name")).toString());
            fetchPlaylistTracks(id, QStringLiteral("/v1/me/library/playlists/%1/tracks?limit=100").arg(id));
        }
        const QString next = o.value(QStringLiteral("next")).toString();
        if (!next.isEmpty())
            fetchPlaylists(next);
    });
}

void Cider::fetchPlaylistTracks(const QString &plId, const QString &path)
{
    amapi(path, [this, plId](const QJsonObject &o) {
        for (const QJsonValue &v : o.value(QStringLiteral("data")).toArray()) {
            const QJsonObject s = v.toObject();
            m_playlistTracks[plId] << s.value(QStringLiteral("id")).toString();
            m_songs << s;
        }
        const QString next = o.value(QStringLiteral("next")).toString();
        if (!next.isEmpty())
            fetchPlaylistTracks(plId, next);
    });
}

static Track trackFrom(const QJsonObject &s)
{
    Track t;
    const QJsonObject a = s.value(QStringLiteral("attributes")).toObject();
    t.remoteId = s.value(QStringLiteral("id")).toString();
    t.href = s.value(QStringLiteral("href")).toString();
    if (t.href.isEmpty() && t.remoteId.startsWith(QLatin1String("i.")))
        t.href = QStringLiteral("/v1/me/library/songs/") + t.remoteId;
    const QJsonObject pp = a.value(QStringLiteral("playParams")).toObject();
    t.catalogId = pp.value(QStringLiteral("catalogId")).toString();
    if (t.catalogId.isEmpty() && !t.remoteId.startsWith(QLatin1String("i.")))
        t.catalogId = t.remoteId;
    t.title = a.value(QStringLiteral("name")).toString();
    t.artist = a.value(QStringLiteral("artistName")).toString();
    t.album = a.value(QStringLiteral("albumName")).toString();
    t.composer = a.value(QStringLiteral("composerName")).toString();
    t.genre = a.value(QStringLiteral("genreNames")).toArray().first().toString();
    t.duration = qint64(a.value(QStringLiteral("durationInMillis")).toDouble());
    t.trackNo = a.value(QStringLiteral("trackNumber")).toInt();
    t.discNo = a.value(QStringLiteral("discNumber")).toInt();
    t.year = a.value(QStringLiteral("releaseDate")).toString().left(4).toInt();
    t.added = QDateTime::fromString(a.value(QStringLiteral("dateAdded")).toString(), Qt::ISODate);
    t.artworkUrl = a.value(QStringLiteral("artwork")).toObject().value(QStringLiteral("url")).toString();
    return t;
}

void Cider::finishLibrary()
{
    QList<Track> tracks;
    QSet<QString> seen;
    for (const QJsonObject &s : m_songs) {
        const Track t = trackFrom(s);
        if (t.remoteId.isEmpty() || seen.contains(t.remoteId))
            continue;
        seen.insert(t.remoteId);
        tracks << t;
    }
    QList<Playlist> playlists;
    for (const auto &p : m_playlists) {
        Playlist pl;
        pl.id = QStringLiteral("am:") + p.first;
        pl.name = p.second;
        pl.kind = Playlist::Remote;
        pl.remoteTracks = m_playlistTracks.value(p.first);
        playlists << pl;
    }
    if (m_libraryFailed) {
        if (m_libraryRetries++ < 6)
            QTimer::singleShot(20000, this, &Cider::reloadLibrary);
        emit status(Library::instance().remoteIds().isEmpty()
                        ? tr("Apple Music didn't answer. Sign in to Cider: iTunes > Preferences > Show Cider.")
                        : QString());
        return;
    }
    m_libraryRetries = 0;
    Library::instance().setRemote(tracks, playlists);
    emit status(QString());
    if (m_shownToSignIn && !tracks.isEmpty() && hidden()) {
        m_shownToSignIn = false;
        QTimer::singleShot(1500, this, [this] {
            rehideStray();
            start();
        });
    }
}

static QString userApps()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications");
}

static QStringList appDirs()
{
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    dirs << QStringLiteral("/var/lib/flatpak/exports/share/applications")
         << QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/applications");
    dirs.removeDuplicates();
    return dirs;
}

static QString entryValue(const QString &file, const QString &key)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    bool main = false;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString l = in.readLine().trimmed();
        if (l.startsWith(QLatin1Char('[')))
            main = l == QLatin1String("[Desktop Entry]");
        else if (main && l.startsWith(key + QLatin1Char('=')))
            return l.mid(key.size() + 1);
    }
    return QString();
}

bool Cider::tookOver()
{
    return !QSettings().value(QStringLiteral("Cider/TakenOver")).toStringList().isEmpty();
}

QString Cider::takeOver()
{
    QStringList done;
    QSettings s;
    const QString mine = userApps();
    QDir().mkpath(mine);
    for (const QString &dir : appDirs()) {
        QDirIterator it(dir, {QStringLiteral("*.desktop"), QStringLiteral("*.desktop.mavernix-backup")}, QDir::Files);
        while (it.hasNext()) {
            const QString file = it.next();
            QString name = QFileInfo(file).fileName();
            name.remove(QStringLiteral(".mavernix-backup"));
            if (done.contains(name))
                continue;
            if (entryValue(file, QStringLiteral("X-Mavernix-Takeover")) == QLatin1String("true"))
                continue;
            const QString appName = entryValue(file, QStringLiteral("Name"));
            if (!name.contains(QLatin1String("cider"), Qt::CaseInsensitive) && appName.compare(QLatin1String("Cider"), Qt::CaseInsensitive) != 0)
                continue;
            QString exec = entryValue(file, QStringLiteral("Exec"));
            exec.remove(QRegularExpression(QStringLiteral("\\s*%[a-zA-Z]")));
            if (s.value(QStringLiteral("Cider/Command")).toString().isEmpty() && !exec.contains(QLatin1String("mavernix-itunes")))
                s.setValue(QStringLiteral("Cider/Command"), exec.trimmed());
            const QString icon = entryValue(file, QStringLiteral("Icon"));
            const QString target = mine + QLatin1Char('/') + name;
            if (file == target)
                QFile::rename(file, target + QStringLiteral(".mavernix-backup"));
            QFile out(target);
            if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
                continue;
            QTextStream ts(&out);
            ts << "[Desktop Entry]\n"
                  "Type=Application\n"
                  "Name=Cider\n"
                  "GenericName=Apple Music\n"
                  "Comment=Apple Music in iTunes 10, with Cider in the background\n"
                  "Exec=mavernix-itunes --cider %U\n"
               << "Icon=" << (icon.isEmpty() ? QStringLiteral("mavernix-itunes") : icon) << "\n"
               << "Terminal=false\n"
                  "Categories=AudioVideo;Audio;Player;\n"
                  "Keywords=cider;apple music;itunes;music;\n"
                  "StartupWMClass=iTunes\n"
                  "X-Mavernix-Takeover=true\n";
            done << name;
        }
    }
    s.setValue(QStringLiteral("Cider/TakenOver"), done);
    setEnabled(true);
    QProcess::startDetached(QStringLiteral("update-desktop-database"), {mine});
    if (done.isEmpty())
        return QCoreApplication::translate("Cider", "No Cider launcher was found. Install Cider, then try again.");
    return QCoreApplication::translate("Cider", "Cider now opens iTunes (%1).").arg(done.join(QStringLiteral(", ")));
}

QString Cider::restore()
{
    QSettings s;
    const QString mine = userApps();
    const QStringList names = s.value(QStringLiteral("Cider/TakenOver")).toStringList();
    for (const QString &name : names) {
        const QString target = mine + QLatin1Char('/') + name;
        if (entryValue(target, QStringLiteral("X-Mavernix-Takeover")) == QLatin1String("true"))
            QFile::remove(target);
        if (QFile::exists(target + QStringLiteral(".mavernix-backup")))
            QFile::rename(target + QStringLiteral(".mavernix-backup"), target);
    }
    s.remove(QStringLiteral("Cider/TakenOver"));
    QProcess::startDetached(QStringLiteral("update-desktop-database"), {mine});
    return QCoreApplication::translate("Cider", "Cider opens on its own again.");
}
