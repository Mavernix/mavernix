#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QSet>
#include <QVector>

class QNetworkAccessManager;

#include <atomic>

struct Track {
    int id = 0;
    QString path;
    QString title, artist, albumArtist, album, genre, composer, comments;
    int year = 0, trackNo = 0, trackCount = 0, discNo = 0, discCount = 0;
    qint64 duration = 0;
    int bitrate = 0, sampleRate = 0;
    qint64 size = 0;
    QDateTime added, modified, lastPlayed;
    int plays = 0, skips = 0;
    int rating = 0;
    bool checked = true;
    QString remoteId, href, catalogId, artworkUrl;
    bool isRemote() const { return !remoteId.isEmpty(); }

    QString displayTitle() const;
    QString displayArtist() const;
    QString albumKey() const;
    QString kind() const;
};

struct Playlist {
    enum Kind { User, Smart, Remote };
    QString id;
    QString name;
    Kind kind = User;
    QVector<int> tracks;
    QStringList remoteTracks;
    QString file;
    QString rule;
};

class Library : public QObject {
    Q_OBJECT
public:
    static Library &instance();
    static QStringList audioSuffixes();

    const QHash<int, Track> &tracks() const { return m_tracks; }
    const Track *track(int id) const;
    QVector<int> allIds() const;
    QVector<int> remoteIds() const;
    void setRemote(const QList<Track> &tracks, const QList<Playlist> &playlists);
    int idForRemote(const QString &remoteId) const { return m_byRemote.value(remoteId); }
    QList<Playlist> playlists() const { return m_playlists; }
    const Playlist *playlist(const QString &id) const;
    QVector<int> playlistTracks(const QString &id) const;

    void add(const QStringList &paths);
    bool importing() const { return m_importing; }
    void cancelImport() { m_cancel = true; }
    int idForPath(const QString &path) const { return m_byPath.value(path); }

    void remove(const QVector<int> &ids, bool trashFiles);
    void update(const Track &t, bool writeTags);
    void setRating(int id, int rating);
    void setChecked(int id, bool on);
    void played(int id);
    void skipped(int id);

    QString addPlaylist(const QString &name, const QVector<int> &tracks = {});
    void renamePlaylist(const QString &id, const QString &name);
    void removePlaylist(const QString &id);
    void addToPlaylist(const QString &id, const QVector<int> &tracks);
    void removeFromPlaylist(const QString &id, const QVector<int> &rows);
    void movePlaylistRows(const QString &id, const QVector<int> &rows, int to);
    static bool isPlaylistFile(const QString &path);
    QString importPlaylistFile(const QString &path);
    bool exportPlaylist(const QString &id, const QString &path) const;

    QPixmap artwork(const Track &t, int size);
    static QPixmap placeholder(int size);

    QString totals(const QVector<int> &ids) const;

signals:
    void changed();
    void trackChanged(int id);
    void importProgress(const QString &file, int done, int total);
    void importFinished(int added);
    void artworkReady();

private:
    Library();
    void load();
    void save();
    void scheduleSave();
    void loadRemoteCache();
    void saveRemoteCache() const;
    bool m_loadingCache = false;
    void addReady(const QList<Track> &tracks, bool last);
    QString artPath(const QString &key) const;

    QHash<int, Track> m_tracks;
    QHash<QString, int> m_byPath;
    QHash<QString, int> m_byRemote;
    int m_nextRemote = 10000000;
    QNetworkAccessManager *m_net = nullptr;
    QSet<QString> m_fetching;
    QList<Playlist> m_playlists;
    int m_nextId = 1;
    QString m_dir, m_artDir;
    bool m_importing = false;
    std::atomic<bool> m_cancel{false};
    QStringList m_pending;
    QStringList m_foundPlaylists;
    bool m_saveQueued = false;
    QHash<QString, QPixmap> m_artCache;
    QHash<QString, bool> m_noArt;
};

Track readTrack(const QString &path);
bool writeTags(const Track &t);
QImage readArtwork(const QString &path);
