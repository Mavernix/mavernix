#include "AquaStyle.h"
#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWindow.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QAbstractSpinBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>
#include <QDialogButtonBox>
#include <QHash>
#include <cmath>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <QToolButton>
#include <QToolTip>
#include <QtMath>

namespace Aqua {
using namespace Paint;

qreal phase(qreal periodMs)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    return std::fmod(qreal(now), periodMs) / periodMs;
}

Style::Style()
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &Style::tick);
}

void applyPalette()
{
    QStyle *s = QApplication::style();
    if (!s)
        return;
    QPalette pal = s->standardPalette();
    QApplication::setPalette(pal);
    const Colors &c = Theme::c();
    QColor sel, selInactive;
    if (c.dark) {
        sel = QColor(63, 99, 139);
        selInactive = QColor(70, 70, 72);
    } else if (c.mojave) {
        sel = QColor(179, 215, 255);
        selInactive = QColor(220, 220, 220);
    } else {
        sel = QColor(181, 213, 255);
        selInactive = QColor(212, 212, 212);
    }
    pal.setColor(QPalette::Active, QPalette::Highlight, sel);
    pal.setColor(QPalette::Active, QPalette::HighlightedText, c.text);
    pal.setColor(QPalette::Inactive, QPalette::Highlight, selInactive);
    pal.setColor(QPalette::Inactive, QPalette::HighlightedText, c.text);
    for (const char *cls : {"QLineEdit", "QTextEdit", "QPlainTextEdit", "QAbstractSpinBox"})
        QApplication::setPalette(pal, cls);
}

void install()
{
    QApplication::setAttribute(Qt::AA_DontShowIconsInMenus, true);
    auto *style = new Style;
    QApplication::setStyle(style);
    applyPalette();
    QApplication::setFont(Theme::font(13));
    QToolTip::setFont(Theme::font(11));
    QObject::connect(&Theme::instance(), &Theme::changed, qApp, [] {
        applyPalette();
    });
    const QString shots = qEnvironmentVariable("MAVERNIX_SCREENSHOT");
    if (!shots.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("MAVERNIX_SCREENSHOT_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 1500, qApp, [shots] {
            QDir().mkpath(shots);
            int n = 0;
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (!w->isVisible())
                    continue;
                QString t = w->windowTitle();
                t.replace(QLatin1Char('/'), QLatin1Char('_'));
                w->grab().save(QStringLiteral("%1/%2-%3.png").arg(shots).arg(n++).arg(t));
            }
            QApplication::quit();
        });
    }
}

QPalette Style::standardPalette() const
{
    const Colors &c = Theme::c();
    QPalette pal;
    pal.setColor(QPalette::Window, c.window);
    pal.setColor(QPalette::WindowText, c.text);
    pal.setColor(QPalette::Base, c.listBase);
    pal.setColor(QPalette::AlternateBase, c.listAlt);
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::Button, c.ctrlMidTop);
    pal.setColor(QPalette::ButtonText, c.ctrlText);
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Highlight, c.listSel);
    pal.setColor(QPalette::HighlightedText, c.listSelText);
    pal.setColor(QPalette::ToolTipBase, c.dark ? QColor(58, 58, 60) : QColor(255, 255, 202));
    pal.setColor(QPalette::ToolTipText, c.text);
    pal.setColor(QPalette::PlaceholderText, c.placeholder);
    pal.setColor(QPalette::Link, c.dark ? QColor(110, 166, 255) : QColor(20, 79, 216));
    pal.setColor(QPalette::LinkVisited, c.dark ? QColor(170, 130, 255) : QColor(85, 26, 139));
    pal.setColor(QPalette::Light, c.dark ? QColor(90, 90, 90) : Qt::white);
    pal.setColor(QPalette::Midlight, c.dark ? QColor(70, 70, 70) : QColor(226, 226, 226));
    pal.setColor(QPalette::Mid, c.dark ? QColor(30, 30, 30) : QColor(170, 170, 170));
    pal.setColor(QPalette::Dark, c.dark ? QColor(20, 20, 20) : QColor(120, 120, 120));
    pal.setColor(QPalette::Shadow, Qt::black);
    pal.setColor(QPalette::Inactive, QPalette::Highlight, c.listSelInactive);
    pal.setColor(QPalette::Inactive, QPalette::HighlightedText, c.listSelTextInactive);
    for (QPalette::ColorRole r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        pal.setColor(QPalette::Disabled, r, c.disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Highlight, c.listSelInactive);
    return pal;
}

void Style::polish(QPalette &pal)
{
    pal = pal.resolve(standardPalette());
}

void Style::polish(QApplication *app)
{
    QProxyStyle::polish(app);
}

static bool aquaTransientScrollBars()
{
    QFile plain(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                + QStringLiteral("/mavernix/plain.json"));
    if (plain.open(QIODevice::ReadOnly)) {
        const QString mode = QJsonDocument::fromJson(plain.readAll()).object()
                                 .value(QStringLiteral("interface")).toObject()
                                 .value(QStringLiteral("scroll_bars")).toString();
        if (mode == QLatin1String("always"))
            return false;
    }
    return true;
}

void Style::polish(QWidget *w)
{
    QProxyStyle::polish(w);
    if (auto *sb = qobject_cast<QScrollBar *>(w)) {
        if (!sb->property("_aqua_scroll_wired").toBool()) {
            sb->setProperty("_aqua_scroll_wired", true);
            auto *timer = new QTimer(sb);
            timer->setSingleShot(true);
            timer->setInterval(900);
            QObject::connect(timer, &QTimer::timeout, sb, [sb] {
                sb->setProperty("_aqua_scrolling", false);
                sb->update();
            });
            QObject::connect(sb, &QAbstractSlider::valueChanged, sb, [sb, timer] {
                sb->setProperty("_aqua_scrolling", true);
                sb->update();
                timer->start();
            });
        }
    }
    if (qobject_cast<QPushButton *>(w) || qobject_cast<QCheckBox *>(w) || qobject_cast<QRadioButton *>(w) ||
        qobject_cast<QComboBox *>(w) || qobject_cast<QScrollBar *>(w) || qobject_cast<QSlider *>(w) ||
        qobject_cast<QToolButton *>(w) || qobject_cast<QTabBar *>(w))
        w->setAttribute(Qt::WA_Hover, true);
    if (auto *menu = qobject_cast<QMenu *>(w)) {
        if (!menu->testAttribute(Qt::WA_WState_Created))
            menu->setAttribute(Qt::WA_TranslucentBackground, true);
    }
    if (auto *header = qobject_cast<QHeaderView *>(w)) {
        header->setFont(Theme::font(11));
        header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }
    if (qobject_cast<QPushButton *>(w) || qobject_cast<QProgressBar *>(w)) {
        w->installEventFilter(this);
        if (w->isVisible())
            m_animated.insert(w);
    }
    if (auto *v = qobject_cast<QAbstractItemView *>(w))
        v->viewport()->setAttribute(Qt::WA_Hover, false);
    if (auto *le = qobject_cast<QLineEdit *>(w)) {
        if (QWidget *pw = le->parentWidget(); pw && (qobject_cast<QComboBox *>(pw) || qobject_cast<QAbstractSpinBox *>(pw)))
            le->setFont(pw->font());
    }
    if (qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w))
        w->installEventFilter(this);
}

void Style::unpolish(QWidget *w)
{
    m_animated.remove(w);
    w->removeEventFilter(this);
    QProxyStyle::unpolish(w);
}

bool Style::eventFilter(QObject *o, QEvent *e)
{
    auto *w = static_cast<QWidget *>(o);
    if (qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w)) {
        if (e->type() == QEvent::FontChange || e->type() == QEvent::Polish || e->type() == QEvent::ChildPolished) {
            for (QLineEdit *le : w->findChildren<QLineEdit *>(Qt::FindDirectChildrenOnly))
                if (le->font() != w->font())
                    le->setFont(w->font());
        }
        return false;
    }
    switch (e->type()) {
    case QEvent::Show:
        m_animated.insert(w);
        if (!m_timer.isActive())
            m_timer.start();
        break;
    case QEvent::Hide:
    case QEvent::Destroy:
        m_animated.remove(w);
        break;
    default:
        break;
    }
    return QProxyStyle::eventFilter(o, e);
}

void Style::tick()
{
    bool any = false;
    for (QWidget *w : std::as_const(m_animated)) {
        if (auto *b = qobject_cast<QPushButton *>(w)) {
            if (b->isDefault() && b->isEnabled() && b->window()->isActiveWindow() && !b->isDown()) {
                b->update();
                any = true;
            }
        } else if (auto *pb = qobject_cast<QProgressBar *>(w)) {
            if (pb->isEnabled()) {
                pb->update();
                any = true;
            }
        }
    }
    if (!any)
        m_timer.stop();
}

int Style::pixelMetric(PixelMetric m, const QStyleOption *opt, const QWidget *w) const
{
    switch (m) {
    case PM_ScrollBarExtent:
        return aquaTransientScrollBars() ? 11 : 15;
    case PM_ScrollBarSliderMin:
        return 26;
    case PM_DefaultFrameWidth:
        return 1;
    case PM_ButtonDefaultIndicator:
    case PM_ButtonShiftHorizontal:
    case PM_ButtonShiftVertical:
    case PM_TabBarTabShiftHorizontal:
    case PM_TabBarTabShiftVertical:
    case PM_MenuPanelWidth:
    case PM_MenuBarPanelWidth:
    case PM_MenuBarItemSpacing:
    case PM_MenuBarVMargin:
    case PM_MenuHMargin:
    case PM_ScrollView_ScrollBarSpacing:
    case PM_TabBarTabOverlap:
    case PM_MenuDesktopFrameWidth:
        return 0;
    case PM_ScrollView_ScrollBarOverlap:
        return aquaTransientScrollBars() ? 11 : 0;
    case PM_ButtonMargin:
        return 14;
    case PM_MenuButtonIndicator:
        return 14;
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return 14;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return 5;
    case PM_SliderThickness:
        return 21;
    case PM_SliderLength:
    case PM_SliderControlThickness:
        return 17;
    case PM_TabBarTabHSpace:
        return 26;
    case PM_TabBarTabVSpace:
        return 6;
    case PM_TabBarBaseOverlap:
        return 11;
    case PM_MenuVMargin:
        return 4;
    case PM_MenuBarHMargin:
        return 6;
    case PM_SmallIconSize:
    case PM_ListViewIconSize:
        return 16;
    case PM_ToolBarIconSize:
        return 32;
    case PM_HeaderMargin:
        return 4;
    case PM_SplitterWidth:
        return 1;
    case PM_ToolTipLabelFrameWidth:
        return 2;
    case PM_ComboBoxFrameWidth:
    case PM_SpinBoxFrameWidth:
        return 2;
    case PM_FocusFrameHMargin:
    case PM_FocusFrameVMargin:
        return 2;
    case PM_HeaderDefaultSectionSizeVertical:
        return 18;
    case PM_TreeViewIndentation:
        return 16;
    case PM_LayoutHorizontalSpacing:
    case PM_LayoutVerticalSpacing:
        return 8;
    case PM_LayoutLeftMargin:
    case PM_LayoutRightMargin:
    case PM_LayoutTopMargin:
    case PM_LayoutBottomMargin:
        return 12;
    default:
        return QProxyStyle::pixelMetric(m, opt, w);
    }
}

int Style::styleHint(StyleHint h, const QStyleOption *opt, const QWidget *w, QStyleHintReturn *ret) const
{
    switch (h) {
    case SH_TabBar_Alignment:
        return Qt::AlignCenter;
    case SH_DialogButtonLayout:
        return QDialogButtonBox::MacLayout;
    case SH_ComboBox_Popup:
    case SH_ItemView_ShowDecorationSelected:
    case SH_ItemView_PaintAlternatingRowColorsForEmptyArea:
    case SH_Menu_FlashTriggeredItem:
    case SH_Menu_Scrollable:
    case SH_ItemView_ArrowKeysNavigateIntoChildren:
    case SH_FocusFrame_AboveWidget:
    case SH_Menu_FillScreenWithScroll:
    case SH_ComboBox_AllowWheelScrolling:
        return 1;
    case SH_ScrollBar_Transient:
        return aquaTransientScrollBars() ? 1 : 0;
    case SH_ScrollBar_ContextMenu:
    case SH_ScrollBar_LeftClickAbsolutePosition:
    case SH_ScrollBar_MiddleClickAbsolutePosition:
    case SH_MenuBar_AltKeyNavigation:
    case SH_UnderlineShortcut:
    case SH_ItemView_ActivateItemOnSingleClick:
    case SH_Menu_AllowActiveAndDisabled:
    case SH_MessageBox_CenterButtons:
    case SH_Menu_SpaceActivatesItem:
    case SH_TabBar_ElideMode:
    case SH_DialogButtonBox_ButtonsHaveIcons:
        return 0;
    case SH_FormLayoutLabelAlignment:
        return Qt::AlignRight | Qt::AlignVCenter;
    case SH_FormLayoutFormAlignment:
        return Qt::AlignHCenter | Qt::AlignTop;
    case SH_FormLayoutFieldGrowthPolicy:
        return 0;
    case SH_Table_GridLineColor:
        return Theme::c().grid.rgba();
    case SH_Menu_SubMenuPopupDelay:
        return 120;
    case SH_ToolTip_WakeUpDelay:
        return 900;
    case SH_Widget_Animation_Duration:
        return 150;
    default:
        return QProxyStyle::styleHint(h, opt, w, ret);
    }
}

static QString macShortcut(const QString &qt);

QSize Style::sizeFromContents(ContentsType t, const QStyleOption *opt, const QSize &size, const QWidget *w) const
{
    switch (t) {
    case CT_PushButton: {
        const auto *b = qstyleoption_cast<const QStyleOptionButton *>(opt);
        const bool hasText = b && !b->text.isEmpty();
        int width = size.width() + 2 * pixelMetric(PM_ButtonMargin);
        if (hasText)
            width = qMax(width, 70);
        if (b && b->features & QStyleOptionButton::HasMenu)
            width += 12;
        const int height = size.height() > 17 ? size.height() + 10 : 22;
        return QSize(width, height);
    }
    case CT_ComboBox: {
        const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
        const bool editable = cb && cb->editable;
        return QSize(size.width() + (editable ? 26 : 34), qMax(22, size.height() + 4));
    }
    case CT_LineEdit:
        return QSize(size.width() + 6, qMax(22, size.height() + 2));
    case CT_SpinBox:
        return QSize(size.width() + 22, qMax(22, size.height()));
    case CT_MenuItem: {
        const auto *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
        if (mi && mi->menuItemType == QStyleOptionMenuItem::Separator)
            return QSize(size.width(), 12);
        int width = size.width() + 46;
        if (mi) {
            const QFont f = mi->font.pixelSize() > 0 && mi->font.family() != QApplication::font().family() ? mi->font : Theme::font(14);
            const QFontMetrics fm(f);
            QString text = mi->text;
            int shortcutW = 0;
            const int tab = text.indexOf(QLatin1Char('\t'));
            if (tab >= 0) {
                shortcutW = fm.horizontalAdvance(macShortcut(text.mid(tab + 1))) + 24;
                text = text.left(tab);
            }
            text.remove(QLatin1Char('&'));
            const int iconW = mi->icon.isNull() ? 0 : 21;
            width = qMax(width, 20 + iconW + fm.horizontalAdvance(text) + 34 + shortcutW);
        }
        return QSize(width, 19);
    }
    case CT_MenuBarItem:
        return QSize(size.width() + 20, 22);
    case CT_MenuBar:
        return QSize(size.width(), 22);
    case CT_TabBarTab: {
        QSize s = QProxyStyle::sizeFromContents(t, opt, size, w);
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(opt);
        if (tab && tab->documentMode)
            return QSize(s.width(), 24);
        return QSize(s.width(), 22);
    }
    case CT_HeaderSection: {
        QSize s = QProxyStyle::sizeFromContents(t, opt, size, w);
        return QSize(s.width() + 8, Theme::mojave() ? 23 : 17);
    }
    case CT_ProgressBar: {
        const auto *pb = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
        if (pb && pb->state & State_Horizontal)
            return QSize(size.width(), 16);
        return QProxyStyle::sizeFromContents(t, opt, size, w);
    }
    case CT_ToolButton:
        return size + QSize(10, 6);
    default:
        return QProxyStyle::sizeFromContents(t, opt, size, w);
    }
}

QRect Style::subElementRect(SubElement e, const QStyleOption *opt, const QWidget *w) const
{
    switch (e) {
    case SE_TabWidgetTabContents: {
        const QRect pane = subElementRect(SE_TabWidgetTabPane, opt, w);
        const auto *tw = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(opt);
        if (tw && (tw->shape == QTabBar::RoundedNorth || tw->shape == QTabBar::TriangularNorth) && !tw->tabBarSize.isEmpty())
            return pane.adjusted(1, 12, -1, -1);
        return pane.adjusted(1, 1, -1, -1);
    }
    case SE_PushButtonFocusRect:
    case SE_CheckBoxFocusRect:
    case SE_RadioButtonFocusRect:
        return QRect();
    case SE_LineEditContents:
        return QProxyStyle::subElementRect(e, opt, w).adjusted(2, 0, -2, 0);
    default:
        return QProxyStyle::subElementRect(e, opt, w);
    }
}

static int cornerTail(const QWidget *w)
{
    const auto *sb = qobject_cast<const QScrollBar *>(w);
    if (!sb || !sb->isVisible())
        return 0;
    const QWidget *win = sb->window();
    if (!win || win->isFullScreen() || win->minimumSize() == win->maximumSize())
        return 0;
    QRect f = win->rect();
    if (const auto *aw = qobject_cast<const Window *>(win))
        f = aw->frameRect();
    const QPoint br = sb->mapTo(win, sb->rect().bottomRight());
    if (qAbs(br.x() - f.right()) > 1 || qAbs(br.y() - f.bottom()) > 1)
        return 0;
    if (const auto *area = qobject_cast<const QAbstractScrollArea *>(sb->parentWidget() ? sb->parentWidget()->parentWidget() : nullptr)) {
        const QScrollBar *other = sb->orientation() == Qt::Vertical ? area->horizontalScrollBar() : area->verticalScrollBar();
        if (other && other->isVisible())
            return 0;
    }
    return 15;
}

static bool scrollable(const QStyleOptionSlider *sb)
{
    return sb->maximum > sb->minimum;
}

static QRect scrollGroove(const QStyleOptionSlider *sb, const QWidget *w)
{
    const QRect r = sb->rect;
    const int cut = (scrollable(sb) && !Theme::mavericks() ? 32 : 0) + cornerTail(w);
    if (sb->orientation == Qt::Vertical)
        return QRect(r.x(), r.y(), r.width(), qMax(0, r.height() - cut));
    return QRect(r.x(), r.y(), qMax(0, r.width() - cut), r.height());
}

QRect Style::subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc, const QWidget *w) const
{
    switch (cc) {
    case CC_ScrollBar: {
        const auto *sb = qstyleoption_cast<const QStyleOptionSlider *>(opt);
        if (!sb)
            break;
        const QRect r = sb->rect;
        const bool vert = sb->orientation == Qt::Vertical;
        const QRect groove = scrollGroove(sb, w);
        const int grooveLen = vert ? groove.height() : groove.width();
        const int range = sb->maximum - sb->minimum;
        int len = grooveLen;
        if (range > 0) {
            len = int(qint64(sb->pageStep) * grooveLen / (range + sb->pageStep));
            len = qMin(qMax(pixelMetric(PM_ScrollBarSliderMin, sb, w), len), grooveLen);
        }
        const int pos = range > 0 ? sliderPositionFromValue(sb->minimum, sb->maximum, sb->sliderPosition, grooveLen - len,
                                                           sb->upsideDown)
                                  : 0;
        auto along = [&](int start, int length) {
            return vert ? QRect(r.x(), r.y() + start, r.width(), length) : QRect(r.x() + start, r.y(), length, r.height());
        };
        switch (sc) {
        case SC_ScrollBarGroove:
            return groove;
        case SC_ScrollBarSlider:
            return range > 0 ? along(pos, len) : QRect();
        case SC_ScrollBarSubPage:
            return along(0, pos);
        case SC_ScrollBarAddPage:
            return along(pos + len, grooveLen - pos - len);
        case SC_ScrollBarSubLine:
            return range > 0 && !Theme::mavericks() ? along(grooveLen, 16) : QRect();
        case SC_ScrollBarAddLine:
            return range > 0 && !Theme::mavericks() ? along(grooveLen + 16, 16) : QRect();
        case SC_ScrollBarFirst:
        case SC_ScrollBarLast:
            return QRect();
        default:
            break;
        }
        break;
    }
    case CC_ComboBox: {
        const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
        if (!cb)
            break;
        const QRect r = cb->rect;
        const int arrowW = cb->editable ? 19 : 18;
        switch (sc) {
        case SC_ComboBoxFrame:
        case SC_ComboBoxListBoxPopup:
            return r;
        case SC_ComboBoxArrow:
            return QRect(r.right() - arrowW + 1, r.y(), arrowW, r.height());
        case SC_ComboBoxEditField:
            if (cb->editable)
                return QRect(r.x() + 3, r.y() + 3, r.width() - arrowW - 6, r.height() - 6);
            return QRect(r.x() + 9, r.y() + 1, r.width() - arrowW - 13, r.height() - 3);
        default:
            break;
        }
        break;
    }
    case CC_SpinBox: {
        const auto *sp = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
        if (!sp)
            break;
        const QRect r = sp->rect;
        const int stepW = 13;
        const int stepH = qMin(r.height(), 23);
        const QRect stepper(r.right() - stepW + 1, r.y() + (r.height() - stepH) / 2, stepW, stepH);
        switch (sc) {
        case SC_SpinBoxUp:
            return QRect(stepper.x(), stepper.y(), stepW, stepH / 2);
        case SC_SpinBoxDown:
            return QRect(stepper.x(), stepper.y() + stepH / 2, stepW, stepH - stepH / 2);
        case SC_SpinBoxFrame:
            return QRect(r.x(), r.y(), r.width() - stepW - 3, r.height());
        case SC_SpinBoxEditField:
            return QRect(r.x() + 3, r.y() + 2, r.width() - stepW - 9, r.height() - 4);
        default:
            break;
        }
        break;
    }
    default:
        break;
    }
    return QProxyStyle::subControlRect(cc, opt, sc, w);
}

QStyle::SubControl Style::hitTestComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, const QPoint &pt,
                                                const QWidget *w) const
{
    if (cc == CC_ScrollBar) {
        for (SubControl sc : {SC_ScrollBarSlider, SC_ScrollBarSubLine, SC_ScrollBarAddLine, SC_ScrollBarSubPage,
                              SC_ScrollBarAddPage})
            if (subControlRect(cc, opt, sc, w).contains(pt))
                return sc;
        return SC_None;
    }
    return QProxyStyle::hitTestComplexControl(cc, opt, pt, w);
}

template <typename F>
static void rotated(QPainter *p, const QRectF &r, bool vertical, F paint)
{
    if (!vertical) {
        paint(r);
        return;
    }
    p->save();
    p->translate(r.left(), r.bottom());
    p->rotate(-90);
    paint(QRectF(0, 0, r.height(), r.width()));
    p->restore();
}

void Style::drawScrollBar(const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const
{
    const auto *sb = qstyleoption_cast<const QStyleOptionSlider *>(opt);
    if (!sb)
        return;
    const Colors &c = Theme::c();
    const bool vert = sb->orientation == Qt::Vertical;
    const bool active = sb->state & State_Active;
    const bool canScroll = scrollable(sb);
    const bool enabled = sb->state & State_Enabled && canScroll;
    const QRect sub = subControlRect(CC_ScrollBar, sb, SC_ScrollBarSubLine, w);
    const QRect add = subControlRect(CC_ScrollBar, sb, SC_ScrollBarAddLine, w);
    const QRect slider = subControlRect(CC_ScrollBar, sb, SC_ScrollBarSlider, w);
    const QRect groove = scrollGroove(sb, w);
    const int tail = cornerTail(w);

    auto norm = [vert](const QRectF &x) { return vert ? x : QRectF(x.y(), x.x(), x.height(), x.width()); };
    if (aquaTransientScrollBars()) {
        if (!enabled || !slider.isValid())
            return;
        const bool pressed = (sb->activeSubControls & SC_ScrollBarSlider) && (sb->state & State_Sunken);
        const bool hover = (sb->state & State_MouseOver) || ((sb->activeSubControls & SC_ScrollBarSlider) && (sb->state & State_MouseOver));
        const bool scrolling = w && w->property("_aqua_scrolling").toBool();
        if (!pressed && !hover && !scrolling)
            return;
        p->save();
        if (!vert)
            p->setTransform(QTransform(0, 1, 1, 0, 0, 0), true);
        p->setRenderHint(QPainter::Antialiasing, true);
        const QRectF t = norm(slider).adjusted(4, 2, -3, -2);
        QColor k = c.dark ? QColor(255, 255, 255, pressed ? 165 : hover ? 130 : 105)
                          : QColor(0, 0, 0, pressed ? 145 : hover ? 115 : 85);
        p->setPen(Qt::NoPen);
        p->setBrush(k);
        p->drawRoundedRect(t, t.width() / 2, t.width() / 2);
        p->restore();
        return;
    }
    if (c.mavericks) {
        p->save();
        if (!vert)
            p->setTransform(QTransform(0, 1, 1, 0, 0, 0), true);
        p->setRenderHint(QPainter::Antialiasing, true);
        const QRectF R = norm(sb->rect);
        p->fillRect(R, c.trackBottom);
        p->fillRect(QRectF(R.left(), R.top(), 1, R.height()), c.trackEdge);
        if (tail) {
            const QRectF box(R.left(), R.bottom() + 1 - tail, R.width(), tail);
            p->fillRect(box, c.dark ? c.trackBottom : QColor(250, 250, 250));
            p->fillRect(QRectF(box.left(), box.top(), box.width(), 1), c.trackEdge);
        }
        if (enabled && slider.isValid()) {
            const bool pressed = (sb->activeSubControls & SC_ScrollBarSlider) && (sb->state & State_Sunken);
            const bool hover = sb->activeSubControls & SC_ScrollBarSlider && sb->state & State_MouseOver;
            const QRectF t = norm(slider).adjusted(4, 2, -3, -2);
            QColor k = c.dark ? QColor(255, 255, 255, pressed ? 150 : hover ? 120 : 90)
                              : QColor(0, 0, 0, pressed ? 128 : hover ? 100 : 62);
            p->setPen(Qt::NoPen);
            p->setBrush(k);
            p->drawRoundedRect(t, t.width() / 2, t.width() / 2);
        }
        p->restore();
        return;
    }
    p->save();
    if (!vert)
        p->setTransform(QTransform(0, 1, 1, 0, 0, 0), true);
    p->setRenderHint(QPainter::Antialiasing, true);
    const QRectF R = norm(sb->rect);
    const QRectF G = norm(groove);
    const qreal cx = R.center().x();

    QLinearGradient tg(R.left(), 0, R.right() + 1, 0);
    tg.setColorAt(0, c.trackTop);
    tg.setColorAt(0.75, c.trackBottom);
    tg.setColorAt(1, c.trackBottom.darker(c.dark ? 115 : 104));
    p->fillRect(R, tg);

    QLinearGradient bg(R.left(), 0, R.right() + 1, 0);
    if (c.dark) {
        bg.setColorAt(0, c.ctrlBottom);
        bg.setColorAt(0.5, c.ctrlTop);
        bg.setColorAt(0.5001, c.ctrlMidBottom);
        bg.setColorAt(1, c.ctrlBottom);
    } else {
        const std::pair<qreal, int> stops[] = {{0, 199}, {0.1, 219}, {0.2, 245}, {0.4, 250}, {0.49, 248},
                                               {0.5, 231}, {0.8, 253}, {0.93, 251}, {1, 242}};
        for (const auto &[at, v] : stops)
            bg.setColorAt(at, QColor(v, v, v));
    }
    const QColor arc = c.dark ? QColor(0, 0, 0, 150) : QColor(0, 0, 0, 95);

    if (canScroll && G.height() > 20) {
        const qreal s = G.top(), e = G.bottom() + 1;
        QLinearGradient sh(0, s + 4, 0, s + 17);
        sh.setColorAt(0, QColor(0, 0, 0, c.dark ? 90 : 48));
        sh.setColorAt(1, QColor(0, 0, 0, 0));
        p->fillRect(QRectF(R.left(), s, R.width(), 17), sh);
        QLinearGradient sh2(0, e - 4, 0, e - 14);
        sh2.setColorAt(0, QColor(0, 0, 0, c.dark ? 60 : 30));
        sh2.setColorAt(1, QColor(0, 0, 0, 0));
        p->fillRect(QRectF(R.left(), e - 14, R.width(), 14), sh2);

        QPainterPath top;
        top.moveTo(R.left(), s);
        top.lineTo(R.right() + 1, s);
        top.lineTo(R.right() + 1, s + 10);
        top.quadTo(cx, s + 2, R.left(), s + 10);
        top.closeSubpath();
        QPainterPath bottom;
        bottom.moveTo(R.left(), e);
        bottom.lineTo(R.right() + 1, e);
        bottom.lineTo(R.right() + 1, e - 10);
        bottom.quadTo(cx, e - 1, R.left(), e - 10);
        bottom.closeSubpath();
        p->fillPath(top, bg);
        p->fillPath(bottom, bg);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(arc, 1));
        QPainterPath a1(QPointF(R.left() + 0.5, s + 10));
        a1.quadTo(cx, s + 2, R.right() + 0.5, s + 10);
        QPainterPath a2(QPointF(R.left() + 0.5, e - 10));
        a2.quadTo(cx, e - 1, R.right() + 0.5, e - 10);
        p->drawPath(a1);
        p->drawPath(a2);
        p->setRenderHint(QPainter::Antialiasing, false);
        p->fillRect(QRectF(R.left(), s, R.width(), 1), QColor(0, 0, 0, c.dark ? 80 : 40));
        p->setRenderHint(QPainter::Antialiasing, true);

        const QRectF S = norm(sub), A = norm(add);
        p->fillRect(S.united(A), bg);
        p->setRenderHint(QPainter::Antialiasing, false);
        p->fillRect(QRectF(R.left(), A.top(), R.width(), 1), QColor(0, 0, 0, c.dark ? 120 : 55));
        p->fillRect(QRectF(R.left(), A.bottom(), R.width(), 1), QColor(0, 0, 0, c.dark ? 80 : 35));
        p->setRenderHint(QPainter::Antialiasing, true);
        for (const auto &[rect, part] : {std::pair<QRectF, SubControl>{S, SC_ScrollBarSubLine}, {A, SC_ScrollBarAddLine}}) {
            if ((sb->activeSubControls & part) && (sb->state & State_Sunken))
                p->fillRect(rect, QColor(0, 0, 0, 60));
            QColor glyph = c.dark ? c.arrowGlyph : QColor(85, 85, 85);
            if (!enabled)
                glyph.setAlpha(90);
            triangle(*p, rect.center() + QPointF(0, part == SC_ScrollBarSubLine ? 0 : -1), 7,
                     part == SC_ScrollBarSubLine ? Qt::UpArrow : Qt::DownArrow, glyph);
        }
    }

    if (tail) {
        const QRectF box(R.left(), R.bottom() + 1 - tail, R.width(), tail);
        p->fillRect(box, c.dark ? c.trackBottom : QColor(250, 250, 250));
        p->setRenderHint(QPainter::Antialiasing, false);
        p->fillRect(QRectF(box.left(), box.top(), box.width(), 1), QColor(0, 0, 0, c.dark ? 110 : 45));
        p->fillRect(QRectF(box.left(), box.top(), 1, box.height()), QColor(0, 0, 0, c.dark ? 80 : 30));
        p->setRenderHint(QPainter::Antialiasing, true);
    }

    if (enabled && slider.isValid()) {
        const QRectF t = norm(slider).adjusted(2, 1, -1, -1);
        const bool pressed = (sb->activeSubControls & SC_ScrollBarSlider) && (sb->state & State_Sunken);
        Gloss g = active ? (pressed ? Gloss::BluePressed : Gloss::Blue) : Gloss::White;
        if (c.dark && !active)
            g = Gloss::White;
        p->save();
        p->translate(t.left(), t.bottom());
        p->rotate(-90);
        const QRectF rr(0, 0, t.height(), t.width());
        glossy(*p, capsule(rr), rr, g, false);
        p->restore();
    }
    p->restore();
}

void Style::drawCheck(const QStyleOption *opt, QPainter *p, bool radio) const
{
    const Colors &c = Theme::c();
    const bool on = opt->state & State_On;
    const bool partial = opt->state & State_NoChange;
    const bool sunken = opt->state & State_Sunken;
    const bool enabled = opt->state & State_Enabled;
    const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -1.5);
    const QRectF box(r.center().x() - 6.5, r.center().y() - 6.5, 13, 13);
    const QPainterPath shape = radio ? capsule(box) : roundRect(box, 2.5);
    Gloss g;
    if (!enabled)
        g = Gloss::Disabled;
    else if (on || partial)
        g = sunken ? Gloss::BluePressed : Gloss::Blue;
    else
        g = sunken ? Gloss::WhitePressed : Gloss::White;
    glossy(*p, shape, box, g);
    if (opt->state & State_HasFocus)
        focusRing(*p, shape);
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    const QColor mark = enabled ? QColor(16, 16, 16) : QColor(16, 16, 16, 110);
    if (radio && on) {
        p->setPen(Qt::NoPen);
        p->setBrush(mark);
        p->drawEllipse(box.center(), 2.8, 2.8);
    } else if (partial) {
        p->setPen(QPen(mark, 2, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(box.left() + 3.5, box.center().y()), QPointF(box.right() - 3.5, box.center().y()));
    } else if (on) {
        QPainterPath tick;
        tick.moveTo(box.left() + 3, box.center().y() - 0.5);
        tick.lineTo(box.left() + 5.6, box.bottom() - 3.2);
        tick.lineTo(box.right() - 1.6, box.top() - 1.2);
        p->setPen(QPen(mark, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPath(tick);
    }
    p->restore();
}

static QString macShortcut(const QString &qt)
{
    if (qt.isEmpty())
        return qt;
    QStringList parts = qt.split(QLatin1Char('+'));
    QString key = parts.takeLast();
    if (key.isEmpty() && qt.endsWith(QLatin1Char('+')))
        key = QStringLiteral("+");
    QString mods;
    if (parts.contains(QLatin1String("Ctrl")))
        mods += QChar(0x2303);
    if (parts.contains(QLatin1String("Alt")))
        mods += QChar(0x2325);
    if (parts.contains(QLatin1String("Shift")))
        mods += QChar(0x21E7);
    if (parts.contains(QLatin1String("Meta")))
        mods += QChar(0x2318);
    static const QHash<QString, QString> names = {
        {QStringLiteral("Backspace"), QString(QChar(0x232B))}, {QStringLiteral("Del"), QString(QChar(0x2326))},
        {QStringLiteral("Delete"), QString(QChar(0x2326))},    {QStringLiteral("Return"), QString(QChar(0x21A9))},
        {QStringLiteral("Enter"), QString(QChar(0x2324))},     {QStringLiteral("Esc"), QString(QChar(0x238B))},
        {QStringLiteral("Tab"), QString(QChar(0x21E5))},       {QStringLiteral("Left"), QString(QChar(0x2190))},
        {QStringLiteral("Right"), QString(QChar(0x2192))},     {QStringLiteral("Up"), QString(QChar(0x2191))},
        {QStringLiteral("Down"), QString(QChar(0x2193))},      {QStringLiteral("PgUp"), QString(QChar(0x21DE))},
        {QStringLiteral("PgDown"), QString(QChar(0x21DF))},    {QStringLiteral("Home"), QString(QChar(0x2196))},
        {QStringLiteral("End"), QString(QChar(0x2198))},       {QStringLiteral("Space"), QStringLiteral("Space")},
    };
    return mods + names.value(key, key);
}

void Style::drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const
{
    const Colors &c = Theme::c();
    switch (pe) {
    case PE_FrameFocusRect:
    case PE_FrameDefaultButton:
    case PE_FrameStatusBarItem:
    case PE_PanelStatusBar:
    case PE_IndicatorToolBarHandle:
    case PE_IndicatorToolBarSeparator:
        return;
    case PE_PanelButtonCommand: {
        const auto *b = qstyleoption_cast<const QStyleOptionButton *>(opt);
        const bool sunken = opt->state & (State_Sunken | State_On);
        const bool enabled = opt->state & State_Enabled;
        const bool isDefault = b && (b->features & QStyleOptionButton::DefaultButton) && (opt->state & State_Active);
        const QRectF r = QRectF(opt->rect).adjusted(1.5, 0.5, -1.5, -1.5);
        const QPainterPath shape = c.mavericks ? roundRect(r, 4) : r.height() <= 24 ? capsule(r) : roundRect(r, 5);
        Gloss g = !enabled ? Gloss::Disabled : sunken ? (isDefault ? Gloss::BluePressed : Gloss::BluePressed)
                                             : isDefault ? Gloss::Blue : Gloss::White;
        glossy(*p, shape, r, g);
        if (isDefault && enabled && !sunken) {
            const qreal t = 0.5 - 0.5 * qCos(phase(1600) * 2 * M_PI);
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(255, 255, 255, int(70 * t)));
            p->drawPath(shape);
            p->restore();
        }
        if (opt->state & State_HasFocus && !isDefault && enabled)
            focusRing(*p, shape);
        return;
    }
    case PE_PanelButtonBevel:
    case PE_PanelButtonTool: {
        const bool sunken = opt->state & (State_Sunken | State_On);
        if ((opt->state & State_AutoRaise) && !sunken)
            return;
        textured(*p, QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -1.5), 3.5, opt->state & State_Sunken, opt->state & State_On);
        return;
    }
    case PE_IndicatorCheckBox:
        drawCheck(opt, p, false);
        return;
    case PE_IndicatorRadioButton:
        drawCheck(opt, p, true);
        return;
    case PE_IndicatorItemViewItemCheck: {
        QStyleOption o(*opt);
        o.state &= ~State_HasFocus;
        drawCheck(&o, p, false);
        return;
    }
    case PE_PanelLineEdit: {
        const auto *f = qstyleoption_cast<const QStyleOptionFrame *>(opt);
        if (f && f->lineWidth <= 0) {
            p->fillRect(opt->rect, opt->palette.base());
            return;
        }
        if (w && qobject_cast<const QComboBox *>(w->parentWidget()))
            return;
        if (w && qobject_cast<const QAbstractSpinBox *>(w->parentWidget()))
            return;
        const QRect r = opt->rect;
        p->fillRect(r.adjusted(1, 1, -1, -1), c.fieldBg);
        drawPrimitive(PE_FrameLineEdit, opt, p, w);
        return;
    }
    case PE_FrameLineEdit: {
        const QRect r = opt->rect.adjusted(0, 0, 0, -1);
        p->save();
        p->fillRect(QRect(r.left(), r.top(), r.width(), 1), c.fieldBorderTop);
        p->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), c.fieldBorderBottom);
        p->fillRect(QRect(r.left(), r.top() + 1, 1, r.height() - 2), c.fieldBorderSide);
        p->fillRect(QRect(r.right(), r.top() + 1, 1, r.height() - 2), c.fieldBorderSide);
        p->fillRect(QRect(r.left() + 1, r.top() + 1, r.width() - 2, 1), c.fieldInnerShadow);
        p->fillRect(QRect(r.left(), r.bottom() + 1, r.width(), 1), c.dark ? QColor(255, 255, 255, 14) : QColor(255, 255, 255, 140));
        p->restore();
        if (opt->state & State_HasFocus && opt->state & State_Enabled) {
            QPainterPath path;
            path.addRect(QRectF(r).adjusted(1, 1, -1, -1));
            focusRing(*p, path);
        }
        return;
    }
    case PE_Frame:
    case PE_FrameWindow: {
        p->save();
        p->setPen(c.dark ? QColor(18, 18, 18) : QColor(160, 160, 160));
        p->setBrush(Qt::NoBrush);
        p->drawRect(QRectF(opt->rect).adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case PE_FrameGroupBox:
    case PE_FrameTabWidget: {
        QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setPen(QPen(c.groupBorder, 1));
        p->setBrush(c.groupFill);
        p->drawRoundedRect(r, 4.5, 4.5);
        p->setPen(QPen(c.groupTopShade, 1));
        p->drawLine(QPointF(r.left() + 4, r.top() + 1), QPointF(r.right() - 4, r.top() + 1));
        p->restore();
        return;
    }
    case PE_FrameTabBarBase:
        return;
    case PE_PanelMenu:
    case PE_FrameMenu: {
        if (pe == PE_FrameMenu)
            return;
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        const bool fromBar = w && qobject_cast<const QMenuBar *>(w->parentWidget());
        const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        if (fromBar) {
            const qreal rad = 5;
            path.moveTo(r.topLeft());
            path.lineTo(r.topRight());
            path.lineTo(r.right(), r.bottom() - rad);
            path.quadTo(r.bottomRight(), QPointF(r.right() - rad, r.bottom()));
            path.lineTo(r.left() + rad, r.bottom());
            path.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - rad));
            path.closeSubpath();
        } else {
            path.addRoundedRect(r, 5, 5);
        }
        p->setPen(QPen(c.menuBorder, 1));
        p->setBrush(c.menuBg);
        p->drawPath(path);
        p->restore();
        return;
    }
    case PE_PanelTipLabel: {
        p->save();
        p->fillRect(opt->rect, opt->palette.toolTipBase());
        p->setPen(c.dark ? QColor(20, 20, 20) : QColor(0, 0, 0, 70));
        p->drawRect(QRectF(opt->rect).adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight: {
        const Qt::ArrowType dir = pe == PE_IndicatorArrowDown ? Qt::DownArrow : pe == PE_IndicatorArrowUp ? Qt::UpArrow
                                  : pe == PE_IndicatorArrowLeft                                         ? Qt::LeftArrow
                                                                                                         : Qt::RightArrow;
        QColor col = opt->palette.color(QPalette::ButtonText);
        if (!(opt->state & State_Enabled))
            col = c.disabledText;
        triangle(*p, QRectF(opt->rect).center(), qMin(8, qMin(opt->rect.width(), opt->rect.height())), dir, col);
        return;
    }
    case PE_IndicatorHeaderArrow: {
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(opt);
        if (!h || c.mojave)
            return;
        const Qt::ArrowType dir = h->sortIndicator == QStyleOptionHeader::SortDown ? Qt::UpArrow : Qt::DownArrow;
        if (Theme::mountainLion() && !c.dark) {
            const QPointF m = QRectF(opt->rect).center();
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(68, 96, 122));
            const qreal t = dir == Qt::UpArrow ? -1 : 1;
            p->drawPolygon(QPolygonF{m + QPointF(-4, -3.25 * t), m + QPointF(4, -3.25 * t), m + QPointF(0, 3.25 * t)});
            p->restore();
            return;
        }
        triangle(*p, QRectF(opt->rect).center(), 7, dir, c.dark ? QColor(220, 220, 220) : QColor(40, 40, 40));
        return;
    }
    case PE_IndicatorBranch: {
        if (!(opt->state & State_Children))
            return;
        const bool sel = opt->state & State_Selected && opt->state & State_Active;
        const QColor col = sel ? Qt::white : (c.dark ? QColor(170, 170, 170) : QColor(118, 118, 118));
        triangle(*p, QRectF(opt->rect).center(), 9, opt->state & State_Open ? Qt::DownArrow : Qt::RightArrow, col);
        return;
    }
    case PE_PanelItemViewItem: {
        const auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(opt);
        if (v && (opt->state & State_Selected)) {
            const bool active = opt->state & State_Active;
            p->fillRect(opt->rect, active ? c.listSel : c.listSelInactive);
            return;
        }
        if (v && v->backgroundBrush.style() != Qt::NoBrush)
            p->fillRect(opt->rect, v->backgroundBrush);
        return;
    }
    case PE_IndicatorProgressChunk:
        return;
    case PE_IndicatorSpinUp:
    case PE_IndicatorSpinDown:
    case PE_IndicatorSpinPlus:
    case PE_IndicatorSpinMinus:
        triangle(*p, QRectF(opt->rect).center(), 6,
                 pe == PE_IndicatorSpinUp || pe == PE_IndicatorSpinPlus ? Qt::UpArrow : Qt::DownArrow, c.arrowGlyph);
        return;
    default:
        QProxyStyle::drawPrimitive(pe, opt, p, w);
    }
}

void Style::drawControl(ControlElement ce, const QStyleOption *opt, QPainter *p, const QWidget *w) const
{
    const Colors &c = Theme::c();
    switch (ce) {
    case CE_PushButtonLabel: {
        auto *b = qstyleoption_cast<const QStyleOptionButton *>(opt);
        if (!b)
            break;
        QStyleOptionButton o(*b);
        const bool sunken = opt->state & (State_Sunken | State_On);
        const bool isDefault = (b->features & QStyleOptionButton::DefaultButton) && (opt->state & State_Active);
        QColor text = !(opt->state & State_Enabled) ? c.ctrlDisabledText
                      : (sunken || isDefault) && c.dark ? Qt::white
                                                        : c.ctrlText;
        if (!o.text.isEmpty()) {
            o.icon = QIcon();
            o.iconSize = QSize();
        }
        o.palette.setColor(QPalette::ButtonText, text);
        o.rect = o.rect.adjusted(0, 0, 0, -1);
        QProxyStyle::drawControl(ce, &o, p, w);
        return;
    }
    case CE_MenuBarEmptyArea: {
        vgradient(*p, opt->rect, c.dark ? QColor(62, 62, 64) : QColor(252, 252, 252),
                  c.dark ? QColor(44, 44, 46) : QColor(226, 226, 226));
        p->fillRect(QRect(opt->rect.left(), opt->rect.bottom(), opt->rect.width(), 1),
                    c.dark ? QColor(16, 16, 16) : QColor(170, 170, 170));
        return;
    }
    case CE_MenuBarItem: {
        const auto *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
        if (!mi)
            break;
        drawControl(CE_MenuBarEmptyArea, opt, p, w);
        const bool sel = (opt->state & State_Selected) && (opt->state & (State_Sunken | State_HasFocus));
        if (sel)
            vgradient(*p, QRectF(opt->rect).adjusted(0, 0, 0, -1), c.menuSelTop, c.menuSelBottom);
        p->setFont(Theme::font(14, false));
        p->setPen(sel ? Qt::white : (opt->state & State_Enabled ? c.menuText : c.menuDisabled));
        p->drawText(opt->rect, Qt::AlignCenter | Qt::TextShowMnemonic, mi->text);
        return;
    }
    case CE_MenuItem: {
        const auto *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
        if (!mi)
            break;
        const QRect r = opt->rect;
        if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
            p->fillRect(QRect(r.left() + 1, r.center().y(), r.width() - 2, 1), c.menuSep);
            return;
        }
        const bool enabled = mi->state & State_Enabled;
        const bool sel = (mi->state & State_Selected) && enabled;
        if (sel)
            vgradient(*p, r, c.menuSelTop, c.menuSelBottom);
        const QColor fg = sel ? Qt::white : enabled ? c.menuText : c.menuDisabled;
        p->save();
        p->setFont(mi->font.pixelSize() > 0 && mi->font.family() != QApplication::font().family() ? mi->font : Theme::font(14));
        p->setPen(fg);
        if (mi->checked && mi->checkType != QStyleOptionMenuItem::NotCheckable) {
            p->drawText(QRect(r.left() + 5, r.top(), 14, r.height()), Qt::AlignCenter, QString(QChar(0x2713)));
        }
        QString text = mi->text;
        QString shortcut;
        const int tab = text.indexOf(QLatin1Char('\t'));
        if (tab >= 0) {
            shortcut = macShortcut(text.mid(tab + 1));
            text = text.left(tab);
        }
        int left = r.left() + 20;
        if (!mi->icon.isNull()) {
            const int is = 16;
            mi->icon.paint(p, QRect(left, r.top() + (r.height() - is) / 2, is, is), Qt::AlignCenter,
                           enabled ? QIcon::Normal : QIcon::Disabled);
            left += is + 5;
        }
        p->drawText(QRect(left, r.top(), r.right() - 30 - left + 1, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
        if (!shortcut.isEmpty())
            p->drawText(QRect(r.left(), r.top(), r.width() - 18, r.height()), Qt::AlignVCenter | Qt::AlignRight, shortcut);
        if (mi->menuItemType == QStyleOptionMenuItem::SubMenu)
            triangle(*p, QPointF(r.right() - 11, r.center().y() + 0.5), 8, Qt::RightArrow, fg);
        p->restore();
        return;
    }
    case CE_HeaderSection: {
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(opt);
        const QRect r = opt->rect;
        const bool sorted = h && h->sortIndicator != QStyleOptionHeader::None;
        if (Theme::mountainLion() && !c.dark) {
            const bool blue = sorted && (opt->state & State_Active);
            const QRectF f(r.left(), r.top(), r.width(), r.height() - 1);
            const qreal hh = f.height();
            QLinearGradient g(f.topLeft(), f.bottomLeft());
            const qreal k = 0.45, e = (hh - 0.5) / hh;
            if (blue) {
                g.setColorAt(0, QColor(173, 209, 241));
                g.setColorAt(k, QColor(145, 197, 240));
                g.setColorAt(k + 0.001, QColor(131, 190, 241));
                g.setColorAt(e - 0.001, QColor(188, 229, 246));
                g.setColorAt(e, QColor(213, 240, 249));
                g.setColorAt(1, QColor(213, 240, 249));
            } else {
                g.setColorAt(0, QColor(253, 253, 253));
                g.setColorAt(k, QColor(244, 244, 244));
                g.setColorAt(k + 0.001, QColor(236, 236, 236));
                g.setColorAt(e - 1 / hh, QColor(238, 238, 238));
                g.setColorAt(e - 0.5 / hh, QColor(244, 244, 244));
                g.setColorAt(1, QColor(248, 248, 248));
            }
            p->fillRect(f, g);
            p->fillRect(QRectF(r.left(), f.bottom(), r.width(), 0.5), blue ? QColor(138, 187, 220) : QColor(212, 212, 212));
            p->fillRect(QRectF(r.left(), f.bottom() + 0.5, r.width(), 0.5), blue ? QColor(110, 149, 177) : QColor(181, 181, 181));
            if (blue) {
                p->fillRect(QRectF(r.left(), r.top(), 0.5, hh), QColor(124, 159, 216));
                p->fillRect(QRectF(r.right() + 0.5, r.top(), 0.5, hh), QColor(124, 159, 216));
            } else if (!h || h->position != QStyleOptionHeader::OnlyOneSection) {
                p->fillRect(QRectF(r.right() + 0.5, r.top() + 2, 0.5, hh - 4), c.headerSep);
            }
            return;
        }
        if (c.mojave) {
            const QRectF f(r);
            p->fillRect(f, c.headerTop);
            p->fillRect(QRectF(f.left(), f.bottom(), f.width(), 1), c.headerLine);
            if (!h || h->position != QStyleOptionHeader::OnlyOneSection)
                p->fillRect(QRectF(r.right() + 0.5, f.top() + 3, 0.5, f.height() - 6), c.headerSep);
            return;
        }
        if (sorted && (opt->state & State_Active))
            vgradient(*p, r, c.headerSortTop, c.headerSortBottom);
        else
            vgradient(*p, r, c.headerTop, c.headerBottom);
        if (opt->state & State_Sunken)
            p->fillRect(r, QColor(0, 0, 0, 30));
        p->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), c.headerLine);
        if (!h || h->position != QStyleOptionHeader::OnlyOneSection)
            p->fillRect(QRect(r.right(), r.top() + 2, 1, r.height() - 4), c.headerSep);
        return;
    }
    case CE_HeaderLabel: {
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(opt);
        if (!h)
            break;
        p->save();
        p->setFont(Theme::font(11, c.mojave && h->sortIndicator != QStyleOptionHeader::None));
        p->setPen(c.headerText);
        QRect r = h->rect.adjusted(c.mojave ? 0 : c.mavericks ? 1 : 5, 0, -4, -1);
        if (c.mojave && (h->textAlignment & Qt::AlignRight)) {
            r = h->rect.adjusted(0, 0, h->sortIndicator != QStyleOptionHeader::None ? 8 : -12, -1);
        } else if (h->sortIndicator != QStyleOptionHeader::None && !c.mojave)
            r.adjust(0, 0, c.mavericks ? 9 : -12, 0);
        const QString t = p->fontMetrics().elidedText(h->text, Qt::ElideRight, r.width());
        p->drawText(r, int(h->textAlignment | Qt::AlignVCenter), t);
        if (c.mojave && h->sortIndicator != QStyleOptionHeader::None) {
            const QRect tr = p->fontMetrics().boundingRect(r, int(h->textAlignment | Qt::AlignVCenter), t);
            const QPointF ctr(tr.right() + 8, r.center().y() + 1);
            const bool up = h->sortIndicator == QStyleOptionHeader::SortDown;
            p->setRenderHint(QPainter::Antialiasing, true);
            QColor chev = c.headerText;
            chev.setAlphaF(0.55);
            p->setPen(QPen(chev, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const qreal d = up ? -1 : 1;
            p->drawPolyline(QPolygonF({ctr + QPointF(-3, -1.5 * d), ctr + QPointF(0, 1.5 * d), ctr + QPointF(3, -1.5 * d)}));
        }
        p->restore();
        return;
    }
    case CE_TabBarTabShape: {
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(opt);
        if (!tab)
            break;
        if (tab->documentMode) {
            QProxyStyle::drawControl(ce, opt, p, w);
            return;
        }
        QRectF r = QRectF(tab->rect).adjusted(0, 0.5, 0, -1.5);
        const bool first = tab->position == QStyleOptionTab::Beginning || tab->position == QStyleOptionTab::OnlyOneTab;
        const bool last = tab->position == QStyleOptionTab::End || tab->position == QStyleOptionTab::OnlyOneTab;
        const qreal rad = 4.5;
        QPainterPath path;
        const QRectF full = r.adjusted(first ? 0.5 : -rad, 0, last ? -0.5 : rad, 0);
        path.addRoundedRect(full, rad, rad);
        QPainterPath clip;
        clip.addRect(QRectF(r.left() + (first ? 0 : 0), r.top() - 2, r.width() + (last ? 0 : 1), r.height() + 4));
        p->save();
        p->setClipPath(clip);
        const bool selected = tab->state & State_Selected;
        const bool pressed = tab->state & State_Sunken;
        const bool active = tab->state & State_Active;
        if (c.mavericks && selected) {
            graphite(*p, path, full);
        } else {
            Gloss g = selected ? (active ? Gloss::Blue : Gloss::WhitePressed) : pressed ? Gloss::WhitePressed : Gloss::White;
            glossy(*p, path, full, g);
        }
        if (!last) {
            p->fillRect(QRectF(r.right(), r.top() + 1, 1, r.height() - 2), c.ctrlBorderBottom);
        }
        p->restore();
        return;
    }
    case CE_TabBarTabLabel: {
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(opt);
        if (!tab || tab->documentMode)
            break;
        p->save();
        p->setFont(Theme::font(13));
        const bool selected = tab->state & State_Selected;
        const bool light = selected && (c.dark || c.mavericks);
        if (light && c.mavericks && !c.mojave) {
            p->setPen(QColor(0, 0, 0, 90));
            p->drawText(QRectF(tab->rect).adjusted(0, -1, 0, -2), Qt::AlignCenter, tab->text);
        }
        p->setPen(!(tab->state & State_Enabled) ? c.disabledText : light ? Qt::white : c.ctrlText);
        p->drawText(QRectF(tab->rect).adjusted(0, 0, 0, -1), Qt::AlignCenter, tab->text);
        p->restore();
        return;
    }
    case CE_ProgressBarGroove:
    case CE_ProgressBarLabel:
        return;
    case CE_ProgressBar: {
        const auto *pb = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
        if (!pb)
            break;
        const bool horizontal = pb->state & State_Horizontal;
        QRectF r = QRectF(pb->rect).adjusted(0.5, 0.5, -0.5, -1.5);
        if (horizontal && r.height() > 14)
            r = QRectF(r.left(), r.center().y() - 6.5, r.width(), 13);
        if (c.mojave && horizontal) {
            const QRectF t(r.left(), r.center().y() - 3, r.width(), 6);
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(c.dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 22));
            p->drawRoundedRect(t, 3, 3);
            const bool busy = pb->minimum == 0 && pb->maximum == 0;
            if (busy) {
                p->setClipPath(roundRect(t, 3));
                const qreal x = t.left() - t.width() * 0.3 + phase(1600) * t.width() * 1.3;
                QLinearGradient lg(x, 0, x + t.width() * 0.3, 0);
                lg.setColorAt(0, QColor(255, 255, 255, 0));
                lg.setColorAt(0.5, QColor(255, 255, 255, 90));
                lg.setColorAt(1, QColor(255, 255, 255, 0));
                p->fillRect(t, lg);
            } else {
                const qreal frac = qBound<qreal>(0, qreal(pb->progress - pb->minimum) / qMax(1, pb->maximum - pb->minimum), 1);
                if (frac > 0) {
                    p->setBrush(pb->state & State_Enabled ? c.blueTop : QColor(120, 120, 124));
                    p->drawRoundedRect(QRectF(t.left(), t.top(), qMax<qreal>(6, t.width() * frac), t.height()), 3, 3);
                }
            }
            p->restore();
            return;
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        const qreal rad = 3.5;
        glossy(*p, roundRect(r, rad), r, Gloss::White);
        const bool busy = pb->minimum == 0 && pb->maximum == 0;
        qreal frac = busy ? 1.0 : qreal(pb->progress - pb->minimum) / qMax(1, pb->maximum - pb->minimum);
        frac = qBound<qreal>(0, frac, 1);
        if (frac > 0) {
            QRectF fill = r;
            fill.setWidth(qMax<qreal>(rad * 2, r.width() * frac));
            const QPainterPath fp = roundRect(fill, rad);
            glossy(*p, fp, fill, pb->state & State_Enabled ? Gloss::Blue : Gloss::WhitePressed, false);
            p->setClipPath(fp);
            const qreal period = busy ? 700 : 1600;
            const qreal shift = phase(period) * 24;
            p->setPen(Qt::NoPen);
            p->setBrush(busy ? QColor(255, 255, 255, 120) : QColor(255, 255, 255, 46));
            for (qreal x = fill.left() - 24 + shift - fill.height(); x < fill.right() + fill.height(); x += 24) {
                QPolygonF stripe;
                stripe << QPointF(x, fill.bottom()) << QPointF(x + 12, fill.bottom()) << QPointF(x + 12 + fill.height(), fill.top())
                       << QPointF(x + fill.height(), fill.top());
                p->drawPolygon(stripe);
            }
        }
        p->restore();
        return;
    }
    case CE_Splitter: {
        p->fillRect(opt->rect, c.dark ? QColor(18, 18, 18) : QColor(160, 160, 160));
        return;
    }
    case CE_RubberBand: {
        p->save();
        QColor fill = c.listSel;
        fill.setAlpha(60);
        p->setPen(QPen(c.listSel, 1));
        p->setBrush(fill);
        p->drawRect(QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5));
        p->restore();
        return;
    }
    case CE_SizeGrip:
        return;
    case CE_ToolBar:
        return;
    default:
        break;
    }
    QProxyStyle::drawControl(ce, opt, p, w);
}

void Style::drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const
{
    const Colors &c = Theme::c();
    switch (cc) {
    case CC_ScrollBar:
        drawScrollBar(opt, p, w);
        return;
    case CC_ComboBox: {
        const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
        if (!cb)
            break;
        const bool enabled = cb->state & State_Enabled;
        const bool sunken = cb->state & State_Sunken;
        const bool tex = c.mavericks && !c.mojave && w && w->property("aquaTextured").toBool();
        if (tex && !cb->editable) {
            const QRectF r = QRectF(cb->rect).adjusted(0.5, 0.5, -0.5, -1.5);
            textured(*p, r, 3.5, sunken);
            if (cb->rect.height() <= 17) {
                const QPointF m(r.right() - 9, r.center().y());
                const QColor a = enabled ? QColor(80, 80, 80) : c.ctrlDisabledText;
                triangle(*p, QPointF(m.x(), m.y() - 2.4), 4.6, Qt::UpArrow, a);
                triangle(*p, QPointF(m.x(), m.y() + 2.4), 4.6, Qt::DownArrow, a);
                return;
            }
            popupArrows(*p, QRectF(r.right() - 15, r.top(), 13, r.height()), enabled ? c.texGlyph : c.ctrlDisabledText);
            return;
        }
        const bool texEdit = tex || (c.mojave && w && w->property("aquaTextured").toBool() && cb->editable);
        if (texEdit) {
            const QRectF all = QRectF(cb->rect).adjusted(0.5, 0.5, -0.5, -1.5);
            textured(*p, all, 3, sunken);
            const qreal split = all.right() - 17;
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            QPainterPath field;
            field.addRoundedRect(QRectF(all.left() + 0.5, all.top() + 0.5, split - all.left() - 0.5, all.height() - 1), 2.5, 2.5);
            QPainterPath cut;
            cut.addRect(QRectF(all.left(), all.top(), split - all.left(), all.height()));
            p->setClipPath(cut);
            QLinearGradient g(all.topLeft(), all.bottomLeft());
            g.setColorAt(0, c.mojave ? c.fieldBg : QColor(222, 222, 222));
            g.setColorAt(0.35, enabled ? c.fieldBg : c.window);
            g.setColorAt(1, enabled ? c.fieldBg : c.window);
            p->setPen(Qt::NoPen);
            p->setBrush(g);
            p->drawPath(field);
            p->restore();
            p->fillRect(QRectF(split, all.top() + 0.5, 0.5, all.height() - 1), c.mojave ? (c.dark ? QColor(40, 40, 42) : QColor(200, 200, 200)) : QColor(105, 105, 105));
            const QRectF btn(split, all.top(), all.right() - split, all.height());
            if (c.mojave) {
                p->save();
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(QPen(enabled ? c.ctrlText : c.ctrlDisabledText, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF m = btn.center() + QPointF(0, 0.5);
                p->drawPolyline(QPolygonF{m + QPointF(-3, -1.5), m + QPointF(0, 1.5), m + QPointF(3, -1.5)});
                p->restore();
            } else {
                triangle(*p, QPointF(btn.center().x(), btn.center().y() + 0.5), 5, Qt::DownArrow, enabled ? QColor(80, 80, 80) : c.ctrlDisabledText);
            }
            return;
        }
        if (cb->editable && c.mojave) {
            const QRectF all = QRectF(cb->rect).adjusted(0, 0.5, 0, -0.5);
            const QRectF btn(all.right() - 18, all.top(), 18, all.height());
            const QRectF field(all.left(), all.top(), btn.left() - all.left(), all.height());
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            p->fillRect(field, c.dark ? QColor(80, 80, 83) : QColor(200, 200, 200));
            p->fillRect(field.adjusted(0.5, 0.5, 0, -0.5), c.dark ? QColor(42, 43, 45) : Qt::white);
            QPainterPath b;
            b.moveTo(btn.topLeft());
            b.lineTo(btn.right() - 3.5, btn.top());
            b.quadTo(btn.topRight(), QPointF(btn.right(), btn.top() + 3.5));
            b.lineTo(btn.right(), btn.bottom() - 3.5);
            b.quadTo(btn.bottomRight(), QPointF(btn.right() - 3.5, btn.bottom()));
            b.lineTo(btn.bottomLeft());
            b.closeSubpath();
            QLinearGradient g(btn.topLeft(), btn.bottomLeft());
            if (!enabled) {
                g.setColorAt(0, c.dark ? QColor(90, 90, 93) : QColor(232, 232, 232));
                g.setColorAt(1, c.dark ? QColor(80, 80, 83) : QColor(222, 222, 222));
            } else if (c.dark) {
                g.setColorAt(0, sunken ? QColor(46, 100, 200) : QColor(56, 116, 223));
                g.setColorAt(1, sunken ? QColor(33, 80, 170) : QColor(41, 96, 198));
            } else {
                g.setColorAt(0, sunken ? QColor(90, 140, 225) : QColor(119, 166, 245));
                g.setColorAt(1, sunken ? QColor(25, 85, 215) : QColor(33, 101, 246));
            }
            p->setPen(Qt::NoPen);
            p->setBrush(g);
            p->drawPath(b);
            p->setPen(QPen(enabled ? QColor(c.dark ? QColor(222, 232, 248) : Qt::white) : c.ctrlDisabledText, 1.3, Qt::SolidLine,
                           Qt::RoundCap, Qt::RoundJoin));
            const QPointF m(btn.center().x(), btn.center().y() + 0.5);
            p->drawPolyline(QPolygonF() << m + QPointF(-3.5, -1.8) << m + QPointF(0, 1.8) << m + QPointF(3.5, -1.8));
            p->restore();
            return;
        }
        if (cb->editable && !c.mojave) {
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            const QRectF r = QRectF(cb->rect).adjusted(0.5, 1.5, -0.5, -1.5);
            const qreal bw = 18;
            const QRectF field(r.left(), r.top(), r.width() - bw, r.height());
            const QRectF btn(r.right() - bw, r.top(), bw, r.height());
            p->fillRect(field, enabled ? c.fieldBg : c.window);
            QPainterPath bp;
            bp.moveTo(btn.left(), btn.top());
            bp.lineTo(btn.right() - 3, btn.top());
            bp.quadTo(btn.right(), btn.top(), btn.right(), btn.top() + 3);
            bp.lineTo(btn.right(), btn.bottom() - 3);
            bp.quadTo(btn.right(), btn.bottom(), btn.right() - 3, btn.bottom());
            bp.lineTo(btn.left(), btn.bottom());
            bp.closeSubpath();
            QLinearGradient g(btn.topLeft(), btn.bottomLeft());
            if (c.dark) {
                g.setColorAt(0, sunken ? QColor(70, 70, 72) : QColor(96, 96, 98));
                g.setColorAt(1, sunken ? QColor(56, 56, 58) : QColor(72, 72, 74));
            } else {
                g.setColorAt(0, sunken ? QColor(200, 200, 200) : QColor(252, 252, 252));
                g.setColorAt(1, sunken ? QColor(176, 176, 176) : QColor(222, 222, 222));
            }
            p->setPen(Qt::NoPen);
            p->setBrush(g);
            p->drawPath(bp);
            const QColor border = c.dark ? QColor(30, 30, 32) : QColor(160, 160, 160);
            p->setBrush(Qt::NoBrush);
            p->setPen(QPen(border, 1));
            p->drawRect(field);
            p->drawPath(bp);
            p->setRenderHint(QPainter::Antialiasing, false);
            p->restore();
            triangle(*p, QPointF(btn.center().x(), btn.center().y() + 0.5), 7, Qt::DownArrow,
                     enabled ? (c.dark ? QColor(210, 210, 212) : QColor(80, 80, 80)) : c.ctrlDisabledText);
            return;
        }
        if (cb->editable) {
            const QRect field = cb->rect.adjusted(0, 0, -17, 0);
            p->fillRect(field.adjusted(1, 1, -1, -2), c.fieldBg);
            QStyleOptionFrame f;
            f.QStyleOption::operator=(*cb);
            f.rect = field;
            f.lineWidth = 1;
            drawPrimitive(PE_FrameLineEdit, &f, p, w);
            const QRectF btn = QRectF(cb->rect.right() - 19, cb->rect.top() + 1.5, 19.5, cb->rect.height() - 3.5);
            QPainterPath path;
            path.addRoundedRect(btn, btn.height() / 2, btn.height() / 2);
            QPainterPath clip;
            clip.addRect(QRectF(btn.left() + 0.5, btn.top() - 2, btn.width() + 2, btn.height() + 4));
            p->save();
            p->setClipPath(clip);
            glossy(*p, c.mavericks ? roundRect(btn, 3.5) : path, btn,
                   !enabled ? Gloss::Disabled : sunken ? Gloss::BluePressed : c.mavericks ? Gloss::White : Gloss::Blue);
            p->restore();
            if (c.mojave) {
                p->save();
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(QPen(enabled ? c.ctrlText : c.ctrlDisabledText, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF m(btn.center().x() - 0.5, btn.center().y() + 0.5);
                p->drawPolyline(QPolygonF() << m + QPointF(-3.5, -1.8) << m + QPointF(0, 1.8) << m + QPointF(3.5, -1.8));
                p->restore();
                return;
            }
            triangle(*p, QPointF(btn.center().x() - 0.5, btn.center().y() + 0.5), 7, Qt::DownArrow,
                     enabled ? c.ctrlText : c.ctrlDisabledText);
            return;
        }
        const QRectF r = QRectF(cb->rect).adjusted(1.5, 0.5, -1.5, -1.5);
        const qreal rad = 4.5;
        const QPainterPath shape = roundRect(r, rad);
        glossy(*p, shape, r, !enabled ? Gloss::Disabled : sunken ? Gloss::WhitePressed : Gloss::White);
        const QRectF arrow(r.right() - 17, r.top(), 17, r.height());
        if (c.mavericks) {
            popupArrows(*p, arrow.adjusted(0, 0, -2, 0), enabled ? c.ctrlText : c.ctrlDisabledText);
            if (cb->state & State_HasFocus)
                focusRing(*p, shape);
            return;
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        QPainterPath clip;
        clip.addRect(arrow);
        p->setClipPath(clip);
        const bool active = cb->state & State_Active;
        glossy(*p, shape, r, !enabled ? Gloss::Disabled : sunken ? Gloss::BluePressed : active ? Gloss::Blue : Gloss::White, false);
        p->setClipping(false);
        p->fillRect(QRectF(arrow.left(), r.top() + 1, 1, r.height() - 2), active && enabled ? c.blueBorder : c.ctrlBorderBottom);
        p->restore();
        popupArrows(*p, arrow.adjusted(1, 0, 0, 0), enabled ? (active || c.dark ? QColor(255, 255, 255) : QColor(30, 30, 30))
                                                             : QColor(255, 255, 255, 120));
        if (active && enabled) {
            p->save();
            p->setOpacity(0.25);
            popupArrows(*p, arrow.adjusted(1, 1, 0, 1), QColor(0, 0, 40));
            p->restore();
            popupArrows(*p, arrow.adjusted(1, 0, 0, 0), Qt::white);
        }
        if (cb->state & State_HasFocus)
            focusRing(*p, shape);
        return;
    }
    case CC_SpinBox: {
        const auto *sp = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
        if (!sp)
            break;
        const QRect frame = subControlRect(CC_SpinBox, sp, SC_SpinBoxFrame, w);
        if (sp->frame) {
            p->fillRect(frame.adjusted(1, 1, -1, -2), c.fieldBg);
            QStyleOptionFrame f;
            f.QStyleOption::operator=(*sp);
            f.rect = frame;
            f.lineWidth = 1;
            drawPrimitive(PE_FrameLineEdit, &f, p, w);
        }
        const QRect up = subControlRect(CC_SpinBox, sp, SC_SpinBoxUp, w);
        const QRect down = subControlRect(CC_SpinBox, sp, SC_SpinBoxDown, w);
        const QRectF step = QRectF(up.united(down)).adjusted(0.5, 0.5, -0.5, -1.5);
        const QPainterPath shape = roundRect(step, 5.5);
        glossy(*p, shape, step, sp->state & State_Enabled ? Gloss::White : Gloss::Disabled);
        p->save();
        if (sp->activeSubControls & (SC_SpinBoxUp | SC_SpinBoxDown) && sp->state & State_Sunken) {
            p->setClipRect(sp->activeSubControls & SC_SpinBoxUp ? up : down);
            glossy(*p, shape, step, Gloss::WhitePressed, false);
        }
        p->restore();
        p->fillRect(QRectF(step.left() + 2, step.center().y(), step.width() - 4, 1), c.ctrlBorderTop);
        const bool upOn = sp->stepEnabled & QAbstractSpinBox::StepUpEnabled;
        const bool downOn = sp->stepEnabled & QAbstractSpinBox::StepDownEnabled;
        QColor g = c.arrowGlyph;
        QColor gd = g;
        gd.setAlpha(80);
        triangle(*p, QPointF(step.center().x(), step.top() + step.height() * 0.27), 6, Qt::UpArrow, upOn ? g : gd);
        triangle(*p, QPointF(step.center().x(), step.bottom() - step.height() * 0.27), 6, Qt::DownArrow, downOn ? g : gd);
        return;
    }
    case CC_Slider: {
        const auto *sl = qstyleoption_cast<const QStyleOptionSlider *>(opt);
        if (!sl)
            break;
        const QRect groove = subControlRect(CC_Slider, sl, SC_SliderGroove, w);
        const QRect handle = subControlRect(CC_Slider, sl, SC_SliderHandle, w);
        const bool horiz = sl->orientation == Qt::Horizontal;
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        if (c.mojave) {
            const QRectF hr = QRectF(handle);
            const QPointF kc = hr.center();
            const QRectF track = horiz ? QRectF(groove.left() + 2, groove.center().y() - 1, groove.width() - 4, 3)
                                       : QRectF(groove.center().x() - 1, groove.top() + 2, 3, groove.height() - 4);
            p->setPen(Qt::NoPen);
            p->setBrush(c.dark ? QColor(255, 255, 255, 35) : QColor(0, 0, 0, 56));
            p->drawRoundedRect(track, 1.5, 1.5);
            const bool enabled = sl->state & State_Enabled;
            QRectF fill;
            const bool up = sl->upsideDown;
            if (horiz)
                fill = up ? QRectF(kc.x(), track.top(), track.right() - kc.x(), track.height())
                          : QRectF(track.left(), track.top(), kc.x() - track.left(), track.height());
            else
                fill = up ? QRectF(track.left(), kc.y(), track.width(), track.bottom() - kc.y())
                          : QRectF(track.left(), track.top(), track.width(), kc.y() - track.top());
            if (enabled) {
                p->setBrush(c.dark ? QColor(45, 103, 215) : QColor(77, 138, 245));
                p->drawRoundedRect(fill, 1.5, 1.5);
            }
            const QRectF k(kc.x() - 7.75, kc.y() - 7.75, 15.5, 15.5);
            p->setBrush(QColor(0, 0, 0, c.dark ? 60 : 30));
            p->drawEllipse(k.translated(0, 0.5).adjusted(-0.5, -0.5, 0.5, 0.5));
            p->setBrush(c.dark ? QColor(56, 56, 56) : QColor(169, 169, 169));
            p->drawEllipse(k);
            const bool pressed = sl->activeSubControls & SC_SliderHandle && sl->state & State_Sunken;
            p->setBrush(c.dark ? (pressed ? QColor(230, 230, 230) : QColor(205, 205, 205)) : (pressed ? QColor(240, 240, 240) : QColor(254, 254, 254)));
            p->drawEllipse(k.adjusted(0.5, 0.5, -0.5, -0.5));
            p->restore();
            return;
        }
        QRectF track = horiz ? QRectF(groove.left() + 2, groove.center().y() - 2, groove.width() - 4, 5)
                             : QRectF(groove.center().x() - 2, groove.top() + 2, 5, groove.height() - 4);
        p->setPen(Qt::NoPen);
        p->setBrush(c.dark ? QColor(255, 255, 255, 20) : QColor(255, 255, 255, 160));
        p->drawRoundedRect(track.translated(0, 1), 2.5, 2.5);
        p->setBrush(c.dark ? QColor(14, 14, 14) : QColor(128, 128, 128));
        p->drawRoundedRect(track, 2.5, 2.5);
        QLinearGradient tg(track.topLeft(), horiz ? track.bottomLeft() : track.topRight());
        tg.setColorAt(0, c.dark ? QColor(30, 30, 30) : QColor(170, 170, 170));
        tg.setColorAt(1, c.dark ? QColor(60, 60, 60) : QColor(222, 222, 222));
        p->setBrush(tg);
        p->drawRoundedRect(track.adjusted(1, 1, -1, -1), 1.5, 1.5);
        const QRectF knob = QRectF(handle).adjusted(0.5, 0.5, -0.5, -0.5);
        const QRectF k(knob.center().x() - 8, knob.center().y() - 8, 16, 16);
        const bool pressed = sl->activeSubControls & SC_SliderHandle && sl->state & State_Sunken;
        glossy(*p, capsule(k), k, !(sl->state & State_Enabled) ? Gloss::Disabled : pressed ? Gloss::WhitePressed : Gloss::White);
        if (sl->state & State_HasFocus)
            focusRing(*p, capsule(k));
        p->restore();
        return;
    }
    case CC_ToolButton: {
        const auto *tb = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
        if (!tb)
            break;
        QStyleOptionToolButton o(*tb);
        const bool sunken = tb->state & (State_Sunken | State_On);
        if (!(tb->state & State_AutoRaise) || sunken) {
            QStyleOption b(*tb);
            b.rect = tb->rect;
            drawPrimitive(PE_PanelButtonTool, &b, p, w);
        }
        o.state &= ~(State_Sunken | State_On | State_MouseOver);
        o.rect = tb->rect.adjusted(0, 0, 0, -1);
        if (tb->features & QStyleOptionToolButton::HasMenu && !(tb->features & QStyleOptionToolButton::MenuButtonPopup)) {
            o.rect.adjust(0, 0, -8, 0);
            triangle(*p, QPointF(tb->rect.right() - 7, tb->rect.center().y()), 6, Qt::DownArrow, c.texGlyph);
        }
        o.features &= ~QStyleOptionToolButton::HasMenu;
        o.subControls &= ~SC_ToolButtonMenu;
        drawControl(CE_ToolButtonLabel, &o, p, w);
        if (sunken && !tb->icon.isNull() && (tb->state & State_AutoRaise))
            p->fillRect(tb->rect, QColor(0, 0, 0, 0));
        return;
    }
    case CC_GroupBox: {
        const auto *gb = qstyleoption_cast<const QStyleOptionGroupBox *>(opt);
        if (!gb)
            break;
        const QRect text = subControlRect(CC_GroupBox, gb, SC_GroupBoxLabel, w);
        const QRect frame = subControlRect(CC_GroupBox, gb, SC_GroupBoxFrame, w);
        if (gb->subControls & SC_GroupBoxFrame) {
            QStyleOption f(*gb);
            f.rect = frame;
            drawPrimitive(PE_FrameGroupBox, &f, p, w);
        }
        if (gb->subControls & SC_GroupBoxCheckBox) {
            QStyleOptionButton box;
            box.QStyleOption::operator=(*gb);
            box.rect = subControlRect(CC_GroupBox, gb, SC_GroupBoxCheckBox, w);
            drawPrimitive(PE_IndicatorCheckBox, &box, p, w);
        }
        if (!gb->text.isEmpty()) {
            p->save();
            p->setFont(Theme::font(11));
            p->setPen(c.text);
            p->drawText(text, Qt::AlignLeft | Qt::AlignVCenter, gb->text);
            p->restore();
        }
        return;
    }
    default:
        break;
    }
    QProxyStyle::drawComplexControl(cc, opt, p, w);
}
}
