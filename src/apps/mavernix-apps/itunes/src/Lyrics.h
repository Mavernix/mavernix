#pragma once

#include <QObject>
#include <QScrollArea>
#include <QVector>

class QNetworkAccessManager;
struct Track;

struct LyricLine {
    qint64 time = -1;
    QString text;
};
using Lyrics = QVector<LyricLine>;

class LyricsFinder : public QObject {
    Q_OBJECT
public:
    static LyricsFinder &instance();
    void find(const Track &t);
    static Lyrics parseLrc(const QString &text);
    static Lyrics parseTtml(const QString &ttml);

signals:
    void found(int trackId, const Lyrics &lyrics);

private:
    LyricsFinder();
    void fromLrclib(const Track &t);
    void deliver(int id, const QString &key, const Lyrics &l);
    QString cachePath(const QString &key) const;
    QNetworkAccessManager *m_net;
    QString m_storefront;
};

class LyricsView : public QScrollArea {
    Q_OBJECT
public:
    explicit LyricsView(QWidget *parent = nullptr);
    void setTrack(int id);
    void setPosition(qint64 ms);

signals:
    void seek(qint64 ms);

private:
    class Page;
    Page *m_page;
    int m_track = 0;
};
