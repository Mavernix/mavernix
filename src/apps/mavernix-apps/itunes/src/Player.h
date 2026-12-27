#pragma once

#include <QObject>
#include <QVector>

class QAudioOutput;
class QMediaDevices;
class QMediaPlayer;

class Player : public QObject {
    Q_OBJECT
public:
    enum Repeat { RepeatOff, RepeatAll, RepeatOne };
    static Player &instance();

    void play(const QVector<int> &queue, int index);
    void playPause();
    void stop();
    void next();
    void previous();
    void seek(qint64 ms);
    void setVolume(float v);
    float volume() const;
    void setShuffle(bool on);
    bool shuffle() const { return m_shuffle; }
    void setRepeat(Repeat r);
    Repeat repeat() const { return m_repeat; }

    void playNext(const QVector<int> &ids);
    void addToUpNext(const QVector<int> &ids);
    QVector<int> upNext(int max = 200) const;
    void removeFromUpNext(int k);
    void clearUpNext();
    void playFromUpNext(int k);

    int current() const { return m_current; }
    bool isPlaying() const;
    qint64 position() const;
    qint64 duration() const;
    QString error() const { return m_error; }

signals:
    void currentChanged(int id);
    void stateChanged(bool playing);
    void positionChanged(qint64 ms);
    void durationChanged(qint64 ms);
    void modesChanged();
    void volumeChanged(float volume);
    void upNextChanged();
    void failed(const QString &message);

private:
    Player();
    void load(int queueIndex, bool start);
    int nextIndex(int dir) const;
    void finished();
    void reshuffle();
    void rebindAudioOutput(bool restorePlayback);

    QMediaPlayer *m_player;
    QAudioOutput *m_audio;
    QMediaDevices *m_devices;
    bool m_recovering = false;
    QVector<int> m_queue;
    QVector<int> m_order;
    int m_pos = -1;
    int m_current = 0;
    int m_added = 0;
    void insertUpNext(const QVector<int> &ids, int at);
    bool m_shuffle = false;
    Repeat m_repeat = RepeatOff;
    bool m_counted = false;
    bool m_remote = false;
    bool m_seenRemote = false;
    qint64 m_remotePos = 0, m_remoteDur = 0;
    bool m_remotePlaying = false;
    void remoteUpdate();
    QString m_error;
};
