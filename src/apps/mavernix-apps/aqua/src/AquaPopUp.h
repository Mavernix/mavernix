#pragma once

#include <QPointer>
#include <functional>
#include <QColor>
#include <QRectF>
#include <QStringList>
#include <QWidget>

class QMenu;
class QPainter;

namespace Aqua {
class PopUp : public QWidget {
    Q_OBJECT
public:
    enum Size { Regular, Small, Mini };
    explicit PopUp(QWidget *parent = nullptr, Size size = Regular);

    void setItems(const QStringList &items);
    void addItem(const QString &text, const QVariant &data = QVariant());
    void addSeparator();
    void clear();
    int count() const { return m_items.size(); }
    void setCurrentIndex(int i);
    int currentIndex() const { return m_current; }
    QString currentText() const;
    QString itemText(int i) const { return i >= 0 && i < m_items.size() ? m_items[i].text : QString(); }
    QVariant currentData() const;
    int findData(const QVariant &data) const;
    int findText(const QString &text) const;
    void setItemEnabled(int i, bool on);

    void setPullDown(const QString &title, QMenu *menu);
    using Glyph = std::function<void(QPainter &, const QRectF &, const QColor &)>;
    void setTitleGlyph(const Glyph &glyph) { m_titleGlyph = glyph; update(); }
    void setTextured(bool on) { m_textured = on; update(); }
    void setMinimumTextWidth(int w) { m_minText = w; updateGeometry(); }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    void activated(int index);
    void currentIndexChanged(int index);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    struct Item {
        QString text;
        QVariant data;
        bool separator = false;
        bool enabled = true;
    };
    void showMenu();
    int fontPx() const;
    int barHeight() const;

    QVector<Item> m_items;
    int m_current = -1;
    Size m_size;
    QString m_pullTitle;
    QPointer<QMenu> m_pullMenu;
    Glyph m_titleGlyph;
    bool m_pressed = false;
    bool m_textured = false;
    int m_minText = 0;
};
}
