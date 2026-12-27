#pragma once

#include "Types.h"

#include <QAbstractScrollArea>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <memory>

class QTextDocument;

class ChatView : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit ChatView(QWidget *parent = nullptr);
    ~ChatView() override;
    void setChannel(const QString &channelId);
    QString channel() const { return m_channel; }
    void jumpTo(const QString &messageId);
    void scrollToBottom();
    QString lastOwnMessage() const;

signals:
    void replyRequested(const QString &messageId);
    void editRequested(const QString &messageId);
    void userClicked(const QString &userId, const QPoint &globalPos);
    void channelClicked(const QString &channelId);
    void threadRequested(const QString &messageId);
    void imageOpened(const QString &url, const QString &original);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    bool viewportEvent(QEvent *) override;
    void scrollContentsBy(int, int) override;
    void showEvent(QShowEvent *) override;

private:
    struct Doc;
    struct Part {
        enum Type { Image, File, Embed, Sticker } type = Image;
        QRect rect;
        QString url, open, label, sub;
        int w = 0, h = 0;
        bool spoiler = false, play = false, gif = false;
        std::shared_ptr<Doc> doc;
        QRect docRect, thumbRect, imageRect;
        QString thumb, image;
        QColor bar;
        int index = 0;
    };
    struct Item {
        enum Kind { Header, Msg, System, Typing, Divider, Loading } kind = Msg;
        QString id, authorId, text;
        int y = 0, h = 0;
        bool own = false, showName = false;
        QRect bubble, textRect, avatar, nameRect, replyRect, footerRect, failRect;
        QString footer, replyText;
        std::shared_ptr<Doc> doc;
        QVector<Part> parts;
        QVector<QPair<QRect, Reaction>> reactions;
        QColor nameColor;
    };

    void rebuild(bool keepBottom, bool keepAnchor);
    void layoutItems();
    void layoutItem(Item &it, int width);
    std::shared_ptr<Doc> docFor(const Message &m, const QColor &text);
    std::shared_ptr<Doc> embedDoc(const Message &m, int index, const Embed &e);
    void paintItem(QPainter &p, const Item &it, int y);
    void paintBubble(QPainter &p, const QRectF &r, bool own, const QColor &top, const QColor &bottom, const QColor &border, bool tail);
    void paintImage(QPainter &p, const QRect &r, const QString &url, bool spoiler, bool revealed, qreal radius);
    int itemAt(int contentY) const;
    const Message *messageFor(const Item &it) const;
    QString anchorAt(const Item &it, const QPoint &local) const;
    void handleClick(const Item &it, const QPoint &local, const QPoint &global);
    void maybeLoadOlder();
    void maybeAck();
    QString dateHeader(const QDateTime &t) const;
    void saveImage(const QString &url);
    void docImageLoaded(const QString &url);

    QString m_channel;
    QVector<Item> m_items;
    QHash<QString, std::shared_ptr<Doc>> m_docs;
    QSet<QString> m_revealed;
    QString m_divider;
    int m_contentH = 0;
    int m_lastWidth = 0;
    bool m_loadingOlder = false;
    bool m_stick = true;
    QString m_flash;
    qint64 m_flashUntil = 0;
    QString m_pendingJump;
    QTimer m_relayout, m_typingAnim, m_ack, m_flashTimer;
    int m_typingPhase = 0;
    QString m_pressAnchor;
    int m_pressItem = -1;
};
