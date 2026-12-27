#pragma once

#include <QTextOption>

#include <QPointer>
#include <QTextBlockFormat>
#include <QWidget>
#include "AquaTheme.h"

class QMenu;
class QTextEdit;
class QComboBox;
class QFontComboBox;
class ColorWell;
namespace Aqua {
class PopUp;
class Segmented;
}

class Ruler : public QWidget {
    Q_OBJECT
public:
    explicit Ruler(QTextEdit *editor, QWidget *parent = nullptr);
    ~Ruler() override;
    void refresh();
    void setVisible(bool visible) override;
    QWidget *formatBar() const { return m_formatBar; }
    QTextBlockFormat currentRuler() const;
    void applyRuler(const QTextBlockFormat &f);
    static qreal pxPerPt();

signals:
    void listRequested(int style);
    void spacingOtherRequested();
    void shownChanged(bool shown);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    enum Marker { None, LeftIndent, FirstLine, RightIndent, TabStop };
    qreal originX() const;
    qreal textWidth() const;
    int stripTop() const { return m_formatBar ? 0 : 25; }
    int rulerBase() const { return stripTop() + (Aqua::Theme::mojave() ? 15 : 13); }
    Marker markerAt(const QPoint &p, int *tabIndex) const;
    void mergeBlock(const std::function<void(QTextBlockFormat &)> &fn);

    QTextEdit *m_editor;
    Aqua::PopUp *m_styles;
    Aqua::Segmented *m_align;
    Aqua::Segmented *m_tabWell;
    QTextOption::TabType m_tabType = QTextOption::LeftTab;
    Aqua::PopUp *m_spacing;
    Aqua::PopUp *m_lists;
    QMenu *m_spacingMenu = nullptr;
    QMenu *m_listMenu = nullptr;
    Marker m_drag = None;
    int m_dragTab = -1;
    qreal m_dragX = 0;
    bool m_dragOff = false;
    QTextBlockFormat m_fmt;
    void buildFormatBar(class QHBoxLayout *row);
    void mergeChar(const std::function<void(QTextCharFormat &)> &fn);
    QFontComboBox *m_family = nullptr;
    QComboBox *m_face = nullptr, *m_size = nullptr;
    ColorWell *m_fg = nullptr, *m_bg = nullptr;
    Aqua::Segmented *m_bius = nullptr;
    bool m_updating = false;
    QPointer<QWidget> m_formatBar;
};
