#include "Chrome.h"

#include "FileUtil.h"
#include "Theme.h"

#include <QApplication>
#include <QDir>
#include <QDrag>
#include <QFile>
#include <QFileInfo>
#include <QHelpEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QPainterPath>
#include <QToolTip>
#include <QUrl>
#include <QWindow>

static QColor g118() { return QColor(118, 118, 118); }

static QString mavernixWindowSetting(const QString &key, const QString &fallback)
{
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/mavernix/plain.json");
    QFile f(cfg);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonValue v = QJsonDocument::fromJson(f.readAll()).object()
            .value(QStringLiteral("window")).toObject().value(key);
        if (v.isString())
            return v.toString();
    }
    return fallback;
}

static bool windowActive(const QWidget *w)
{
    return Theme::isActive(w);
}

static QPainterPath roundedRect(const QRectF &r, qreal radius)
{
    QPainterPath p;
    p.addRoundedRect(r, radius, radius);
    return p;
}

bool startWindowMoveIfDragged(QWidget *w, const QPoint &pressPos, const QPoint &pos, bool &armed)
{
    if (!armed || (pos - pressPos).manhattanLength() < 3)
        return false;
    armed = false;
    return Theme::startSystemMove(w);
}

SegButton::SegButton(const QVector<Glyph::Id> &glyphs, int segWidth, QWidget *parent)
    : QWidget(parent)
    , m_glyphs(glyphs)
    , m_enabled(glyphs.size(), true)
    , m_segWidth(segWidth)
{
    setFixedSize(sizeHint());
    setAttribute(Qt::WA_Hover, true);
}

QSize SegButton::sizeHint() const
{
    const int gap = m_separated && m_glyphs.size() > 1 ? 1 : 0;
    return QSize(m_glyphs.size() * m_segWidth + (m_glyphs.size() - 1) * gap + 1, 23);
}

void SegButton::setSeparated(bool on)
{
    if (m_separated == on)
        return;
    m_separated = on;
    setFixedSize(sizeHint());
    update();
}

void SegButton::setChecked(int seg)
{
    m_checked = seg;
    update();
}

void SegButton::setSegmentEnabled(int seg, bool on)
{
    if (seg >= 0 && seg < m_enabled.size() && m_enabled[seg] != on) {
        m_enabled[seg] = on;
        update();
    }
}

void SegButton::setMenu(QMenu *menu, bool showArrow)
{
    m_menu = menu;
    m_arrow = showArrow;
    update();
}

void SegButton::setToolTips(const QStringList &tips)
{
    m_tips = tips;
}

int SegButton::segmentAt(int x) const
{
    const int step = m_segWidth + (m_separated ? 1 : 0);
    return qBound(0, x / qMax(1, step), m_glyphs.size() - 1);
}

bool SegButton::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const int seg = segmentAt(he->pos().x());
        if (seg < m_tips.size())
            QToolTip::showText(he->globalPos(), m_tips[seg], this);
        return true;
    }
    return QWidget::event(e);
}

void SegButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const FinderColors &c = Theme::c();
    const int W = width();
    const int H = 22;
    const bool active = windowActive(this);
    const qreal radius = 3.5;

    const int n = m_glyphs.size();
    if (m_separated && n > 1) {
        const int gap = 1;
        for (int i = 0; i < n; ++i) {
            const qreal bx = i * (m_segWidth + gap);
            const QRectF bRect(bx, 0, m_segWidth, H);
            const bool on = i == m_pressed || (m_exclusive && i == m_checked);
            const bool drawBorder = (on ? c.btnPressedBorder.alpha() : qMax(c.btnBorderTop.alpha(), c.btnBorderBottom.alpha())) > 0;
            p.fillPath(roundedRect(bRect.translated(0, 1), radius), c.btnUnderHighlight);
            const QPainterPath bOuter = roundedRect(bRect, radius);
            const QPainterPath bFill = drawBorder ? roundedRect(bRect.adjusted(1, 1, -1, -1), radius - 1) : bOuter;
            if (on) {
                if (drawBorder)
                    p.fillPath(bOuter, c.btnPressedBorder);
                QLinearGradient pressed(0, 1, 0, H - 1);
                pressed.setColorAt(0, c.btnPressedTop);
                pressed.setColorAt(1, c.btnPressedBottom);
                p.fillPath(bFill, pressed);
            } else {
                if (drawBorder) {
                    QLinearGradient border(0, 0, 0, H);
                    border.setColorAt(0, c.btnBorderTop);
                    border.setColorAt(1, c.btnBorderBottom);
                    p.fillPath(bOuter, border);
                }
                QLinearGradient fill(0, 1, 0, H - 1);
                fill.setColorAt(0, c.btnTop);
                fill.setColorAt(1, c.btnBottom);
                p.fillPath(bFill, fill);
            }
        }
        if (!active)
            p.setOpacity(0.55);
        for (int i = 0; i < n; ++i) {
            const qreal bx = i * (m_segWidth + gap);
            const bool on = i == m_pressed || (m_exclusive && i == m_checked);
            QColor col = on ? c.glyphOn : c.glyph;
            QColor emb = on ? c.glyphOnEmboss : c.glyphEmboss;
            if (!m_enabled[i]) {
                col.setAlphaF(0.38);
                emb.setAlphaF(emb.alphaF() * 0.5);
            }
            const qreal cx = bx + m_segWidth / 2.0 + 0.5;
            Glyph::paintEmbossed(p, m_glyphs[i], QRectF(cx - 8, H / 2.0 - 8, 16, 16), col, emb);
        }
        return;
    }

    p.fillPath(roundedRect(QRectF(0, 1, W, H), radius), c.btnUnderHighlight);
    QLinearGradient border(0, 0, 0, H);
    border.setColorAt(0, c.btnBorderTop);
    border.setColorAt(1, c.btnBorderBottom);
    const QPainterPath outer = roundedRect(QRectF(0, 0, W, H), radius);
    p.fillPath(outer, border);
    const QPainterPath inner = roundedRect(QRectF(1, 1, W - 2, H - 2), radius - 1);
    QLinearGradient fill(0, 1, 0, H - 1);
    fill.setColorAt(0, c.btnTop);
    fill.setColorAt(1, c.btnBottom);
    p.fillPath(inner, fill);

    for (int i = 0; i < n; ++i) {
        const bool on = i == m_pressed || (m_exclusive && i == m_checked);
        if (!on)
            continue;
        const QRectF seg(i * m_segWidth, 0, m_segWidth + 1, H);
        p.save();
        p.setClipRect(seg);
        p.fillPath(outer, c.btnPressedBorder);
        QLinearGradient pressed(0, 1, 0, H - 1);
        pressed.setColorAt(0, c.btnPressedTop);
        pressed.setColorAt(1, c.btnPressedBottom);
        p.fillPath(inner, pressed);
        if (c.mojave) {
            p.restore();
            continue;
        }
        p.setClipPath(inner, Qt::IntersectClip);
        p.fillRect(QRectF(seg.x(), 1, seg.width(), 2), QColor(0, 0, 0, c.dark ? 60 : 30));
        p.fillRect(QRectF(seg.x() + 1, 1, 1, H - 2), QColor(0, 0, 0, 22));
        p.fillRect(QRectF(seg.right() - 2, 1, 1, H - 2), QColor(0, 0, 0, 22));
        p.restore();
    }
    for (int i = 1; i < n; ++i) {
        const bool nearOn = (m_exclusive && (i == m_checked || i - 1 == m_checked)) || i == m_pressed || i - 1 == m_pressed;
        p.fillRect(QRectF(i * m_segWidth, 1, 1, H - 2), nearOn ? c.btnPressedBorder : c.btnDivider);
    }

    if (!active)
        p.setOpacity(0.55);
    const bool pulldown = m_menu && m_arrow && n == 1;
    for (int i = 0; i < n; ++i) {
        const bool on = i == m_pressed || (m_exclusive && i == m_checked);
        QColor col = on ? c.glyphOn : c.glyph;
        QColor emb = on ? c.glyphOnEmboss : c.glyphEmboss;
        if (!m_enabled[i]) {
            col.setAlphaF(0.38);
            emb.setAlphaF(emb.alphaF() * 0.5);
        }
        const qreal cx = pulldown ? 15 : i * m_segWidth + m_segWidth / 2.0 + 0.5;
        Glyph::paintEmbossed(p, m_glyphs[i], QRectF(cx - 8, H / 2.0 - 8, 16, 16), col, emb);
        if (pulldown)
            Glyph::paintEmbossed(p, Glyph::Dropdown, QRectF(W - 18, H / 2.0 - 7.5, 16, 16), col, emb);
    }
}

void SegButton::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const int seg = segmentAt(e->pos().x());
    if (!m_enabled[seg])
        return;
    m_pressed = seg;
    update();
    if (m_menu) {
        emit aboutToShowMenu();
        m_menu->exec(mapToGlobal(QPoint(0, height() + 1)));
        m_pressed = -1;
        update();
    }
}

void SegButton::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_pressed < 0)
        return;
    const int seg = m_pressed;
    m_pressed = -1;
    update();
    if (rect().contains(e->pos()) && segmentAt(e->pos().x()) == seg) {
        if (m_exclusive)
            m_checked = seg;
        emit clicked(seg);
    }
}

SearchField::SearchField(QWidget *parent)
    : QWidget(parent)
    , m_edit(new QLineEdit(this))
{
    m_edit->setFrame(false);
    m_edit->setFocusPolicy(Qt::ClickFocus);
    m_edit->setFont(Theme::font(12));
    m_edit->setAttribute(Qt::WA_MacShowFocusRect, false);
    m_edit->installEventFilter(this);
    auto styleEdit = [this] {
        const FinderColors &c = Theme::c();
        m_edit->setStyleSheet(QStringLiteral("QLineEdit{background:transparent;border:none;padding:0;color:%1;"
                                             "selection-background-color:%2;selection-color:%3;}")
                                  .arg(c.fieldText.name(), c.listSel.name(), c.listSelText.name()));
    };
    styleEdit();
    connect(&Theme::instance(), &Theme::changed, this, styleEdit);
    auto placeholder = [this] { m_edit->setPlaceholderText(Theme::mojave() ? tr("Search") : QString()); };
    placeholder();
    connect(&Theme::instance(), &Theme::changed, this, placeholder);
    connect(m_edit, &QLineEdit::textEdited, this, [this](const QString &t) {
        update();
        emit textEdited(t);
    });
    connect(m_edit, &QLineEdit::returnPressed, this, &SearchField::returnPressed);
    setCursor(Qt::IBeamCursor);
    setFixedHeight(29);
}

QString SearchField::text() const
{
    return m_edit->text();
}

void SearchField::clear()
{
    m_edit->clear();
    update();
}

void SearchField::focusField()
{
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
}

QRectF SearchField::fieldRect() const
{
    return QRectF(3, 3, width() - 6, 22);
}

void SearchField::resizeEvent(QResizeEvent *)
{
    const QRectF f = fieldRect();
    m_edit->setGeometry(int(f.x()) + 22, int(f.y()) + 3, int(f.width()) - 22 - 22, 16);
}

void SearchField::paintEvent(QPaintEvent *)
{
    const FinderColors &c = Theme::c();
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, c.fieldText);
    if (c.mojave)
        pal.setColor(QPalette::PlaceholderText, c.dark ? QColor(143, 143, 146) : QColor(170, 170, 170));
    if (pal != m_edit->palette())
        m_edit->setPalette(pal);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF f = fieldRect();
    if (c.mojave) {
        const qreal hh = f.height();
        if (c.dark) {
            QLinearGradient g(f.topLeft(), f.bottomLeft());
            g.setColorAt(0, QColor(112, 112, 115));
            g.setColorAt(0.5 / hh, QColor(112, 112, 115));
            g.setColorAt(0.5 / hh + 0.001, QColor(106, 106, 109));
            g.setColorAt(1, QColor(102, 102, 105));
            p.fillPath(roundedRect(f, 5), g);
        } else {
            QLinearGradient edge(f.topLeft(), f.bottomLeft());
            edge.setColorAt(0, QColor(0, 0, 0, 26));
            edge.setColorAt(1 - 1 / hh, QColor(0, 0, 0, 26));
            edge.setColorAt(1, QColor(0, 0, 0, 62));
            p.fillPath(roundedRect(f, 5), edge);
            QLinearGradient face(f.topLeft(), f.bottomLeft());
            face.setColorAt(0, QColor(252, 252, 252));
            face.setColorAt(0.1, QColor(246, 246, 246));
            face.setColorAt(1, QColor(243, 243, 243));
            p.fillPath(roundedRect(f.adjusted(0.5, 0.5, -0.5, -0.5), 4.5), face);
        }
        if (m_edit->hasFocus()) {
            p.setPen(QPen(c.focusRing, 3.0));
            p.setBrush(Qt::NoBrush);
            p.drawPath(roundedRect(f.adjusted(-1, -1, 1, 1), 6));
        }
        const QColor icon = c.dark ? QColor(233, 233, 233) : QColor(85, 85, 85);
        Glyph::paint(p, Glyph::Search, QRectF(f.x() + 5, f.y() + (hh - 16) / 2, 16, 16), icon);
        if (!m_edit->text().isEmpty())
            Glyph::paint(p, Glyph::ClearField, QRectF(f.right() - 19, f.y() + (hh - 16) / 2, 16, 16), c.fieldIcon);
        return;
    }
    const qreal r = f.height() / 2;
    p.fillPath(roundedRect(f.translated(0, 1), r), c.btnUnderHighlight);
    QLinearGradient border(0, f.top(), 0, f.bottom());
    border.setColorAt(0, c.fieldBorderTop);
    border.setColorAt(1, c.fieldBorderBottom);
    p.fillPath(roundedRect(f, r), border);
    const QRectF in = f.adjusted(1, 1, -1, -1);
    QLinearGradient fill(0, in.top(), 0, in.bottom());
    fill.setColorAt(0, c.fieldShade);
    fill.setColorAt(2.0 / in.height(), c.fieldFill);
    fill.setColorAt(1, c.fieldFill);
    p.fillPath(roundedRect(in, r - 1), fill);
    if (m_edit->hasFocus()) {
        p.setPen(QPen(c.focusRing, 3.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(roundedRect(f.adjusted(-1, -1, 1, 1), r + 1));
    }
    Glyph::paint(p, Glyph::Search, QRectF(f.x() + 6, f.y() + 3, 16, 16), c.fieldIcon);
    if (!m_edit->text().isEmpty())
        Glyph::paint(p, Glyph::ClearField, QRectF(f.right() - 19, f.y() + 3, 16, 16), c.fieldIcon);
}

void SearchField::mousePressEvent(QMouseEvent *e)
{
    const QRectF f = fieldRect();
    if (!m_edit->text().isEmpty() && e->pos().x() > f.right() - 20) {
        clear();
        emit cleared();
        return;
    }
    m_edit->setFocus(Qt::MouseFocusReason);
}

bool SearchField::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit) {
        if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
            update();
        if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
            clear();
            emit cleared();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

TitleToolbar::TitleToolbar(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    nav = new SegButton({Glyph::Back, Glyph::Forward}, 26, this);
    nav->setSeparated(Theme::mojave());
    nav->setToolTips({tr("Back"), tr("Forward")});
    view = new SegButton({Glyph::ViewIcons, Glyph::ViewList, Glyph::ViewColumns, Glyph::ViewCoverFlow}, Theme::mojave() ? 27 : 28, this);
    view->setExclusive(true);
    view->setToolTips({tr("Icons"), tr("List"), tr("Columns"), Theme::mojave() ? tr("Gallery") : tr("Cover Flow")});
    const int menuW = Theme::mojave() ? 46 : 39, plainW = Theme::mojave() ? 38 : 39;
    arrange = new SegButton({Glyph::Arrange}, menuW, this);
    arrange->setToolTips({tr("Arrange")});
    share = new SegButton({Glyph::Share}, plainW, this);
    share->setToolTips({tr("Share")});
    tags = new SegButton({Glyph::Tags}, plainW, this);
    tags->setToolTips({tr("Edit Tags")});
    quickLook = new SegButton({Glyph::QuickLook}, 39, this);
    quickLook->setToolTips({tr("Quick Look")});
    action = new SegButton({Glyph::Action}, menuW, this);
    newItem = new SegButton({Glyph::NewItem}, 39, this);
    action->setToolTips({tr("Action")});
    newItem->setToolTips({tr("New Folder or Document")});
    search = new SearchField(this);
    setTabsVisible(false);
}

void TitleToolbar::setTitle(const QString &title, const QIcon &icon)
{
    m_title = title;
    m_icon = icon;
    update(QRect(0, 0, width(), m_titleHeight));
}

void TitleToolbar::setProxyPath(const QString &path)
{
    m_proxyPath = path;
}

void TitleToolbar::setTabsVisible(bool visible)
{
    m_tabs = visible;
    setFixedHeight(gradientHeight() + (visible ? 0 : 1));
    update();
}

void TitleToolbar::setToolbarVisible(bool visible)
{
    m_barHidden = !visible;
    setTabsVisible(m_tabs);
    relayout();
}

void TitleToolbar::setSystemTitleBar(bool system)
{
    m_system = system;
    m_titleHeight = system ? 0 : 22;
    setTabsVisible(m_tabs);
    relayout();
}

void TitleToolbar::setSquareCorners(bool square)
{
    m_square = square;
    update();
}

void TitleToolbar::resizeEvent(QResizeEvent *)
{
    relayout();
}

void TitleToolbar::relayout()
{
    const int y = m_titleHeight + 2;
    if (Theme::snowLeopard()) {
        nav->move(8, y);
        view->move(70, y);
        action->move(188, y);
        for (SegButton *b : {arrange, share, tags, quickLook, newItem})
            b->hide();
        for (SegButton *b : {nav, view, action})
            b->setVisible(!m_barHidden);
        search->setVisible(!m_barHidden);
        if (m_barHidden)
            return;
        const int right = width() - 8;
        const int w = qBound(120, right - (action->geometry().right() + 24), 243);
        search->setGeometry(right - w - 3, y - 3, w + 6, 29);
        return;
    }
    const bool moj = Theme::mojave();
    nav->move(7, y);
    view->move(moj ? 158 : 140, y);
    const bool lion = Theme::mountainLion();
    arrange->move(moj ? 276 : lion ? 308 : 260, y);
    action->move(moj ? 330 : lion ? 260 : 308, y);
    share->move(moj ? 384 : 356, y);
    tags->move(moj ? 430 : 404, y);
    quickLook->hide();
    newItem->hide();

    const int right = width() - (moj ? 4 : 5);
    const int minSearch = 120, maxSearch = moj ? 328 : 329;
    const QList<SegButton *> order = lion ? QList<SegButton *>{share, arrange, action} : QList<SegButton *>{tags, share, action, arrange};
    int lastRight = (lion ? share : tags)->geometry().right();
    for (SegButton *b : {nav, view, arrange, action, share, tags})
        b->setVisible(!m_barHidden && !(lion && b == tags));
    search->setVisible(!m_barHidden);
    if (m_barHidden)
        return;
    for (SegButton *b : order) {
        if (right - (lastRight + 24) >= minSearch)
            break;
        b->hide();
        lastRight = b->x() - 8;
    }
    const int w = qBound(minSearch, right - (lastRight + 24), maxSearch);
    search->setGeometry(right - w - 3, y - 3, w + 6, 29);
}

int TitleToolbar::lightAt(const QPoint &p) const
{
    if (m_system)
        return -1;
    for (int i = 0; i < 3; ++i)
        if (lightRect(i).adjusted(-2, -2, 2, 2).contains(p))
            return i;
    if (fullscreenRect().contains(p) && !Theme::mojave())
        return 3;
    return -1;
}

void TitleToolbar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const FinderColors &c = Theme::c();
    const bool active = windowActive(this);
    const int w = width();
    const int gh = gradientHeight();
    const qreal r = (m_square || m_system) ? 0 : 4.5;

    QPainterPath shape;
    shape.moveTo(0, height());
    shape.lineTo(0, r);
    if (r > 0)
        shape.arcTo(QRectF(0, 0, 2 * r, 2 * r), 180, -90);
    shape.lineTo(w - r, 0);
    if (r > 0)
        shape.arcTo(QRectF(w - 2 * r, 0, 2 * r, 2 * r), 90, -90);
    shape.lineTo(w, height());
    shape.closeSubpath();

    QLinearGradient g(0, 0, 0, gh);
    g.setColorAt(0, active ? c.toolbarTop : c.toolbarTopInactive);
    if (active && c.toolbarMid.isValid())
        g.setColorAt(0.45, c.toolbarMid);
    g.setColorAt(1, active ? c.toolbarBottom : c.toolbarBottomInactive);
    p.fillPath(shape, g);
    p.save();
    p.setClipPath(shape);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRect(0, 0, w, 1), c.toolbarHighlight);
    if (!m_tabs)
        p.fillRect(QRect(0, gh, w, 1), active ? c.toolbarLine : c.toolbarLineInactive);
    p.restore();

    if (m_system)
        return;
    for (int i = 0; i < 3; ++i)
        Glyph::trafficLight(p, lightRect(i), Glyph::Light(i), active, m_hoverLights, m_pressedLight == i);
    if (c.snowLeopard) {
        const QRectF pill = QRectF(w - 28, 6, 20, 10);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, c.dark ? 20 : 120));
        p.drawRoundedRect(pill.translated(0, 0.8), 5, 5);
        p.setBrush(c.dark ? QColor(20, 20, 20) : (active ? g118() : QColor(160, 160, 160)));
        p.drawRoundedRect(pill, 5, 5);
        const QRectF in = pill.adjusted(0.9, 0.9, -0.9, -0.9);
        QLinearGradient lg(in.topLeft(), in.bottomLeft());
        const bool down = m_pressedLight == 3;
        lg.setColorAt(0, down ? QColor(170, 170, 170) : c.dark ? QColor(120, 120, 120) : Qt::white);
        lg.setColorAt(0.5, down ? QColor(190, 190, 190) : c.dark ? QColor(96, 96, 96) : QColor(238, 238, 238));
        lg.setColorAt(0.51, down ? QColor(195, 195, 195) : c.dark ? QColor(84, 84, 84) : QColor(222, 222, 222));
        lg.setColorAt(1, down ? QColor(210, 210, 210) : c.dark ? QColor(104, 104, 104) : QColor(250, 250, 250));
        p.setBrush(lg);
        p.drawRoundedRect(in, in.height() / 2, in.height() / 2);
        p.restore();
    } else if (!c.mojave) {
        Glyph::fullscreenButton(p, fullscreenRect(), c.dark);
    }

    const QFont f = Theme::font(13);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int maxText = qMax(0, w - 2 * 80 - 20);
    const QString text = fm.elidedText(m_title, Qt::ElideMiddle, maxText);
    const int tw = fm.horizontalAdvance(text);
    const int total = (m_icon.isNull() ? 0 : 20) + tw;
    int x = (w - total) / 2;
    const int titleStart = x;
    if (!m_icon.isNull()) {
        m_iconRect = QRect(x, 3, 16, 16);
        m_icon.paint(&p, m_iconRect, Qt::AlignCenter, active ? QIcon::Normal : QIcon::Disabled);
        x += 20;
    } else {
        m_iconRect = QRect();
    }
    m_titleRect = QRect(titleStart, 0, total, m_titleHeight);
    p.setPen(active ? c.titleText : c.titleTextInactive);
    if (!c.dark && active) {
        p.save();
        p.setPen(QColor(255, 255, 255, 110));
        p.drawText(QRect(x, 1, tw + 2, m_titleHeight), Qt::AlignLeft | Qt::AlignVCenter, text);
        p.restore();
    }
    p.drawText(QRect(x, 0, tw + 2, m_titleHeight), Qt::AlignLeft | Qt::AlignVCenter, text);
}

void TitleToolbar::mousePressEvent(QMouseEvent *e)
{
    const bool inTitle = !m_system && m_titleRect.isValid()
        && m_titleRect.adjusted(-6, 0, 6, 0).contains(e->pos());
    const bool contextClick = e->button() == Qt::RightButton
        || (e->button() == Qt::LeftButton && (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)));
    if (contextClick) {
        if (inTitle) {
            emit titlePathMenuRequested(mapToGlobal(QPoint(qMax(0, m_titleRect.left() - 22), 0)));
            return;
        }
        if (e->button() == Qt::RightButton && lightAt(e->pos()) < 0) {
            emit toolbarContextMenuRequested(mapToGlobal(e->pos()));
            return;
        }
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    const int light = lightAt(e->pos());
    if (light >= 0) {
        m_pressedLight = light;
        update();
        return;
    }
    m_pressPos = e->pos();
    if (!m_proxyPath.isEmpty() && m_iconRect.isValid() && m_iconRect.adjusted(-2, -2, 2, 2).contains(e->pos())) {
        m_proxyDragArmed = true;
        m_dragArmed = false;
        return;
    }
    m_proxyDragArmed = false;
    m_dragArmed = true;
}

void TitleToolbar::mouseMoveEvent(QMouseEvent *e)
{
    const bool hover = !m_system && QRectF(4, 0, 64, 20).contains(e->pos());
    if (hover != m_hoverLights) {
        m_hoverLights = hover;
        update(QRect(0, 0, 80, 22));
    }
    if (m_proxyDragArmed && (e->buttons() & Qt::LeftButton)
        && (e->pos() - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        m_proxyDragArmed = false;
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setUrls({QUrl::fromLocalFile(m_proxyPath)});
        drag->setMimeData(mime);
        if (!m_icon.isNull())
            drag->setPixmap(m_icon.pixmap(16, 16));
        drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
        return;
    }
    if (e->buttons() & Qt::LeftButton)
        startWindowMoveIfDragged(this, m_pressPos, e->pos(), m_dragArmed);
}

void TitleToolbar::mouseReleaseEvent(QMouseEvent *e)
{
    m_dragArmed = false;
    m_proxyDragArmed = false;
    const int pressed = m_pressedLight;
    m_pressedLight = -1;
    update(QRect(0, 0, 80, 22));
    if (pressed < 0 || lightAt(e->pos()) != pressed)
        return;
    switch (pressed) {
    case 0: emit closeClicked(); break;
    case 1: emit minimizeClicked(); break;
    case 2:
        if (!Theme::mojave() || (e->modifiers() & Qt::AltModifier) ||
            mavernixWindowSetting(QStringLiteral("green_button"), QStringLiteral("fullscreen")) == QLatin1String("zoom"))
            emit zoomClicked();
        else
            emit fullscreenClicked();
        break;
    case 3: emit fullscreenClicked(); break;
    }
}

void TitleToolbar::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && lightAt(e->pos()) < 0) {
        const QString act = mavernixWindowSetting(QStringLiteral("title_double_click"), QStringLiteral("maximize"));
        if (act == QLatin1String("maximize"))
            emit zoomClicked();
        else if (act == QLatin1String("minimize"))
            emit minimizeClicked();
    }
}

void TitleToolbar::leaveEvent(QEvent *)
{
    if (m_hoverLights) {
        m_hoverLights = false;
        update(QRect(0, 0, 80, 22));
    }
}

TabBar::TabBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(23);
    setMouseTracking(true);
}

void TabBar::setTabs(const QStringList &titles, int current)
{
    m_titles = titles;
    m_current = current;
    update();
}

QRect TabBar::tabRect(int i) const
{
    const int left = 9, plus = 25;
    const int n = qMax(1, m_titles.size());
    const int avail = width() - left - plus;
    const int x0 = left + avail * i / n;
    const int x1 = left + avail * (i + 1) / n;
    return QRect(x0, 0, x1 - x0, 22);
}

QRect TabBar::closeRect(int i) const
{
    const QRect r = tabRect(i);
    return QRect(r.x() + 4, 3, 16, 16);
}

int TabBar::tabAt(const QPoint &p) const
{
    for (int i = 0; i < m_titles.size(); ++i)
        if (tabRect(i).contains(p))
            return i;
    return -1;
}

void TabBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const FinderColors &c = Theme::c();
    const bool active = windowActive(this);
    const int w = width();

    QLinearGradient bg(0, 1, 0, 22);
    bg.setColorAt(0, c.tabTop);
    bg.setColorAt(0.3, c.tabBottom);
    bg.setColorAt(1, c.tabBottom);
    p.fillRect(QRect(0, 0, w, 22), bg);
    p.fillRect(QRect(0, 0, w, 1), c.tabLine);
    p.fillRect(QRect(0, 1, w, 1), c.tabShade);
    p.fillRect(QRect(0, 22, w, 1), active ? c.toolbarLine : c.toolbarLineInactive);

    for (int i = 1; i < m_titles.size(); ++i)
        if (i != m_current && i - 1 != m_current)
            p.fillRect(QRect(tabRect(i).x(), 0, 1, 22), c.tabLine);
    p.fillRect(QRect(w - 25, 0, 1, 22), c.tabLine);

    if (m_current >= 0 && m_current < m_titles.size()) {
        const QRect r = tabRect(m_current);
        QLinearGradient g(0, 0, 0, 22);
        g.setColorAt(0, active ? c.toolbarBottom : c.toolbarBottomInactive);
        g.setColorAt(1, active ? c.tabActiveBottom : c.toolbarBottomInactive);
        p.fillRect(QRect(r.x(), 0, r.width(), 22), g);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(c.tabLine, 1));
        p.setBrush(Qt::NoBrush);
        QPainterPath edges;
        const qreal l = r.x() + 0.5, rr = r.right() + 0.5;
        edges.moveTo(l - 4, 0.5);
        edges.quadTo(l, 0.5, l, 4.5);
        edges.lineTo(l, 22);
        edges.moveTo(rr + 4, 0.5);
        edges.quadTo(rr, 0.5, rr, 4.5);
        edges.lineTo(rr, 22);
        p.drawPath(edges);
        p.setRenderHint(QPainter::Antialiasing, false);
    }

    p.setFont(Theme::font(11, true));
    for (int i = 0; i < m_titles.size(); ++i) {
        const QRect r = tabRect(i).adjusted(22, 0, -22, 0);
        p.setPen(i == m_current ? c.tabTextActive : c.tabText);
        p.drawText(r, Qt::AlignCenter, p.fontMetrics().elidedText(m_titles[i], Qt::ElideMiddle, r.width()));
        if (i == m_hover)
            Glyph::paint(p, Glyph::Close, closeRect(i), c.tabText);
    }
    Glyph::paint(p, Glyph::Plus, QRectF(w - 21, 3, 16, 16), c.tabText);
}

void TabBar::mousePressEvent(QMouseEvent *e)
{
    const int i = tabAt(e->pos());
    if (e->button() == Qt::MiddleButton && i >= 0) {
        emit tabClosed(i);
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    if (e->pos().x() >= width() - 25) {
        emit newTabClicked();
        return;
    }
    if (i < 0)
        return;
    if (closeRect(i).contains(e->pos()))
        emit tabClosed(i);
    else
        emit tabClicked(i);
}

void TabBar::mouseReleaseEvent(QMouseEvent *) {}

void TabBar::mouseMoveEvent(QMouseEvent *e)
{
    const int i = tabAt(e->pos());
    if (i != m_hover) {
        m_hover = i;
        update();
    }
}

void TabBar::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}

PathBar::PathBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(23);
}

void PathBar::setPath(const QString &path)
{
    m_crumbs.clear();
    QString p = QDir::cleanPath(path);
    QStringList chain;
    for (;;) {
        chain.prepend(p);
        if (p == QLatin1String("/") || p.isEmpty())
            break;
        p = QFileInfo(p).absolutePath();
    }
    for (const QString &c : chain) {
        const QFileInfo fi(c);
        m_crumbs.append({c, FileUtil::displayName(fi), FileUtil::icon(fi), QRect()});
    }
    layoutCrumbs();
    update();
}

void PathBar::setLabel(const QString &text, const QIcon &icon)
{
    m_crumbs = {{QString(), text, icon, QRect()}};
    layoutCrumbs();
    update();
}

void PathBar::layoutCrumbs()
{
    const QFontMetrics fm(Theme::font(12));
    const int avail = width() - 22;
    QVector<int> textW;
    int total = 0;
    for (const Crumb &c : m_crumbs) {
        textW << fm.horizontalAdvance(c.name) + 2;
        total += 16 + 3 + textW.last() + 19;
    }
    for (int i = 0; i < textW.size() - 1 && total > avail; ++i) {
        const int give = qMin(textW[i] - 24, total - avail);
        if (give > 0) {
            textW[i] -= give;
            total -= give;
        }
    }
    int x = 11;
    for (int i = 0; i < m_crumbs.size(); ++i) {
        m_crumbs[i].rect = QRect(x, 1, 16 + 3 + qMax(0, textW[i]), 22);
        x = m_crumbs[i].rect.right() + 1 + 19;
    }
}

void PathBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const FinderColors &c = Theme::c();
    p.fillRect(rect(), c.pathBg);
    p.fillRect(QRect(0, 0, width(), 1), c.pathLine);
    layoutCrumbs();
    p.setFont(Theme::font(12));
    for (int i = 0; i < m_crumbs.size(); ++i) {
        const Crumb &cr = m_crumbs[i];
        cr.icon.paint(&p, QRect(cr.rect.x(), cr.rect.y() + 3, 16, 16));
        p.setPen(c.pathText);
        const QRect tr(cr.rect.x() + 19, cr.rect.y(), cr.rect.width() - 19, 21);
        p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(cr.name, Qt::ElideMiddle, tr.width()));
        if (i + 1 < m_crumbs.size())
            Glyph::paint(p, Glyph::PathArrow, QRectF(cr.rect.right() + 2, cr.rect.y() + 2.5, 16, 16), c.pathArrow);
    }
}

void PathBar::mousePressEvent(QMouseEvent *e)
{
    for (const Crumb &c : m_crumbs)
        if (c.rect.contains(e->pos()) && !c.path.isEmpty())
            emit pathClicked(c.path);
}

StatusBar::StatusBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(24);
    setMouseTracking(true);
}

void StatusBar::setText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        update();
    }
}

void StatusBar::setTextClickable(bool on)
{
    m_clickable = on;
    if (!on)
        unsetCursor();
}

QRect StatusBar::textBounds() const
{
    const QRect tr(m_slider ? 130 : 10, 1, width() - (m_slider ? 260 : 20), height() - 1);
    const QFontMetrics fm(Theme::font(12));
    const int w = qMin(tr.width(), fm.horizontalAdvance(m_text)) + 12;
    return QRect(tr.center().x() - w / 2, 0, w, height());
}

void StatusBar::setSliderVisible(bool visible)
{
    m_slider = visible;
    update();
}

void StatusBar::setSliderValue(int px)
{
    m_value = px;
    update();
}

void StatusBar::setSquareCorners(bool square)
{
    m_square = square;
    update();
}

QRect StatusBar::trackRect() const
{
    return QRect(width() - 112, 7, 82, 11);
}

void StatusBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const FinderColors &c = Theme::c();
    const bool active = windowActive(this);
    const int w = width(), h = height();
    const qreal r = m_square ? 0 : 4.5;

    QPainterPath shape;
    shape.moveTo(0, 0);
    shape.lineTo(w, 0);
    shape.lineTo(w, h - r);
    if (r > 0)
        shape.arcTo(QRectF(w - 2 * r, h - 2 * r, 2 * r, 2 * r), 0, -90);
    shape.lineTo(r, h);
    if (r > 0)
        shape.arcTo(QRectF(0, h - 2 * r, 2 * r, 2 * r), 270, -90);
    shape.closeSubpath();
    QLinearGradient g(0, 2, 0, h);
    g.setColorAt(0, active ? c.statusTop : c.statusTopInactive);
    g.setColorAt(1, active ? c.statusBottom : c.statusBottomInactive);
    p.fillPath(shape, g);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRect(0, 0, w, 1), c.statusLine);
    p.fillRect(QRect(0, 1, w, 1), c.statusHighlight);

    p.setFont(Theme::font(12));
    p.setPen(active ? c.statusText : c.titleTextInactive);
    const QRect tr(m_slider ? 130 : 10, 1, w - (m_slider ? 260 : 20), h - 1);
    p.drawText(tr, Qt::AlignCenter, p.fontMetrics().elidedText(m_text, Qt::ElideRight, tr.width()));

    if (m_slider) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRect t = trackRect();
        const QColor glyph = c.dark ? QColor(200, 200, 200) : QColor(110, 110, 110);
        p.setPen(QPen(glyph, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(t.x() - 14.5, t.center().y() - 2.5, 6, 5));
        p.drawRect(QRectF(t.right() + 6.5, t.center().y() - 5.5, 11, 10));
        const qreal ty = t.center().y() + 0.5;
        p.setPen(QPen(c.dark ? QColor(20, 20, 20) : QColor(120, 120, 120), 3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(t.x() + 4, ty), QPointF(t.right() - 4, ty));
        p.setPen(QPen(c.dark ? QColor(90, 90, 90) : QColor(200, 200, 200), 1.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(t.x() + 4, ty + 0.5), QPointF(t.right() - 4, ty + 0.5));
        const qreal f = (m_value - 16) / qreal(256 - 16);
        const QPointF knob(t.x() + 5 + f * (t.width() - 10), ty);
        QLinearGradient kg(knob.x(), knob.y() - 5.5, knob.x(), knob.y() + 5.5);
        kg.setColorAt(0, c.dark ? QColor(200, 200, 200) : Qt::white);
        kg.setColorAt(1, c.dark ? QColor(140, 140, 140) : QColor(214, 214, 214));
        p.setPen(QPen(c.dark ? QColor(30, 30, 30) : QColor(130, 130, 130), 1));
        p.setBrush(kg);
        p.drawEllipse(knob, 5.5, 5.5);
    }
}

void StatusBar::setFromX(int x)
{
    const QRect t = trackRect();
    const qreal f = qBound(0.0, (x - t.x() - 5) / qreal(t.width() - 10), 1.0);
    const int v = int(16 + f * (256 - 16));
    const int snapped = v < 24 ? 16 : v;
    if (snapped != m_value) {
        m_value = snapped;
        update();
        emit sliderMoved(m_value);
    }
}

void StatusBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    if (m_slider && trackRect().adjusted(-4, -4, 4, 4).contains(e->pos())) {
        m_dragging = true;
        setFromX(e->pos().x());
        return;
    }
    m_pressPos = e->pos();
    m_dragArmed = true;
}

void StatusBar::mouseMoveEvent(QMouseEvent *e)
{
    if (m_clickable && !(e->buttons() & Qt::LeftButton))
        setCursor(textBounds().contains(e->pos()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (m_dragging)
        setFromX(e->pos().x());
    else if (e->buttons() & Qt::LeftButton)
        startWindowMoveIfDragged(this, m_pressPos, e->pos(), m_dragArmed);
}

void StatusBar::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragArmed && !m_dragging && m_clickable && textBounds().contains(e->pos()))
        emit textClicked(mapToGlobal(QPoint(textBounds().center().x(), 2)));
    m_dragging = false;
    m_dragArmed = false;
}

ScopeBar::ScopeBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(26);
}

void ScopeBar::setScopes(const QStringList &scopes, int current)
{
    m_scopes = scopes;
    m_current = current;
    update();
}

void ScopeBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const FinderColors &c = Theme::c();
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, c.scopeTop);
    g.setColorAt(1, c.scopeBottom);
    p.fillRect(rect(), g);
    p.fillRect(QRect(0, height() - 1, width(), 1), c.scopeLine);

    p.setFont(Theme::font(12, true));
    p.setPen(c.scopeText);
    const QString label = tr("Search:");
    p.drawText(QRect(10, 0, 80, height() - 1), Qt::AlignLeft | Qt::AlignVCenter, label);
    int x = 10 + p.fontMetrics().horizontalAdvance(label) + 10;
    m_rects.clear();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < m_scopes.size(); ++i) {
        const QFontMetrics fm(Theme::font(12, i == m_current));
        const QRect r(x, 4, fm.horizontalAdvance(m_scopes[i]) + 18, 17);
        m_rects << r;
        if (i == m_current) {
            p.setPen(Qt::NoPen);
            p.setBrush(c.dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 52));
            p.drawRoundedRect(QRectF(r), 8.5, 8.5);
        }
        p.setFont(Theme::font(12, i == m_current));
        p.setPen(i == m_current && !c.dark ? Qt::white : c.scopeText);
        p.drawText(r, Qt::AlignCenter, m_scopes[i]);
        x = r.right() + 8;
    }

    const QRectF b = QRectF(saveRect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient bg(b.topLeft(), b.bottomLeft());
    if (c.dark) {
        bg.setColorAt(0, m_savePressed ? QColor(60, 60, 62) : QColor(92, 92, 94));
        bg.setColorAt(1, m_savePressed ? QColor(50, 50, 52) : QColor(74, 74, 76));
    } else {
        bg.setColorAt(0, m_savePressed ? QColor(210, 210, 210) : QColor(255, 255, 255));
        bg.setColorAt(1, m_savePressed ? QColor(196, 196, 196) : QColor(236, 236, 236));
    }
    p.setPen(QPen(c.dark ? QColor(20, 20, 20) : QColor(0, 0, 0, 80), 1));
    p.setBrush(bg);
    p.drawRoundedRect(b, 4, 4);
    p.setFont(Theme::font(11));
    p.setPen(c.dark ? QColor(230, 230, 230) : QColor(30, 30, 30));
    p.drawText(saveRect(), Qt::AlignCenter, tr("Save"));
}

QRect ScopeBar::saveRect() const
{
    const int w = QFontMetrics(Theme::font(11)).horizontalAdvance(tr("Save")) + 22;
    return QRect(width() - w - 10, 4, w, 17);
}

void ScopeBar::mouseReleaseEvent(QMouseEvent *e)
{
    const bool was = m_savePressed;
    m_savePressed = false;
    update();
    if (was && saveRect().contains(e->pos()))
        emit saveClicked();
}

void ScopeBar::mousePressEvent(QMouseEvent *e)
{
    if (saveRect().contains(e->pos())) {
        m_savePressed = true;
        update();
        return;
    }
    for (int i = 0; i < m_rects.size(); ++i) {
        if (m_rects[i].contains(e->pos()) && i != m_current) {
            m_current = i;
            update();
            emit scopeChanged(i);
        }
    }
}

namespace Frame {
const int kShadowBlur = 7;
const int kShadowOffsetY = 8;
const int kShadowCore = 40;

bool ownShadow()
{
    const QSettings s;
    if (s.contains(QStringLiteral("Window/Shadow")))
        return s.value(QStringLiteral("Window/Shadow")).toBool();
    static const bool framedByCompositor = [] {
        if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") || qEnvironmentVariableIsSet("SWAYSOCK") ||
            qEnvironmentVariableIsSet("NIRI_SOCKET"))
            return true;
        const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
        for (const char *wm : {"hyprland", "sway", "niri", "river"})
            if (desktop.contains(QLatin1String(wm)))
                return true;
        return false;
    }();
    return !framedByCompositor;
}

QMargins shadowMargins()
{
    return QMargins(22, 14, 22, 30);
}

void blurAlpha(QImage &img, int radius)
{
    const int w = img.width(), h = img.height();
    QVector<int> a(w * h), t(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            a[y * w + x] = qAlpha(img.pixel(x, y));
    const int div = 2 * radius + 1;
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            int sum = 0;
            for (int x = -radius; x <= radius; ++x)
                sum += (x >= 0 && x < w) ? a[y * w + x] : 0;
            for (int x = 0; x < w; ++x) {
                t[y * w + x] = sum / div;
                const int out = x - radius, in = x + radius + 1;
                sum += (in < w ? a[y * w + in] : 0) - (out >= 0 ? a[y * w + out] : 0);
            }
        }
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int y = -radius; y <= radius; ++y)
                sum += (y >= 0 && y < h) ? t[y * w + x] : 0;
            for (int y = 0; y < h; ++y) {
                a[y * w + x] = sum / div;
                const int out = y - radius, in = y + radius + 1;
                sum += (in < h ? t[in * w + x] : 0) - (out >= 0 ? t[out * w + x] : 0);
            }
        }
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            img.setPixel(x, y, qRgba(0, 0, 0, a[y * w + x]));
}

QImage makeShadow(int alpha)
{
    const QMargins m = shadowMargins();
    QImage img(m.left() + m.right() + kShadowCore, m.top() + m.bottom() + kShadowCore,
               QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, alpha));
        p.drawRoundedRect(QRectF(m.left(), m.top() + kShadowOffsetY, kShadowCore, kShadowCore), 5, 5);
    }
    blurAlpha(img, kShadowBlur);
    return img;
}

void drawNinePatch(QPainter &p, const QRect &target, const QImage &src, const QMargins &b)
{
    const int sw = src.width(), sh = src.height();
    const int tw = target.width(), th = target.height();
    const int xs[4] = {0, b.left(), sw - b.right(), sw};
    const int ys[4] = {0, b.top(), sh - b.bottom(), sh};
    const int xt[4] = {target.x(), target.x() + b.left(), target.x() + tw - b.right(), target.x() + tw};
    const int yt[4] = {target.y(), target.y() + b.top(), target.y() + th - b.bottom(), target.y() + th};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            if (i == 1 && j == 1)
                continue;
            p.drawImage(QRect(xt[i], yt[j], xt[i + 1] - xt[i], yt[j + 1] - yt[j]),
                        src, QRect(xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j]));
        }
}
}
