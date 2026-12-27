#pragma once

#include <QTimer>
#include <QWidget>
struct Track;
class QPainter;

class Transport : public QWidget {
    Q_OBJECT
public:
    explicit Transport(QWidget *parent = nullptr);
    void setPlaying(bool on);
    QSize sizeHint() const override;

signals:
    void previous();
    void playPause();
    void next();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    QRectF button(int i) const;
    int at(const QPointF &p) const;
    bool m_playing = false;
    int m_pressed = -1;
};

class VolumeSlider : public QWidget {
    Q_OBJECT
public:
    explicit VolumeSlider(QWidget *parent = nullptr);
    void setValue(float v);
    float value() const { return m_value; }
    QSize sizeHint() const override { return QSize(112, 40); }

signals:
    void changed(float v);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    QRectF track() const;
    void setFromX(qreal x);
    float m_value = 0.75f;
};

QImage itunesTemplate(const QString &name, const QColor &color);

class AirPlayButton : public QWidget {
    Q_OBJECT
public:
    explicit AirPlayButton(QWidget *parent = nullptr) : QWidget(parent) {}
    QSize sizeHint() const override { return QSize(21, 40); }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *) override { m_down = true; update(); }
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    bool m_down = false;
};

class Lcd : public QWidget {
    Q_OBJECT
public:
    explicit Lcd(QWidget *parent = nullptr);
    void setTrack(int id);
    void setPosition(qint64 ms);
    void setDuration(qint64 ms);
    void setImport(const QString &file, int done, int total);
    void setMessage(const QString &text);
    QSize sizeHint() const override { return QSize(440, 48); }
    QSize minimumSizeHint() const override { return QSize(260, 48); }

signals:
    void seek(qint64 ms);
    void clicked();
    void upNextClicked(const QPoint &globalBelow);

protected:
    void paintIt11Track(QPainter &p, const QRectF &r, const Track &t);
    void paintMavericks(QPainter &p, const QRectF &r);
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    QRectF m_upNextHit;
    QRectF bar() const;
    QRectF rightTime() const;
    static QString time(qint64 ms);

    int m_track = 0;
    qint64 m_pos = 0, m_dur = 0;
    bool m_remaining = true;
    bool m_dragging = false;
    int m_line = 0;
    QTimer m_cycle;
    QString m_importFile, m_message;
    int m_importDone = 0, m_importTotal = 0;
};
