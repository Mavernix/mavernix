#pragma once

#include <QIcon>
#include <QMenu>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QMouseEvent>
#include <QTreeView>
#include <QVector>
#include <QWidget>
#include <functional>

class QLineEdit;
class QMenu;
class QStandardItemModel;
class QStandardItem;
class QLabel;
class QVBoxLayout;

namespace Aqua {
class ToolItem : public QWidget {
    Q_OBJECT
public:
    ToolItem(const QIcon &icon, const QString &label, QWidget *parent = nullptr);
    ToolItem(QWidget *control, const QString &label, QWidget *parent = nullptr);
    void setCheckable(bool on) { m_checkable = on; }
    void setChecked(bool on);
    bool isChecked() const { return m_checked; }
    void setIcon(const QIcon &icon);
    void setLabel(const QString &label);
    void setSegmentLabels(const QStringList &labels);
    void setMenu(QMenu *menu) { m_menu = menu; }
    QWidget *control() const { return m_control; }
    QSize sizeHint() const override;

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    QIcon m_icon;
    QString m_label;
    QStringList m_segLabels;
    QWidget *m_control = nullptr;
    QPointer<QMenu> m_menu;
    bool m_pressed = false;
    bool m_inside = false;
    bool m_checkable = false;
    bool m_checked = false;
};

class Segmented : public QWidget {
    Q_OBJECT
public:
    enum Mode { SelectOne, SelectAny, Momentary };
    enum Look { Textured, Rounded, SmallSquare, Capsule };
    using Glyph = std::function<void(QPainter &, const QRectF &, const QColor &)>;

    explicit Segmented(Mode mode = Momentary, Look look = Textured, QWidget *parent = nullptr);
    int addSegment(const QString &text, int width = 0);
    int addSegment(const Glyph &glyph, int width = 28);
    int addSegment(const QIcon &icon, int width = 28);
    void setSelected(int seg, bool on = true);
    bool isSelected(int seg) const;
    int selected() const;
    void setSegmentEnabled(int seg, bool on);
    void setSegmentToolTip(int seg, const QString &tip);
    void setSegmentMenu(int seg, QMenu *menu);
    void setTint(const QColor &tint) { m_tint = tint; update(); }
    void setLeather(bool on) { m_leather = on; updateGeometry(); update(); }
    void setSegmentIcon(int seg, const QIcon &icon);
    void setTextSize(int pt) { m_textSize = pt; update(); }
    int count() const { return m_segs.size(); }
    QRectF segmentRect(int i) const { return segRect(i); }
    Look look() const { return m_look; }
    QSize sizeHint() const override;

signals:
    void clicked(int seg);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    bool event(QEvent *e) override;

private:
    struct Seg {
        QString text;
        Glyph glyph;
        QIcon icon;
        int width = 0;
        bool on = false;
        bool enabled = true;
        QString tip;
        QPointer<QMenu> menu;
    };
    QRectF segRect(int i) const;
    int segAt(const QPoint &p) const;
    QVector<Seg> m_segs;
    Mode m_mode;
    Look m_look;
    QColor m_tint;
    bool m_leather = false;
    int m_textSize = 0;
    int m_pressed = -1;
    void paintLeather(QPainter &p);
};

class SearchField : public QWidget {
    Q_OBJECT
public:
    explicit SearchField(QWidget *parent = nullptr);
    QLineEdit *edit() const { return m_edit; }
    QString text() const;
    void setPlaceholder(const QString &text);
    void setMenu(QMenu *menu) { m_menu = menu; update(); }
    QSize sizeHint() const override
    {
        const int w = m_preferred > 0 ? m_preferred : minimumWidth() == maximumWidth() && maximumWidth() > 0 ? maximumWidth() : 180;
        return QSize(w, 22);
    }
    void setPreferredWidth(int width)
    {
        m_preferred = width;
        setMinimumWidth(qMin(width, 110));
        setMaximumWidth(width);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        updateGeometry();
    }

signals:
    void textChanged(const QString &text);
    void returnPressed();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QLineEdit *m_edit;
    QPointer<QMenu> m_menu;
    int m_preferred = 0;
};

class GradientButton : public QWidget {
    Q_OBJECT
public:
    using Glyph = std::function<void(QPainter &, const QRectF &, const QColor &)>;
    GradientButton(const Glyph &glyph, QWidget *parent = nullptr);
    void setMenu(QMenu *menu) { m_menu = menu; }
    void setGlyph(const Glyph &glyph) { m_glyph = glyph; update(); }
    QSize sizeHint() const override { return QSize(m_menu ? 32 : 24, 22); }
    static Glyph plus();
    static Glyph minus();
    static Glyph gear();
    static Glyph check();

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    Glyph m_glyph;
    QPointer<QMenu> m_menu;
    bool m_pressed = false;
};

class SourceList : public QTreeView {
    Q_OBJECT
public:
    explicit SourceList(QWidget *parent = nullptr);
    QStandardItemModel *model() const { return m_model; }
    QStandardItem *addGroup(const QString &title);
    QStandardItem *addItem(QStandardItem *group, const QIcon &icon, const QString &text, const QVariant &data = QVariant());
    static constexpr int BadgeRole = Qt::UserRole + 100;

protected:
    void drawRow(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override;
    void mousePressEvent(QMouseEvent *e) override
    {
        if (!indexAt(e->pos()).isValid())
            return;
        QTreeView::mousePressEvent(e);
    }
public:
    void setBackground(const QColor &c) { m_bg = c; viewport()->update(); }
    void setPlainGroupTitles(bool on) { m_plainTitles = on; }
    void setGroupTitleColor(const QColor &c) { m_groupColor = c; }
    void setItemInset(int px) { m_itemInset = px; }
    void setSelectionColors(const QColor &line, const QColor &top, const QColor &bottom) { m_selLine = line, m_selTop = top, m_selBottom = bottom; }
    void setIconGap(int px) { m_iconGap = px; }
    void setItemHeight(int px) { m_itemHeight = px; }
    int itemHeight() const { return m_itemHeight; }
    void setIconSize(int px) { m_iconSize = px; }
    void setFontSize(int px) { m_fontPx = px; }
    void setFlatSelection(const QColor &fill, const QColor &text = QColor(0, 0, 0)) { m_flatSel = fill, m_flatText = text; }
    void setGroupTitleX(int px) { m_titleX = px; }
    void setGroupHeights(int first, int other) { m_groupFirst = first, m_groupOther = other; }
    int groupHeight(bool first) const { return first ? m_groupFirst : m_groupOther; }
    void setSelectionText(const QColor &c) { m_selText = c; viewport()->update(); }
protected:
    QColor m_bg, m_selText;
    bool m_plainTitles = false;
    QColor m_groupColor, m_selLine, m_selTop, m_selBottom;
    int m_itemInset = 14;
    int m_iconGap = 21;
    int m_itemHeight = 20;
    int m_iconSize = 16, m_fontPx = 12, m_titleX = 10, m_groupFirst = 24, m_groupOther = 30;
    QColor m_flatSel, m_flatText;
    void paintEvent(QPaintEvent *e) override;
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}

private:
    QStandardItemModel *m_model;
};

class Sheet : public QWidget {
    Q_OBJECT
public:
    explicit Sheet(QWidget *window);
    QVBoxLayout *contentLayout() const { return m_layout; }
    int exec();
    void done(int result);

protected:
    void paintEvent(QPaintEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void place();
    QVBoxLayout *m_layout;
    QWidget *m_shade;
    int m_result = 0;
    bool m_done = false;
};

int alert(QWidget *window, const QString &message, const QString &info, const QStringList &buttons,
          int cancelIndex = -1, const QIcon &icon = QIcon());

void showAbout(const QString &name, const QString &version, const QIcon &icon, const QString &copyright);

QIcon appIcon(const QStringList &names, const QIcon &fallback = QIcon());
}
