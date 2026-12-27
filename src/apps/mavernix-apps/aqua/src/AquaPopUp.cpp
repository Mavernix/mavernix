#include "AquaPopUp.h"
#include "AquaPaint.h"
#include "AquaTheme.h"

#include <QAction>
#include <QActionGroup>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QScreen>

namespace Aqua {
using namespace Paint;

PopUp::PopUp(QWidget *parent, Size size)
    : QWidget(parent)
    , m_size(size)
{
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

int PopUp::fontPx() const
{
    return m_size == Regular ? 13 : m_size == Small ? 11 : 9;
}

int PopUp::barHeight() const
{
    return m_size == Regular ? 22 : m_size == Small ? 19 : 16;
}

void PopUp::setItems(const QStringList &items)
{
    m_items.clear();
    for (const QString &t : items)
        addItem(t);
    if (m_current < 0 && !m_items.isEmpty())
        m_current = 0;
    updateGeometry();
    update();
}

void PopUp::addItem(const QString &text, const QVariant &data)
{
    Item it;
    it.text = text;
    it.data = data;
    m_items.append(it);
    if (m_current < 0)
        m_current = m_items.size() - 1;
    updateGeometry();
    update();
}

void PopUp::addSeparator()
{
    Item it;
    it.separator = true;
    m_items.append(it);
}

void PopUp::clear()
{
    m_items.clear();
    m_current = -1;
    update();
}

void PopUp::setCurrentIndex(int i)
{
    if (i < -1 || i >= m_items.size() || i == m_current)
        return;
    m_current = i;
    update();
    emit currentIndexChanged(i);
}

QString PopUp::currentText() const
{
    return m_current >= 0 ? m_items[m_current].text : QString();
}

QVariant PopUp::currentData() const
{
    return m_current >= 0 ? m_items[m_current].data : QVariant();
}

int PopUp::findData(const QVariant &data) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (!m_items[i].separator && m_items[i].data == data)
            return i;
    return -1;
}

int PopUp::findText(const QString &text) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (!m_items[i].separator && m_items[i].text == text)
            return i;
    return -1;
}

void PopUp::setItemEnabled(int i, bool on)
{
    if (i >= 0 && i < m_items.size())
        m_items[i].enabled = on;
}

void PopUp::setPullDown(const QString &title, QMenu *menu)
{
    m_pullTitle = title;
    m_pullMenu = menu;
    updateGeometry();
    update();
}

QSize PopUp::sizeHint() const
{
    const QFontMetrics fm(Theme::font(fontPx()));
    int w = m_minText;
    if (m_pullMenu)
        w = qMax(w, fm.horizontalAdvance(m_pullTitle));
    for (const Item &it : m_items)
        if (!it.separator)
            w = qMax(w, fm.horizontalAdvance(it.text));
    const int arrow = m_size == Regular ? 18 : m_size == Small ? 15 : 13;
    return QSize(w + arrow + (m_size == Regular ? 20 : 14), barHeight() + 1);
}

void PopUp::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Colors &c = Theme::c();
    const bool enabled = isEnabled();
    const bool active = window()->isActiveWindow();
    const QRectF r = QRectF(1.5, 0.5 + (height() - barHeight() - 1) / 2, width() - 3, barHeight() - 1);
    const int arrowW = m_size == Regular ? 17 : m_size == Small ? 14 : 12;
    if (m_textured) {
        textured(p, r, 3.5, m_pressed);
    } else {
        const QPainterPath shape = roundRect(r, m_size == Regular ? 4.5 : 3.5);
        glossy(p, shape, r, !enabled ? Gloss::Disabled : m_pressed ? Gloss::WhitePressed : Gloss::White);
        if (!c.mavericks) {
            p.save();
            p.setClipRect(QRectF(r.right() - arrowW, r.top() - 1, arrowW + 2, r.height() + 3));
            glossy(p, shape, r, !enabled ? Gloss::Disabled : m_pressed ? Gloss::BluePressed : active ? Gloss::Blue : Gloss::White, false);
            p.restore();
            p.fillRect(QRectF(r.right() - arrowW, r.top() + 1, 1, r.height() - 2), active && enabled ? c.blueBorder : c.ctrlBorderBottom);
        }
        if (hasFocus())
            focusRing(p, shape);
    }
    const QRectF arrowRect(r.right() - arrowW + 1, r.top(), arrowW - 1, r.height());
    const QColor arrowColor = enabled && property("aquaArrowColor").isValid() ? property("aquaArrowColor").value<QColor>()
                              : m_textured ? c.texGlyph
                              : c.dark                   ? QColor(255, 255, 255)
                              : !enabled                 ? QColor(120, 120, 120)
                              : c.mavericks              ? QColor(64, 64, 64)
                                                         : QColor(12, 18, 30);
    if (c.mojave) {
        p.save();
        p.setPen(QPen(arrowColor, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QPointF m = arrowRect.center() + QPointF(-1, 0.5);
        if (m_pullMenu && !property("aquaUpDown").toBool()) {
            p.drawPolyline(QPolygonF() << m + QPointF(-3, -1.5) << m + QPointF(0, 1.5) << m + QPointF(3, -1.5));
        } else {
            p.drawPolyline(QPolygonF() << m + QPointF(-2.6, -1.6) << m + QPointF(0, -4) << m + QPointF(2.6, -1.6));
            p.drawPolyline(QPolygonF() << m + QPointF(-2.6, 1.6) << m + QPointF(0, 4) << m + QPointF(2.6, 1.6));
        }
        p.restore();
    } else if (m_pullMenu && !property("aquaUpDown").toBool())
        triangle(p, arrowRect.center() + QPointF(0, 0.5), m_size == Regular ? 8 : 7, Qt::DownArrow, arrowColor);
    else if (m_pullMenu) {
        const QPointF cc = arrowRect.center() + QPointF(-1, 0);
        triangle(p, QPointF(cc.x(), cc.y() - 2.4), 4.2, Qt::UpArrow, arrowColor);
        triangle(p, QPointF(cc.x(), cc.y() + 2.4), 4.2, Qt::DownArrow, arrowColor);
    }
    else if (m_size == Mini)
        triangle(p, arrowRect.center() + QPointF(0, 0.5), 5, Qt::DownArrow, arrowColor);
    else {
        const bool tex = m_textured && m_size == Small;
        const QPointF cc = arrowRect.center() + QPointF(tex ? -3.5 : 0, 0);
        const qreal s = m_size == Regular ? 7 : tex ? 5 : 5.5, gap = m_size == Regular ? 3.2 : tex ? 2.8 : 2.6;
        triangle(p, QPointF(cc.x(), cc.y() - gap), s, Qt::UpArrow, arrowColor);
        triangle(p, QPointF(cc.x(), cc.y() + gap), s, Qt::DownArrow, arrowColor);
    }
    p.setFont(Theme::font(fontPx()));
    const QColor ink = !enabled ? c.ctrlDisabledText : m_textured && c.mavericks && !c.mojave && !c.dark ? QColor(46, 46, 46) : c.ctrlText;
    p.setPen(ink);
    const QString text = m_pullMenu ? m_pullTitle : currentText();
    const qreal drop = m_size == Small && !c.mojave ? 1.5 : 0;
    const QRectF tr(r.left() + (m_size == Regular ? 9 : 6), r.top() + drop, r.width() - arrowW - (m_size == Regular ? 12 : 8), r.height() - 1);
    if (m_titleGlyph) {
        m_titleGlyph(p, tr.adjusted(0, -drop, 0, 0), ink);
        return;
    }
    p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(text, Qt::ElideRight, int(tr.width())));
}

void PopUp::showMenu()
{
    if (m_pullMenu) {
        m_pressed = true;
        update();
        m_pullMenu->exec(mapToGlobal(QPoint(0, height())));
        m_pressed = false;
        update();
        return;
    }
    QMenu menu(this);
    menu.setFont(Theme::font(m_size == Regular ? 14 : fontPx() + 1));
    QActionGroup group(&menu);
    QAction *cur = nullptr;
    for (int i = 0; i < m_items.size(); ++i) {
        const Item &it = m_items[i];
        if (it.separator) {
            menu.addSeparator();
            continue;
        }
        QAction *a = menu.addAction(it.text);
        a->setData(i);
        a->setCheckable(true);
        a->setEnabled(it.enabled);
        a->setActionGroup(&group);
        if (i == m_current) {
            a->setChecked(true);
            cur = a;
        }
    }
    menu.setMinimumWidth(width() - 2);
    QPoint pos = mapToGlobal(QPoint(-14, 0));
    if (cur) {
        menu.ensurePolished();
        const QRect ar = menu.actionGeometry(cur);
        pos.ry() -= ar.top() - (height() - ar.height()) / 2;
    }
    m_pressed = true;
    update();
    QAction *chosen = menu.exec(pos, cur);
    m_pressed = false;
    update();
    if (chosen) {
        const int i = chosen->data().toInt();
        setCurrentIndex(i);
        emit activated(i);
    }
}

void PopUp::mousePressEvent(QMouseEvent *)
{
    if (isEnabled())
        showMenu();
}

void PopUp::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space || e->key() == Qt::Key_Down)
        showMenu();
    else
        QWidget::keyPressEvent(e);
}

void PopUp::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    update();
}
}
