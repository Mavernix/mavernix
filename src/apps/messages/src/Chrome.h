#pragma once

#include <QIcon>
#include <QWidget>

class QLineEdit;

namespace Glyphs {
enum Id { Compose, Search, Clear, Smiley, Camera, Pin, People, Back, Hash, Speaker, Thread, Megaphone, Forum, Lock, Paperclip, Reply, Plus, Gear, Folder, At };
void paint(QPainter &p, Id id, const QRectF &box, const QColor &color);
enum Light { Close, Minimize, Zoom };
void trafficLight(QPainter &p, const QRectF &r, Light which, bool active, bool symbol, bool pressed,
                  bool disabled = false);
void statusDot(QPainter &p, const QPointF &c, qreal r, const QString &status, const QColor &ring);
}

namespace Frame {
int shadowMargin();
void paintShadow(QPainter &p, const QRect &window, int radius);
}

class ToolButton : public QWidget {
    Q_OBJECT
public:
    ToolButton(Glyphs::Id glyph, QWidget *parent = nullptr);
    void setChecked(bool on);
    bool isChecked() const { return m_checked; }
    void setCheckable(bool on) { m_checkable = on; }
    QSize sizeHint() const override { return QSize(30, 22); }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    Glyphs::Id m_glyph;
    bool m_pressed = false, m_checked = false, m_checkable = false;
};

class SearchField : public QWidget {
    Q_OBJECT
public:
    explicit SearchField(QWidget *parent = nullptr);
    QLineEdit *edit() const { return m_edit; }
    QString text() const;
    void clear();
    void setPlaceholder(const QString &t);

signals:
    void textChanged(const QString &);
    void returnPressed();
    void escapePressed();
    void downPressed();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QLineEdit *m_edit;
};

class Segmented : public QWidget {
    Q_OBJECT
public:
    Segmented(const QStringList &labels, QWidget *parent = nullptr);
    void setCurrent(int i);
    int current() const { return m_current; }
    void setDot(int i, bool on);
    QSize sizeHint() const override;

signals:
    void currentChanged(int);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;

private:
    QRectF segRect(int i) const;
    QStringList m_labels;
    QVector<bool> m_dots;
    int m_current = 0;
};

class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget *parent = nullptr);
    void setTitle(const QString &t);
    void setSidebarWidth(int w);
    void setRecipient(const QString &label, const QString &text);
    void setSystemFrame(bool on);
    void setRounded(bool on) { m_rounded = on; update(); }

    ToolButton *compose, *pins, *details;
    SearchField *search;

signals:
    void closeClicked();
    void minimizeClicked();
    void zoomClicked();
    void fullscreenClicked();
    void contextMenuAt(const QPoint &global);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    void relayout();
    int lightAt(const QPoint &p) const;
    QRectF lightRect(int i) const { return QRectF(8 + i * 20, 5, 12, 12); }
    QString m_title, m_toLabel, m_toText;
    int m_sidebar = 220;
    int m_titleH = 22;
    bool m_system = false;
    bool m_rounded = true;
    bool m_hoverLights = false;
    int m_pressedLight = -1;
    QPoint m_pressPos;
    bool m_dragArmed = false;
};
