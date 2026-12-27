#pragma once

#include <QAbstractScrollArea>
#include <QSet>
#include <QTimer>

class Segmented;

class Sidebar : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum Mode { DMs, Servers, Channels };

    explicit Sidebar(QWidget *parent = nullptr);
    Mode mode() const { return m_mode; }
    void setMode(Mode m);
    void openGuild(const QString &guildId);
    QString guildId() const { return m_guild; }
    void setCurrentChannel(const QString &id);
    void setFilter(const QString &text);
    void selectNext(int delta);
    void activateFirstMatch();
    Segmented *switcher() const { return m_switch; }

signals:
    void channelActivated(const QString &channelId);
    void modeChanged(Mode m);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void scrollContentsBy(int, int) override { viewport()->update(); }
    bool viewportEvent(QEvent *e) override;

private:
    enum Kind { Conversation, Guild, FolderHeader, Category, ChannelRow, BackRow };
    struct Row {
        Kind kind;
        QString id;
        int y = 0, h = 0;
        QString label;
    };
    void rebuild();
    void relayout();
    int rowAt(int y) const;
    void paintRow(QPainter &p, const Row &r, int y, bool selected);
    QString preview(const QString &channelId) const;
    QString timeLabel(const QString &channelId) const;
    void queuePrefetch(const QString &channelId);
    void updateDots();

    Segmented *m_switch;
    Mode m_mode = DMs;
    QString m_guild;
    QString m_current;
    QString m_filter;
    QVector<Row> m_rows;
    int m_contentH = 0;
    int m_hover = -1;
    int m_headerH = 34;
    QTimer m_rebuild, m_prefetch;
    QStringList m_prefetchQueue;
    QSet<QString> m_prefetched;
};
