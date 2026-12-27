#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QWidget>

class FileJob;

class CopyProgress : public QWidget {
    Q_OBJECT
public:
    static void open(QWidget *window, const QPoint &tip);

    static QString timeLeft(qint64 seconds);
    static double speedOf(FileJob *job);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    explicit CopyProgress(QWidget *window);
    void refresh();
    void place();
    int jobHeight(FileJob *job) const;
    QRect stopRect(int top) const;

    QPoint m_tip;
    QTimer m_timer;
    QList<QPointer<FileJob>> m_jobs;
    int m_hoverStop = -1;
    int m_margin = 0;
    static QPointer<CopyProgress> s_open;
};
