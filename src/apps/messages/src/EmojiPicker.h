#pragma once

#include <QWidget>

class QLineEdit;

class EmojiPicker : public QWidget {
    Q_OBJECT
public:
    struct Pick {
        QString name;
        QString unicode;
        QString id;
        bool animated = false;
    };
    explicit EmojiPicker(const QString &guildId, QWidget *parent = nullptr);
    void popup(const QPoint &bottomCentre);
    static const QVector<QPair<QString, QString>> &unicodeList();
    static QString lookup(const QString &shortcode);

signals:
    void picked(const EmojiPicker::Pick &p);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    struct Cell {
        Pick pick;
        QString section;
    };
    void refilter();
    int cellAt(const QPoint &p) const;
    QRect gridRect() const { return QRect(8, 40, width() - 16, height() - 48); }
    QString m_guild;
    QVector<Cell> m_all, m_shown;
    QLineEdit *m_search;
    int m_scroll = 0;
    int m_hover = -1;
    int m_contentH = 0;
};
