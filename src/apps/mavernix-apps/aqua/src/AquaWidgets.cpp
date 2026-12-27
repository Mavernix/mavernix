#include "AquaWidgets.h"
#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWindow.h"

#include <QAction>
#include <QApplication>
#include <cmath>
#include <QEventLoop>
#include <QPointer>
#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QVariantAnimation>
#include <QPushButton>
#include <QStandardItemModel>
#include <QToolTip>
#include <QVBoxLayout>

namespace Aqua {
using namespace Paint;

static QPixmap darkened(const QPixmap &src, int alpha)
{
    QPixmap pm = src;
    QPainter p(&pm);
    p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    p.fillRect(pm.rect(), QColor(0, 0, 0, alpha));
    return pm;
}

ToolItem::ToolItem(const QIcon &icon, const QString &label, QWidget *parent)
    : QWidget(parent)
    , m_icon(icon)
    , m_label(label)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

ToolItem::ToolItem(QWidget *control, const QString &label, QWidget *parent)
    : QWidget(parent)
    , m_label(label)
    , m_control(control)
{
    control->setParent(this);
    setSizePolicy(control->sizePolicy().horizontalPolicy() == QSizePolicy::Expanding ? QSizePolicy::Expanding
                                                                                      : QSizePolicy::Fixed,
                  QSizePolicy::Preferred);
}

void ToolItem::setSegmentLabels(const QStringList &labels)
{
    m_segLabels = labels;
    updateGeometry();
    update();
}

void ToolItem::setChecked(bool on)
{
    m_checked = on;
    update();
}

void ToolItem::setIcon(const QIcon &icon)
{
    m_icon = icon;
    update();
}

void ToolItem::setLabel(const QString &label)
{
    m_label = label;
    updateGeometry();
    update();
}

QSize ToolItem::sizeHint() const
{
    const QFontMetrics fm(Theme::font(11));
    int labelW = m_label.isEmpty() ? 0 : fm.horizontalAdvance(m_label) + 10;
    for (const QString &l : m_segLabels)
        labelW = qMax(labelW, fm.horizontalAdvance(l) + 4);
    const bool labelled = !m_label.isEmpty() || !m_segLabels.isEmpty();
    int w = m_control ? m_control->sizeHint().width() : 36;
    w = qMax(w, labelW);
    if (!m_control)
        return QSize(qMax(w, 50), labelled ? 52 : 38);
    if (!labelled && property("aquaTight").toBool())
        return QSize(w, m_control->sizeHint().height());
    return QSize(w, labelled ? 44 : 29);
}

void ToolItem::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    const bool enabled = isEnabled();
    const bool active = Theme::isActive(this);
    const bool labelled = !m_label.isEmpty() || !m_segLabels.isEmpty();
    const int labelTop = height() - 15;
    if (m_control) {
        const QSize cs = m_control->sizeHint();
        const int cw = sizePolicy().horizontalPolicy() == QSizePolicy::Expanding ? width() : cs.width();
        const int area = labelled ? labelTop : height();
        m_control->setGeometry((width() - cw) / 2, qMax(0, (area - cs.height() + 1) / 2), cw, cs.height());
    }
    if (m_checked) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, -1, -0.5, 2);
        QLinearGradient lg(r.topLeft(), r.bottomLeft());
        lg.setColorAt(0, QColor(0, 0, 0, c.dark ? 50 : 18));
        lg.setColorAt(1, QColor(0, 0, 0, c.dark ? 90 : 46));
        p.setPen(Qt::NoPen);
        p.setBrush(lg);
        p.drawRect(r);
        p.fillRect(QRectF(r.left(), r.top(), 1, r.height()), QColor(0, 0, 0, c.dark ? 120 : 60));
        p.fillRect(QRectF(r.right() - 1, r.top(), 1, r.height()), QColor(0, 0, 0, c.dark ? 120 : 60));
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    if (!m_control && !m_icon.isNull()) {
        const qreal dpr = devicePixelRatioF();
        QPixmap pm = m_icon.pixmap(QSize(32, 32), dpr, QIcon::Normal);
        if (m_pressed && m_inside)
            pm = darkened(pm, 110);
        if (!enabled)
            p.setOpacity(0.5);
        p.drawPixmap(QRect((width() - 32) / 2, 5, 32, 32), pm);
        p.setOpacity(1);
    }
    p.setFont(Theme::font(11));
    const QColor fg = enabled ? (active ? c.toolLabel : c.titleTextInactive) : c.toolLabelDisabled;
    const auto *seg = qobject_cast<const Segmented *>(m_control);
    if (seg && !m_segLabels.isEmpty()) {
        for (int i = 0; i < m_segLabels.size() && i < seg->count(); ++i) {
            const qreal cx = m_control->x() + seg->segmentRect(i).center().x();
            embossText(p, QRectF(cx - 60, labelTop, 120, 14), Qt::AlignHCenter | Qt::AlignTop, m_segLabels[i], fg,
                       c.toolLabelShadow);
        }
    } else if (!m_label.isEmpty()) {
        embossText(p, QRectF(0, labelTop, width(), 14), Qt::AlignHCenter | Qt::AlignTop, m_label, fg, c.toolLabelShadow);
    }
}

void ToolItem::mousePressEvent(QMouseEvent *e)
{
    if (m_control || e->button() != Qt::LeftButton) {
        e->ignore();
        return;
    }
    m_pressed = m_inside = true;
    update();
    if (m_menu) {
        m_menu->exec(mapToGlobal(QPoint(0, height())));
        m_pressed = false;
        update();
    }
}

void ToolItem::mouseMoveEvent(QMouseEvent *e)
{
    const bool inside = rect().contains(e->pos());
    if (inside != m_inside) {
        m_inside = inside;
        update();
    }
}

void ToolItem::mouseReleaseEvent(QMouseEvent *e)
{
    const bool fire = m_pressed && rect().contains(e->pos());
    m_pressed = false;
    update();
    if (fire) {
        if (m_checkable)
            m_checked = true;
        emit clicked();
    }
}

void ToolItem::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::EnabledChange)
        update();
}

static void capsuleButton(QPainter &p, const QRectF &r, bool pressed, bool on)
{
    const bool dark = Theme::c().dark;
    auto g = [](int v) { return QColor(v, v, v); };
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    const qreal rad = r.height() / 2;
    p.setBrush(dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 100));
    p.drawRoundedRect(r.translated(0, 1), rad, rad);
    QLinearGradient bl(r.topLeft(), r.bottomLeft());
    bl.setColorAt(0, dark ? g(14) : g(140));
    bl.setColorAt(1, dark ? g(26) : g(184));
    p.setBrush(bl);
    p.drawRoundedRect(r, rad, rad);
    const QRectF in = r.adjusted(1, 1, -1, -1);
    QLinearGradient lg(in.topLeft(), in.bottomLeft());
    const bool down = pressed || on;
    struct Stop { qreal at; QColor col; };
    QVector<Stop> stops;
    if (!dark && !down)
        stops = {{0, g(229)}, {0.06, g(218)}, {0.5, g(213)}, {0.5001, g(200)}, {1, g(221)}};
    else if (!dark)
        stops = {{0, QColor(199, 202, 205)}, {0.06, QColor(182, 186, 190)}, {0.5, QColor(167, 171, 176)},
                 {0.5001, QColor(138, 146, 151)}, {1, QColor(187, 197, 204)}};
    else if (!down)
        stops = {{0, g(118)}, {0.06, g(100)}, {0.5, g(92)}, {0.5001, g(76)}, {1, g(90)}};
    else
        stops = {{0, g(74)}, {0.06, g(62)}, {0.5, g(56)}, {0.5001, g(42)}, {1, g(58)}};
    for (const Stop &st : stops)
        lg.setColorAt(st.at, pressed && on ? st.col.darker(110) : st.col);
    p.setBrush(lg);
    p.drawRoundedRect(in, rad - 1, rad - 1);
    p.restore();
}

Segmented::Segmented(Mode mode, Look look, QWidget *parent)
    : QWidget(parent)
    , m_mode(mode)
    , m_look(look)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_Hover, true);
}

int Segmented::addSegment(const QString &text, int width)
{
    Seg s;
    s.text = text;
    s.width = width > 0 ? width : QFontMetrics(Theme::font(m_look == Textured ? 11 : 13)).horizontalAdvance(text) + 22;
    m_segs.append(s);
    updateGeometry();
    return m_segs.size() - 1;
}

int Segmented::addSegment(const Glyph &glyph, int width)
{
    Seg s;
    s.glyph = glyph;
    s.width = width;
    m_segs.append(s);
    updateGeometry();
    return m_segs.size() - 1;
}

int Segmented::addSegment(const QIcon &icon, int width)
{
    Seg s;
    s.icon = icon;
    s.width = width;
    m_segs.append(s);
    updateGeometry();
    return m_segs.size() - 1;
}

void Segmented::setSelected(int seg, bool on)
{
    if (seg < 0 || seg >= m_segs.size())
        return;
    if (m_mode == SelectOne && on)
        for (Seg &s : m_segs)
            s.on = false;
    m_segs[seg].on = on;
    update();
}

bool Segmented::isSelected(int seg) const
{
    return seg >= 0 && seg < m_segs.size() && m_segs[seg].on;
}

int Segmented::selected() const
{
    for (int i = 0; i < m_segs.size(); ++i)
        if (m_segs[i].on)
            return i;
    return -1;
}

void Segmented::setSegmentEnabled(int seg, bool on)
{
    if (seg >= 0 && seg < m_segs.size()) {
        m_segs[seg].enabled = on;
        update();
    }
}

void Segmented::setSegmentToolTip(int seg, const QString &tip)
{
    if (seg >= 0 && seg < m_segs.size())
        m_segs[seg].tip = tip;
}

void Segmented::setSegmentIcon(int seg, const QIcon &icon)
{
    if (seg >= 0 && seg < m_segs.size()) {
        m_segs[seg].icon = icon;
        update();
    }
}

void Segmented::setSegmentMenu(int seg, QMenu *menu)
{
    if (seg >= 0 && seg < m_segs.size())
        m_segs[seg].menu = menu;
}

QSize Segmented::sizeHint() const
{
    int w = 0;
    for (const Seg &s : m_segs)
        w += s.width;
    const int tex = Theme::mojave() && m_look == Textured ? 25 : 24;
    return QSize(w + 2, m_leather ? 24 : m_look == Textured ? tex : m_look == Capsule ? 24 : 23);
}

void Segmented::paintLeather(QPainter &p)
{
    const bool active = Theme::isActive(this);
    const QRectF all(1.5, 0.5, sizeHint().width() - 3, height() - 2);
    QPainterPath shape;
    shape.addRoundedRect(all, 4, 4);
    p.setPen(QPen(QColor(255, 236, 200, active ? 120 : 80), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shape.translated(0, 1));
    QLinearGradient face(all.topLeft(), all.bottomLeft());
    face.setColorAt(0, QColor(70, 40, 10, 46));
    face.setColorAt(0.25, QColor(70, 40, 10, 22));
    face.setColorAt(1, QColor(255, 240, 210, 18));
    p.setPen(Qt::NoPen);
    p.fillPath(shape, face);
    const QColor edge(active ? QColor(96, 64, 32) : QColor(128, 104, 80));
    for (int i = 0; i < m_segs.size(); ++i) {
        const Seg &s = m_segs[i];
        QRectF r = segRect(i);
        r.setTop(all.top());
        r.setBottom(all.bottom());
        const bool down = m_pressed == i || s.on;
        if (down) {
            p.save();
            p.setClipPath(shape);
            p.fillRect(r, QColor(80, 50, 18, active ? 132 : 90));
            QLinearGradient in(r.topLeft(), QPointF(r.left(), r.top() + 5));
            in.setColorAt(0, QColor(40, 20, 0, 110));
            in.setColorAt(1, QColor(40, 20, 0, 0));
            p.fillRect(r, in);
            p.restore();
        }
        if (i > 0) {
            const bool full = down || m_pressed == i - 1 || m_segs[i - 1].on;
            const qreal inset = full ? 0 : all.height() * 0.22;
            p.fillRect(QRectF(r.left() - 0.5, all.top() + inset, 1, all.height() - 2 * inset), edge);
        }
        const bool dk = Theme::dark();
        const QColor ink = dk ? QColor(238, 224, 198) : QColor(65, 42, 6);
        const QColor fg = !s.enabled || !isEnabled() ? QColor(ink.red(), ink.green(), ink.blue(), 110) : down ? QColor(Qt::white) : ink;
        const QColor shadow = down || dk ? QColor(20, 10, 0, 150) : QColor(255, 236, 200, 150);
        const QRectF content = r.adjusted(0, 0, 0, -1);
        if (s.glyph) {
            p.save();
            p.translate(0, down ? -1 : 1);
            s.glyph(p, content, shadow);
            p.restore();
            s.glyph(p, content, fg);
        } else {
            QFont f = Theme::font(12);
            f.setBold(true);
            p.setFont(f);
            if (down) {
                p.setPen(shadow);
                p.drawText(content.translated(0, -1), Qt::AlignCenter, s.text);
                p.setPen(fg);
                p.drawText(content, Qt::AlignCenter, s.text);
            } else {
                embossText(p, content, Qt::AlignCenter, s.text, fg, shadow);
            }
        }
    }
    p.setPen(QPen(edge, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shape);
}

QRectF Segmented::segRect(int i) const
{
    qreal x = 1;
    for (int k = 0; k < i; ++k)
        x += m_segs[k].width;
    return QRectF(x, 0.5, m_segs[i].width, height() - 2.5);
}

int Segmented::segAt(const QPoint &p) const
{
    for (int i = 0; i < m_segs.size(); ++i)
        if (segRect(i).contains(p))
            return i;
    return -1;
}

void Segmented::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Colors &c = Theme::c();
    if (m_segs.isEmpty())
        return;
    if (m_leather) {
        paintLeather(p);
        return;
    }
    const QRectF all = m_look == Capsule ? QRectF(1, 0.5, sizeHint().width() - 2, 22)
                                         : QRectF(1, 0.5, sizeHint().width() - 2, height() - 2.5);
    const qreal rad = m_look == Textured ? 3.5 : m_look == Rounded ? all.height() / 2 : 0;
    const bool active = Theme::isActive(this);
    for (int i = 0; i < m_segs.size(); ++i) {
        const Seg &s = m_segs[i];
        const QRectF r = segRect(i);
        const bool down = (m_pressed == i) || s.on;
        p.save();
        p.setClipRect(r.adjusted(i == 0 ? -2 : 0, -2, i == m_segs.size() - 1 ? 2 : 0, 3));
        if (m_look == Textured && property("aquaWhite").toBool() && !c.dark) {
            const QRectF b = all.adjusted(0, 0, 0, 0);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(197, 197, 197));
            p.drawPath(roundRect(b.adjusted(-0.5, -0.5, 0.5, 0.5), 2.5));
            p.setBrush(QColor(174, 174, 174));
            p.drawPath(roundRect(b, 2));
            const QRectF in = b.adjusted(0.5, 0.5, -0.5, -0.5);
            QLinearGradient g(in.topLeft(), in.bottomLeft());
            if (s.on || m_pressed == i) {
                g.setColorAt(0, QColor(205, 205, 205));
                g.setColorAt(4 / in.height(), QColor(236, 236, 236));
                g.setColorAt(1, QColor(241, 241, 241));
            } else {
                g.setColorAt(0, QColor(254, 254, 254));
                g.setColorAt(1, QColor(240, 240, 240));
            }
            p.setBrush(g);
            p.drawPath(roundRect(in, 1.6));
        } else if (m_look == Textured)
            textured(p, all, rad, m_pressed == i, s.on);
        else if (m_look == Capsule)
            capsuleButton(p, all, m_pressed == i, s.on);
        else if (m_look == Rounded && c.mavericks && s.on)
            graphite(p, roundRect(all, 4), all);
        else if (m_look == Rounded)
            glossy(p, c.mavericks ? roundRect(all, 4) : capsule(all), all,
                   down ? (s.on && active ? Gloss::Blue : Gloss::WhitePressed) : Gloss::White);
        else {
            glossy(p, roundRect(all, 4), all,
                   s.on && active ? (m_pressed == i ? Gloss::BluePressed : Gloss::Blue) : down ? Gloss::WhitePressed : Gloss::White);
        }
        p.restore();
        if (i > 0 && property("aquaWhite").toBool() && !c.dark) {
            p.fillRect(QRectF(r.left(), all.top(), 0.5, all.height()), QColor(174, 174, 174));
        } else if (i > 0 && m_look == Textured && c.mavericks && !c.mojave) {
            if (!s.on && !m_segs[i - 1].on) {
                const qreal inset = qRound(all.height() * 0.22);
                p.fillRect(QRectF(r.left(), all.top() + inset, 1, all.height() - 2 * inset), c.texBorder);
            }
        } else if (i > 0)
            p.fillRect(QRectF(r.left(), all.top() + 1, 1, all.height() - 2),
                       c.mojave ? (c.dark ? QColor(40, 40, 42) : QColor(200, 200, 200))
                       : m_look == Textured ? c.texBorder
                       : m_look == Capsule ? (c.dark ? QColor(16, 16, 16) : QColor(150, 150, 150))
                                           : (c.dark ? QColor(20, 20, 20) : QColor(130, 130, 130)));
        if (m_look == Capsule) {
            const QRectF content(r.left(), all.top(), r.width(), all.height());
            const bool on = s.enabled && isEnabled();
            const QColor outline = c.dark ? QColor(0, 0, 0, on ? 150 : 70) : QColor(0, 0, 0, on ? 70 : 30);
            const QColor fg = c.dark ? QColor(225, 225, 225, on ? 255 : 110) : QColor(255, 255, 255, on ? 255 : 150);
            if (s.glyph) {
                for (const QPointF d : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)})
                    s.glyph(p, content.translated(d), outline);
                s.glyph(p, content, fg);
            } else if (!s.icon.isNull()) {
                const int is = 18;
                if (!on)
                    p.setOpacity(0.45);
                s.icon.paint(&p, QRect(int(content.center().x() - is / 2.0), int(content.center().y() - is / 2.0), is, is),
                             Qt::AlignCenter, QIcon::Normal);
                p.setOpacity(1);
            } else {
                p.setFont(Theme::font(11));
                embossText(p, content, Qt::AlignCenter, s.text, c.texGlyph, c.texGlyphShadow);
            }
            continue;
        }
        const QColor off = c.mojave && m_look == Textured ? (c.dark ? QColor(149, 150, 153) : QColor(171, 171, 171)) : c.disabledText;
        const QColor fg = property("aquaWhite").toBool() && !c.dark ? QColor(84, 84, 84, s.enabled && isEnabled() ? 255 : 110)
                          : !s.enabled || !isEnabled() ? off
                          : c.mojave && s.on && m_look != Capsule ? (c.dark ? QColor(28, 28, 30) : QColor(Qt::white))
                          : m_look == Rounded && s.on && active ? Qt::white
                          : (m_look == Textured && s.on && (c.dark || c.mavericks)) ? Qt::white
                          : (m_look == Rounded && s.on && c.mavericks)                ? Qt::white
                                                                                      : c.texGlyph;
        QColor fgOwn = fg;
        if (s.enabled && isEnabled() && property(s.on ? "aquaGlyphOn" : "aquaGlyph").isValid())
            fgOwn = property(s.on ? "aquaGlyphOn" : "aquaGlyph").value<QColor>();
        const QColor shadow = property("aquaWhite").toBool() && !c.dark ? QColor(255, 255, 255, 200)
                              : c.mojave ? QColor(0, 0, 0, 0)
                              : (m_look == Rounded || c.mavericks) && s.on ? QColor(0, 0, 0, 90) : c.texGlyphShadow;
        const QRectF content = r.adjusted(0, 0, 0, -1);
        if (s.glyph) {
            p.save();
            p.translate(0, 1);
            s.glyph(p, content, shadow);
            p.restore();
            s.glyph(p, content, fgOwn);
        } else if (!s.icon.isNull()) {
            const int is = 16;
            s.icon.paint(&p, QRect(int(content.center().x() - is / 2.0), int(content.center().y() - is / 2.0), is, is),
                         Qt::AlignCenter, s.enabled ? QIcon::Normal : QIcon::Disabled);
        } else {
            p.setFont(Theme::font(m_textSize ? m_textSize : m_look == Textured && !c.mavericks ? 11 : m_look == Textured ? 12 : 13));
            const QColor tc = c.mavericks && !c.mojave && !c.dark && fg == c.texGlyph ? QColor(46, 46, 46) : fg;
            embossText(p, content, Qt::AlignCenter, s.text, tc, shadow);
        }
    }
    if (m_tint.isValid()) {
        p.setClipping(false);
        p.setCompositionMode(QPainter::CompositionMode_Multiply);
        QPainterPath shape;
        const qreal tr = m_look == Rounded && c.mavericks ? 4 : rad;
        shape.addRoundedRect(all.adjusted(-0.5, -0.5, 0.5, 1.5), tr + 0.5, tr + 0.5);
        p.fillPath(shape, m_tint);
    }
}

void Segmented::mousePressEvent(QMouseEvent *e)
{
    const int s = segAt(e->pos());
    if (s < 0 || !m_segs[s].enabled || e->button() != Qt::LeftButton)
        return;
    m_pressed = s;
    update();
    if (m_segs[s].menu) {
        m_segs[s].menu->exec(mapToGlobal(segRect(s).bottomLeft().toPoint() + QPoint(0, 3)));
        m_pressed = -1;
        update();
    }
}

void Segmented::mouseReleaseEvent(QMouseEvent *e)
{
    const int s = m_pressed;
    m_pressed = -1;
    if (s >= 0 && segAt(e->pos()) == s) {
        if (m_mode == SelectOne)
            setSelected(s, true);
        else if (m_mode == SelectAny)
            setSelected(s, !m_segs[s].on);
        emit clicked(s);
    }
    update();
}

bool Segmented::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const int s = segAt(he->pos());
        if (s >= 0 && !m_segs[s].tip.isEmpty())
            QToolTip::showText(he->globalPos(), m_segs[s].tip, this);
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(e);
}

SearchField::SearchField(QWidget *parent)
    : QWidget(parent)
{
    m_edit = new QLineEdit(this);
    m_edit->setFrame(false);
    m_edit->setFont(Theme::font(12));
    m_edit->setAttribute(Qt::WA_MacShowFocusRect, false);
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    m_edit->setPalette(pal);
    m_edit->setStyleSheet(QStringLiteral("QLineEdit{background:transparent;border:none;}"));
    m_edit->installEventFilter(this);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setFocusProxy(m_edit);
    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
        update();
        emit textChanged(t);
    });
    connect(m_edit, &QLineEdit::returnPressed, this, &SearchField::returnPressed);
}

QString SearchField::text() const
{
    return m_edit->text();
}

void SearchField::setPlaceholder(const QString &text)
{
    m_edit->setPlaceholderText(text);
}

void SearchField::resizeEvent(QResizeEvent *)
{
    int left = (m_menu && !Theme::mojave()) ? 30 : 23;
    if (property("aquaTextLeft").isValid())
        left = property("aquaTextLeft").toInt();
    m_edit->setGeometry(left, 2, width() - left - 22, height() - 4);
}

void SearchField::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Colors &c = Theme::c();
    const QRectF r = c.mojave ? QRectF(rect()).adjusted(1.5, 0, -1.5, 0) : QRectF(rect()).adjusted(1.5, 0.5, -1.5, -0.5);
    const QPainterPath shape = c.mojave ? roundRect(r, 5) : capsule(r);
    p.setPen(Qt::NoPen);
    if (c.mojave) {
        const QRectF m = QRectF(rect()).adjusted(1.5, 0, -1.5, 0);
        const qreal hh = m.height();
        if (c.dark) {
            QLinearGradient g(m.topLeft(), m.bottomLeft());
            g.setColorAt(0, QColor(112, 112, 115));
            g.setColorAt(0.5 / hh, QColor(112, 112, 115));
            g.setColorAt(0.5 / hh + 0.001, m_edit->hasFocus() ? QColor(78, 78, 82) : QColor(106, 106, 109));
            g.setColorAt(1, m_edit->hasFocus() ? QColor(78, 78, 82) : QColor(102, 102, 105));
            p.setBrush(g);
            p.drawPath(roundRect(m, 5));
        } else {
            QLinearGradient edge(m.topLeft(), m.bottomLeft());
            edge.setColorAt(0, QColor(0, 0, 0, 26));
            edge.setColorAt(1 - 1 / hh, QColor(0, 0, 0, 26));
            edge.setColorAt(1, QColor(0, 0, 0, 62));
            p.setBrush(edge);
            p.drawPath(roundRect(m, 5));
            QLinearGradient face(m.topLeft(), m.bottomLeft());
            face.setColorAt(0, QColor(252, 252, 252));
            face.setColorAt(0.1, QColor(246, 246, 246));
            face.setColorAt(1, QColor(243, 243, 243));
            p.setBrush(face);
            p.drawPath(roundRect(m.adjusted(0.5, 0.5, -0.5, -0.5), 4.5));
        }
    } else {
    p.setBrush(c.dark ? QColor(255, 255, 255, 16) : QColor(255, 255, 255, 120));
    p.drawPath(shape.translated(0, 1));
    QLinearGradient border(r.topLeft(), r.bottomLeft());
    border.setColorAt(0, c.fieldBorderTop);
    border.setColorAt(1, c.fieldBorderBottom);
    p.setBrush(border);
    p.drawPath(shape);
    const QRectF in = r.adjusted(1, 1, -1, -1);
    p.setBrush(c.fieldBg);
    p.drawRoundedRect(in, in.height() / 2, in.height() / 2);
    QLinearGradient shade(in.topLeft(), in.bottomLeft());
    const qreal k = 4 / in.height();
    if (c.mavericks && !c.dark) {
        shade.setColorAt(0, QColor(0, 0, 0, 40));
        shade.setColorAt(1.5 / in.height(), QColor(0, 0, 0, 0));
        shade.setColorAt(1, QColor(0, 0, 0, 0));
    } else {
        shade.setColorAt(0, QColor(0, 0, 0, c.dark ? 90 : 35));
        shade.setColorAt(k, QColor(0, 0, 0, c.dark ? 20 : 7));
        shade.setColorAt(1, QColor(0, 0, 0, 0));
    }
    p.setBrush(shade);
    p.drawRoundedRect(in, in.height() / 2, in.height() / 2);
    }

    QColor glyph = c.mojave ? (c.dark ? QColor(233, 233, 233) : QColor(85, 85, 85)) : c.dark ? QColor(170, 170, 170) : QColor(116, 116, 116);
    if (property("aquaGlass").isValid())
        glyph = property("aquaGlass").value<QColor>();
    const qreal gs = property("aquaGlassScale").isValid() ? property("aquaGlassScale").toDouble() : 1.0;
    p.setPen(QPen(glyph, 1.5));
    p.setBrush(Qt::NoBrush);
    if (c.mojave) {
        p.setPen(QPen(glyph, 1));
        const QPointF mc(r.left() + 10.5, r.center().y() - 0.75);
        p.drawEllipse(mc, 4.2, 4.2);
        p.setPen(QPen(glyph, 1.1, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(mc + QPointF(3.1, 3.1), mc + QPointF(6.2, 6.2));
        if (m_menu) {
            p.setPen(QPen(glyph, 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF m(r.left() + 20, r.center().y() + 0.5);
            p.drawPolyline(QPolygonF{m + QPointF(-2.2, -1.2), m + QPointF(0, 1), m + QPointF(2.2, -1.2)});
        }
    } else {
        const QPointF mc(r.left() + 10.25 + (gs - 1) * 2, r.center().y() - 1.25 * gs);
        p.setPen(QPen(glyph, 1.5));
        p.drawEllipse(mc, 3.5 * gs, 3.5 * gs);
        p.setPen(QPen(glyph, 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(mc + QPointF(3.4, 3.4) * gs, mc + QPointF(6.6, 6.6) * gs);
        if (m_menu)
            triangle(p, QPointF(r.left() + 20 + (gs - 1) * 4, r.center().y() - 0.5), 6, Qt::DownArrow, glyph);
    }
    if (!m_edit->text().isEmpty()) {
        const QPointF cc(r.right() - 9, r.center().y());
        p.setPen(Qt::NoPen);
        p.setBrush(c.dark ? QColor(150, 150, 150) : QColor(140, 140, 140));
        p.drawEllipse(cc, 6.5, 6.5);
        p.setPen(QPen(c.fieldBg, 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(cc + QPointF(-2.6, -2.6), cc + QPointF(2.6, 2.6));
        p.drawLine(cc + QPointF(-2.6, 2.6), cc + QPointF(2.6, -2.6));
    }
    if (m_edit->hasFocus())
        focusRing(p, shape);
}

void SearchField::mousePressEvent(QMouseEvent *e)
{
    if (!m_edit->text().isEmpty() && e->pos().x() > width() - 22) {
        m_edit->clear();
        m_edit->setFocus();
        return;
    }
    if (m_menu && e->pos().x() < 30) {
        m_menu->exec(mapToGlobal(QPoint(0, height())));
        return;
    }
    m_edit->setFocus();
}

bool SearchField::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit && (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut))
        update();
    if (o == m_edit && e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        m_edit->clear();
        return true;
    }
    return QWidget::eventFilter(o, e);
}

GradientButton::GradientButton(const Glyph &glyph, QWidget *parent)
    : QWidget(parent)
    , m_glyph(glyph)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

GradientButton::Glyph GradientButton::plus()
{
    return [](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setPen(QPen(c, 2));
        const QPointF m = r.center();
        p.drawLine(m + QPointF(-4, 0), m + QPointF(4, 0));
        p.drawLine(m + QPointF(0, -4), m + QPointF(0, 4));
        p.restore();
    };
}

GradientButton::Glyph GradientButton::minus()
{
    return [](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setPen(QPen(c, 2));
        const QPointF m = r.center();
        p.drawLine(m + QPointF(-4, 0), m + QPointF(4, 0));
        p.restore();
    };
}

GradientButton::Glyph GradientButton::check()
{
    return [](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(c, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF m = r.center();
        QPainterPath path;
        path.moveTo(m + QPointF(-4.5, 0));
        path.lineTo(m + QPointF(-1.5, 3.5));
        path.lineTo(m + QPointF(4.5, -4.5));
        p.drawPath(path);
        p.restore();
    };
}

GradientButton::Glyph GradientButton::gear()
{
    return [](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        const QPointF m = r.center() - QPointF(r.width() > 26 ? 4 : 0, 0);
        QPainterPath gear;
        const int teeth = 8;
        for (int i = 0; i < teeth * 2; ++i) {
            const qreal a = i * M_PI / teeth;
            const qreal rad = (i % 2) ? 5.2 : 6.6;
            const QPointF pt = m + QPointF(std::cos(a) * rad, std::sin(a) * rad);
            if (i == 0)
                gear.moveTo(pt);
            else
                gear.lineTo(pt);
        }
        gear.closeSubpath();
        QPainterPath hole;
        hole.addEllipse(m, 2.2, 2.2);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(gear.subtracted(hole));
        if (r.width() > 26)
            triangle(p, QPointF(r.right() - 7, r.center().y() + 1), 5, Qt::DownArrow, c);
        p.restore();
    };
}

void GradientButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    const QRect r = rect();
    if (property("aquaBare").toBool()) {
        const QRectF in(0, 0, width(), height());
        if (!c.dark)
            m_glyph(p, in.translated(0, 1), QColor(255, 255, 255, 140));
        m_glyph(p, in, !isEnabled() ? QColor(150, 150, 150) : m_pressed ? QColor(0, 0, 0) : c.dark ? QColor(220, 220, 220) : QColor(52, 52, 54));
        return;
    }
    if (property("aquaInset").toBool() && !c.dark) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF b((width() - 18) / 2.0, (height() - 17.5) / 2.0, 18, 17.5);
        p.setPen(Qt::NoPen);
        QLinearGradient e(b.topLeft(), b.bottomLeft());
        e.setColorAt(0, QColor(117, 117, 117));
        e.setColorAt(1, QColor(100, 100, 100));
        p.setBrush(e);
        p.drawRoundedRect(b, 1.5, 1.5);
        const QRectF in = b.adjusted(0.5, 0.5, -0.5, -0.5);
        QLinearGradient f(in.topLeft(), in.bottomLeft());
        f.setColorAt(0, m_pressed ? QColor(200, 200, 200) : QColor(245, 245, 245));
        f.setColorAt(1, m_pressed ? QColor(185, 185, 185) : QColor(229, 229, 229));
        p.setBrush(f);
        p.drawRoundedRect(in, 1.2, 1.2);
        m_glyph(p, in, isEnabled() ? QColor(52, 52, 52) : QColor(150, 150, 150));
        return;
    }
    p.fillRect(r, c.dark ? QColor(20, 20, 20) : QColor(158, 158, 158));
    const QRect in = r.adjusted(1, 1, -1, -1);
    if (m_pressed)
        vgradient(p, in, c.dark ? QColor(46, 46, 46) : QColor(180, 180, 180), c.dark ? QColor(60, 60, 60) : QColor(202, 202, 202));
    else
        vgradient(p, in, c.dark ? QColor(96, 96, 96) : Qt::white, c.dark ? QColor(70, 70, 70) : QColor(232, 232, 232));
    QColor g = isEnabled() ? (c.dark ? QColor(225, 225, 225) : QColor(50, 50, 50)) : c.disabledText;
    m_glyph(p, QRectF(in), g);
}

void GradientButton::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_pressed = true;
    update();
    if (m_menu) {
        m_menu->exec(mapToGlobal(QPoint(0, height())));
        m_pressed = false;
        update();
    }
}

void GradientButton::mouseReleaseEvent(QMouseEvent *e)
{
    const bool fire = m_pressed && rect().contains(e->pos()) && !m_menu;
    m_pressed = false;
    update();
    if (fire)
        emit clicked();
}

void GradientButton::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    update();
}

namespace {
class SourceDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &idx) const override
    {
        auto *list = qobject_cast<const SourceList *>(parent());
        if (!idx.parent().isValid())
            return QSize(100, list ? list->groupHeight(idx.row() == 0) : idx.row() == 0 ? 24 : 30);
        return QSize(100, list ? list->itemHeight() : 20);
    }
};
}

SourceList::SourceList(QWidget *parent)
    : QTreeView(parent)
{
    m_model = new QStandardItemModel(this);
    setModel(m_model);
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setFrameShape(QFrame::NoFrame);
    setItemDelegate(new SourceDelegate(this));
    setSelectionMode(SingleSelection);
    setEditTriggers(NoEditTriggers);
    setFocusPolicy(Qt::StrongFocus);
    setUniformRowHeights(false);
    setItemsExpandable(false);
    setExpandsOnDoubleClick(false);
    setAttribute(Qt::WA_MacShowFocusRect, false);
    viewport()->setAutoFillBackground(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_model, &QStandardItemModel::rowsInserted, this, [this](const QModelIndex &parent) {
        if (!parent.isValid())
            expandAll();
        else
            expand(parent);
    });
    connect(&Theme::instance(), &Theme::changed, viewport(), qOverload<>(&QWidget::update));
}

QStandardItem *SourceList::addGroup(const QString &title)
{
    auto *g = new QStandardItem(Theme::mojave() || m_plainTitles ? title : title.toUpper());
    g->setFlags(Qt::ItemIsEnabled);
    m_model->appendRow(g);
    expand(g->index());
    return g;
}

QStandardItem *SourceList::addItem(QStandardItem *group, const QIcon &icon, const QString &text, const QVariant &data)
{
    auto *it = new QStandardItem(icon, text);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    if (data.isValid())
        it->setData(data, Qt::UserRole);
    group->appendRow(it);
    expand(group->index());
    return it;
}

void SourceList::paintEvent(QPaintEvent *e)
{
    {
        QPainter p(viewport());
        const Colors &c = Theme::c();
        if (c.mojave && !m_bg.isValid() && Theme::isActive(this)
            && window()->testAttribute(Qt::WA_TranslucentBackground)) {
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.fillRect(viewport()->rect(), c.dark ? QColor(38, 38, 40, 185) : QColor(236, 236, 236, 185));
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        } else {
            p.fillRect(viewport()->rect(), m_bg.isValid() ? m_bg : Theme::isActive(this) ? c.sideBg : c.sideBgInactive);
        }
    }
    QTreeView::paintEvent(e);
}

void SourceList::drawRow(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const
{
    const Colors &c = Theme::c();
    const QRect r(0, opt.rect.top(), viewport()->width(), opt.rect.height());
    const bool active = Theme::isActive(this);
    p->save();
    if (!idx.parent().isValid() && m_selText.isValid()) {
        p->setFont(Theme::font(11, true));
        p->setPen(c.dark ? (active ? QColor(140, 140, 144) : QColor(105, 105, 108)) : active ? QColor(150, 150, 150) : QColor(175, 175, 175));
        p->drawText(QRectF(r).adjusted(15, 0, -6, -2), Qt::AlignLeft | Qt::AlignBottom, idx.data().toString());
        p->restore();
        return;
    }
    if (m_selText.isValid()) {
        const bool sel = selectionModel() && selectionModel()->isSelected(idx);
        p->setFont(Theme::font(13, true));
        p->setPen(sel ? (active ? (c.dark ? m_selText.lighter(135) : m_selText) : QColor(150, 120, 110)) : c.dark ? QColor(205, 205, 208) : QColor(82, 82, 82));
        const QRectF tr(r.left() + 21, r.top(), r.width() - 27, r.height());
        p->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, p->fontMetrics().elidedText(idx.data().toString(), Qt::ElideRight, int(tr.width())));
        p->restore();
        return;
    }
    if (!idx.parent().isValid()) {
        QFont hf = Theme::font(11, true);
        if (Theme::mojave())
            hf.setWeight(QFont::Medium);
        p->setFont(hf);
        if (m_groupColor.isValid()) {
            p->setPen(active ? m_groupColor : m_groupColor.lighter(115));
            p->drawText(QRectF(r).adjusted(m_titleX, 0, -6, -2), Qt::AlignLeft | Qt::AlignBottom, idx.data().toString());
        } else {
            embossText(*p, QRectF(r).adjusted(9, 0, -6, -2), Qt::AlignLeft | Qt::AlignBottom, idx.data().toString(),
                       active ? c.sideHeader : c.secondaryText, c.sideHeaderShadow);
        }
        p->restore();
        return;
    }
    const bool sel = selectionModel() && selectionModel()->isSelected(idx);
    if (sel && m_flatSel.isValid()) {
        p->fillRect(m_itemHeight >= 26 ? r.adjusted(0, 1, 0, -1) : r, c.dark ? QColor(86, 86, 88) : m_flatSel);
    } else if (sel) {
        QColor line, top, bottom;
        if (!active)
            line = c.sideSelLineI, top = c.sideSelTopI, bottom = c.sideSelBottomI;
        else if (hasFocus())
            line = c.sideSelLine, top = c.sideSelTop, bottom = c.sideSelBottom;
        else
            line = c.sideSelLineU, top = c.sideSelTopU, bottom = c.sideSelBottomU;
        if (m_selTop.isValid() && active && !c.dark)
            line = m_selLine, top = m_selTop, bottom = m_selBottom;
        vgradient(*p, QRectF(r), top, bottom);
        p->fillRect(QRect(r.left(), r.top(), r.width(), 1), line);
    }
    const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
    int x = r.left() + m_itemInset;
    if (!icon.isNull()) {
        icon.paint(p, QRect(x, r.top() + (r.height() - m_iconSize) / 2, m_iconSize, m_iconSize), Qt::AlignCenter,
                   sel && active && !m_flatSel.isValid() ? QIcon::Selected : QIcon::Normal);
        x += m_iconGap;
    }
    const QString badge = idx.data(BadgeRole).toString();
    int right = r.right() - 6;
    if (!badge.isEmpty()) {
        p->setFont(Theme::font(11, true));
        const int bw = qMax(20, p->fontMetrics().horizontalAdvance(badge) + 12);
        const QRectF br(right - bw, r.top() + 3.5, bw, r.height() - 7);
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setPen(Qt::NoPen);
        p->setBrush(sel ? QColor(255, 255, 255) : (active ? QColor(130, 148, 178) : QColor(160, 160, 160)));
        p->drawRoundedRect(br, br.height() / 2, br.height() / 2);
        p->setPen(sel ? QColor(60, 110, 190) : Qt::white);
        p->drawText(br, Qt::AlignCenter, badge);
        right -= bw + 4;
    }
    const bool flat = m_flatSel.isValid();
    p->setFont(sel && !flat && !Theme::mojave() ? Theme::font(m_fontPx, true) : Theme::font(m_fontPx));
    const QString text = p->fontMetrics().elidedText(idx.data().toString(), Qt::ElideRight, right - x);
    if (flat)
        p->setPen(c.dark ? QColor(223, 223, 225) : m_flatText), p->drawText(QRectF(x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
    else if (sel && Theme::mojave() && !c.dark && !(active && hasFocus()))
        p->setPen(c.text), p->drawText(QRectF(x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
    else if (sel)
        embossText(*p, QRectF(x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text, Qt::white,
                   QColor(0, 0, 0, 90));
    else
        p->setPen(c.sideText), p->drawText(QRectF(x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
    p->restore();
}

Sheet::Sheet(QWidget *window)
    : QWidget(window)
{
    m_shade = new QWidget(window);
    m_shade->setAttribute(Qt::WA_NoSystemBackground);
    m_shade->installEventFilter(this);
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(20, 18, 20, 18);
    m_layout->setSpacing(10);
    window->installEventFilter(this);
    hide();
    m_shade->hide();
}

void Sheet::place()
{
    QWidget *win = parentWidget();
    int top = 0;
    QRect frame = win->rect();
    if (auto *w = qobject_cast<Window *>(win)) {
        frame = w->frameRect();
        top = frame.top() + w->titleBar()->height();
    }
    m_shade->setGeometry(frame.left(), top, frame.width(), qMax(0, frame.bottom() - top + 1));
    const QSize s = sizeHint().expandedTo(QSize(300, 60)).boundedTo(QSize(frame.width() - 20, frame.height()));
    setGeometry(frame.left() + (frame.width() - s.width()) / 2, top, s.width(), s.height());
}

int Sheet::exec()
{
    adjustSize();
    place();
    const QRect end = geometry();
    m_shade->show();
    m_shade->raise();
    // Move off the title bar and keep hidden until the first >0px frame so
    // an empty QRegion mask can never flash the full sheet over the title bar.
    setGeometry(end.x(), end.y() - end.height(), end.width(), end.height());
    auto *anim = new QVariantAnimation(this);
    anim->setDuration(180);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setEasingCurve(QEasingCurve::Linear);
    connect(anim, &QVariantAnimation::valueChanged, this, [this, end](const QVariant &v) {
        const qreal t = v.toReal();
        const int hidden = qRound((1.0 - t) * end.height());
        const int visH = end.height() - hidden;
        if (visH <= 0) {
            hide();
            return;
        }
        move(end.x(), end.y() - hidden);
        if (hidden > 0)
            setMask(QRegion(0, hidden, end.width(), visH));
        else
            clearMask();
        if (!isVisible()) {
            show();
            raise();
        }
    });
    connect(anim, &QVariantAnimation::finished, this, [this, end]() {
        setGeometry(end);
        clearMask();
        if (!isVisible()) {
            show();
            raise();
        }
    });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    for (QPushButton *b : findChildren<QPushButton *>())
        if (b->isDefault())
            b->setFocus();
    QEventLoop loop;
    QPointer<Sheet> self(this);
    QPointer<QWidget> shade(m_shade);
    while (self && !m_done && parentWidget()->isVisible())
        loop.processEvents(QEventLoop::WaitForMoreEvents);
    if (!self)
        return -1;
    if (!m_done)
        m_result = -1;
    hide();
    m_shade->hide();
    m_shade->deleteLater();
    return m_result;
}

void Sheet::done(int result)
{
    m_result = result;
    m_done = true;
}

void Sheet::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    p.fillRect(rect(), c.window);
    QLinearGradient lg(0, 0, 0, 8);
    lg.setColorAt(0, QColor(0, 0, 0, c.dark ? 120 : 70));
    lg.setColorAt(1, QColor(0, 0, 0, 0));
    p.fillRect(QRect(0, 0, width(), 8), lg);
    p.setPen(c.dark ? QColor(0, 0, 0, 200) : QColor(0, 0, 0, 90));
    p.drawLine(0, 0, 0, height() - 1);
    p.drawLine(width() - 1, 0, width() - 1, height() - 1);
    p.drawLine(0, height() - 1, width() - 1, height() - 1);
}

bool Sheet::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_shade) {
        switch (e->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
            QApplication::beep();
            return true;
        default:
            break;
        }
    }
    if (o == parentWidget() && e->type() == QEvent::Resize && isVisible())
        place();
    return QWidget::eventFilter(o, e);
}

int alert(QWidget *window, const QString &message, const QString &info, const QStringList &buttons, int cancelIndex,
          const QIcon &icon)
{
    QWidget *host = window ? window->window() : nullptr;
    if (host && !host->isVisible())
        host = nullptr;
    Panel *own = nullptr;
    QWidget *body = nullptr;
    Sheet *sheet = nullptr;
    QEventLoop loop;
    int ownResult = cancelIndex >= 0 ? cancelIndex : 0;
    if (!host) {
        own = new Panel;
        own->titleBar()->hide();
        own->setTitle(QString());
        own->setWindowModality(Qt::ApplicationModal);
        body = new QWidget;
        auto *bl = new QVBoxLayout(body);
        bl->setContentsMargins(20, 15, 20, 18);
        own->setCentralWidget(body);
    } else {
        sheet = new Sheet(host);
    }
    auto finish = [&](int i) {
        if (sheet) {
            sheet->done(i);
        } else {
            ownResult = i;
            loop.quit();
        }
    };
    QWidget *ctx = sheet ? static_cast<QWidget *>(sheet) : own;
    auto *row = new QHBoxLayout;
    row->setSpacing(16);
    auto *iconLabel = new QLabel;
    const QIcon ic = icon.isNull() ? QApplication::windowIcon() : icon;
    iconLabel->setPixmap(ic.pixmap(64, 64));
    iconLabel->setAlignment(Qt::AlignTop);
    row->addWidget(iconLabel, 0, Qt::AlignTop);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(8);
    auto *msg = new QLabel(message);
    msg->setFont(Theme::font(13, true));
    msg->setWordWrap(true);
    msg->setMinimumWidth(320);
    texts->addWidget(msg);
    if (!info.isEmpty()) {
        auto *inf = new QLabel(info);
        inf->setFont(Theme::font(11));
        inf->setWordWrap(true);
        texts->addWidget(inf);
    }
    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(10);
    QVector<QPushButton *> made;
    for (int i = 0; i < buttons.size(); ++i) {
        auto *b = new QPushButton(buttons[i]);
        made << b;
        QObject::connect(b, &QPushButton::clicked, ctx, [&finish, i] { finish(i); });
        if (i == 0)
            b->setDefault(true);
    }
    for (int i = 2; i < made.size(); ++i)
        btnRow->addWidget(made[i]);
    btnRow->addStretch();
    if (made.size() > 1)
        btnRow->addWidget(made[1]);
    if (!made.isEmpty())
        btnRow->addWidget(made[0]);
    texts->addSpacing(6);
    texts->addLayout(btnRow);
    row->addLayout(texts, 1);
    if (sheet)
        sheet->contentLayout()->addLayout(row);
    else
        static_cast<QVBoxLayout *>(body->layout())->addLayout(row);
    auto *esc = new QAction(ctx);
    esc->setShortcut(QKeySequence(Qt::Key_Escape));
    esc->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(esc, &QAction::triggered, ctx, [&finish, cancelIndex] {
        if (cancelIndex >= 0)
            finish(cancelIndex);
    });
    ctx->addAction(esc);
    if (sheet) {
        const int r = sheet->exec();
        sheet->deleteLater();
        return r;
    }
    own->adjustSize();
    own->setFixedSize(qMax(own->width(), 420), own->height());
    if (QScreen *sc = QGuiApplication::screenAt(QCursor::pos()) ? QGuiApplication::screenAt(QCursor::pos()) : QGuiApplication::primaryScreen()) {
        const QRect a = sc->availableGeometry();
        own->move(a.center().x() - own->width() / 2, a.top() + a.height() / 5);
    }
    QObject::connect(own, &QObject::destroyed, &loop, &QEventLoop::quit);
    own->setAttribute(Qt::WA_DeleteOnClose);
    QPointer<Panel> guard(own);
    own->show();
    own->raise();
    own->activateWindow();
    if (!made.isEmpty())
        made[0]->setFocus();
    loop.exec();
    if (guard)
        guard->deleteLater();
    return ownResult;
}

void showAbout(const QString &name, const QString &version, const QIcon &icon, const QString &copyright)
{
    static QPointer<Panel> panel;
    if (panel) {
        panel->show();
        panel->raise();
        panel->activateWindow();
        return;
    }
    panel = new Panel;
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setTitle(QString());
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(24, 14, 24, 18);
    v->setSpacing(6);
    auto *img = new QLabel;
    img->setPixmap(icon.pixmap(64, 64));
    img->setAlignment(Qt::AlignCenter);
    v->addWidget(img);
    auto *n = new QLabel(name);
    n->setFont(Theme::font(14, true));
    n->setAlignment(Qt::AlignCenter);
    v->addWidget(n);
    auto *ver = new QLabel(QApplication::translate("Aqua", "Version %1").arg(version));
    ver->setFont(Theme::font(11));
    ver->setAlignment(Qt::AlignCenter);
    v->addWidget(ver);
    v->addSpacing(12);
    auto *cp = new QLabel(copyright);
    cp->setFont(Theme::font(10));
    cp->setAlignment(Qt::AlignCenter);
    cp->setWordWrap(true);
    QPalette pal = cp->palette();
    pal.setColor(QPalette::WindowText, Theme::c().secondaryText);
    cp->setPalette(pal);
    v->addWidget(cp);
    panel->setCentralWidget(body);
    panel->resize(QSize(290, 230) + QSize(Paint::shadowMargins().left() + Paint::shadowMargins().right(),
                                          Paint::shadowMargins().top() + Paint::shadowMargins().bottom()));
    panel->show();
}

QIcon appIcon(const QStringList &names, const QIcon &fallback)
{
    for (const QString &n : names)
        if (QIcon::hasThemeIcon(n))
            return QIcon::fromTheme(n);
    return fallback;
}
}
