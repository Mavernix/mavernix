#pragma once

#include "Glyphs.h"
#include "Theme.h"

#include <QIcon>
#include <QPointer>
#include <QVector>
#include <QWidget>

class QLineEdit;
class QImage;
class QMargins;
class QRect;

namespace Frame {
bool ownShadow();
QMargins shadowMargins();
QImage makeShadow(int alpha);
void drawNinePatch(QPainter &p, const QRect &target, const QImage &src, const QMargins &b);
}
class QMenu;

class SegButton : public QWidget {
    Q_OBJECT
public:
    SegButton(const QVector<Glyph::Id> &glyphs, int segWidth, QWidget *parent = nullptr);
    void setExclusive(bool on) { m_exclusive = on; }
    void setSeparated(bool on);
    void setChecked(int seg);
    int checked() const { return m_checked; }
    void setSegmentEnabled(int seg, bool on);
    bool segmentEnabled(int seg) const { return m_enabled.value(seg); }
    void setMenu(QMenu *menu, bool showArrow = false);
    void setToolTips(const QStringList &tips);
    QSize sizeHint() const override;

signals:
    void clicked(int segment);
    void aboutToShowMenu();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    bool event(QEvent *e) override;

private:
    int segmentAt(int x) const;
    QVector<Glyph::Id> m_glyphs;
    QVector<bool> m_enabled;
    QStringList m_tips;
    int m_segWidth;
    int m_checked = -1;
    int m_pressed = -1;
    bool m_exclusive = false;
    bool m_separated = false;
    bool m_arrow = false;
    QPointer<QMenu> m_menu;
};

class SearchField : public QWidget {
    Q_OBJECT
public:
    explicit SearchField(QWidget *parent = nullptr);
    QLineEdit *edit() const { return m_edit; }
    QString text() const;
    void clear();
    void focusField();

signals:
    void textEdited(const QString &text);
    void returnPressed();
    void cleared();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QRectF fieldRect() const;
    QLineEdit *m_edit;
};

class TitleToolbar : public QWidget {
    Q_OBJECT
public:
    explicit TitleToolbar(QWidget *parent = nullptr);
    void setTitle(const QString &title, const QIcon &icon);
    void setProxyPath(const QString &path);
    void setTabsVisible(bool visible);
    void setSystemTitleBar(bool system);
    void setSquareCorners(bool square);
    int gradientHeight() const { return m_titleHeight + (m_barHidden ? 0 : 33); }
    void setToolbarVisible(bool visible);
    bool toolbarVisible() const { return !m_barHidden; }

    SegButton *nav, *view, *arrange, *share, *tags, *quickLook, *action, *newItem;
    SearchField *search;

signals:
    void closeClicked();
    void minimizeClicked();
    void zoomClicked();
    void fullscreenClicked();
    void titlePathMenuRequested(const QPoint &globalPos);
    void toolbarContextMenuRequested(const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    void relayout();
    int lightAt(const QPoint &p) const;
    QRectF lightRect(int i) const { return QRectF(8 + i * 20, 4, 12, 12); }
    QRectF fullscreenRect() const
    {
        return Theme::snowLeopard() ? QRectF(width() - 31, 3, 26, 16) : QRectF(width() - 20, 1, 16, 16);
    }

    QString m_title;
    QIcon m_icon;
    QString m_proxyPath;
    QRect m_titleRect;
    QRect m_iconRect;
    bool m_tabs = false;
    bool m_system = false;
    bool m_barHidden = false;
    bool m_square = false;
    int m_titleHeight = 22;
    bool m_hoverLights = false;
    int m_pressedLight = -1;
    QPoint m_pressPos;
    bool m_dragArmed = false;
    bool m_proxyDragArmed = false;
};

class TabBar : public QWidget {
    Q_OBJECT
public:
    explicit TabBar(QWidget *parent = nullptr);
    void setTabs(const QStringList &titles, int current);

signals:
    void tabClicked(int index);
    void tabClosed(int index);
    void newTabClicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QRect tabRect(int i) const;
    QRect closeRect(int i) const;
    int tabAt(const QPoint &p) const;
    QStringList m_titles;
    int m_current = 0;
    int m_hover = -1;
};

class PathBar : public QWidget {
    Q_OBJECT
public:
    explicit PathBar(QWidget *parent = nullptr);
    void setPath(const QString &path);
    void setLabel(const QString &text, const QIcon &icon);

signals:
    void pathClicked(const QString &path);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    struct Crumb {
        QString path, name;
        QIcon icon;
        QRect rect;
    };
    void layoutCrumbs();
    QVector<Crumb> m_crumbs;
};

class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget *parent = nullptr);
    void setText(const QString &text);
    void setSliderVisible(bool visible);
    void setSliderValue(int px);
    void setSquareCorners(bool square);
    void setTextClickable(bool on);

signals:
    void sliderMoved(int px);
    void textClicked(const QPoint &tip);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    QRect trackRect() const;
    void setFromX(int x);
    QRect textBounds() const;
    QString m_text;
    bool m_clickable = false;
    bool m_slider = false;
    bool m_square = false;
    int m_value = 64;
    bool m_dragging = false;
    QPoint m_pressPos;
    bool m_dragArmed = false;
};

class ScopeBar : public QWidget {
    Q_OBJECT
public:
    explicit ScopeBar(QWidget *parent = nullptr);
    void setScopes(const QStringList &scopes, int current);
    int current() const { return m_current; }

signals:
    void scopeChanged(int index);
    void saveClicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    QRect saveRect() const;
    QStringList m_scopes;
    QVector<QRect> m_rects;
    int m_current = 0;
    bool m_savePressed = false;
};

bool startWindowMoveIfDragged(QWidget *w, const QPoint &pressPos, const QPoint &pos, bool &armed);
