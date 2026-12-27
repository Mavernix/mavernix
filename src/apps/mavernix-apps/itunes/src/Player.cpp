#include "Player.h"
#include "Cider.h"
#include "Library.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>
#include <QUrl>

#include <algorithm>

Player &Player::instance()
{
    static Player p;
    return p;
}

Player::Player()
{
    m_player = new QMediaPlayer(this);
    m_devices = new QMediaDevices(this);
    const QAudioDevice defOut = QMediaDevices::defaultAudioOutput();
    m_audio = defOut.isNull() ? new QAudioOutput(this) : new QAudioOutput(defOut, this);
    m_player->setAudioOutput(m_audio);
    QSettings s;
    m_audio->setVolume(s.value(QStringLiteral("Volume"), 0.75).toFloat());
    m_shuffle = s.value(QStringLiteral("Shuffle"), false).toBool();
    m_repeat = Repeat(s.value(QStringLiteral("Repeat"), int(RepeatOff)).toInt());

    connect(m_devices, &QMediaDevices::audioOutputsChanged, this, [this] {
        rebindAudioOutput(true);
    });
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState st) {
        if (st == QMediaPlayer::PlayingState)
            m_recovering = false;
        if (!m_remote)
            emit stateChanged(st == QMediaPlayer::PlayingState);
    });
    connect(&Cider::instance(), &Cider::nowPlayingChanged, this, &Player::remoteUpdate);
    connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64 ms) {
        const qint64 d = duration();
        if (!m_counted && d > 0 && ms > d * 0.9) {
            m_counted = true;
            Library::instance().played(m_current);
        }
        emit positionChanged(ms);
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 ms) {
        if (const Track *t = Library::instance().track(m_current); t && ms > 0 && qAbs(t->duration - ms) > 1500) {
            Track u = *t;
            u.duration = ms;
            Library::instance().update(u, false);
        }
        emit durationChanged(ms);
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus st) {
        if (st == QMediaPlayer::EndOfMedia)
            finished();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error err, const QString &msg) {
        if (err == QMediaPlayer::ResourceError && !m_remote && m_current > 0 && !m_recovering) {
            m_recovering = true;
            QTimer::singleShot(150, this, [this] { rebindAudioOutput(true); });
            return;
        }
        m_error = msg;
        emit failed(msg);
    });
}

void Player::rebindAudioOutput(bool restorePlayback)
{
    const QAudioDevice def = QMediaDevices::defaultAudioOutput();
    if (def.isNull())
        return;
    if (m_audio && m_audio->device() == def && m_player->error() == QMediaPlayer::NoError)
        return;

    const float vol = m_audio ? m_audio->volume() : 0.75f;
    const bool wasPlaying = !m_remote && m_current > 0 &&
                            (m_player->playbackState() == QMediaPlayer::PlayingState || m_recovering);
    const qint64 pos = m_player->position();
    const QUrl src = m_player->source();

    auto *oldAudio = m_audio;
    m_audio = new QAudioOutput(def, this);
    m_audio->setVolume(vol);
    m_player->setAudioOutput(m_audio);
    if (oldAudio)
        oldAudio->deleteLater();

    if (restorePlayback && !m_remote && m_current > 0 && !src.isEmpty() &&
        (wasPlaying || m_player->error() != QMediaPlayer::NoError)) {
        m_player->stop();
        m_player->setSource(src);
        if (pos > 0)
            m_player->setPosition(pos);
        if (wasPlaying)
            m_player->play();
    }
}

void Player::reshuffle()
{
    m_order.resize(m_queue.size());
    for (int i = 0; i < m_queue.size(); ++i)
        m_order[i] = i;
    if (m_shuffle)
        std::shuffle(m_order.begin(), m_order.end(), *QRandomGenerator::global());
}

void Player::play(const QVector<int> &queue, int index)
{
    m_queue.clear();
    int start = -1;
    for (int i = 0; i < queue.size(); ++i) {
        const Track *t = Library::instance().track(queue[i]);
        if (!t || (!t->checked && i != index))
            continue;
        if (i == index)
            start = int(m_queue.size());
        m_queue << queue[i];
    }
    if (m_queue.isEmpty())
        return;
    if (start < 0)
        start = 0;
    reshuffle();
    if (m_shuffle) {
        const int at = int(m_order.indexOf(start));
        std::swap(m_order[0], m_order[at]);
    }
    m_pos = int(m_order.indexOf(start));
    m_added = 0;
    load(m_pos, true);
    emit upNextChanged();
}

void Player::insertUpNext(const QVector<int> &ids, int at)
{
    QVector<int> add;
    for (int id : ids)
        if (Library::instance().track(id))
            add << id;
    if (add.isEmpty())
        return;
    if (m_pos < 0 || m_order.isEmpty()) {
        m_added = 0;
        play(add, 0);
        emit upNextChanged();
        return;
    }
    at = qBound(m_pos + 1, at, int(m_order.size()));
    for (int i = 0; i < add.size(); ++i) {
        m_queue << add[i];
        m_order.insert(at + i, int(m_queue.size()) - 1);
    }
    emit upNextChanged();
}

void Player::playNext(const QVector<int> &ids)
{
    const bool playing = m_pos >= 0 && !m_order.isEmpty();
    insertUpNext(ids, m_pos + 1);
    if (playing)
        m_added += int(ids.size());
}

void Player::addToUpNext(const QVector<int> &ids)
{
    const bool playing = m_pos >= 0 && !m_order.isEmpty();
    insertUpNext(ids, m_pos + 1 + m_added);
    if (playing)
        m_added += int(ids.size());
}

QVector<int> Player::upNext(int max) const
{
    QVector<int> out;
    if (m_pos < 0)
        return out;
    for (int i = m_pos + 1; i < m_order.size() && out.size() < max; ++i)
        out << m_queue[m_order[i]];
    return out;
}

void Player::removeFromUpNext(int k)
{
    const int i = m_pos + 1 + k;
    if (m_pos < 0 || i >= m_order.size())
        return;
    m_order.remove(i);
    if (k < m_added)
        --m_added;
    emit upNextChanged();
}

void Player::clearUpNext()
{
    if (m_pos < 0)
        return;
    m_order.resize(m_pos + 1);
    m_added = 0;
    emit upNextChanged();
}

void Player::playFromUpNext(int k)
{
    const int i = m_pos + 1 + k;
    if (m_pos < 0 || i >= m_order.size())
        return;
    m_order.remove(m_pos + 1, k);
    m_added = qMax(0, m_added - k);
    load(m_pos + 1, true);
}

void Player::load(int pos, bool start)
{
    if (pos < 0 || pos >= m_order.size())
        return;
    if (pos == m_pos + 1 && m_added > 0)
        --m_added;
    else if (pos != m_pos)
        m_added = 0;
    m_pos = pos;
    m_current = m_queue[m_order[pos]];
    m_counted = false;
    m_recovering = false;
    m_error.clear();
    const Track *t = Library::instance().track(m_current);
    if (t && t->isRemote()) {
        m_player->stop();
        m_player->setSource(QUrl());
        m_remote = true;
        m_seenRemote = false;
        m_remotePos = 0;
        m_remoteDur = t->duration;
        m_remotePlaying = start;
        Cider::instance().play(*t);
        emit currentChanged(m_current);
        emit stateChanged(start);
        emit durationChanged(m_remoteDur);
        emit positionChanged(0);
        return;
    }
    if (m_remote)
        Cider::instance().pause();
    m_remote = false;
    m_player->setSource(t ? QUrl::fromLocalFile(t->path) : QUrl());
    if (start)
        m_player->play();
    emit currentChanged(m_current);
}

void Player::remoteUpdate()
{
    if (!m_remote || !m_current)
        return;
    const Track *t = Library::instance().track(m_current);
    const Cider::NowPlaying &n = Cider::instance().nowPlaying();
    if (!t)
        return;
    const bool ours = !n.id.isEmpty()
                      && (n.id == t->remoteId || (!t->catalogId.isEmpty() && (n.id == t->catalogId || n.catalogId == t->catalogId)));
    if (ours) {
        const bool ending = m_seenRemote && !n.playing && m_remoteDur > 0 && m_remotePos >= m_remoteDur - 2500;
        m_seenRemote = true;
        m_remotePos = n.position;
        if (n.duration > 0)
            m_remoteDur = n.duration;
        if (m_remotePlaying != n.playing) {
            m_remotePlaying = n.playing;
            emit stateChanged(n.playing);
        }
        emit durationChanged(m_remoteDur);
        emit positionChanged(m_remotePos);
        if (!m_counted && m_remoteDur > 0 && m_remotePos > m_remoteDur * 0.9) {
            m_counted = true;
            Library::instance().played(m_current);
        }
        if (ending)
            finished();
    } else if (m_seenRemote && !n.id.isEmpty()) {
        finished();
    }
}

void Player::playPause()
{
    if (m_current == 0)
        return;
    if (m_remote) {
        Cider::instance().playPause();
        m_remotePlaying = !m_remotePlaying;
        emit stateChanged(m_remotePlaying);
        return;
    }
    if (m_player->playbackState() == QMediaPlayer::PlayingState)
        m_player->pause();
    else
        m_player->play();
}

void Player::stop()
{
    if (m_remote)
        Cider::instance().pause();
    m_remote = false;
    m_player->stop();
    m_queue.clear();
    m_order.clear();
    m_pos = -1;
    m_added = 0;
    m_current = 0;
    emit currentChanged(0);
    emit upNextChanged();
}

int Player::nextIndex(int dir) const
{
    if (m_order.isEmpty())
        return -1;
    const int n = m_pos + dir;
    if (n >= 0 && n < m_order.size())
        return n;
    if (m_repeat == RepeatAll)
        return (n + int(m_order.size())) % int(m_order.size());
    return -1;
}

void Player::next()
{
    if (m_current && !m_counted && position() > 2000)
        Library::instance().skipped(m_current);
    const int n = nextIndex(1);
    if (n < 0) {
        stop();
        return;
    }
    load(n, true);
}

void Player::previous()
{
    if (position() > 3000 || nextIndex(-1) < 0) {
        seek(0);
        return;
    }
    load(nextIndex(-1), true);
}

void Player::finished()
{
    if (m_repeat == RepeatOne) {
        m_counted = false;
        if (m_remote) {
            load(m_pos, true);
            return;
        }
        m_player->setPosition(0);
        m_player->play();
        return;
    }
    if (!m_counted) {
        m_counted = true;
        Library::instance().played(m_current);
    }
    const int n = nextIndex(1);
    if (n < 0) {
        stop();
        return;
    }
    if (n == 0 && m_shuffle)
        reshuffle();
    load(n, true);
}

void Player::seek(qint64 ms)
{
    if (m_remote) {
        Cider::instance().seek(ms);
        m_remotePos = ms;
        emit positionChanged(ms);
        return;
    }
    m_player->setPosition(ms);
}

void Player::setVolume(float v)
{
    m_audio->setVolume(qBound(0.f, v, 1.f));
    if (Cider::instance().isConnected())
        Cider::instance().setVolume(m_audio->volume());
    QSettings().setValue(QStringLiteral("Volume"), m_audio->volume());
    emit volumeChanged(m_audio->volume());
}

float Player::volume() const
{
    return m_audio->volume();
}

void Player::setShuffle(bool on)
{
    m_shuffle = on;
    QSettings().setValue(QStringLiteral("Shuffle"), on);
    if (!m_queue.isEmpty()) {
        const int cur = m_pos >= 0 ? m_order[m_pos] : 0;
        reshuffle();
        const int at = int(m_order.indexOf(cur));
        if (on)
            std::swap(m_order[0], m_order[at]), m_pos = 0;
        else
            m_pos = at;
    }
    emit modesChanged();
}

void Player::setRepeat(Repeat r)
{
    m_repeat = r;
    QSettings().setValue(QStringLiteral("Repeat"), int(r));
    emit modesChanged();
}

bool Player::isPlaying() const
{
    if (m_remote)
        return m_remotePlaying;
    return m_player->playbackState() == QMediaPlayer::PlayingState;
}

qint64 Player::position() const
{
    if (m_remote)
        return m_remotePos;
    return m_player->position();
}

qint64 Player::duration() const
{
    if (m_remote)
        return m_remoteDur;
    const qint64 d = m_player->duration();
    if (d > 0)
        return d;
    const Track *t = Library::instance().track(m_current);
    return t ? t->duration : 0;
}
