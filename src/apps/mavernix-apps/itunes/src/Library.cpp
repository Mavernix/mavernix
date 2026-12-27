#include "Library.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <functional>

#ifdef HAVE_TAGLIB
#include <taglib/attachedpictureframe.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4file.h>
#include <taglib/mpegfile.h>
#include <taglib/oggflacfile.h>
#include <taglib/opusfile.h>
#include <taglib/tpropertymap.h>
#include <taglib/vorbisfile.h>
#endif

QString Track::displayTitle() const
{
    return title.isEmpty() ? QFileInfo(path).completeBaseName() : title;
}

QString Track::displayArtist() const
{
    return !albumArtist.isEmpty() ? albumArtist : artist;
}

QString Track::albumKey() const
{
    if (album.isEmpty())
        return QLatin1Char('\x01') + displayArtist().toLower();
    return displayArtist().toLower() + QLatin1Char('\x01') + album.toLower();
}

QString Track::kind() const
{
    if (isRemote())
        return QObject::tr("Apple Music AAC audio file");
    const QString s = QFileInfo(path).suffix().toLower();
    if (s == QLatin1String("mp3"))
        return QObject::tr("MPEG audio file");
    if (s == QLatin1String("m4a") || s == QLatin1String("aac") || s == QLatin1String("mp4"))
        return QObject::tr("AAC audio file");
    if (s == QLatin1String("flac"))
        return QObject::tr("FLAC audio file");
    if (s == QLatin1String("ogg") || s == QLatin1String("oga"))
        return QObject::tr("Ogg Vorbis audio file");
    if (s == QLatin1String("opus"))
        return QObject::tr("Opus audio file");
    if (s == QLatin1String("wav"))
        return QObject::tr("WAV audio file");
    if (s == QLatin1String("aif") || s == QLatin1String("aiff"))
        return QObject::tr("AIFF audio file");
    return QObject::tr("%1 audio file").arg(s.toUpper());
}

#ifdef HAVE_TAGLIB
static QString qs(const TagLib::String &s)
{
    return QString::fromStdWString(s.toWString()).trimmed();
}

static TagLib::String ts(const QString &s)
{
    return TagLib::String(s.toStdWString());
}

static void splitNumber(const TagLib::StringList &l, int *n, int *of)
{
    if (l.isEmpty())
        return;
    const QStringList parts = qs(l.front()).split(QLatin1Char('/'));
    *n = parts.value(0).toInt();
    if (of && parts.size() > 1)
        *of = parts.value(1).toInt();
}
#endif

QStringList Library::audioSuffixes()
{
    return {QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("flac"), QStringLiteral("ogg"),
            QStringLiteral("oga"),  QStringLiteral("opus"), QStringLiteral("wav"), QStringLiteral("aif"),  QStringLiteral("aiff"),
            QStringLiteral("wma"),  QStringLiteral("mp2"),  QStringLiteral("ape"), QStringLiteral("wv")};
}

Track readTrack(const QString &path)
{
    Track t;
    t.path = path;
    const QFileInfo fi(path);
    t.size = fi.size();
    t.modified = fi.lastModified();
    t.added = QDateTime::currentDateTime();
#ifdef HAVE_TAGLIB
    TagLib::FileRef f(QFile::encodeName(path).constData(), true, TagLib::AudioProperties::Fast);
    if (!f.isNull() && f.tag()) {
        TagLib::Tag *tag = f.tag();
        t.title = qs(tag->title());
        t.artist = qs(tag->artist());
        t.album = qs(tag->album());
        t.genre = qs(tag->genre());
        t.comments = qs(tag->comment());
        t.year = int(tag->year());
        t.trackNo = int(tag->track());
        const TagLib::PropertyMap props = f.file()->properties();
        auto get = [&](const char *key) {
            const auto it = props.find(key);
            return it == props.end() || it->second.isEmpty() ? QString() : qs(it->second.front());
        };
        t.albumArtist = get("ALBUMARTIST");
        t.composer = get("COMPOSER");
        if (props.contains("TRACKNUMBER"))
            splitNumber(props["TRACKNUMBER"], &t.trackNo, &t.trackCount);
        if (props.contains("TRACKTOTAL"))
            t.trackCount = get("TRACKTOTAL").toInt();
        if (props.contains("DISCNUMBER"))
            splitNumber(props["DISCNUMBER"], &t.discNo, &t.discCount);
        if (props.contains("DISCTOTAL"))
            t.discCount = get("DISCTOTAL").toInt();
    }
    if (!f.isNull() && f.audioProperties()) {
        t.duration = f.audioProperties()->lengthInMilliseconds();
        t.bitrate = f.audioProperties()->bitrate();
        t.sampleRate = f.audioProperties()->sampleRate();
    }
#endif
    if (t.title.isEmpty()) {
        QString base = fi.completeBaseName();
        const QStringList dash = base.split(QStringLiteral(" - "));
        if (dash.size() >= 2 && t.artist.isEmpty()) {
            t.artist = dash.first().trimmed();
            base = dash.mid(1).join(QStringLiteral(" - "));
        }
        static const QRegularExpression num(QStringLiteral("^(\\d{1,3})[ ._-]+"));
        const auto m = num.match(base);
        if (m.hasMatch()) {
            if (!t.trackNo)
                t.trackNo = m.captured(1).toInt();
            base = base.mid(m.capturedLength());
        }
        t.title = base.trimmed();
    }
    return t;
}

bool writeTags(const Track &t)
{
#ifdef HAVE_TAGLIB
    TagLib::FileRef f(QFile::encodeName(t.path).constData(), false);
    if (f.isNull() || !f.tag())
        return false;
    TagLib::PropertyMap props = f.file()->properties();
    auto set = [&](const char *key, const QString &v) {
        if (v.isEmpty())
            props.erase(key);
        else
            props.replace(key, TagLib::StringList(ts(v)));
    };
    auto number = [](int n, int of) { return n <= 0 ? QString() : of > 0 ? QStringLiteral("%1/%2").arg(n).arg(of) : QString::number(n); };
    set("TITLE", t.title);
    set("ARTIST", t.artist);
    set("ALBUMARTIST", t.albumArtist);
    set("ALBUM", t.album);
    set("GENRE", t.genre);
    set("COMPOSER", t.composer);
    set("COMMENT", t.comments);
    set("DATE", t.year > 0 ? QString::number(t.year) : QString());
    set("TRACKNUMBER", number(t.trackNo, t.trackCount));
    set("DISCNUMBER", number(t.discNo, t.discCount));
    f.file()->setProperties(props);
    return f.save();
#else
    Q_UNUSED(t);
    return false;
#endif
}

QImage readArtwork(const QString &path)
{
    QImage img;
#ifdef HAVE_TAGLIB
    const QByteArray name = QFile::encodeName(path);
    const QString s = QFileInfo(path).suffix().toLower();
    auto fromData = [&](const TagLib::ByteVector &v) { img.loadFromData(reinterpret_cast<const uchar *>(v.data()), int(v.size())); };
    if (s == QLatin1String("mp3") || s == QLatin1String("mp2")) {
        TagLib::MPEG::File f(name.constData(), false);
        if (f.isValid() && f.ID3v2Tag()) {
            const auto frames = f.ID3v2Tag()->frameListMap()["APIC"];
            const TagLib::ID3v2::AttachedPictureFrame *best = nullptr;
            for (auto *fr : frames)
                if (auto *pic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(fr))
                    if (!best || pic->type() == TagLib::ID3v2::AttachedPictureFrame::FrontCover)
                        best = pic;
            if (best)
                fromData(best->picture());
        }
    } else if (s == QLatin1String("m4a") || s == QLatin1String("mp4") || s == QLatin1String("aac")) {
        TagLib::MP4::File f(name.constData(), false);
        if (f.isValid() && f.tag() && f.tag()->contains("covr")) {
            const auto covers = f.tag()->item("covr").toCoverArtList();
            if (!covers.isEmpty())
                fromData(covers.front().data());
        }
    } else if (s == QLatin1String("flac")) {
        TagLib::FLAC::File f(name.constData(), false);
        if (f.isValid()) {
            const auto pics = f.pictureList();
            for (auto *p : pics)
                if (img.isNull() || p->type() == TagLib::FLAC::Picture::FrontCover)
                    fromData(p->data());
        }
    } else if (s == QLatin1String("ogg") || s == QLatin1String("oga") || s == QLatin1String("opus")) {
        TagLib::FileRef ref(name.constData(), false);
        TagLib::Ogg::XiphComment *x = nullptr;
        if (auto *v = dynamic_cast<TagLib::Ogg::Vorbis::File *>(ref.file()))
            x = v->tag();
        else if (auto *o = dynamic_cast<TagLib::Ogg::Opus::File *>(ref.file()))
            x = o->tag();
        if (x)
            for (auto *p : x->pictureList())
                if (img.isNull() || p->type() == TagLib::FLAC::Picture::FrontCover)
                    fromData(p->data());
    }
#endif
    if (img.isNull()) {
        const QDir dir = QFileInfo(path).absoluteDir();
        const QStringList files = dir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png")}, QDir::Files);
        QString pick;
        for (const QString &f : files) {
            const QString l = f.toLower();
            if (l.startsWith(QLatin1String("cover")) || l.startsWith(QLatin1String("folder")) || l.startsWith(QLatin1String("front"))
                || l.startsWith(QLatin1String("album"))) {
                pick = f;
                break;
            }
        }
        if (pick.isEmpty() && files.size() == 1)
            pick = files.first();
        if (!pick.isEmpty())
            img.load(dir.filePath(pick));
    }
    return img;
}

Library &Library::instance()
{
    static Library l;
    return l;
}

Library::Library()
{
    m_dir = qEnvironmentVariable("MAVERNIX_ITUNES_DIR");
    if (m_dir.isEmpty())
        m_dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/iTunes");
    m_artDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/Mavernix/iTunes/Artwork");
    QDir().mkpath(m_dir);
    QDir().mkpath(m_artDir);
    load();
}

static QJsonObject toJson(const Track &t)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), t.id);
    o.insert(QStringLiteral("path"), t.path);
    auto str = [&](const char *k, const QString &v) {
        if (!v.isEmpty())
            o.insert(QLatin1String(k), v);
    };
    auto num = [&](const char *k, qint64 v) {
        if (v)
            o.insert(QLatin1String(k), double(v));
    };
    str("title", t.title);
    str("artist", t.artist);
    str("albumArtist", t.albumArtist);
    str("album", t.album);
    str("genre", t.genre);
    str("composer", t.composer);
    str("comments", t.comments);
    num("year", t.year);
    num("track", t.trackNo);
    num("trackCount", t.trackCount);
    num("disc", t.discNo);
    num("discCount", t.discCount);
    num("duration", t.duration);
    num("bitrate", t.bitrate);
    num("sampleRate", t.sampleRate);
    num("size", t.size);
    num("plays", t.plays);
    num("skips", t.skips);
    num("rating", t.rating);
    str("added", t.added.toString(Qt::ISODate));
    str("modified", t.modified.toString(Qt::ISODate));
    str("lastPlayed", t.lastPlayed.toString(Qt::ISODate));
    str("remoteId", t.remoteId);
    str("href", t.href);
    str("catalogId", t.catalogId);
    str("artworkUrl", t.artworkUrl);
    if (!t.checked)
        o.insert(QStringLiteral("unchecked"), true);
    return o;
}

static Track fromJson(const QJsonObject &o)
{
    Track t;
    t.id = o.value(QStringLiteral("id")).toInt();
    t.path = o.value(QStringLiteral("path")).toString();
    auto str = [&](const char *k) { return o.value(QLatin1String(k)).toString(); };
    auto num = [&](const char *k) { return qint64(o.value(QLatin1String(k)).toDouble()); };
    t.title = str("title");
    t.artist = str("artist");
    t.albumArtist = str("albumArtist");
    t.album = str("album");
    t.genre = str("genre");
    t.composer = str("composer");
    t.comments = str("comments");
    t.year = int(num("year"));
    t.trackNo = int(num("track"));
    t.trackCount = int(num("trackCount"));
    t.discNo = int(num("disc"));
    t.discCount = int(num("discCount"));
    t.duration = num("duration");
    t.bitrate = int(num("bitrate"));
    t.sampleRate = int(num("sampleRate"));
    t.size = num("size");
    t.plays = int(num("plays"));
    t.skips = int(num("skips"));
    t.rating = int(num("rating"));
    t.added = QDateTime::fromString(str("added"), Qt::ISODate);
    t.modified = QDateTime::fromString(str("modified"), Qt::ISODate);
    t.lastPlayed = QDateTime::fromString(str("lastPlayed"), Qt::ISODate);
    t.checked = !o.value(QStringLiteral("unchecked")).toBool();
    t.remoteId = str("remoteId");
    t.href = str("href");
    t.catalogId = str("catalogId");
    t.artworkUrl = str("artworkUrl");
    return t;
}

void Library::load()
{
    QFile f(m_dir + QStringLiteral("/Library.json"));
    bool fresh = !f.exists();
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        for (const QJsonValue &v : root.value(QStringLiteral("tracks")).toArray()) {
            Track t = fromJson(v.toObject());
            if (t.id <= 0 || t.path.isEmpty())
                continue;
            m_tracks.insert(t.id, t);
            m_byPath.insert(t.path, t.id);
            m_nextId = qMax(m_nextId, t.id + 1);
        }
        for (const QJsonValue &v : root.value(QStringLiteral("playlists")).toArray()) {
            const QJsonObject o = v.toObject();
            Playlist p;
            p.id = o.value(QStringLiteral("id")).toString();
            p.name = o.value(QStringLiteral("name")).toString();
            p.rule = o.value(QStringLiteral("rule")).toString();
            p.file = o.value(QStringLiteral("file")).toString();
            p.kind = p.rule.isEmpty() ? Playlist::User : Playlist::Smart;
            for (const QJsonValue &id : o.value(QStringLiteral("tracks")).toArray())
                if (m_tracks.contains(id.toInt()))
                    p.tracks << id.toInt();
            m_playlists << p;
        }
    }
    loadRemoteCache();
    if (fresh) {
        const QList<QPair<QString, QString>> smart = {{tr("90’s Music"), QStringLiteral("90s")},
                                                      {tr("Classical Music"), QStringLiteral("classical")},
                                                      {tr("My Top Rated"), QStringLiteral("toprated")},
                                                      {tr("Recently Added"), QStringLiteral("recentadded")},
                                                      {tr("Recently Played"), QStringLiteral("recentplayed")},
                                                      {tr("Top 25 Most Played"), QStringLiteral("top25")}};
        for (const auto &s : smart) {
            Playlist p;
            p.id = s.second;
            p.name = s.first;
            p.kind = Playlist::Smart;
            p.rule = s.second;
            m_playlists << p;
        }
        save();
    }
}

void Library::loadRemoteCache()
{
    QFile f(m_dir + QStringLiteral("/AppleMusic.json"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    QList<Track> tracks;
    for (const QJsonValue &v : root.value(QStringLiteral("tracks")).toArray()) {
        Track t = fromJson(v.toObject());
        if (!t.remoteId.isEmpty())
            tracks << t;
    }
    QList<Playlist> lists;
    for (const QJsonValue &v : root.value(QStringLiteral("playlists")).toArray()) {
        const QJsonObject o = v.toObject();
        Playlist p;
        p.id = o.value(QStringLiteral("id")).toString();
        p.name = o.value(QStringLiteral("name")).toString();
        p.kind = Playlist::Remote;
        for (const QJsonValue &id : o.value(QStringLiteral("tracks")).toArray())
            p.remoteTracks << id.toString();
        lists << p;
    }
    m_loadingCache = true;
    setRemote(tracks, lists);
    m_loadingCache = false;
}

void Library::saveRemoteCache() const
{
    QJsonArray tracks, lists;
    for (const Track &t : m_tracks)
        if (t.isRemote())
            tracks << toJson(t);
    for (const Playlist &p : m_playlists) {
        if (p.kind != Playlist::Remote)
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("id"), p.id);
        o.insert(QStringLiteral("name"), p.name);
        o.insert(QStringLiteral("tracks"), QJsonArray::fromStringList(p.remoteTracks));
        lists << o;
    }
    QJsonObject root;
    root.insert(QStringLiteral("tracks"), tracks);
    root.insert(QStringLiteral("playlists"), lists);
    QSaveFile f(m_dir + QStringLiteral("/AppleMusic.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void Library::save()
{
    m_saveQueued = false;
    QJsonArray tracks, playlists;
    QList<int> ids = m_tracks.keys();
    std::sort(ids.begin(), ids.end());
    for (int id : ids)
        if (!m_tracks.value(id).isRemote())
            tracks << toJson(m_tracks.value(id));
    for (const Playlist &p : m_playlists) {
        if (p.kind == Playlist::Remote)
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("id"), p.id);
        o.insert(QStringLiteral("name"), p.name);
        if (!p.file.isEmpty())
            o.insert(QStringLiteral("file"), p.file);
        if (p.kind == Playlist::Smart)
            o.insert(QStringLiteral("rule"), p.rule);
        else {
            QJsonArray a;
            for (int id : p.tracks)
                a << id;
            o.insert(QStringLiteral("tracks"), a);
        }
        playlists << o;
    }
    QJsonObject root;
    root.insert(QStringLiteral("tracks"), tracks);
    root.insert(QStringLiteral("playlists"), playlists);
    QSaveFile f(m_dir + QStringLiteral("/Library.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
    saveRemoteCache();
}

void Library::scheduleSave()
{
    if (m_saveQueued)
        return;
    m_saveQueued = true;
    QTimer::singleShot(1500, this, &Library::save);
}

const Track *Library::track(int id) const
{
    const auto it = m_tracks.constFind(id);
    return it == m_tracks.constEnd() ? nullptr : &*it;
}

QVector<int> Library::allIds() const
{
    QVector<int> ids;
    ids.reserve(m_tracks.size());
    for (auto it = m_tracks.begin(); it != m_tracks.end(); ++it)
        if (!it->isRemote())
            ids << it.key();
    return ids;
}

QVector<int> Library::remoteIds() const
{
    QVector<int> ids;
    for (auto it = m_tracks.begin(); it != m_tracks.end(); ++it)
        if (it->isRemote())
            ids << it.key();
    return ids;
}

void Library::setRemote(const QList<Track> &tracks, const QList<Playlist> &playlists)
{
    QHash<QString, Track> keep;
    for (auto it = m_tracks.begin(); it != m_tracks.end();) {
        if (it->isRemote()) {
            keep.insert(it->remoteId, *it);
            it = m_tracks.erase(it);
        } else {
            ++it;
        }
    }
    QHash<QString, int> byRemote;
    for (Track t : tracks) {
        const Track old = keep.value(t.remoteId);
        t.id = old.id ? old.id : m_byRemote.value(t.remoteId, m_nextRemote++);
        t.rating = old.rating;
        t.plays = old.plays;
        t.lastPlayed = old.lastPlayed;
        m_tracks.insert(t.id, t);
        byRemote.insert(t.remoteId, t.id);
    }
    m_byRemote = byRemote;
    m_playlists.erase(std::remove_if(m_playlists.begin(), m_playlists.end(), [](const Playlist &p) { return p.kind == Playlist::Remote; }),
                      m_playlists.end());
    m_playlists += playlists;
    if (!m_loadingCache)
        saveRemoteCache();
    emit changed();
}

const Playlist *Library::playlist(const QString &id) const
{
    for (const Playlist &p : m_playlists)
        if (p.id == id)
            return &p;
    return nullptr;
}

QVector<int> Library::playlistTracks(const QString &id) const
{
    const Playlist *p = playlist(id);
    if (!p)
        return {};
    if (p->kind == Playlist::User)
        return p->tracks;
    if (p->kind == Playlist::Remote) {
        QVector<int> out;
        for (const QString &r : p->remoteTracks)
            if (const int id = m_byRemote.value(r))
                out << id;
        return out;
    }
    QVector<int> out;
    const QDateTime twoWeeks = QDateTime::currentDateTime().addDays(-14);
    for (const Track &t : m_tracks) {
        if (t.isRemote())
            continue;
        bool in = false;
        if (p->rule == QLatin1String("90s"))
            in = t.year >= 1990 && t.year <= 1999;
        else if (p->rule == QLatin1String("classical"))
            in = t.genre.compare(QLatin1String("Classical"), Qt::CaseInsensitive) == 0;
        else if (p->rule == QLatin1String("toprated"))
            in = t.rating >= 80;
        else if (p->rule == QLatin1String("recentadded"))
            in = t.added >= twoWeeks;
        else if (p->rule == QLatin1String("recentplayed"))
            in = t.lastPlayed.isValid() && t.lastPlayed >= twoWeeks;
        else if (p->rule == QLatin1String("top25"))
            in = t.plays > 0;
        if (in)
            out << t.id;
    }
    if (p->rule == QLatin1String("top25")) {
        std::sort(out.begin(), out.end(), [this](int a, int b) { return m_tracks[a].plays > m_tracks[b].plays; });
        out.resize(qMin<int>(out.size(), 25));
    } else if (p->rule == QLatin1String("recentplayed")) {
        std::sort(out.begin(), out.end(), [this](int a, int b) { return m_tracks[a].lastPlayed > m_tracks[b].lastPlayed; });
    } else if (p->rule == QLatin1String("recentadded")) {
        std::sort(out.begin(), out.end(), [this](int a, int b) { return m_tracks[a].added > m_tracks[b].added; });
    }
    return out;
}

class ImportWorker : public QThread {
public:
    QStringList paths;
    QSet<QString> known;
    std::atomic<bool> *cancel = nullptr;
    std::function<void(const QList<Track> &, const QString &, int, int, bool)> deliver;
    QStringList playlists;

protected:
    void run() override
    {
        QStringList files;
        const QStringList suffixes = Library::audioSuffixes();
        for (const QString &p : paths) {
            const QFileInfo fi(p);
            if (fi.isDir()) {
                QDirIterator it(p, QDir::Files | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
                while (it.hasNext() && !*cancel) {
                    const QString f = it.next();
                    if (suffixes.contains(QFileInfo(f).suffix().toLower()))
                        files << f;
                    else if (Library::isPlaylistFile(f))
                        playlists << f;
                }
            } else if (fi.isFile() && suffixes.contains(fi.suffix().toLower())) {
                files << fi.absoluteFilePath();
            } else if (fi.isFile() && Library::isPlaylistFile(p)) {
                playlists << fi.absoluteFilePath();
            }
        }
        files.erase(std::remove_if(files.begin(), files.end(), [this](const QString &f) { return known.contains(f); }), files.end());
        files.sort();
        QList<Track> batch;
        for (int i = 0; i < files.size() && !*cancel; ++i) {
            batch << readTrack(files[i]);
            if (batch.size() >= 50 || i == files.size() - 1) {
                deliver(batch, files[i], i + 1, int(files.size()), false);
                batch.clear();
            }
        }
        deliver(batch, QString(), files.isEmpty() ? 0 : int(files.size()), int(files.size()), true);
    }
};

void Library::add(const QStringList &paths)
{
    if (m_importing) {
        m_pending << paths;
        return;
    }
    m_importing = true;
    m_cancel = false;
    auto *w = new ImportWorker;
    w->paths = paths;
    for (auto it = m_byPath.begin(); it != m_byPath.end(); ++it)
        w->known.insert(it.key());
    w->cancel = &m_cancel;
    w->deliver = [this, w](const QList<Track> &tracks, const QString &file, int done, int total, bool last) {
        const QStringList lists = last ? w->playlists : QStringList();
        QMetaObject::invokeMethod(this, [=] {
            m_foundPlaylists << lists;
            emit importProgress(file, done, total);
            addReady(tracks, last);
        }, Qt::QueuedConnection);
    };
    connect(w, &QThread::finished, w, &QObject::deleteLater);
    w->start(QThread::LowPriority);
}

void Library::addReady(const QList<Track> &tracks, bool last)
{
    static int added = 0;
    for (Track t : tracks) {
        if (m_byPath.contains(t.path))
            continue;
        t.id = m_nextId++;
        m_tracks.insert(t.id, t);
        m_byPath.insert(t.path, t.id);
        ++added;
    }
    if (!tracks.isEmpty()) {
        scheduleSave();
        emit changed();
    }
    if (last) {
        m_importing = false;
        const QStringList lists = m_foundPlaylists;
        m_foundPlaylists.clear();
        for (const QString &f : lists)
            importPlaylistFile(f);
        save();
        emit importFinished(added);
        added = 0;
        if (!m_pending.isEmpty()) {
            const QStringList next = m_pending;
            m_pending.clear();
            add(next);
        }
    }
}

void Library::remove(const QVector<int> &ids, bool trashFiles)
{
    for (int id : ids) {
        const Track *t = track(id);
        if (!t)
            continue;
        if (trashFiles)
            QFile::moveToTrash(t->path);
        m_byPath.remove(t->path);
        m_tracks.remove(id);
    }
    for (Playlist &p : m_playlists)
        p.tracks.erase(std::remove_if(p.tracks.begin(), p.tracks.end(), [this](int id) { return !m_tracks.contains(id); }), p.tracks.end());
    save();
    emit changed();
}

void Library::update(const Track &t, bool tags)
{
    if (!m_tracks.contains(t.id))
        return;
    const QString oldKey = m_tracks[t.id].albumKey();
    m_tracks[t.id] = t;
    if (tags)
        writeTags(t);
    if (oldKey != t.albumKey())
        m_artCache.clear();
    scheduleSave();
    emit trackChanged(t.id);
    emit changed();
}

void Library::setRating(int id, int rating)
{
    if (!m_tracks.contains(id))
        return;
    m_tracks[id].rating = qBound(0, rating, 100);
    scheduleSave();
    emit trackChanged(id);
}

void Library::setChecked(int id, bool on)
{
    if (!m_tracks.contains(id))
        return;
    m_tracks[id].checked = on;
    scheduleSave();
    emit trackChanged(id);
}

void Library::played(int id)
{
    if (!m_tracks.contains(id))
        return;
    m_tracks[id].plays++;
    m_tracks[id].lastPlayed = QDateTime::currentDateTime();
    scheduleSave();
    emit trackChanged(id);
}

void Library::skipped(int id)
{
    if (!m_tracks.contains(id))
        return;
    m_tracks[id].skips++;
    scheduleSave();
    emit trackChanged(id);
}

QString Library::addPlaylist(const QString &name, const QVector<int> &tracks)
{
    Playlist p;
    p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.name = name;
    p.tracks = tracks;
    m_playlists << p;
    save();
    emit changed();
    return p.id;
}

void Library::renamePlaylist(const QString &id, const QString &name)
{
    for (Playlist &p : m_playlists)
        if (p.id == id && !name.trimmed().isEmpty())
            p.name = name.trimmed();
    save();
    emit changed();
}

void Library::removePlaylist(const QString &id)
{
    m_playlists.erase(std::remove_if(m_playlists.begin(), m_playlists.end(), [&](const Playlist &p) { return p.id == id; }), m_playlists.end());
    save();
    emit changed();
}

void Library::addToPlaylist(const QString &id, const QVector<int> &tracks)
{
    for (Playlist &p : m_playlists)
        if (p.id == id && p.kind == Playlist::User)
            p.tracks += tracks;
    save();
    emit changed();
}

void Library::removeFromPlaylist(const QString &id, const QVector<int> &rows)
{
    for (Playlist &p : m_playlists) {
        if (p.id != id)
            continue;
        QVector<int> sorted = rows;
        std::sort(sorted.begin(), sorted.end(), std::greater<int>());
        for (int r : sorted)
            if (r >= 0 && r < p.tracks.size())
                p.tracks.removeAt(r);
    }
    save();
    emit changed();
}

void Library::movePlaylistRows(const QString &id, const QVector<int> &rows, int to)
{
    for (Playlist &p : m_playlists) {
        if (p.id != id)
            continue;
        QVector<int> moving;
        QVector<int> sorted = rows;
        std::sort(sorted.begin(), sorted.end());
        int before = 0;
        for (int r : sorted) {
            if (r < 0 || r >= p.tracks.size())
                continue;
            moving << p.tracks[r];
            if (r < to)
                ++before;
        }
        for (int i = int(sorted.size()) - 1; i >= 0; --i)
            if (sorted[i] >= 0 && sorted[i] < p.tracks.size())
                p.tracks.removeAt(sorted[i]);
        int at = qBound(0, to - before, int(p.tracks.size()));
        for (int id2 : moving)
            p.tracks.insert(at++, id2);
    }
    save();
    emit changed();
}

bool Library::isPlaylistFile(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    return s == QLatin1String("m3u") || s == QLatin1String("m3u8") || s == QLatin1String("pls");
}

QString Library::importPlaylistFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    const QDir base = QFileInfo(path).absoluteDir();
    const bool pls = QFileInfo(path).suffix().compare(QLatin1String("pls"), Qt::CaseInsensitive) == 0;
    QStringList entries;
    for (QString line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (pls) {
            if (!line.startsWith(QLatin1String("File"), Qt::CaseInsensitive) || !line.contains(QLatin1Char('=')))
                continue;
            line = line.mid(line.indexOf(QLatin1Char('=')) + 1).trimmed();
        } else if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1String("file://")))
            line = QUrl(line).toLocalFile();
        else if (line.contains(QLatin1String("://")))
            continue;
        line.replace(QLatin1Char('\\'), QLatin1Char('/'));
        entries << QFileInfo(base, line).absoluteFilePath();
    }
    QVector<int> ids;
    bool added = false;
    for (const QString &e : entries) {
        int id = m_byPath.value(e);
        if (!id && QFileInfo(e).isFile() && audioSuffixes().contains(QFileInfo(e).suffix().toLower())) {
            Track t = readTrack(e);
            t.id = id = m_nextId++;
            m_tracks.insert(t.id, t);
            m_byPath.insert(t.path, t.id);
            added = true;
        }
        if (id)
            ids << id;
    }
    const QString abs = QFileInfo(path).absoluteFilePath();
    for (Playlist &p : m_playlists)
        if (p.file == abs) {
            if (p.tracks != ids || added) {
                p.tracks = ids;
                save();
                emit changed();
            }
            return p.id;
        }
    Playlist p;
    p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.name = QFileInfo(path).completeBaseName();
    p.tracks = ids;
    p.file = abs;
    m_playlists << p;
    save();
    emit changed();
    return p.id;
}

bool Library::exportPlaylist(const QString &id, const QString &path) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    QString out = QStringLiteral("#EXTM3U\n");
    for (int tid : playlistTracks(id)) {
        const Track *t = track(tid);
        if (!t || t->isRemote())
            continue;
        out += QStringLiteral("#EXTINF:%1,%2 - %3\n%4\n").arg(t->duration / 1000).arg(t->artist, t->displayTitle(), t->path);
    }
    f.write(out.toUtf8());
    return f.commit();
}

QString Library::artPath(const QString &key) const
{
    return m_artDir + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex()) + QStringLiteral(".jpg");
}

QPixmap Library::placeholder(int size)
{
    static QHash<int, QPixmap> cache;
    if (cache.contains(size))
        return cache.value(size);
    QPixmap pm(size, size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, 0, size);
    g.setColorAt(0, QColor(214, 214, 214));
    g.setColorAt(1, QColor(176, 176, 176));
    p.fillRect(pm.rect(), g);
    const qreal u = size / 100.0;
    QPainterPath note;
    note.addEllipse(QRectF(28 * u, 60 * u, 20 * u, 15 * u));
    note.addEllipse(QRectF(58 * u, 53 * u, 20 * u, 15 * u));
    note.addRect(QRectF(44 * u, 26 * u, 4.5 * u, 42 * u));
    note.addRect(QRectF(74 * u, 19 * u, 4.5 * u, 42 * u));
    QPainterPath beam;
    beam.moveTo(44 * u, 26 * u);
    beam.lineTo(78.5 * u, 19 * u);
    beam.lineTo(78.5 * u, 29 * u);
    beam.lineTo(44 * u, 36 * u);
    beam.closeSubpath();
    note = note.united(beam);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 120));
    p.drawPath(note.translated(0, u));
    p.setBrush(QColor(140, 140, 140));
    p.drawPath(note);
    p.end();
    cache.insert(size, pm);
    return pm;
}

QPixmap Library::artwork(const Track &t, int size)
{
    const QString key = t.albumKey();
    const QString ck = key + QLatin1Char('@') + QString::number(size);
    if (m_artCache.contains(ck))
        return m_artCache.value(ck);
    if (m_noArt.value(key))
        return placeholder(size);
    QImage img;
    const QString cached = artPath(key);
    if (QFile::exists(cached)) {
        img.load(cached);
    } else if (t.isRemote()) {
        if (!t.artworkUrl.isEmpty() && !m_fetching.contains(key)) {
            m_fetching.insert(key);
            if (!m_net)
                m_net = new QNetworkAccessManager(this);
            QString url = t.artworkUrl;
            url.replace(QStringLiteral("{w}"), QStringLiteral("600")).replace(QStringLiteral("{h}"), QStringLiteral("600"));
            url.replace(QStringLiteral("{f}"), QStringLiteral("jpg"));
            QNetworkReply *r = m_net->get(QNetworkRequest(QUrl(url)));
            connect(r, &QNetworkReply::finished, this, [this, r, key, cached] {
                r->deleteLater();
                QImage got;
                if (r->error() == QNetworkReply::NoError && got.loadFromData(r->readAll()) && got.save(cached, "JPG", 90)) {
                    for (auto it = m_artCache.begin(); it != m_artCache.end();)
                        it = it.key().startsWith(key + QLatin1Char('@')) ? m_artCache.erase(it) : std::next(it);
                    emit artworkReady();
                }
            });
        }
        return placeholder(size);
    } else {
        img = readArtwork(t.path);
        if (img.isNull()) {
            m_noArt.insert(key, true);
            return placeholder(size);
        }
        img.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(cached, "JPG", 90);
    }
    if (img.isNull())
        return placeholder(size);
    QPixmap pm = QPixmap::fromImage(img.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    if (pm.width() != size || pm.height() != size)
        pm = pm.copy((pm.width() - size) / 2, (pm.height() - size) / 2, size, size);
    if (m_artCache.size() > 600)
        m_artCache.clear();
    m_artCache.insert(ck, pm);
    return pm;
}

QString Library::totals(const QVector<int> &ids) const
{
    qint64 ms = 0, bytes = 0;
    for (int id : ids)
        if (const Track *t = track(id)) {
            ms += t->duration;
            bytes += t->size;
        }
    const QLocale l;
    QString time;
    const double minutes = ms / 60000.0;
    if (minutes < 60)
        time = tr("%1 minutes").arg(qRound(minutes));
    else if (minutes < 60 * 24)
        time = tr("%1 hours").arg(l.toString(minutes / 60, 'f', 1));
    else
        time = tr("%1 days").arg(l.toString(minutes / 60 / 24, 'f', 1));
    const QString items = ids.size() == 1 ? tr("1 item") : tr("%1 items").arg(l.toString(int(ids.size())));
    if (ids.isEmpty())
        return QString();
    if (bytes <= 0)
        return QStringLiteral("%1, %2").arg(items, time);
    return QStringLiteral("%1, %2, %3").arg(items, time, l.formattedDataSize(bytes, 2, QLocale::DataSizeTraditionalFormat));
}
