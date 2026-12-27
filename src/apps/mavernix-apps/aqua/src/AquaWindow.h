#pragma once

#include <QIcon>
#include <QImage>
#include <QPointer>
#include <QWidget>
#include <functional>

class QHBoxLayout;
class QMenu;
class QMenuBar;
class QVariantAnimation;
class QVBoxLayout;
class QObject;

class QTimer;

namespace Aqua {
class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    QString title() const { return m_title; }
    void setProxyIcon(const QIcon &icon);
    void setDocumentEdited(bool edited);
    void setButtonsEnabled(bool close, bool minimise, bool zoom);
    void setUtility(bool on);

    QHBoxLayout *toolbarLayout() const { return m_toolLayout; }
    QWidget *toolbar() const { return m_toolbar; }
    void setToolbarVisible(bool visible);
    bool toolbarVisible() const;
    void setUnified(bool on);
    void setSquareCorners(bool square);
    void setVerticalLights(bool on);
    void setFullScreenCorner(bool on) { m_fsCorner = on; update(); }
    void setMiniPlayerButton(bool on) { m_mini = on; update(); }
    QRectF miniRect() const;
    int titleHeight() const { return m_vertical || m_compact ? 0 : m_utility ? 16 : 22; }
    void setCompact(bool on);
    void setCompactLightsTop(bool on) { m_compactTop = on; relayout(); }
    using Background = std::function<void(QPainter &, const QRectF &, bool active)>;
    void setBackground(const Background &paint, const QColor &text = QColor());
    bool isCompact() const { return m_compact; }
    void setBoldTitle(bool on) { m_boldTitle = on; update(); }

signals:
    void closeClicked();
    void minimiseClicked();
    void zoomClicked();
    void toolbarToggled(bool visible);
    void fullscreenClicked();
    void miniPlayerClicked();
    void proxyIconDragged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    bool event(QEvent *e) override;

private:
    QRectF lightRect(int i) const;
    QRectF pillRect() const;
    bool hasCornerButton() const;
    int lightAt(const QPoint &p) const;
    void relayout();

    QString m_title;
    QIcon m_proxy;
    bool m_edited = false;
    bool m_enabled[3] = {true, true, true};
    bool m_utility = false;
    bool m_unified = true;
    bool m_square = false;
    bool m_vertical = false;
    bool m_compact = false;
    bool m_compactTop = false;
    bool m_boldTitle = false;
    Background m_background;
    QColor m_backgroundText;
    bool m_hoverLights = false;
    QTimer *m_hoverPoll = nullptr;
    bool overLights(const QPoint &pos) const;
    void updateHover();
    int m_pressed = -1;
    bool m_fsCorner = false;
    bool m_mini = false;
    QPoint m_pressPos;
    bool m_dragArmed = false;
    QWidget *m_toolbar;
    QHBoxLayout *m_toolLayout;
};

class BottomBar : public QWidget {
    Q_OBJECT
public:
    explicit BottomBar(QWidget *parent = nullptr, int height = 22);
    QHBoxLayout *layout() const { return m_layout; }
    void setText(const QString &text);
    void setSquareCorners(bool) {}
    void setColors(const QColor &top, const QColor &bottom, const QColor &line)
    {
        m_top = top, m_bottom = bottom, m_line = line;
        update();
    }

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    QColor m_top, m_bottom, m_line;
    QHBoxLayout *m_layout;
    QString m_text;
    QPoint m_pressPos;
    bool m_dragArmed = false;
};

bool setSurfaceMargins(QWidget *w, const QMargins &m);

class Window : public QWidget {
    Q_OBJECT
public:
    explicit Window(QWidget *parent = nullptr);
    ~Window() override;

    void setCentralWidget(QWidget *w);
    QWidget *centralWidget() const { return m_central; }
    TitleBar *titleBar() const { return m_title; }
    BottomBar *bottomBar(int height = 22);
    QMenuBar *menuBar() const { return m_menuBar; }
    void publishMenus();

    void setTitle(const QString &title);
    void setProxyIcon(const QIcon &icon);
    void setDocumentEdited(bool edited);
    QRect frameRect() const;
    void saveFrame(const QString &key) const;
    bool restoreFrame(const QString &key, const QSize &fallback);
    void zoom();

protected:
    void paintEvent(QPaintEvent *e) override;
    void changeEvent(QEvent *e) override;
    void releaseTitle();
    void showEvent(QShowEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void leaveEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    Qt::Edges edgesAt(const QPoint &p) const;
    void updateMargins();
    void applySurfaceMargins(bool keepSize);
    void setFullscreenTitleShown(bool shown, int panelHeight, int durationMs, const QString &curve);
    void sendFullscreenTitlebarHover(bool hovered);
    void registerMenus();
    void setMenusOnShell(bool on);

    QWidget *m_frame;
    QVBoxLayout *m_frameLayout;
    TitleBar *m_title;
    QWidget *m_central = nullptr;
    BottomBar *m_bottom = nullptr;
    QMenuBar *m_menuBar;
    bool m_shadowOn;
    QImage m_shadow;
    bool m_shadowActive = false;
    QString m_menuPath;
    QObject *m_menuExport = nullptr;
    QObject *m_registrarWatch = nullptr;
    bool m_menuOnShell = false;
    bool m_minimized = false;
    bool m_titleHeld = false;
    QString m_heldTitle;
#ifdef HAVE_DBUS
private slots:
    void onFullscreenBarChanged(const QString &output, bool shown, int panelHeight, int durationMs, const QString &curve);
#endif

private:
    QMargins m_surfaceMargins;
    bool m_surfaceSet = false;
    bool m_titleHiddenForFs = false;
    bool m_fsBarShown = false;
    bool m_fsPendingHide = false;
    bool m_fsHoverSent = false;
    int m_fsPanelHeight = 24;
    int m_fsDurationMs = 220;
    QString m_fsCurve = QStringLiteral("ease-in-out");
    QVariantAnimation *m_fsAnim = nullptr;
};

class Panel : public Window {
    Q_OBJECT
public:
    explicit Panel(QWidget *parent = nullptr, bool utility = false);
};
}
