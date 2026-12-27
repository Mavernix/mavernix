#pragma once

#include "Profiles.h"

#include <QHash>
#include <QPointer>
#include <QVector>
#include <QWidget>

#include <deque>

extern "C" {
#include <vterm.h>
}

class QScrollBar;
class QSocketNotifier;
class QTimer;

class TermView : public QWidget {
    Q_OBJECT
public:
    explicit TermView(const Profile &profile, QWidget *parent = nullptr);
    ~TermView() override;

    bool start(const QString &dir = QString(), const QString &command = QString());

    Profile profile() const { return m_profile; }
    void setProfile(const Profile &p);
    QString profileName() const { return m_profile.name; }

    int columns() const { return m_cols; }
    int rows() const { return m_rows; }
    QSize sizeForGrid(int cols, int rows) const;
    QSize sizeHint() const override { return sizeForGrid(m_profile.columns, m_profile.rows); }
    void setGrid(int cols, int rows);

    QString title() const;
    QString tabTitle() const;
    QString processName() const;
    QStringList processes() const;
    QString ttyName() const { return m_tty; }
    QString customTitle() const { return m_customTitle; }
    void setCustomTitle(const QString &t);
    QString workingDirectory() const;
    bool hasRunningProcesses() const;
    bool isFinished() const { return m_pid <= 0; }
    bool bellPending() const { return m_bellPending; }

    void copy();
    void paste();
    void pasteSelection();
    void selectAll();
    void clearScrollback();
    void reset(bool hard);
    void scrollToTop();
    void scrollToBottom();
    void scrollLines(int n);
    void scrollPages(int n);
    void zoomFont(int delta);
    bool hasSelection() const { return m_selStart != m_selEnd; }
    QString selectedText() const;
    QString allText() const;
    bool find(const QString &needle, bool backwards, bool caseSensitive);
    void sendText(const QString &text);

signals:
    void titleChanged();
    void finished(int exitCode, bool clean);
    void bell();
    void gridChanged(int cols, int rows);
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    bool focusNextPrevChild(bool) override { return false; }
    bool event(QEvent *e) override;

private:
    struct Cell {
        char32_t ch = 0;
        VTermColor fg, bg;
        quint16 attrs = 0;
        quint8 width = 1;
    };
    using Line = QVector<Cell>;

    static int cbDamage(VTermRect r, void *u);
    static int cbMoveRect(VTermRect d, VTermRect s, void *u);
    static int cbMoveCursor(VTermPos pos, VTermPos old, int visible, void *u);
    static int cbSetTermProp(VTermProp prop, VTermValue *val, void *u);
    static int cbBell(void *u);
    static int cbResize(int rows, int cols, void *u);
    static int cbPushLine(int cols, const VTermScreenCell *cells, void *u);
    static int cbPopLine(int cols, VTermScreenCell *cells, void *u);
    static int cbClear(void *u);
    static void cbOutput(const char *s, size_t len, void *u);

    static Cell fromVTerm(const VTermScreenCell &c);
    Line lineAt(qint64 abs) const;
    const Line &lineRef(qint64 abs) const;
    QRect cellPixelRect(int screenRow, int startCol, int endCol) const;
    qint64 firstAbs() const { return m_dropped; }
    qint64 screenAbs() const { return m_dropped + qint64(m_scrollback.size()); }
    qint64 topAbs() const { return screenAbs() - m_scroll; }
    QPoint cellAt(const QPoint &pos, bool clamp = true) const;
    QPair<qint64, int> absAt(const QPoint &pos) const;
    QColor resolve(const VTermColor &c, bool fg, bool bold) const;
    QColor readable(const QColor &fg, const QColor &bg) const;
    void readPty();
    void writePty(const QByteArray &data);
    void childExited();
    void updateScrollBar();
    void scheduleUpdate(const QRect &rect = QRect());
    void applyFont();
    void resizeGrid();
    void clearSelection();
    void selectWord(qint64 line, int col);
    void flashBell();
    bool mouseReporting() const;
    VTermModifier mods(Qt::KeyboardModifiers m) const;

    Profile m_profile;
    Profile m_shown;
    VTerm *m_vt = nullptr;
    VTermScreen *m_screen = nullptr;
    int m_rows = 24, m_cols = 80;
    int m_fd = -1;
    int m_pid = -1;
    QString m_tty;
    QString m_shellName;
    QSocketNotifier *m_notifier = nullptr;
    QScrollBar *m_bar;
    QTimer *m_blink, *m_paintTimer, *m_titleTimer;

    std::deque<Line> m_scrollback;
    qint64 m_dropped = 0;
    int m_scroll = 0;

    QFont m_font, m_boldFont;
    qreal m_cw = 7;
    int m_ch = 14, m_ascent = 11;
    int m_pad = 2;

    VTermPos m_cursor{0, 0};
    bool m_cursorVisible = true;
    bool m_cursorBlinkOn = true;
    bool m_appCursorBlink = false;
    int m_cursorShape = 0;
    bool m_altScreen = false;
    bool m_reverse = false;
    int m_mouseMode = VTERM_PROP_MOUSE_NONE;
    bool m_focused = false;
    QString m_vtTitle;
    QString m_customTitle;
    QString m_preedit;

    QPair<qint64, int> m_selStart{0, 0}, m_selEnd{0, 0}, m_selAnchor{0, 0};
    bool m_selecting = false;
    int m_selMode = 0;
    bool m_bellPending = false;
    qreal m_flash = 0;
    mutable QHash<quint64, QColor> m_contrastCache;
    mutable Line m_rowBuf;
    QRect m_dirtyRect;
    bool m_dirtyAll = true;
    int m_exitCode = 0;
    qint64 m_doubleAt = 0;
    qint64 m_doubleLine = -1;
};
