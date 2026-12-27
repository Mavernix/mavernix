#pragma once

#include <QWidget>

class Controller : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal fade READ fade WRITE setFade)
public:
    enum Style { Glossy, Vibrant };
    explicit Controller(QWidget *parent);

    void setStyle(Style s);
    Style style() const { return m_style; }
    QSize sizeHint() const override;

    void setPlaying(bool playing);
    void setPosition(double seconds);
    void setDuration(double seconds);
    void setVolume(double volume, bool muted);
    void setHasAudio(bool on);
    void setSpeed(double speed);
    void setFullScreen(bool on);
    void setAudioOnly(bool on);
    bool dragging() const { return m_drag != None; }

    qreal fade() const { return m_fade; }
    void setFade(qreal f);

signals:
    void playPause();
    void rewind();
    void fastForward();
    void stepBack();
    void stepForward();
    void share(const QPoint &global);
    void fullScreen();
    void muteToggled();
    void seekTo(double seconds, bool final);
    void volumeTo(double volume);
    void moved(const QPoint &topLeft);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    enum Part { None, Speaker, Volume, SpeakerMax, Rewind, Play, Forward, Share, Full, Track, Remaining, Body };
    QRectF partRect(Part p) const;
    Part partAt(const QPointF &pos) const;
    QRectF trackRect() const;
    double timeAt(qreal x) const;
    void paintGlyph(QPainter &p, Part part, const QRectF &r, bool pressed) const;
    QString timeText(double s, bool negative) const;

    Style m_style = Glossy;
    bool m_playing = false;
    double m_pos = 0, m_dur = 0, m_scrub = -1;
    double m_volume = 100;
    bool m_muted = false;
    bool m_hasAudio = true;
    bool m_full = false;
    bool m_audioOnly = false;
    bool m_showRemaining = true;
    double m_speed = 1;
    qreal m_fade = 1;
    Part m_pressed = None;
    Part m_drag = None;
    QPoint m_dragOffset;
    bool m_alt = false;
};
