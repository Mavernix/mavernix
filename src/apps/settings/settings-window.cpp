#include "settings-window.hpp"

#include <QHBoxLayout>
#include <QIcon>
#include <QLineEdit>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStackedWidget>
#include <QPropertyAnimation>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QTimer>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "bluetooth-pane.hpp"
#include "choices.hpp"
#include "desktop-pane.hpp"
#include "desktops-pane.hpp"
#include "defaults-pane.hpp"
#include "dock-pane.hpp"
#include "input-sources-pane.hpp"
#include "keyboard-pane.hpp"
#include "sound-pane.hpp"
#include "startup-pane.hpp"
#include "display-pane.hpp"
#include "energy-pane.hpp"
#include "overview.hpp"
#include "pane-resets.hpp"
#include "extensions-pane.hpp"
#include "theme-pane.hpp"
#include "mouse-pane.hpp"
#include "moved-pane.hpp"
#include "network-pane.hpp"
#include "trackpad-pane.hpp"
#include "windows-pane.hpp"
#include "accessibility-pane.hpp"
#include "datetime-pane.hpp"
#include "fingerprint-pane.hpp"
#include "locale-pane.hpp"
#include "notifications-pane.hpp"
#include "printers-pane.hpp"
#include "security-pane.hpp"
#include "sharing-pane.hpp"
#include "spotlight-pane.hpp"
#include "update-pane.hpp"
#include "users-pane.hpp"

// A small magnifying glass in one colour, for the search field: icon themes'
// own are often large and coloured.
static QIcon magnifyingGlass(const QColor& colour)
{
    const int side = 16;
    QIcon icon;
    // At single and double density, so it stays sharp on either.
    for (const int scale : {1, 2})
    {
        QPixmap glass(side * scale, side * scale);
        glass.setDevicePixelRatio(scale);
        glass.fill(Qt::transparent);
        QPainter painter(&glass);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(colour, 1.5, Qt::SolidLine, Qt::RoundCap));
        // The lens, upper left, and the handle down to the lower right.
        painter.drawEllipse(QRectF(3.5, 3.5, 7, 7));
        painter.drawLine(QPointF(9.5, 9.5), QPointF(12.5, 12.5));
        painter.end();
        icon.addPixmap(glass);
    }
    return icon;
}

class TrafficLightsWidget : public QWidget
{
  public:
    TrafficLightsWidget(const QString& imagesDir, QWidget* window)
        : QWidget(window), m_imagesDir(imagesDir), m_window(window)
    {
        setFixedSize(62, 28);
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover);
        if (m_window)
        {
            m_window->installEventFilter(this);
        }
    }

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_window && event->type() == QEvent::ActivationChange)
        {
            update();
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const bool active = m_window && m_window->isActiveWindow();
        const int d = 16;
        const int y = (height() - d) / 2;
        const int xs[3] = {10, 30, 50};
        const char* names[3] = {"close", "minimize", "maximize"};
        const QColor fills[3] = {QColor(255, 95, 86), QColor(255, 189, 46), QColor(120, 120, 125)};
        const QColor inactiveFill = m_window && m_window->palette().window().color().lightness() < 128
                                        ? QColor(78, 78, 82)
                                        : QColor(200, 200, 204);
        const bool hiDpi = devicePixelRatioF() > 1.25;
        for (int i = 0; i < 3; ++i)
        {
            const QRect r(xs[i] - d / 2, y, d, d);
            QString state = QStringLiteral("normal");
            if (i == 2)
            {
                state = QStringLiteral("disabled");
            }
            else if (!active)
            {
                state = QStringLiteral("inactive");
            }
            else if (m_pressed == i)
            {
                state = QStringLiteral("pressed");
            }
            else if (m_hovered)
            {
                state = QStringLiteral("hover");
            }

            const QString hiPath = QStringLiteral("%1/%2-%3@2x.png").arg(m_imagesDir, QLatin1String(names[i]), state);
            const QString loPath = QStringLiteral("%1/%2-%3.png").arg(m_imagesDir, QLatin1String(names[i]), state);
            if (hiDpi && QFile::exists(hiPath))
            {
                QPixmap pm(hiPath);
                if (!pm.isNull())
                {
                    pm.setDevicePixelRatio(2.0);
                    p.drawPixmap(r, pm);
                    continue;
                }
            }
            if (QFile::exists(loPath))
            {
                QPixmap pm(loPath);
                if (!pm.isNull())
                {
                    p.drawPixmap(r, pm);
                    continue;
                }
            }
            p.setPen(Qt::NoPen);
            p.setBrush((!active || i == 2) ? inactiveFill : fills[i]);
            p.drawEllipse(r.adjusted(2, 2, -2, -2));
        }
    }

    int hit(const QPoint& pt) const
    {
        const int xs[3] = {10, 30, 50};
        const int cy = height() / 2;
        for (int i = 0; i < 2; ++i)
        {
            if (QRect(xs[i] - 8, cy - 8, 16, 16).contains(pt))
            {
                return i;
            }
        }
        return -1;
    }

    void enterEvent(QEnterEvent*) override
    {
        m_hovered = true;
        update();
    }

    void leaveEvent(QEvent*) override
    {
        m_hovered = false;
        m_pressed = -1;
        update();
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton)
        {
            m_pressed = hit(e->pos());
            update();
            if (m_pressed >= 0)
            {
                return;
            }
        }
        QWidget::mousePressEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent* e) override
    {
        const int idx = m_pressed;
        m_pressed = -1;
        update();
        if (e->button() == Qt::LeftButton && idx >= 0 && hit(e->pos()) == idx && m_window)
        {
            if (idx == 0)
            {
                m_window->close();
            }
            else if (idx == 1)
            {
                m_window->showMinimized();
            }
            return;
        }
        QWidget::mouseReleaseEvent(e);
    }

  private:
    QString m_imagesDir;
    QWidget* m_window;
    bool m_hovered = false;
    int m_pressed = -1;
};

static QIcon navArrowIcon(bool forward, bool joined, const QColor& active, const QColor& disabled)
{
    const int side = 16;
    QIcon icon;
    auto render = [&](const QColor& colour, QIcon::Mode mode) {
        for (const int scale : {1, 2})
        {
            QPixmap pm(side * scale, side * scale);
            pm.setDevicePixelRatio(scale);
            pm.fill(Qt::transparent);
            QPainter painter(&pm);
            painter.setRenderHint(QPainter::Antialiasing);
            if (joined)
            {
                painter.setPen(Qt::NoPen);
                painter.setBrush(colour);
                const QPolygonF poly = forward
                                           ? QPolygonF({QPointF(11.5, 8.0), QPointF(5.0, 3.5), QPointF(5.0, 12.5)})
                                           : QPolygonF({QPointF(4.5, 8.0), QPointF(11.0, 3.5), QPointF(11.0, 12.5)});
                painter.drawPolygon(poly);
            }
            else
            {
                painter.setPen(QPen(colour, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPolygonF poly = forward
                                           ? QPolygonF({QPointF(5.5, 2.8), QPointF(10.8, 8.0), QPointF(5.5, 13.2)})
                                           : QPolygonF({QPointF(10.5, 2.8), QPointF(5.2, 8.0), QPointF(10.5, 13.2)});
                painter.drawPolyline(poly);
            }
            painter.end();
            icon.addPixmap(pm, mode);
        }
    };
    render(active, QIcon::Normal);
    render(disabled, QIcon::Disabled);
    return icon;
}

static QIcon showAllGridIcon(const QColor& colour)
{
    QIcon icon;
    for (const int scale : {1, 2})
    {
        QPixmap pm(16 * scale, 14 * scale);
        pm.setDevicePixelRatio(scale);
        pm.fill(Qt::transparent);
        QPainter painter(&pm);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(colour);
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 4; ++c)
            {
                painter.drawRoundedRect(QRectF(1.5 + c * 3.5, 2.0 + r * 3.8, 2.2, 2.2), 0.5, 0.5);
            }
        }
        painter.end();
        icon.addPixmap(pm);
    }
    return icon;
}

// Each known pane's theme icon, and the title used when the config gives none.
struct KnownPane
{
    const char* name;
    const char* icon;
    const char* title;
    // Other words people search for, space-separated; the config's
    // [settings.words] NAME_keywords replaces them.
    const char* keywords;
};
static const KnownPane known_panes[] = {
    {"dock", "preferences-dock", "Dock & Menu Bar",
        "taskbar launcher magnification hide autohide size menu bar clock time 24 hour status icons"},
    {"icons", "applications-other", "App Icons & Names", "application program icon picture change name rename"},
    {"theme", "preferences-desktop-theme", "Theme",
        "look appearance dark light colours colors style night day schedule"},
    {"desktop", "preferences-desktop-wallpaper", "Desktop", "wallpaper background picture image name icons files"},
    {"sound", "preferences-desktop-sound", "Sound",
        "volume audio speaker headphones microphone input output alert beep"},
    {"trackpad", "input-touchpad", "Touchpad", "touchpad tap click scroll natural gestures"},
    {"mouse", "input-mouse", "Mouse", "pointer cursor speed acceleration scroll wheel left handed button"},
    {"energy", "preferences-system-power-management", "Energy",
        "power battery sleep suspend screen off lock lid saver"},
    {"display", "preferences-desktop-display", "Display",
        "screen monitor resolution refresh rate scale size brightness arrange"},
    {"desktops", "preferences-desktop-virtual", "Desktops", "workspaces spaces virtual mission control"},
    {"windows", "preferences-system-windows", "Windows", "snap tile title bar buttons double click drag move resize"},
    {"extensions", "preferences-plugin", "Extensions", "plugins add-ons addons"},
    {"toolkits", "preferences-system", "App Style", "gtk qt kde programs apps look theme icons icon theme"},
    {"network", "preferences-system-network", "Network",
        "wifi wi-fi wlan wireless internet ethernet cable lan ip router password"},
    {"bluetooth", "preferences-system-bluetooth", "Bluetooth", "pair headphones keyboard mouse speaker devices"},
    {"keyboard", "input-keyboard", "Keyboard", "shortcuts keys hotkeys layout language input sources typing repeat"},
    {"defaults", "applications-other", "Default Apps", "default programs browser mail open with"},
    {"startup", "preferences-system-startup", "Startup", "login autostart start programs items"},
    {"locale", "preferences-desktop-locale", "Language & Region", "language region locale celsius fahrenheit week"},
    {"security", "preferences-system-privacy", "Security & Privacy",
        "security privacy password lock firewall ufw"},
    {"fingerprint", "auth-fingerprint", "Fingerprint",
        "fingerprint biometric unlock lock sddm sudo polkit enroll"},
    {"spotlight", "preferences-system-search", "Search", "search categories exclude privacy"},
    {"notifications", "preferences-desktop-notification", "Notifications", "notification center alerts banners"},
    {"printers", "preferences-devices-printer", "Printers & Scanners",
        "printer print scanner scan queue cups pdf default add remove"},
    {"update", "system-software-update", "Software Update", "software update packages pacman system"},
    {"sharing", "preferences-system-sharing", "Sharing", "sharing hostname ssh samba remote login"},
    {"users", "preferences-system-users", "Users & Groups", "users groups account password picture avatar"},
    {"datetime", "preferences-system-time", "Date & Time", "date time clock timezone ntp 24 hour"},
    {"accessibility", "preferences-desktop-accessibility", "Accessibility", "accessibility transparency cursor shake"},
};

// The icon themes the user picked for programs and for the Dock and menu bar
// (in Setups), as their file holds them now.
static QStringList icon_theme_choices(const Choices& choices)
{
    const QString table = QStringLiteral("icons");
    return {choices.current(table, QStringLiteral("programs")).toString(),
        choices.current(table, QStringLiteral("dock_and_menu_bar")).toString()};
}

SettingsWindow::SettingsWindow(Choices& choices) : choices(choices)
{
    const QVariantMap wishes = choices.configTable(QStringLiteral("settings"));
    words = wishes.value(QStringLiteral("words")).toMap();
    program_name = wishes.value(QStringLiteral("name"), QStringLiteral("Settings")).toString();

    page_motion = choices.themeTable(QStringLiteral("animation")).value(QStringLiteral("settings_page")).toMap();
    resizing = new QVariantAnimation(this);
    resizing->setEasingCurve(QEasingCurve::InOutQuad);
    connect(resizing, &QVariantAnimation::valueChanged, this,
        [this](const QVariant& height) { setFixedHeight(height.toInt()); });

    const QVariantMap overview_looks =
        choices.themeTable(QStringLiteral("settings")).value(QStringLiteral("overview")).toMap();
    const bool unified_toolbar = overview_looks.value(QStringLiteral("unified_toolbar"), false).toBool();
    const bool joined_nav = overview_looks.value(QStringLiteral("joined_nav"), false).toBool();
    const bool show_all_icon = overview_looks.value(QStringLiteral("show_all_icon"), false).toBool();
    const bool capsule_search = overview_looks.value(QStringLiteral("capsule_search"), false).toBool();
    const bool dark = palette().window().color().lightness() < 128;

    if (unified_toolbar)
    {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setContentsMargins(1, 0, 1, 1);
    }

    auto* tool_bar = addToolBar(QStringLiteral("navigation"));
    tool_bar->setMovable(false);
    tool_bar->setContextMenuPolicy(Qt::PreventContextMenu);
    if (unified_toolbar)
    {
        tool_bar->setFixedHeight(38);
        tool_bar->setObjectName(QStringLiteral("unifiedToolbar"));
        tool_bar->setStyleSheet(QStringLiteral("QToolBar { background: transparent; border: none; }"));
        tool_bar->installEventFilter(this);
    }

    // Room between the window's sides and the controls at its ends, as on a
    // Mac (the style adds a little of its own).
    const auto add_end_room = [tool_bar]() {
        const int end_room_px = 6;
        auto* room = new QWidget;
        room->setFixedWidth(end_room_px);
        tool_bar->addWidget(room);
    };
    add_end_room();

    if (unified_toolbar)
    {
        tool_bar->addWidget(new TrafficLightsWidget(choices.themeDirectory() + QStringLiteral("/images"), this));
        auto* gapLights = new QWidget;
        gapLights->setFixedWidth(6);
        tool_bar->addWidget(gapLights);
    }

    back_button = new QToolButton;
    forward_button = new QToolButton;
    const QColor navActive = back_button->palette().color(QPalette::ButtonText);
    const QColor navDisabled = back_button->palette().color(QPalette::Disabled, QPalette::ButtonText);
    back_button->setIcon(navArrowIcon(false, joined_nav, navActive, navDisabled));
    forward_button->setIcon(navArrowIcon(true, joined_nav, navActive, navDisabled));
    back_button->setIconSize(QSize(16, 16));
    forward_button->setIconSize(QSize(16, 16));
    connect(back_button, &QToolButton::clicked, this, [this]() { stepInHistory(-1); });
    connect(forward_button, &QToolButton::clicked, this, [this]() { stepInHistory(1); });
    if (joined_nav)
    {
        auto* nav_pair = new QWidget;
        auto* nav_layout = new QHBoxLayout(nav_pair);
        nav_layout->setContentsMargins(0, 0, 0, 0);
        nav_layout->setSpacing(0);
        const QString base =
            dark ? QStringLiteral(
                       "QToolButton { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #555558, stop:1 #3a3a3d);"
                       " border: 1px solid #232325; margin: 0; padding: 0; }"
                       "QToolButton:pressed { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #2d2d30,"
                       " stop:1 #444447); }")
                 : QStringLiteral(
                       "QToolButton { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #f9f9f9, stop:1 #d7d7d7);"
                       " border: 1px solid #969696; margin: 0; padding: 0; }"
                       "QToolButton:pressed { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #b9b9b9,"
                       " stop:1 #d8d8d8); }");
        const QString divider = dark ? QStringLiteral("#2a2a2d") : QStringLiteral("#a8a8a8");
        back_button->setFixedSize(27, 22);
        forward_button->setFixedSize(27, 22);
        back_button->setStyleSheet(
            base + QStringLiteral("QToolButton { border-top-left-radius: 4px;"
                                  " border-bottom-left-radius: 4px; border-top-right-radius: 0px;"
                                  " border-bottom-right-radius: 0px; border-right: 1px solid %1; }")
                       .arg(divider));
        forward_button->setStyleSheet(
            base + QStringLiteral("QToolButton { border-top-left-radius: 0px;"
                                  " border-bottom-left-radius: 0px; border-top-right-radius: 4px;"
                                  " border-bottom-right-radius: 4px; border-left: none; }"));
        nav_layout->addWidget(back_button);
        nav_layout->addWidget(forward_button);
        nav_pair->setFixedSize(54, 22);
        tool_bar->addWidget(nav_pair);
    }
    else
    {
        const int edgePad = dark ? 2 : 1;
        const int overlap = 2 * edgePad - 1;
        const QSize btnSize = back_button->sizeHint().expandedTo(forward_button->sizeHint());
        auto* nav_pair = new QWidget;
        back_button->setParent(nav_pair);
        forward_button->setParent(nav_pair);
        back_button->setGeometry(0, 0, btnSize.width(), btnSize.height());
        forward_button->setGeometry(btnSize.width() - overlap, 0, btnSize.width(), btnSize.height());
        nav_pair->setFixedSize(btnSize.width() * 2 - overlap, btnSize.height());
        tool_bar->addWidget(nav_pair);
    }

    // A gap between the pair and "Show All", so that a style which joins
    // neighbouring tool buttons into one control joins only the pair.
    const int gap_between_buttons_px = 8;
    auto* gap = new QWidget;
    gap->setFixedWidth(gap_between_buttons_px);
    tool_bar->addWidget(gap);

    // A tool button: themes draw tool bar buttons differently
    // (`[controls.tool_button]`).
    auto* show_all = new QToolButton;
    const QString showAllLabel = words.value(QStringLiteral("show_all"), QStringLiteral("Show All")).toString();
    if (show_all_icon)
    {
        show_all->setIcon(showAllGridIcon(show_all->palette().color(QPalette::ButtonText)));
        show_all->setIconSize(QSize(16, 14));
        show_all->setToolTip(showAllLabel);
        show_all->setAccessibleName(showAllLabel);
        show_all->setFixedSize(34, 22);
    }
    else
    {
        show_all->setText(showAllLabel);
    }
    show_all->setAutoRaise(false);
    show_all->setFocusPolicy(Qt::TabFocus);
    connect(show_all, &QToolButton::clicked, this, &SettingsWindow::showOverview);
    tool_bar->addWidget(show_all);

    auto* spring = new QWidget;
    spring->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tool_bar->addWidget(spring);

    search = new QLineEdit;
    search->setPlaceholderText(words.value(QStringLiteral("search"), QStringLiteral("Search")).toString());
    search->setClearButtonEnabled(true);
    const QColor phColor =
        capsule_search ? QColor(125, 125, 130) : (dark ? QColor(154, 154, 158) : QColor(115, 115, 120));
    QPalette sp = search->palette();
    sp.setColor(QPalette::PlaceholderText, phColor);
    search->setPalette(sp);
    search->addAction(magnifyingGlass(phColor), QLineEdit::LeadingPosition);
    const int search_width = 164;
    const int search_height = 22;
    search->setFixedSize(search_width, search_height);
    if (capsule_search)
    {
        search->setStyleSheet(QStringLiteral("QLineEdit { background: #ffffff; border: 1px solid #9a9a9e;"
                                             " border-top-color: #7c7c80; border-radius: 11px; padding: 0 4px; }"
                                             "QLineEdit:focus { border-color: #4a90d9; }"));
    }
    else
    {
        search->setStyleSheet(QStringLiteral("QLineEdit { background: %1; border: 1px solid %2;"
                                             " border-radius: 5px; padding: 0 4px; }"
                                             "QLineEdit:focus { border-color: palette(highlight); }")
                .arg(dark ? QStringLiteral("#262628") : QStringLiteral("#ffffff"),
                    dark ? QStringLiteral("#48484a") : QStringLiteral("#c2c2c6")));
    }
    tool_bar->addWidget(search);
    add_end_room();

    pages = new QStackedWidget;
    setCentralWidget(pages);

    // [settings] groups, else one group of [settings] panes, else all known.
    QList<QStringList> wanted_groups;
    for (const QVariant& group : wishes.value(QStringLiteral("groups")).toList())
    {
        wanted_groups.append(group.toStringList());
    }
    if (wanted_groups.isEmpty())
    {
        QStringList wanted = wishes.value(QStringLiteral("panes")).toStringList();
        if (wanted.isEmpty())
        {
            for (const KnownPane& pane : known_panes)
            {
                wanted << QLatin1String(pane.name);
            }
        }
        wanted_groups.append(wanted);
    }

    QList<QList<Overview::Entry>> groups;
    pages->addWidget(new QWidget);
    for (const QStringList& wanted : wanted_groups)
    {
        QList<Overview::Entry> group;
        for (const QString& name : wanted)
        {
            QWidget* pane = makePane(name);
            if (pane == nullptr)
            {
                std::fprintf(stderr,
                    "mavernix-settings: the config asks for a pane \"%s\", "
                    "which this program does not have; known: theme, desktop, dock, icons, sound, trackpad, mouse, "
                    "energy, "
                    "display, desktops, windows, toolkits, extensions, network, bluetooth, keyboard, defaults\n",
                    qPrintable(name));
                continue;
            }

            const KnownPane* known = nullptr;
            for (const KnownPane& candidate : known_panes)
            {
                if (name == QLatin1String(candidate.name))
                {
                    known = &candidate;
                }
            }
            const QString title = words.value(name + QStringLiteral("_title"), QLatin1String(known->title)).toString();

            auto* page = new QWidget;
            auto* page_rows = new QVBoxLayout(page);
            const int page_margin = 20;
            page_rows->setContentsMargins(page_margin, page_margin, page_margin, page_margin);
            page_rows->addWidget(pane, 0, Qt::AlignHCenter | Qt::AlignTop);
            page_rows->addStretch();
            pane_widgets.insert(name, pane);
            if (!pane_choices(name).isEmpty())
            {
                auto* restore = new QPushButton(word("restore_defaults", "Restore Defaults…"));
                connect(restore, &QPushButton::clicked, this, [this, name]() { restoreDefaults(name); });
                page_rows->addWidget(restore, 0, Qt::AlignRight);
            }
            pane_pages.insert(name, pages->addWidget(page));
            page->installEventFilter(this);
            // A title may be broken in two lines for the overview.
            pane_titles.insert(name, QString(title).replace(QLatin1Char('\n'), QLatin1Char(' ')));
            const QString keywords =
                words.value(name + QStringLiteral("_keywords"), QLatin1String(known->keywords)).toString();
            QString iconName = QLatin1String(known->icon);
            if (name == QLatin1String("fingerprint"))
            {
                const QString themeDir = choices.themeDirectory();
                const QString hi = themeDir + QStringLiteral("/images/dialog/fingerprint@2x.png");
                const QString lo = themeDir + QStringLiteral("/images/dialog/fingerprint.png");
                if (!themeDir.isEmpty() && QFile::exists(hi))
                    iconName = hi;
                else if (!themeDir.isEmpty() && QFile::exists(lo))
                    iconName = lo;
            }
            group.append({name, title, iconName, keywords});
        }
        groups.append(group);
    }

    overview =
        new Overview(groups, choices.themeTable(QStringLiteral("settings")).value(QStringLiteral("overview")).toMap());
    connect(overview, &Overview::chosen, this, &SettingsWindow::showPane);
    connect(search, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (!text.isEmpty() && pages->currentIndex() != 0)
        {
            showOverview();
        }
        overview->mark(text);
    });
    connect(search, &QLineEdit::returnPressed, this, [this]() {
        const QString found = search->text().isEmpty() ? QString() : overview->firstWith(search->text());
        if (!found.isEmpty())
        {
            search->clear();
            showPane(found);
        }
    });
    // The overview takes the focus itself, so no pane button stands marked
    // before a key is touched; Tab still reaches the buttons.
    overview->setFocusPolicy(Qt::ClickFocus);
    QWidget* placeholder = pages->widget(0);
    pages->removeWidget(placeholder);
    delete placeholder;
    auto* front = new QWidget;
    auto* front_rows = new QVBoxLayout(front);
    front_rows->setContentsMargins(0, 0, 0, 0);
    front_rows->addWidget(overview);
    // The window is as wide as the overview: the button's room is its own row's.
    auto* reset_all = new QPushButton(word("reset_all", "Reset All Settings…"));
    connect(reset_all, &QPushButton::clicked, this, &SettingsWindow::resetAll);
    auto* reset_row = new QHBoxLayout;
    const int reset_margin = 12;
    reset_row->setContentsMargins(0, 0, reset_margin, reset_margin);
    reset_row->addStretch();
    reset_row->addWidget(reset_all);
    front_rows->addLayout(reset_row);
    pages->insertWidget(0, front);

    makeMenus(words);

    // Not resizable by hand: it takes each page's own height.
    setFixedWidth(overview->sizeHint().width());
    showOverview();
}

QString SettingsWindow::word(const char* key, const char* fallback) const
{
    return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
}

bool SettingsWindow::askFirst(const QString& question, const QString& note, const QString& button)
{
    QMessageBox asking(this);
    asking.setWindowTitle(windowTitle());
    asking.setIcon(QMessageBox::Warning);
    asking.setText(question);
    asking.setInformativeText(note);
    QPushButton* go = asking.addButton(button, QMessageBox::DestructiveRole);
    QPushButton* cancel = asking.addButton(word("cancel", "Cancel"), QMessageBox::RejectRole);
    // Return and Escape leave everything as it is.
    asking.setDefaultButton(cancel);
    asking.setEscapeButton(cancel);
    asking.exec();
    return asking.clickedButton() == go;
}

void SettingsWindow::restoreDefaults(const QString& name)
{
    const QString title = pane_titles.value(name);
    if (!askFirst(word("restore_defaults_question", "Restore the defaults of %1?").arg(title),
            word("restore_defaults_note", "Your choices in this pane are replaced by the desktop's own. This can't be "
                                          "undone."),
            word("restore_defaults_button", "Restore Defaults")))
    {
        return;
    }
    const QString problem = choices.remove(pane_choices(name));
    if (!problem.isEmpty())
    {
        QMessageBox::warning(this, windowTitle(), problem);
    }
    remakePane(name);
}

void SettingsWindow::resetAll()
{
    if (!askFirst(word("reset_all_question", "Reset all settings?"),
            word("reset_all_note", "Every choice you made is replaced by the desktop's own, including the Dock's "
                                   "contents, app icons and names, and keyboard shortcuts. A copy is kept as %1. Some "
                                   "changes take effect the next time you log in.")
                .arg(QString(choices.backupFile())
                        .replace(QRegularExpression(QStringLiteral("^") + QRegularExpression::escape(QDir::homePath())),
                            QStringLiteral("~"))),
            word("reset_all_button", "Reset All")))
    {
        return;
    }
    // The icon themes are what the session must rewrite its files for at
    // once; the rest is read at the next login or by the shell.
    const QStringList icon_themes = icon_theme_choices(choices);
    const QString problem = choices.removeAll();
    if (!problem.isEmpty())
    {
        QMessageBox::warning(this, windowTitle(), problem);
    }
    if (icon_theme_choices(choices) != icon_themes)
    {
        // As a switch to the running desktop does.
        QProcess::startDetached(QStringLiteral("mavernix-switch"), {choices.runningDesktop()});
    }
    for (const QString& name : pane_widgets.keys())
    {
        remakePane(name);
    }
}

void SettingsWindow::remakePane(const QString& name)
{
    QWidget* old_pane = pane_widgets.value(name);
    QWidget* page = pages->widget(pane_pages.value(name));
    QWidget* new_pane = makePane(name);
    if (old_pane == nullptr || page == nullptr || new_pane == nullptr)
    {
        delete new_pane;
        return;
    }
    delete page->layout()->replaceWidget(old_pane, new_pane);
    old_pane->hide();
    old_pane->deleteLater();
    // A widget put into a window already shown stays hidden until told.
    new_pane->show();
    pane_widgets.insert(name, new_pane);
    // Once the layout has taken the new pane's size.
    QTimer::singleShot(0, this, &SettingsWindow::fitHeight);
}

// In the desktop's menu bar, as a Mac's System Preferences has them: View
// moves about (back and forward, the overview, the search field, and every
// pane by name), Window minimises and closes.
void SettingsWindow::makeMenus(const QVariantMap& words)
{
    const auto word = [&words](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    QMenu* view = menuBar()->addMenu(word("menu_view", "View"));
    back_action = view->addAction(
        word("menu_back", "Back"), QKeySequence(Qt::CTRL | Qt::Key_BracketLeft), this, [this]() { stepInHistory(-1); });
    forward_action = view->addAction(word("menu_forward", "Forward"), QKeySequence(Qt::CTRL | Qt::Key_BracketRight),
        this, [this]() { stepInHistory(1); });
    view->addAction(
        word("menu_show_all", "Show All"), QKeySequence(Qt::CTRL | Qt::Key_L), this, &SettingsWindow::showOverview);
    view->addAction(word("menu_search", "Search"), QKeySequence::Find, this, [this]() {
        search->setFocus();
        search->selectAll();
    });
    view->addSeparator();
    QStringList names = pane_titles.keys();
    std::sort(names.begin(), names.end(), [this](const QString& first, const QString& second) {
        return pane_titles.value(first).localeAwareCompare(pane_titles.value(second)) < 0;
    });
    for (const QString& name : names)
    {
        // "&" would mark a shortcut letter, as in "Dock & Menu Bar".
        const QString title = QString(pane_titles.value(name)).replace(QLatin1Char('&'), QStringLiteral("&&"));
        view->addAction(title, this, [this, name]() { showPane(name); });
    }

    QMenu* window = menuBar()->addMenu(word("menu_window", "Window"));
    window->addAction(
        word("menu_minimize", "Minimize"), QKeySequence(Qt::CTRL | Qt::Key_M), this, &QWidget::showMinimized);
    window->addAction(word("menu_close", "Close"), QKeySequence::Close, this, &QWidget::close);
}

QWidget* SettingsWindow::makePane(const QString& name)
{
    if (name == QLatin1String("dock"))
    {
        return new DockPane(choices);
    }
    if (name == QLatin1String("icons"))
    {
        return new MovedPane(choices, name, QStringLiteral("icons"));
    }
    if (name == QLatin1String("theme"))
    {
        return new ThemePane(choices);
    }
    if (name == QLatin1String("desktop"))
    {
        return new DesktopPane(choices);
    }
    if (name == QLatin1String("sound"))
    {
        return new SoundPane(choices);
    }
    if (name == QLatin1String("trackpad"))
    {
        return new TrackpadPane(choices);
    }
    if (name == QLatin1String("mouse"))
    {
        return new MousePane(choices);
    }
    if (name == QLatin1String("network"))
    {
        return new NetworkPane(choices);
    }
    if (name == QLatin1String("energy"))
    {
        return new EnergyPane(choices);
    }
    if (name == QLatin1String("display"))
    {
        return new DisplayPane(choices);
    }
    if (name == QLatin1String("desktops"))
    {
        return new DesktopsPane(choices);
    }
    if (name == QLatin1String("windows"))
    {
        return new WindowsPane(choices);
    }
    if (name == QLatin1String("extensions"))
    {
        return new ExtensionsPane(choices);
    }
    if (name == QLatin1String("toolkits"))
    {
        return new MovedPane(choices, name, QStringLiteral("style"));
    }
    if (name == QLatin1String("bluetooth"))
    {
        return new BluetoothPane(choices);
    }
    if (name == QLatin1String("keyboard"))
    {
        return makeKeyboardPane();
    }
    if (name == QLatin1String("defaults"))
    {
        return new DefaultsPane(choices);
    }
    if (name == QLatin1String("startup"))
    {
        return new StartupPane(choices);
    }
    if (name == QLatin1String("locale"))
    {
        return new LocalePane(choices);
    }
    if (name == QLatin1String("security"))
    {
        return new SecurityPane(choices);
    }
    if (name == QLatin1String("fingerprint"))
    {
        return new FingerprintPane(choices);
    }
    if (name == QLatin1String("spotlight"))
    {
        return new SearchPane(choices);
    }
    if (name == QLatin1String("notifications"))
    {
        return new NotificationsPane(choices);
    }
    if (name == QLatin1String("printers"))
    {
        return new PrintersPane(choices);
    }
    if (name == QLatin1String("update"))
    {
        return new UpdatePane(choices);
    }
    if (name == QLatin1String("sharing"))
    {
        return new SharingPane(choices);
    }
    if (name == QLatin1String("users"))
    {
        return new UsersPane(choices);
    }
    if (name == QLatin1String("datetime"))
    {
        return new DateTimePane(choices);
    }
    if (name == QLatin1String("accessibility"))
    {
        return new AccessibilityPane(choices);
    }

    return nullptr;
}

// The keyboard's page: tabs for the shortcuts and the input sources.
QWidget* SettingsWindow::makeKeyboardPane()
{
    const QVariantMap words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();
    const auto word = [&words](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    auto* tabs = new QTabWidget;
    tabs->addTab(new KeyboardPane(choices), word("keyboard_tab_shortcuts", "Shortcuts"));
    tabs->addTab(new InputSourcesPane(choices), word("keyboard_tab_input_sources", "Input Sources"));
    return tabs;
}

void SettingsWindow::showPane(const QString& name)
{
    if (!pane_pages.contains(name))
    {
        return;
    }
    visit(name);
}

void SettingsWindow::showOverview()
{
    visit(QString());
}

void SettingsWindow::visit(const QString& name)
{
    // Forget what lay ahead, as in a browser.
    while (history.size() > history_place + 1)
    {
        history.removeLast();
    }
    if (history.isEmpty() || history.last() != name)
    {
        history.append(name);
    }
    history_place = int(history.size()) - 1;
    showPlace();
}

void SettingsWindow::stepInHistory(int by)
{
    const int place = history_place + by;
    if (place < 0 || place >= history.size())
    {
        return;
    }
    history_place = place;
    showPlace();
}

void SettingsWindow::showPlace()
{
    const QString name = history.value(history_place);
    const bool is_overview = name.isEmpty();
    const int index = is_overview ? 0 : pane_pages.value(name);
    const bool animated = isVisible() && index != pages->currentIndex() &&
                          page_motion.value(QStringLiteral("kind")).toString() == QLatin1String("resize");
    // A change of page still under way ends here, so its pictures are not
    // in the picture taken of the page now left.
    endTransition();
    const QPixmap left_page = animated ? pages->grab() : QPixmap();
    const int left_height = height();

    pages->setCurrentIndex(index);
    setWindowTitle(is_overview ? program_name : pane_titles.value(name));
    // Not while searching: the field keeps the keyboard.
    if (is_overview && !search->hasFocus())
    {
        overview->setFocus();
    }
    back_button->setEnabled(history_place > 0);
    forward_button->setEnabled(history_place + 1 < history.size());
    back_action->setEnabled(back_button->isEnabled());
    forward_action->setEnabled(forward_button->isEnabled());

    // The window takes the page's height: every page but the one shown
    // gives up its claim to room, else the highest page would decide.
    for (int index = 0; index < pages->count(); index++)
    {
        const bool shown = index == pages->currentIndex();
        pages->widget(index)->setSizePolicy(
            QSizePolicy::Preferred, shown ? QSizePolicy::Preferred : QSizePolicy::Ignored);
    }
    fitHeight();
    if (animated)
    {
        changePage(left_page, left_height);
    }
}

// Screen height kept clear of the window: menu bar, title bar and dock.
static const int screen_room_px = 140;

void SettingsWindow::fitHeight()
{
    // Only the height follows the page: the width is the overview's, fixed.
    pages->updateGeometry();
    // Never taller than the screen leaves room for: a page that doesn't fit
    // gets its least height (a list gives way) instead of parts drawn over
    // each other. The room is for the menu bar, the title bar and the dock.
    int wanted = sizeHint().height();
    if (const QScreen* shown_on = screen())
    {
        const int room = shown_on->availableGeometry().height() - screen_room_px;
        wanted = std::min(wanted, std::max(minimumSizeHint().height(), room));
    }
    if (resizing->state() == QAbstractAnimation::Running)
    {
        // The page changed its mind on the way; the motion goes on there.
        resizing->setEndValue(wanted);
        return;
    }
    setFixedHeight(wanted);
}

void SettingsWindow::changePage(const QPixmap& leftPage, int leftHeight)
{
    // The new page, laid out once at its own height, as a picture: the
    // window's height changes on every frame, and the page itself would be
    // laid out anew on each.
    layout()->activate();
    const QPixmap new_page = pages->grab();
    const int new_height = height();

    // Over the real pages until the motion is done: the new page's picture,
    // and the left page's fading out above it.
    transition = new QWidget(pages);
    transition->setAttribute(Qt::WA_TransparentForMouseEvents);
    transition->setGeometry(0, 0, pages->width(),
        std::max(
            new_page.deviceIndependentSize().toSize().height(), leftPage.deviceIndependentSize().toSize().height()));
    const auto picture_of = [this](const QPixmap& page) {
        auto* shown = new QLabel(transition);
        shown->setPixmap(page);
        shown->setGeometry(QRect(QPoint(0, 0), page.deviceIndependentSize().toSize()));
        return shown;
    };
    picture_of(new_page);
    QLabel* left = picture_of(leftPage);
    auto* opacity = new QGraphicsOpacityEffect(left);
    left->setGraphicsEffect(opacity);
    auto* fading = new QPropertyAnimation(opacity, "opacity", transition);
    fading->setStartValue(1.0);
    fading->setEndValue(0.0);
    transition->show();

    // Timed as AppKit times a window's resizing: duration_ms for a change of
    // 150 points, a larger one taking longer in proportion; the fade along
    // with it, but never quicker than half the time for 150 points.
    const int points_per_duration = 150;
    const int duration_ms = page_motion.value(QStringLiteral("duration_ms"), 200).toInt();
    const int resize_ms = std::abs(new_height - leftHeight) * duration_ms / points_per_duration;
    fading->setDuration(std::max(duration_ms / 2, resize_ms));
    connect(fading, &QAbstractAnimation::finished, this, &SettingsWindow::endTransition);
    fading->start();

    if (resize_ms > 0)
    {
        setFixedHeight(leftHeight);
        resizing->setDuration(resize_ms);
        resizing->setStartValue(leftHeight);
        resizing->setEndValue(new_height);
        resizing->start();
    }
}

void SettingsWindow::endTransition()
{
    if (transition == nullptr)
    {
        return;
    }
    if (resizing->state() == QAbstractAnimation::Running)
    {
        resizing->stop();
        setFixedHeight(resizing->endValue().toInt());
    }
    delete transition;
}

bool SettingsWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched && watched->objectName() == QLatin1String("unifiedToolbar"))
    {
        auto* tb = qobject_cast<QToolBar*>(watched);
        if (event->type() == QEvent::Paint && tb)
        {
            const bool handled = QMainWindow::eventFilter(watched, event);
            QPainter p(tb);
            const bool dark = tb->palette().window().color().lightness() < 128;
            p.fillRect(0, tb->height() - 1, tb->width(), 1, dark ? QColor(0, 0, 0, 110) : QColor(0, 0, 0, 45));
            QFont f = font();
            f.setPixelSize(13);
            f.setWeight(QFont::Medium);
            p.setFont(f);
            const QColor titleCol =
                tb->palette().color(isActiveWindow() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
            p.setPen(titleCol);
            p.drawText(tb->rect(), Qt::AlignCenter, windowTitle());
            return handled;
        }
        if (event->type() == QEvent::MouseButtonPress && tb)
        {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && tb->childAt(me->pos()) == nullptr && windowHandle())
            {
                windowHandle()->startSystemMove();
                return true;
            }
        }
    }
    if (event->type() == QEvent::LayoutRequest && watched == pages->currentWidget())
    {
        // After the page has laid itself out anew.
        QTimer::singleShot(0, this, &SettingsWindow::fitHeight);
    }
    return QMainWindow::eventFilter(watched, event);
}

void SettingsWindow::paintEvent(QPaintEvent* event)
{
    if (!testAttribute(Qt::WA_TranslucentBackground))
    {
        QMainWindow::paintEvent(event);
        return;
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, 6.0, 6.0);
    p.fillPath(path, palette().window());
    const bool dark = palette().window().color().lightness() < 128;
    p.setPen(QPen(dark ? QColor(0, 0, 0, 180) : QColor(0, 0, 0, 60), 1.0));
    p.drawPath(path);
}
