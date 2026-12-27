#include "AquaWindow.h"
#include "AquaPaint.h"
#include "AquaTheme.h"

#ifdef HAVE_DBUS
#include "DBusMenuExporter.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#endif
#ifdef HAVE_WAYLAND_APPMENU
#include "WaylandAppMenu.h"
#include <qpa/qplatformnativeinterface.h>
#endif

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWindow>

namespace Aqua {
using namespace Paint;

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

bool setSurfaceMargins(QWidget *w, const QMargins &m)
{
#ifdef HAVE_WAYLAND_APPMENU
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return false;
    QWindow *win = w->windowHandle();
    QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
    if (!win || !win->handle() || !native)
        return false;
    using SetMargins = void (*)(QWindow *, const QMargins &);
    auto set = reinterpret_cast<SetMargins>(reinterpret_cast<void (*)()>(native->nativeResourceFunctionForWindow("setmargins")));
    if (!set)
        return false;
    set(win, m);
    return true;
#else
    Q_UNUSED(w);
    Q_UNUSED(m);
    return false;
#endif
}

static bool moveIfDragged(QWidget *w, const QPoint &pressPos, const QPoint &pos, bool &armed)
{
    if (!armed || (pos - pressPos).manhattanLength() < 3)
        return false;
    armed = false;
    return Theme::startSystemMove(w);
}

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 22, 0, 0);
    v->setSpacing(0);
    m_toolbar = new QWidget(this);
    m_toolLayout = new QHBoxLayout(m_toolbar);
    m_toolLayout->setContentsMargins(8, 1, 8, 2);
    m_toolLayout->setSpacing(6);
    v->addWidget(m_toolbar);
    m_toolbar->hide();
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    relayout();
}

void TitleBar::relayout()
{
    const int top = titleHeight();
    static_cast<QVBoxLayout *>(layout())->setContentsMargins(m_vertical ? 28 : m_compact ? (m_compactTop ? 54 : 70) : 0, top, 0, 0);
    int h = top;
    if (m_toolbar->isVisibleTo(this))
        h += qMax(m_toolbar->sizeHint().height(), m_toolbar->minimumHeight());
    setFixedHeight(h);
    update();
}

void TitleBar::setCompact(bool on)
{
    m_compact = on;
    if (on)
        m_toolbar->setMinimumHeight(38);
    relayout();
}

void TitleBar::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void TitleBar::setProxyIcon(const QIcon &icon)
{
    m_proxy = icon;
    update();
}

void TitleBar::setDocumentEdited(bool edited)
{
    m_edited = edited;
    update();
}

void TitleBar::setButtonsEnabled(bool close, bool minimise, bool zoom)
{
    m_enabled[0] = close;
    m_enabled[1] = minimise;
    m_enabled[2] = zoom;
    update();
}

void TitleBar::setUtility(bool on)
{
    m_utility = on;
    relayout();
}

void TitleBar::setVerticalLights(bool on)
{
    m_vertical = on;
    m_toolLayout->setContentsMargins(on ? 2 : 8, on ? 3 : 1, 8, on ? 3 : 2);
    m_toolbar->setMinimumHeight(on ? 64 : 0);
    if (on)
        m_toolbar->show();
    relayout();
}

void TitleBar::setToolbarVisible(bool visible)
{
    if (m_vertical)
        visible = true;
    if (m_toolLayout->count() == 0)
        visible = false;
    m_toolbar->setVisible(visible);
    relayout();
}

bool TitleBar::toolbarVisible() const
{
    return m_toolbar->isVisibleTo(this);
}

void TitleBar::setUnified(bool on)
{
    m_unified = on;
    update();
}

void TitleBar::setSquareCorners(bool square)
{
    m_square = square;
    update();
}

QRectF TitleBar::lightRect(int i) const
{
    if (m_utility)
        return QRectF(6 + i * 15, 3, 10, 10);
    if (m_vertical)
        return QRectF(9, 8 + i * 20, 12, 12);
    if (m_compact && m_compactTop)
        return QRectF(8 + i * 20, 5, 12, 12);
    if (m_compact)
        return QRectF(12 + i * 20, qRound((height() - 12) / 2.0), 12, 12);
    return QRectF(8 + i * 20, 5, 12, 12);
}

QRectF TitleBar::pillRect() const
{
    if (!Theme::mavericks() && !Theme::mountainLion() && !m_fsCorner)
        return QRectF(width() - 28, 6, 20, 10);
    return QRectF(width() - 22, 3, 15, 16);
}

bool TitleBar::hasCornerButton() const
{
    if (m_utility || m_vertical || !m_enabled[2] || Theme::mojave())
        return false;
    if (m_fsCorner)
        return true;
    return Theme::mavericks() || Theme::mountainLion() || (m_toolLayout && m_toolLayout->count() > 0);
}

int TitleBar::lightAt(const QPoint &p) const
{
    for (int i = 0; i < 3; ++i)
        if (m_enabled[i] && lightRect(i).adjusted(-2, -3, 2, 3).contains(p))
            return i;
    if (hasCornerButton() && pillRect().adjusted(-3, -4, 3, 4).contains(p))
        return 3;
    if (m_mini && miniRect().adjusted(-2, -3, 2, 3).contains(p))
        return 4;
    return -1;
}

QRectF TitleBar::miniRect() const
{
    return QRectF(width() - 40.5, 5.5, 14, 10.5);
}

bool TitleBar::event(QEvent *e)
{
    if (e->type() == QEvent::LayoutRequest)
        QTimer::singleShot(0, this, &TitleBar::relayout);
    return QWidget::event(e);
}

void TitleBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    const bool active = Theme::isActive(this);
    const QRectF r = rect();
    const qreal rad = m_square ? 0 : 5;

    QPainterPath shape;
    shape.moveTo(r.left(), r.bottom() + 1);
    shape.lineTo(r.left(), r.top() + rad);
    shape.quadTo(r.topLeft(), QPointF(r.left() + rad, r.top()));
    shape.lineTo(r.right() + 1 - rad, r.top());
    shape.quadTo(QPointF(r.right() + 1, r.top()), QPointF(r.right() + 1, r.top() + rad));
    shape.lineTo(r.right() + 1, r.bottom() + 1);
    shape.closeSubpath();

    p.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient lg(r.topLeft(), r.bottomLeft());
    QColor top = active ? c.barTop : c.barTopInactive;
    QColor bottom = active ? c.barBottom : c.barBottomInactive;
    lg.setColorAt(0, top);
    lg.setColorAt(1, bottom);
    if (m_background) {
        p.save();
        p.setClipPath(shape);
        m_background(p, r, active);
        p.restore();
        p.setRenderHint(QPainter::Antialiasing, false);
    } else {
        p.fillPath(shape, lg);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(active ? c.barHighlight : c.barHighlightInactive);
        p.drawLine(QPointF(rad, 0.5), QPointF(r.right() - rad, 0.5));
        const QColor line = active ? c.barLine : c.barLineInactive;
        p.fillRect(QRectF(0, r.height() - 1, r.width(), 1), line);
    }

    const QPoint mouse = mapFromGlobal(QCursor::pos());
    const bool hover = m_hoverLights && rect().contains(mouse);
    for (int i = 0; i < 3; ++i) {
        const QRectF lr = lightRect(i);
        if (!m_enabled[i]) {
            trafficLight(p, lr, i, active, false, false, false, true);
            continue;
        }
        trafficLight(p, lr, i, active, hover, m_pressed == i, i == 0 && m_edited);
    }
    if (hasCornerButton()) {
        if (Theme::mavericks() || Theme::mountainLion() || m_fsCorner)
            fullscreenButton(p, pillRect(), m_pressed == 3);
        else
            toolbarPill(p, pillRect(), active, m_pressed == 3);
    }
    if (m_mini) {
        const QRectF r = miniRect();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(m_pressed == 4 ? QColor(110, 110, 110) : QColor(152, 152, 152));
        p.drawRoundedRect(r, 2, 2);
        p.setBrush(QColor(246, 246, 246));
        p.drawRoundedRect(QRectF(r.left() + 3, r.top() + 2.2, r.width() - 6, 3.2), 1, 1);
    }

    if (!m_title.isEmpty() && !m_vertical && !m_compact) {
        const QFont f = Theme::font(m_utility ? 11 : 13, m_boldTitle);
        p.setFont(f);
        const QFontMetrics fm(f);
        const int iconW = m_proxy.isNull() || m_utility ? 0 : 20;
        const int avail = width() - 2 * 80 - iconW;
        const QString t = fm.elidedText(m_title, Qt::ElideMiddle, qMax(40, avail));
        const int tw = fm.horizontalAdvance(t) + iconW;
        const int x = (width() - tw) / 2;
        const int th = titleHeight();
        if (iconW) {
            QIcon::Mode mode = active ? QIcon::Normal : QIcon::Disabled;
            m_proxy.paint(&p, QRect(x, (th - 16) / 2 + 1, 16, 16), Qt::AlignCenter, mode);
        }
        if (m_background && m_backgroundText.isValid())
            embossText(p, QRectF(x + iconW, 0, tw - iconW + 2, th), Qt::AlignVCenter | Qt::AlignLeft, t,
                       active ? m_backgroundText : QColor(m_backgroundText.red(), m_backgroundText.green(), m_backgroundText.blue(), 170),
                       m_backgroundText.lightness() < 128 ? QColor(255, 255, 255, 110) : QColor(0, 0, 0, 120));
        else
            embossText(p, QRectF(x + iconW, 0, tw - iconW + 2, th), Qt::AlignVCenter | Qt::AlignLeft, t,
                       active ? c.titleText : c.titleTextInactive, c.titleShadow);
    }
}

void TitleBar::setBackground(const Background &paint, const QColor &text)
{
    m_background = paint;
    m_backgroundText = text;
    update();
}

void TitleBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_pressed = lightAt(e->pos());
    if (m_pressed < 0) {
        m_pressPos = e->pos();
        m_dragArmed = true;
    }
    update();
}

bool TitleBar::overLights(const QPoint &pos) const
{
    const QRectF lights = lightRect(0).united(lightRect(2)).adjusted(-6, -5, 6, 5);
    return lights.contains(pos);
}

void TitleBar::updateHover()
{
    const bool over = overLights(mapFromGlobal(QCursor::pos()));
    if (over != m_hoverLights) {
        m_hoverLights = over;
        update();
    }
}

void TitleBar::enterEvent(QEnterEvent *e)
{
    QWidget::enterEvent(e);
    if (!m_hoverPoll) {
        m_hoverPoll = new QTimer(this);
        m_hoverPoll->setInterval(50);
        connect(m_hoverPoll, &QTimer::timeout, this, &TitleBar::updateHover);
    }
    m_hoverPoll->start();
    updateHover();
}

void TitleBar::mouseMoveEvent(QMouseEvent *e)
{
    const bool over = overLights(e->pos());
    if (over != m_hoverLights) {
        m_hoverLights = over;
        update();
    }
    if (m_pressed < 0)
        moveIfDragged(this, m_pressPos, e->pos(), m_dragArmed);
}

void TitleBar::mouseReleaseEvent(QMouseEvent *e)
{
    const int was = m_pressed;
    m_pressed = -1;
    m_dragArmed = false;
    update();
    if (was < 0 || lightAt(e->pos()) != was)
        return;
    switch (was) {
    case 0:
        emit closeClicked();
        break;
    case 1:
        emit minimiseClicked();
        break;
    case 2:
        if (!Theme::mojave() || (e->modifiers() & Qt::AltModifier) ||
            mavernixWindowSetting(QStringLiteral("green_button"), QStringLiteral("fullscreen")) == QLatin1String("zoom"))
            emit zoomClicked();
        else
            emit fullscreenClicked();
        break;
    case 3:
        if (Theme::mavericks() || Theme::mountainLion() || m_fsCorner)
            emit fullscreenClicked();
        else
            setToolbarVisible(!toolbarVisible());
        break;
    case 4:
        emit miniPlayerClicked();
        break;
    }
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && lightAt(e->pos()) < 0 && e->pos().y() < height()) {
        const QString act = mavernixWindowSetting(QStringLiteral("title_double_click"), QStringLiteral("maximize"));
        if (act == QLatin1String("maximize") && m_enabled[2])
            emit zoomClicked();
        else if (act == QLatin1String("minimize") && m_enabled[1])
            emit minimiseClicked();
    }
}

void TitleBar::leaveEvent(QEvent *)
{
    if (m_hoverPoll)
        m_hoverPoll->stop();
    m_hoverLights = false;
    update();
}

BottomBar::BottomBar(QWidget *parent, int height)
    : QWidget(parent)
{
    setFixedHeight(height);
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(6, 1, 6, 0);
    m_layout->setSpacing(4);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void BottomBar::setText(const QString &text)
{
    m_text = text;
    update();
}

void BottomBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    const bool active = Theme::isActive(this);
    const QRectF r = rect();
    const QWidget *win = window();
    const bool square = !win || win->isFullScreen() ||
                        (win->layout() && win->layout()->contentsMargins().isNull());
    if (!square) {
        const qreal rad = 5.0;
        QPainterPath clip;
        clip.moveTo(r.left(), r.top());
        clip.lineTo(r.right() + 1, r.top());
        clip.lineTo(r.right() + 1, r.bottom() + 1 - rad);
        clip.quadTo(QPointF(r.right() + 1, r.bottom() + 1), QPointF(r.right() + 1 - rad, r.bottom() + 1));
        clip.lineTo(r.left() + rad, r.bottom() + 1);
        clip.quadTo(QPointF(r.left(), r.bottom() + 1), QPointF(r.left(), r.bottom() + 1 - rad));
        clip.closeSubpath();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setClipPath(clip);
    }
    if (m_top.isValid() && !c.dark) {
        vgradient(p, r, active ? m_top : m_top.lighter(104), active ? m_bottom : m_top);
        p.fillRect(QRectF(0, 0, r.width(), 1), active ? m_line : m_line.lighter(130));
    } else {
        vgradient(p, r, active ? c.bottomTop : c.bottomTopInactive, active ? c.bottomBottom : c.bottomBottomInactive);
        p.fillRect(QRectF(0, 0, r.width(), 1), active ? c.bottomLine : c.bottomLineInactive);
        p.fillRect(QRectF(0, 1, r.width(), 1), active ? c.bottomHighlight : c.bottomTopInactive.lighter(103));
    }
    if (!m_text.isEmpty()) {
        p.setFont(Theme::font(11));
        embossText(p, r.adjusted(0, 1, 0, 0), Qt::AlignCenter, m_text, active ? c.bottomText : c.titleTextInactive,
                   c.dark ? QColor(0, 0, 0, 120) : QColor(255, 255, 255, 120));
    }
}

void BottomBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_pressPos = e->pos();
        m_dragArmed = true;
    }
}

void BottomBar::mouseMoveEvent(QMouseEvent *e)
{
    moveIfDragged(this, m_pressPos, e->pos(), m_dragArmed);
}

namespace {
class ResizeGrip : public QWidget {
public:
    explicit ResizeGrip(QWidget *frame)
        : QWidget(frame)
    {
        setFixedSize(15, 15);
        setCursor(Qt::SizeFDiagCursor);
        frame->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == parent() && (e->type() == QEvent::Resize || e->type() == QEvent::LayoutRequest)) {
            const QWidget *f = parentWidget();
            move(f->width() - width(), f->height() - height());
            const QWidget *win = window();
            setVisible(!win->isFullScreen() && win->minimumSize() != win->maximumSize());
            raise();
        }
        return false;
    }
    void paintEvent(QPaintEvent *) override
    {
        if (Theme::mojave())
            return;
        QPainter p(this);
        const bool dark = Theme::c().dark;
        const QColor line = dark ? QColor(0, 0, 0, 170) : QColor(0, 0, 0, 102);
        const QColor light = dark ? QColor(255, 255, 255, 46) : QColor(223, 223, 223, 144);
        const QColor soft = dark ? QColor(0, 0, 0, 50) : QColor(0, 0, 0, 30);
        for (int i = 0; i < 3; ++i) {
            const int len = 10 - 4 * i;
            for (int k = 0; k < len; ++k) {
                const int x = 13 - k, y = 4 + 4 * i + k;
                p.fillRect(x - 1, y, 1, 1, soft);
                p.fillRect(x, y, 1, 1, line);
                if (k > 0)
                    p.fillRect(x + 1, y, 1, 1, light);
            }
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && window()->windowHandle())
            window()->windowHandle()->startSystemResize(Qt::BottomEdge | Qt::RightEdge);
    }
};

static QRegion bottomRoundedRegion(const QSize &sz, qreal rad)
{
    if (sz.isEmpty() || rad <= 0)
        return {};
    QPainterPath p;
    const QRectF r(0, 0, sz.width(), sz.height());
    p.moveTo(r.left(), r.top());
    p.lineTo(r.right(), r.top());
    p.lineTo(r.right(), r.bottom() - rad);
    p.quadTo(r.bottomRight(), QPointF(r.right() - rad, r.bottom()));
    p.lineTo(r.left() + rad, r.bottom());
    p.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - rad));
    p.closeSubpath();
    return QRegion(p.toFillPolygon().toPolygon());
}

class InnerRimOverlay : public QWidget {
public:
    explicit InnerRimOverlay(QWidget *frame, bool shadowOn)
        : QWidget(frame)
        , m_frame(frame)
        , m_shadowOn(shadowOn)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        frame->installEventFilter(this);
        connect(&Theme::instance(), &Theme::changed, this, [this] {
            sync();
            update();
        });
        sync();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_frame && (e->type() == QEvent::Resize || e->type() == QEvent::Show ||
                             e->type() == QEvent::ChildAdded || e->type() == QEvent::LayoutRequest)) {
            sync();
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        if (!m_shadowOn || !Theme::dark() || !Theme::mojave())
            return;
        const QWidget *win = window();
        if (!win || win->isFullScreen())
            return;
        const bool active = Theme::isActive(this);
        const QColor topCol = active ? QColor(255, 255, 255, 0x38) : QColor(255, 255, 255, 0x24);
        const QColor sideCol = active ? QColor(255, 255, 255, 0x2e) : QColor(255, 255, 255, 0x1c);
        const QColor botCol = active ? QColor(255, 255, 255, 0x29) : QColor(255, 255, 255, 0x18);

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        constexpr qreal rad = 4.5;

        QPainterPath top;
        top.moveTo(r.left(), r.top() + rad);
        top.quadTo(r.topLeft(), QPointF(r.left() + rad, r.top()));
        top.lineTo(r.right() - rad, r.top());
        top.quadTo(r.topRight(), QPointF(r.right(), r.top() + rad));
        p.setPen(QPen(topCol, 1));
        p.drawPath(top);

        if (r.bottom() - rad > r.top() + rad) {
            p.setPen(QPen(sideCol, 1));
            p.drawLine(QPointF(r.left(), r.top() + rad), QPointF(r.left(), r.bottom() - rad));
            p.drawLine(QPointF(r.right(), r.top() + rad), QPointF(r.right(), r.bottom() - rad));
        }

        QPainterPath bot;
        bot.moveTo(r.left(), r.bottom() - rad);
        bot.quadTo(r.bottomLeft(), QPointF(r.left() + rad, r.bottom()));
        bot.lineTo(r.right() - rad, r.bottom());
        bot.quadTo(r.bottomRight(), QPointF(r.right(), r.bottom() - rad));
        p.setPen(QPen(botCol, 1));
        p.drawPath(bot);
    }

private:
    void sync()
    {
        if (!m_frame)
            return;
        const bool square = !m_shadowOn || (window() && window()->isFullScreen());
        for (QObject *child : m_frame->children()) {
            auto *w = qobject_cast<QWidget *>(child);
            if (!w || w == this || qobject_cast<TitleBar *>(w) || qobject_cast<QMenuBar *>(w) ||
                qobject_cast<BottomBar *>(w) || dynamic_cast<ResizeGrip *>(w))
                continue;
            if (!square && w->isVisible() && w->geometry().bottom() >= m_frame->rect().bottom() - 1)
                w->setMask(bottomRoundedRegion(w->size(), 5.0));
            else if (!w->mask().isEmpty())
                w->clearMask();
        }
        const bool show = m_shadowOn && Theme::dark() && Theme::mojave() &&
                          (!window() || !window()->isFullScreen());
        if (geometry() != m_frame->rect())
            setGeometry(m_frame->rect());
        setVisible(show);
        if (show)
            raise();
    }

    QWidget *m_frame;
    bool m_shadowOn;
};

class Frame : public QWidget {
public:
    using QWidget::QWidget;
    bool square = false;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath path;
        const QRectF r(0, 0, width(), height());
        const qreal rad = square ? 0 : 5;
        if (rad > 0) {
            path.addRoundedRect(r, rad, rad);
        } else {
            path.addRect(r);
        }
        p.fillPath(path, Theme::c().window);
    }
};
}

Window::Window(QWidget *parent)
    : QWidget(parent)
{
    const QSettings s(QStringLiteral("Mavernix"), QStringLiteral("Apps"));
    m_shadowOn = Paint::ownShadow();
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);

    auto *outer = new QVBoxLayout(this);
    outer->setSpacing(0);
    m_frame = new Frame(this);
    m_frame->setMouseTracking(true);
    outer->addWidget(m_frame);
    m_frameLayout = new QVBoxLayout(m_frame);
    m_frameLayout->setContentsMargins(0, 0, 0, 0);
    m_frameLayout->setSpacing(0);

#ifdef HAVE_WAYLAND_APPMENU
    if (WaylandAppMenu::available())
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar, true);
#endif
    m_menuBar = new QMenuBar(this);
    const QString mode = s.value(QStringLiteral("Window/MenuBar"), QStringLiteral("auto")).toString();
    bool qtGlobal = mode == QLatin1String("auto");
#ifdef HAVE_WAYLAND_APPMENU
    if (WaylandAppMenu::available())
        qtGlobal = false;
#endif
    m_menuBar->setNativeMenuBar(qtGlobal);
    m_menuBar->hide();
    m_frameLayout->addWidget(m_menuBar);

    m_title = new TitleBar(m_frame);
    m_frameLayout->addWidget(m_title);
    connect(m_title, &TitleBar::closeClicked, this, &QWidget::close);
    connect(m_title, &TitleBar::minimiseClicked, this, &QWidget::showMinimized);
    connect(m_title, &TitleBar::zoomClicked, this, &Window::zoom);
    connect(m_title, &TitleBar::fullscreenClicked, this, [this] {
        if (isFullScreen())
            showNormal();
        else
            showFullScreen();
    });

    m_central = new QWidget(m_frame);
    m_frameLayout->addWidget(m_central, 1);
    new ResizeGrip(m_frame);
    new InnerRimOverlay(m_frame, m_shadowOn);
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        m_shadow = QImage();
        update();
        m_frame->update();
    });
    m_fsAnim = new QVariantAnimation(this);
    connect(m_fsAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        if (isFullScreen() && m_titleHiddenForFs && m_title->parent() == m_frame) {
            const int barH = m_title->sizeHint().height();
            m_title->setGeometry(0, v.toInt(), m_frame->width(), barH);
        }
    });
    connect(m_fsAnim, &QVariantAnimation::finished, this, [this] {
        if (isFullScreen() && m_titleHiddenForFs && !m_fsBarShown)
            m_title->hide();
    });
#ifdef HAVE_DBUS
    QDBusConnection::sessionBus().connect(
        QString(),
        QStringLiteral("/org/mavernix/Shell/FullscreenBar"),
        QStringLiteral("org.mavernix.Shell.FullscreenBar"),
        QStringLiteral("Changed"),
        this,
        SLOT(onFullscreenBarChanged(QString,bool,int,int,QString)));
#endif
    updateMargins();
}

Window::~Window() = default;

void Window::setCentralWidget(QWidget *w)
{
    const int idx = m_frameLayout->indexOf(m_central);
    if (m_central)
        m_central->deleteLater();
    m_central = w;
    w->setParent(m_frame);
    m_frameLayout->insertWidget(idx, w, 1);
}

BottomBar *Window::bottomBar(int height)
{
    if (!m_bottom) {
        m_bottom = new BottomBar(m_frame, height);
        m_frameLayout->addWidget(m_bottom);
    }
    return m_bottom;
}

void Window::setTitle(const QString &title)
{
    m_title->setTitle(title);
    if (m_minimized) {
        m_heldTitle = title;
        m_titleHeld = true;
        return;
    }
    m_titleHeld = false;
    setWindowTitle(title);
}

void Window::releaseTitle()
{
    m_minimized = false;
    if (m_titleHeld) {
        m_titleHeld = false;
        setWindowTitle(m_heldTitle);
    }
}

void Window::setProxyIcon(const QIcon &icon)
{
    m_title->setProxyIcon(icon);
}

void Window::setDocumentEdited(bool edited)
{
    setWindowModified(edited);
    m_title->setDocumentEdited(edited);
}

QRect Window::frameRect() const
{
    return m_frame->geometry();
}

void Window::saveFrame(const QString &key) const
{
    if (key.isEmpty() || isMaximized() || isFullScreen())
        return;
    QSettings().setValue(key, QRect(m_frame->mapToGlobal(QPoint(0, 0)), m_frame->size()));
}

bool Window::restoreFrame(const QString &key, const QSize &fallback)
{
    const QMargins m = layout()->contentsMargins();
    const QRect saved = key.isEmpty() ? QRect() : QSettings().value(key).toRect();
    if (saved.isValid() && saved.width() > 100 && saved.height() > 60) {
        resize(saved.size() + QSize(m.left() + m.right(), m.top() + m.bottom()));
        move(saved.topLeft() - QPoint(m.left(), m.top()));
        return true;
    }
    resize(fallback + QSize(m.left() + m.right(), m.top() + m.bottom()));
    if (QScreen *s = screen()) {
        const QRect a = s->availableGeometry();
        move(a.center() - rect().center() - QPoint(0, a.height() / 10));
    }
    return false;
}

void Window::zoom()
{
    if (isMaximized())
        showNormal();
    else
        showMaximized();
}

void Window::applySurfaceMargins(bool keepSize)
{
    const QMargins m = layout()->contentsMargins();
    if (m_surfaceSet && m == m_surfaceMargins)
        return;
    const QSize before = size();
    if (!setSurfaceMargins(this, m))
        return;
    const QMargins was = m_surfaceSet ? m_surfaceMargins : QMargins();
    m_surfaceMargins = m;
    m_surfaceSet = true;
    if (keepSize && was != m)
        resize(before);
}

void Window::updateMargins()
{
    const bool full = isMaximized() || isFullScreen();
    QMargins m;
    if (!full)
        m = m_shadowOn ? Paint::shadowMargins() : QMargins(1, 1, 1, 1);
    layout()->setContentsMargins(m);
    const bool square = full || !m_shadowOn;
    static_cast<Frame *>(m_frame)->square = square;
    m_title->setSquareCorners(square);
    if (isFullScreen()) {
        if (m_title->parent() == m_frame && !m_titleHiddenForFs && m_title->isVisibleTo(m_frame)) {
            m_titleHiddenForFs = true;
            m_fsBarShown = false;
            m_fsPendingHide = false;
            m_frameLayout->removeWidget(m_title);
            m_title->hide();
            if (qApp)
                qApp->installEventFilter(this);
        }
    } else if (m_titleHiddenForFs) {
        sendFullscreenTitlebarHover(false);
        m_titleHiddenForFs = false;
        m_fsBarShown = false;
        m_fsPendingHide = false;
        m_fsAnim->stop();
        if (qApp)
            qApp->removeEventFilter(this);
        if (m_title->parent() == m_frame) {
            m_frameLayout->insertWidget(1, m_title);
            m_title->show();
        }
    }
    if (m_surfaceSet)
        applySurfaceMargins(false);
    update();
}

void Window::paintEvent(QPaintEvent *)
{
    const QMargins m = layout()->contentsMargins();
    if (m.isNull())
        return;
    QPainter p(this);
    const Colors &c = Theme::c();
    const QRect f = m_frame->geometry();
    if (!m_shadowOn) {
        p.fillRect(rect(), c.dark ? QColor(10, 10, 10) : QColor(120, 120, 120));
        return;
    }
    const bool active = Theme::isActive(this);
    if (m_shadow.isNull() || m_shadowActive != active) {
        m_shadowActive = active;
        m_shadow = makeShadow(active ? (c.dark ? 190 : 120) : (c.dark ? 130 : 70));
    }
    const QMargins sm = shadowMargins();
    drawNinePatch(p, f.marginsAdded(sm), m_shadow, QMargins(sm.left() + 46, sm.top() + 60, sm.right() + 46, sm.bottom() + 30));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    const QRectF fr = QRectF(f).adjusted(-0.5, -0.5, 0.5, 0.5);
    const qreal rad = 5.5;
    QPainterPath sides;
    sides.moveTo(fr.left(), fr.top() + rad);
    sides.lineTo(fr.left(), fr.bottom() - rad);
    sides.quadTo(fr.bottomLeft(), QPointF(fr.left() + rad, fr.bottom()));
    sides.lineTo(fr.right() - rad, fr.bottom());
    sides.quadTo(fr.bottomRight(), QPointF(fr.right(), fr.bottom() - rad));
    sides.lineTo(fr.right(), fr.top() + rad);
    QPainterPath top;
    top.moveTo(fr.left(), fr.top() + rad);
    top.quadTo(fr.topLeft(), QPointF(fr.left() + rad, fr.top()));
    top.lineTo(fr.right() - rad, fr.top());
    top.quadTo(fr.topRight(), QPointF(fr.right(), fr.top() + rad));
    p.setPen(QPen(c.dark ? c.hairline : QColor(0, 0, 0, 58), 1));
    p.drawPath(sides);
    p.setPen(QPen(c.dark ? c.hairline : QColor(0, 0, 0, 40), 1));
    p.drawPath(top);
}

void Window::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::ActivationChange) {
        if (isActiveWindow()) {
            if (windowHandle())
                windowHandle()->setProperty("_mavernix_moving", false);
            releaseTitle();
            registerMenus();
        } else {
            sendFullscreenTitlebarHover(false);
        }
        update();
        for (QWidget *w : findChildren<QWidget *>())
            w->update();
    } else if (e->type() == QEvent::WindowStateChange) {
        if (windowState() & Qt::WindowMinimized)
            m_minimized = true;
        else if (m_minimized)
            releaseTitle();
        updateMargins();
    } else if (e->type() == QEvent::WindowTitleChange) {
        if (!m_titleHeld && m_title->title() != windowTitle())
            m_title->setTitle(windowTitle());
    }
}

void Window::showEvent(QShowEvent *e)
{
    if (!m_surfaceSet)
        applySurfaceMargins(!isMaximized() && !isFullScreen());
    QWidget::showEvent(e);
    if (QWindow *w = windowHandle())
        w->installEventFilter(this);
    registerMenus();
    QTimer::singleShot(0, this, &Window::registerMenus);
    QTimer::singleShot(250, this, &Window::registerMenus);
    QTimer::singleShot(1000, this, &Window::registerMenus);
}

void Window::sendFullscreenTitlebarHover(bool hovered)
{
#ifdef HAVE_DBUS
    if (m_fsHoverSent == hovered)
        return;
    m_fsHoverSent = hovered;
    const QString output = (windowHandle() && windowHandle()->screen())
        ? windowHandle()->screen()->name()
        : QString();
    QDBusMessage sig = QDBusMessage::createSignal(
        QStringLiteral("/org/mavernix/Shell/FullscreenBar"),
        QStringLiteral("org.mavernix.Shell.FullscreenBar"),
        QStringLiteral("TitlebarHover"));
    sig << output << hovered;
    QDBusConnection::sessionBus().send(sig);
#else
    Q_UNUSED(hovered);
#endif
}

void Window::setFullscreenTitleShown(bool shown, int panelHeight, int durationMs, const QString &curve)
{
    if (!isFullScreen() || !m_titleHiddenForFs || m_title->parent() != m_frame)
        return;
    m_fsPanelHeight = qMax(0, panelHeight);
    m_fsDurationMs = qMax(0, durationMs);
    m_fsCurve = curve;
    const int barH = m_title->sizeHint().height();
    const int startY = m_title->isVisible() ? m_title->y() : -barH;
    const int endY = shown ? m_fsPanelHeight : -barH;
    m_fsBarShown = shown;
    if (shown) {
        m_fsPendingHide = false;
        if (!m_title->isVisible()) {
            m_title->setGeometry(0, startY, m_frame->width(), barH);
            m_title->raise();
            m_title->show();
        }
    } else {
        sendFullscreenTitlebarHover(false);
    }
    if (m_fsDurationMs <= 0 || startY == endY) {
        m_fsAnim->stop();
        m_title->setGeometry(0, endY, m_frame->width(), barH);
        if (!shown)
            m_title->hide();
        return;
    }
    QEasingCurve::Type ec = QEasingCurve::InOutQuad;
    if (curve.contains(QLatin1String("out-cubic"), Qt::CaseInsensitive))
        ec = QEasingCurve::OutCubic;
    else if (curve.contains(QLatin1String("out"), Qt::CaseInsensitive) && !curve.contains(QLatin1String("in-out"), Qt::CaseInsensitive))
        ec = QEasingCurve::OutQuad;
    else if (curve.contains(QLatin1String("linear"), Qt::CaseInsensitive))
        ec = QEasingCurve::Linear;
    m_fsAnim->stop();
    m_fsAnim->setDuration(m_fsDurationMs);
    m_fsAnim->setEasingCurve(ec);
    m_fsAnim->setStartValue(startY);
    m_fsAnim->setEndValue(endY);
    m_fsAnim->start();
}

#ifdef HAVE_DBUS
void Window::onFullscreenBarChanged(const QString &output, bool shown, int panelHeight, int durationMs, const QString &curve)
{
    if (!isFullScreen() || !m_titleHiddenForFs || m_title->parent() != m_frame)
        return;
    if (!output.isEmpty() && windowHandle() && windowHandle()->screen()
        && windowHandle()->screen()->name() != output)
        return;
    if (shown && !isActiveWindow())
        return;
    if (!shown && (m_title->underMouse() || QApplication::activePopupWidget())) {
        m_fsPendingHide = true;
        sendFullscreenTitlebarHover(true);
        return;
    }
    setFullscreenTitleShown(shown, panelHeight, durationMs, curve);
}
#endif

bool Window::eventFilter(QObject *o, QEvent *e)
{
    if (o == windowHandle() && (e->type() == QEvent::PlatformSurface || e->type() == QEvent::Expose) && isVisible())
        QTimer::singleShot(0, this, &Window::registerMenus);
    if (isFullScreen() && m_titleHiddenForFs && m_title->parent() == m_frame
        && (e->type() == QEvent::MouseMove || e->type() == QEvent::HoverMove)) {
        if (auto *w = qobject_cast<QWidget *>(o); w && w->window() == this) {
            const QPoint local = (e->type() == QEvent::MouseMove)
                ? static_cast<QMouseEvent *>(e)->pos()
                : static_cast<QHoverEvent *>(e)->position().toPoint();
            const int y = w->mapTo(this, local).y();
            const int barH = m_title->sizeHint().height();
            const bool overTitle = m_fsBarShown && y >= 0 && y <= m_fsPanelHeight + barH + 2;
            const bool keepOpen = overTitle || (m_fsBarShown && QApplication::activePopupWidget());
            sendFullscreenTitlebarHover(keepOpen);
            if (m_fsPendingHide && !keepOpen && y > m_fsPanelHeight + barH + 8) {
                m_fsPendingHide = false;
                setFullscreenTitleShown(false, m_fsPanelHeight, m_fsDurationMs, m_fsCurve);
            } else if (!m_fsBarShown && y <= 4) {
                setFullscreenTitleShown(true, m_fsPanelHeight, m_fsDurationMs, m_fsCurve);
            }
        }
    }
    return QWidget::eventFilter(o, e);
}

void Window::closeEvent(QCloseEvent *e)
{
    sendFullscreenTitlebarHover(false);
#ifdef HAVE_DBUS
    if (m_menuOnShell && testAttribute(Qt::WA_WState_Created) &&
        !QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("com.canonical.AppMenu.Registrar"),
                                                           QStringLiteral("/com/canonical/AppMenu/Registrar"),
                                                           QStringLiteral("com.canonical.AppMenu.Registrar"),
                                                           QStringLiteral("UnregisterWindow"));
        call << uint(winId());
        QDBusConnection::sessionBus().asyncCall(call);
    }
#endif
    e->accept();
}

Qt::Edges Window::edgesAt(const QPoint &p) const
{
    const QMargins m = layout()->contentsMargins();
    if (m.isNull())
        return {};
    const QRect f = m_frame->geometry();
    const int reach = 8, corner = 16;
    if (!f.adjusted(-reach, -reach, reach, reach).contains(p) || f.contains(p))
        return {};
    const bool l = p.x() < f.left(), r = p.x() > f.right(), t = p.y() < f.top(), b = p.y() > f.bottom();
    Qt::Edges e;
    if (l || ((t || b) && p.x() < f.left() + corner))
        e |= Qt::LeftEdge;
    if (r || ((t || b) && p.x() > f.right() - corner))
        e |= Qt::RightEdge;
    if (t || ((l || r) && p.y() < f.top() + corner))
        e |= Qt::TopEdge;
    if (b || ((l || r) && p.y() > f.bottom() - corner))
        e |= Qt::BottomEdge;
    return e;
}

void Window::mousePressEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->pos());
    if (e->button() == Qt::LeftButton && edges && windowHandle())
        windowHandle()->startSystemResize(edges);
}

void Window::mouseMoveEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->pos());
    if (!edges)
        unsetCursor();
    else if (edges == Qt::LeftEdge || edges == Qt::RightEdge)
        setCursor(Qt::SizeHorCursor);
    else if (edges == Qt::TopEdge || edges == Qt::BottomEdge)
        setCursor(Qt::SizeVerCursor);
    else if (edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge))
        setCursor(Qt::SizeFDiagCursor);
    else
        setCursor(Qt::SizeBDiagCursor);
}

void Window::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (isFullScreen() && m_titleHiddenForFs && m_title->parent() == m_frame && m_title->isVisible())
        m_title->setGeometry(0, m_title->y(), m_frame->width(), m_title->sizeHint().height());
}

void Window::leaveEvent(QEvent *)
{
    unsetCursor();
}

void Window::publishMenus()
{
    const QString mode =
        QSettings(QStringLiteral("Mavernix"), QStringLiteral("Apps")).value(QStringLiteral("Window/MenuBar"), QStringLiteral("auto")).toString();
    if (mode == QLatin1String("hidden"))
        return;
    if (m_menuBar->isNativeMenuBar())
        return;
    m_menuBar->setVisible(true);
#ifdef HAVE_DBUS
    if (mode == QLatin1String("auto")) {
        static int serial = 0;
        QString app = QCoreApplication::applicationName();
        app.remove(QLatin1Char(' '));
        m_menuPath = QStringLiteral("/org/mavernix/%1/Window%2").arg(app).arg(++serial);
        QList<QMenu *> menus;
        for (QAction *top : m_menuBar->actions())
            if (top->menu())
                menus << top->menu();
        auto *exporter = new DBusMenuExporter(menus, m_menuBar);
        exporter->publish(m_menuPath);
        m_menuExport = exporter;
        registerMenus();
    }
#endif
}

void Window::registerMenus()
{
#ifdef HAVE_DBUS
    if (!m_menuExport)
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
#ifdef HAVE_WAYLAND_APPMENU
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland")) && WaylandAppMenu::available()) {
        if (!testAttribute(Qt::WA_WState_Created)) {
            setMenusOnShell(true);
            return;
        }
        QDBusConnection shell = WaylandAppMenu::shellBus();
        const QStringList on = m_menuExport->property("publishedOn").toStringList();
        if (shell.name() != bus.name() && !on.contains(shell.name())) {
            static_cast<DBusMenuExporter *>(m_menuExport)->publish(m_menuPath, shell);
            m_menuExport->setProperty("publishedOn", on + QStringList{shell.name()});
        }
        const bool sent = WaylandAppMenu::publish(windowHandle(), shell.baseService(), m_menuPath);
        setMenusOnShell(sent || !isVisible());
        return;
    }
#endif
    static const QString registrar = QStringLiteral("com.canonical.AppMenu.Registrar");
    if (!m_registrarWatch) {
        auto *watch = new QDBusServiceWatcher(registrar, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
            if (owner.isEmpty())
                setMenusOnShell(false);
            else
                registerMenus();
        });
        m_registrarWatch = watch;
    }
    if (!bus.interface() || !bus.interface()->isServiceRegistered(registrar)) {
        setMenusOnShell(false);
        return;
    }
    if (!testAttribute(Qt::WA_WState_Created)) {
        setMenusOnShell(true);
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(registrar, QStringLiteral("/com/canonical/AppMenu/Registrar"), registrar,
                                                       QStringLiteral("RegisterWindow"));
    call << uint(winId()) << QVariant::fromValue(QDBusObjectPath(m_menuPath));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    const QPointer<QObject> exporter(m_menuExport);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, exporter] {
        watcher->deleteLater();
        if (exporter && exporter == m_menuExport)
            setMenusOnShell(!watcher->isError());
    });
#endif
}

void Window::setMenusOnShell(bool on)
{
    if (m_menuBar->isNativeMenuBar() || on == m_menuOnShell)
        return;
    m_menuOnShell = on;
    m_menuBar->setVisible(!on);
}

Panel::Panel(QWidget *parent, bool utility)
    : Window(parent)
{
    titleBar()->setButtonsEnabled(true, false, false);
    titleBar()->setUtility(utility);
}
}
