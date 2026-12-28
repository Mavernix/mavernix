#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QTime>

struct Palette {
    bool dark = false;
    QColor windowLine;
    QColor barTop, barBottom, barLine, barHighlight, barTopInactive, barBottomInactive, title, titleInactive;
    QColor btnTop, btnBottom, btnBorder, btnGlyph, btnPressedTop, btnPressedBottom;
    QColor fieldFill, fieldBorder, fieldText, fieldPlaceholder;
    QColor listBg, listLine, listName, listPreview, listTime, listSelTop, listSelBottom, listSelLine, listSelText, listSelTime;
    QColor listHeader, unreadDot, badge;
    QColor chatTop, chatBottom, chatInfo, chatName;
    QColor composerBg, composerLine;
    QColor ownTop, ownBottom, ownBorder, ownText;
    QColor otherTop, otherBottom, otherBorder, otherText;
    QColor link, mentionBg, mentionText, codeBg, quoteBar, spoiler;
    QColor reactionBg, reactionBorder, reactionMineBg, reactionMineBorder, reactionText;
    QColor embedBg, embedBorder, embedTitle, embedText;
    QColor failed;
    QColor divider;
};

class Style : public QObject {
    Q_OBJECT
public:
    enum Mode { Auto, Light, Dark };
    enum BubbleColors { ByPerson, ByRole, Classic };

    static Style &instance();
    static const Palette &c() { return instance().m_p; }
    static bool dark() { return instance().m_p.dark; }
    static bool plain();
    static QString themeDirectory();
    static QString assetPath(const QString &relative);
    static QString appDisplayName(const QString &appId, const QString &plainFallback);
    static QFont font(qreal px, bool bold = false);
    static QString family() { return instance().m_family; }
    static QString timeText(const QTime &t);

    Mode mode() const { return m_mode; }
    void setMode(Mode m, bool persist = true);
    BubbleColors bubbleColors() const { return m_bubbles; }
    void setBubbleColors(BubbleColors b);
    int textSize() const { return m_textPx; }
    void setTextSize(int px);

    struct Bubble {
        QColor top, bottom, border, text;
    };
    Bubble bubbleFor(const QString &userId, int roleColor) const;
    Bubble ownBubble() const;
    static QColor nameColor(const QString &userId, int roleColor);

    QString menuStyleSheet() const;
    QString styleSheet() const;

signals:
    void changed();

private:
    Style();
    void apply(bool dark);
    Palette m_p;
    Mode m_mode = Auto;
    BubbleColors m_bubbles = ByPerson;
    int m_textPx = 13;
    QString m_family;
};
