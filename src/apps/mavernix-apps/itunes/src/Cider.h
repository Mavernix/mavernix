#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
struct Track;

class Cider : public QObject {
    Q_OBJECT
public:
    struct NowPlaying {
        QString id, catalogId, name, artist, album, artworkUrl;
        qint64 position = 0, duration = 0;
        bool playing = false;
    };

    static Cider &instance();
    static bool enabled();
    static void setEnabled(bool on);
    static QString command();
    static QString apiBase();
    static QString token();

    void start();
    bool isConnected() const { return m_connected; }
    void reloadLibrary();
    void query(const QString &path, const std::function<void(const QJsonObject &)> &done);

    void play(const Track &t);
    void playItem(const QString &type, const QString &id);
    void playNext(const QString &type, const QString &id);
    void playLater(const QString &type, const QString &id);
    void addToLibrary(const QString &type, const QString &id);
    void playPause();
    void pause();
    void next();
    void previous();
    void seek(qint64 ms);
    void setVolume(float v);
    const NowPlaying &nowPlaying() const { return m_now; }

    static bool hidden();
    void showWindow();
    void shutdown();
    static bool quitWithITunes();
    static void setQuitWithITunes(bool on);

    static QString takeOver();
    static QString restore();
    static bool tookOver();

signals:
    void connectedChanged(bool on);
    void status(const QString &text);
    void libraryProgress(int songs);
    void nowPlayingChanged();

private:
    Cider();
    QNetworkReply *get(const QString &path);
    QNetworkReply *post(const QString &path, const QJsonObject &body);
    void probe();
    bool launch(bool hide);
    void poll();
    void amapi(const QString &path, const std::function<void(const QJsonObject &)> &done);
    void fetchSongs(const QString &path);
    void fetchPlaylists(const QString &path);
    void fetchPlaylistTracks(const QString &plId, const QString &path);
    void finishLibrary();

    QNetworkAccessManager *m_net;
    QTimer m_probe, m_poll;
    int m_probes = 0;
    bool m_connected = false;
    bool m_launched = false;
    qint64 m_pid = 0;
    NowPlaying m_now;
    QList<QJsonObject> m_songs;
    QList<QPair<QString, QString>> m_playlists;
    QHash<QString, QStringList> m_playlistTracks;
    int m_pending = 0;
    bool m_libraryFailed = false;
    int m_libraryRetries = 0;
    bool m_shownToSignIn = false;
    void rehideStray();
};
