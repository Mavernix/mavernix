#include "Style.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>

static QString messagesShellSettingsPath()
{
    QString cfgPath = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    if (cfgPath.isEmpty()) {
        const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (!runtimeDir.isEmpty())
            cfgPath = runtimeDir + QStringLiteral("/mavernix/shell.json");
    }
    return cfgPath;
}

Style &Style::instance()
{
    static Style s;
    return s;
}

Style::Style()
{
    const QStringList families = QFontDatabase::families();
    {
        QFile plain(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/mavernix/plain.json"));
        if (plain.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(plain.readAll()).object();
            const QString f = root.value(QStringLiteral("fonts")).toObject().value(QStringLiteral("family")).toString().trimmed();
            if (!f.isEmpty())
                m_family = f;
        }
        if (m_family.isEmpty()) {
            const QString cfgPath = messagesShellSettingsPath();
            QFile cfg(cfgPath);
            if (!cfgPath.isEmpty() && cfg.open(QIODevice::ReadOnly)) {
                const QJsonObject root = QJsonDocument::fromJson(cfg.readAll()).object();
                const QString f = root.value(QStringLiteral("theme")).toObject()
                                      .value(QStringLiteral("fonts")).toObject()
                                      .value(QStringLiteral("interface")).toObject()
                                      .value(QStringLiteral("family")).toString().trimmed();
                if (!f.isEmpty())
                    m_family = f;
            }
        }
    }
    if (m_family.isEmpty()) {
        const QStringList preferred = {QStringLiteral("Lucida Grande"), QStringLiteral("LucidaGrande"), QStringLiteral("Lucida Sans Unicode"),
                                       QStringLiteral("Lucida Sans")};
        for (const QString &f : preferred)
            if (families.contains(f, Qt::CaseInsensitive)) {
                m_family = f;
                break;
            }
    }
    if (m_family.isEmpty())
        m_family = QApplication::font().family();

    QSettings s;
    const QString mode = s.value(QStringLiteral("Appearance"), QStringLiteral("auto")).toString();
    m_mode = mode == QLatin1String("light") ? Light : mode == QLatin1String("dark") ? Dark : Auto;
    const QString b = s.value(QStringLiteral("BubbleColors"), QStringLiteral("person")).toString();
    m_bubbles = b == QLatin1String("role") ? ByRole : b == QLatin1String("classic") ? Classic : ByPerson;
    m_textPx = qBound(10, s.value(QStringLiteral("TextSize"), 13).toInt(), 20);
    setMode(m_mode, false);
}

QString Style::timeText(const QTime &t)
{
    QString fmt = QLocale().timeFormat(QLocale::ShortFormat);
    fmt.remove(QStringLiteral(":ss"));
    fmt.remove(QStringLiteral(".ss"));
    if (QLocale().name() == QLatin1String("C"))
        fmt = QStringLiteral("h:mm AP");
    return QLocale().toString(t, fmt);
}

QFont Style::font(qreal px, bool bold)
{
    QFont f(instance().m_family);
    f.setPixelSize(qRound(px));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

void Style::setMode(Mode m, bool persist)
{
    m_mode = m;
    if (persist)
        QSettings().setValue(QStringLiteral("Appearance"), m == Light ? QStringLiteral("light") : m == Dark ? QStringLiteral("dark") : QStringLiteral("auto"));
    bool dark = m == Dark;
    if (m == Auto) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
        dark = QApplication::palette().color(QPalette::Window).lightness() < 110;
#endif
    }
    apply(dark);
}

void Style::setBubbleColors(BubbleColors b)
{
    m_bubbles = b;
    QSettings().setValue(QStringLiteral("BubbleColors"), b == ByRole ? QStringLiteral("role") : b == Classic ? QStringLiteral("classic") : QStringLiteral("person"));
    emit changed();
}

void Style::setTextSize(int px)
{
    m_textPx = qBound(10, px, 20);
    QSettings().setValue(QStringLiteral("TextSize"), m_textPx);
    emit changed();
}

void Style::apply(bool dark)
{
    Palette p;
    p.dark = dark;
    if (!dark) {
        p.windowLine = QColor(0x8a, 0x8a, 0x8a);
        p.barTop = QColor(0xec, 0xec, 0xec);
        p.barBottom = QColor(0xd3, 0xd3, 0xd3);
        p.barLine = QColor(0xa8, 0xa8, 0xa8);
        p.barHighlight = QColor(0xfa, 0xfa, 0xfa);
        p.barTopInactive = QColor(0xf6, 0xf6, 0xf6);
        p.barBottomInactive = QColor(0xe6, 0xe6, 0xe6);
        p.title = QColor(0x4d, 0x4d, 0x4d);
        p.titleInactive = QColor(0xa6, 0xa6, 0xa6);
        p.btnTop = QColor(0xfe, 0xfe, 0xfe);
        p.btnBottom = QColor(0xf1, 0xf1, 0xf1);
        p.btnBorder = QColor(0xa5, 0xa5, 0xa5);
        p.btnGlyph = QColor(0x55, 0x55, 0x55);
        p.btnPressedTop = QColor(0xc9, 0xc9, 0xc9);
        p.btnPressedBottom = QColor(0xd9, 0xd9, 0xd9);
        p.fieldFill = Qt::white;
        p.fieldBorder = QColor(0xa3, 0xa3, 0xa3);
        p.fieldText = QColor(0x1a, 0x1a, 0x1a);
        p.fieldPlaceholder = QColor(0xa0, 0xa0, 0xa0);
        p.listBg = Qt::white;
        p.listLine = QColor(0xe2, 0xe2, 0xe2);
        p.listName = QColor(0x10, 0x10, 0x10);
        p.listPreview = QColor(0x80, 0x80, 0x80);
        p.listTime = QColor(0x3d, 0x7f, 0xd8);
        p.listSelTop = QColor(0xd9, 0xdf, 0xe8);
        p.listSelBottom = QColor(0xc3, 0xcb, 0xd7);
        p.listSelLine = QColor(0xb2, 0xbb, 0xc8);
        p.listSelText = QColor(0x10, 0x10, 0x10);
        p.listSelTime = QColor(0x3d, 0x7f, 0xd8);
        p.listHeader = QColor(0x8c, 0x8c, 0x8c);
        p.unreadDot = QColor(0x2f, 0x86, 0xf6);
        p.badge = QColor(0xe4, 0x3c, 0x36);
        p.chatTop = QColor(0xfd, 0xfd, 0xfd);
        p.chatBottom = QColor(0xf4, 0xf5, 0xf7);
        p.chatInfo = QColor(0x9a, 0x9a, 0x9a);
        p.chatName = QColor(0x8a, 0x8a, 0x8a);
        p.composerBg = QColor(0xf2, 0xf2, 0xf2);
        p.composerLine = QColor(0xc8, 0xc8, 0xc8);
        p.ownTop = QColor(0x9d, 0xd2, 0xfb);
        p.ownBottom = QColor(0x63, 0xb1, 0xf3);
        p.ownBorder = QColor(0x4f, 0x95, 0xd6);
        p.ownText = QColor(0x0d, 0x0d, 0x0d);
        p.otherTop = QColor(0xf1, 0xf1, 0xf1);
        p.otherBottom = QColor(0xdc, 0xdc, 0xdc);
        p.otherBorder = QColor(0xb5, 0xb5, 0xb5);
        p.otherText = QColor(0x0d, 0x0d, 0x0d);
        p.link = QColor(0x10, 0x4c, 0xb0);
        p.mentionBg = QColor(255, 255, 255, 140);
        p.mentionText = QColor(0x1f, 0x4f, 0xa6);
        p.codeBg = QColor(255, 255, 255, 150);
        p.quoteBar = QColor(0, 0, 0, 70);
        p.spoiler = QColor(0x3a, 0x3a, 0x3a);
        p.reactionBg = QColor(0xf3, 0xf3, 0xf3);
        p.reactionBorder = QColor(0xc6, 0xc6, 0xc6);
        p.reactionMineBg = QColor(0xdc, 0xec, 0xfd);
        p.reactionMineBorder = QColor(0x6c, 0xa8, 0xea);
        p.reactionText = QColor(0x44, 0x44, 0x44);
        p.embedBg = QColor(255, 255, 255, 190);
        p.embedBorder = QColor(0, 0, 0, 40);
        p.embedTitle = QColor(0x10, 0x4c, 0xb0);
        p.embedText = QColor(0x22, 0x22, 0x22);
        p.failed = QColor(0xe0, 0x3a, 0x30);
        p.divider = QColor(0xb6, 0xb6, 0xb6);
    } else {
        p.windowLine = QColor(0x10, 0x10, 0x10);
        p.barTop = QColor(0x4a, 0x4a, 0x4c);
        p.barBottom = QColor(0x33, 0x33, 0x35);
        p.barLine = QColor(0x18, 0x18, 0x18);
        p.barHighlight = QColor(0x5e, 0x5e, 0x60);
        p.barTopInactive = QColor(0x3c, 0x3c, 0x3e);
        p.barBottomInactive = QColor(0x31, 0x31, 0x33);
        p.title = QColor(0xdc, 0xdc, 0xdc);
        p.titleInactive = QColor(0x80, 0x80, 0x80);
        p.btnTop = QColor(0x5c, 0x5c, 0x5e);
        p.btnBottom = QColor(0x46, 0x46, 0x48);
        p.btnBorder = QColor(0x1e, 0x1e, 0x1e);
        p.btnGlyph = QColor(0xd8, 0xd8, 0xd8);
        p.btnPressedTop = QColor(0x2e, 0x2e, 0x30);
        p.btnPressedBottom = QColor(0x3a, 0x3a, 0x3c);
        p.fieldFill = QColor(0x2a, 0x2a, 0x2c);
        p.fieldBorder = QColor(0x18, 0x18, 0x18);
        p.fieldText = QColor(0xe8, 0xe8, 0xe8);
        p.fieldPlaceholder = QColor(0x80, 0x80, 0x80);
        p.listBg = QColor(0x26, 0x26, 0x28);
        p.listLine = QColor(0x33, 0x33, 0x35);
        p.listName = QColor(0xee, 0xee, 0xee);
        p.listPreview = QColor(0x9a, 0x9a, 0x9a);
        p.listTime = QColor(0x6c, 0xaa, 0xf5);
        p.listSelTop = QColor(0x4a, 0x52, 0x60);
        p.listSelBottom = QColor(0x3c, 0x43, 0x50);
        p.listSelLine = QColor(0x2c, 0x32, 0x3c);
        p.listSelText = QColor(0xf4, 0xf4, 0xf4);
        p.listSelTime = QColor(0x8c, 0xc0, 0xff);
        p.listHeader = QColor(0x88, 0x88, 0x88);
        p.unreadDot = QColor(0x3d, 0x93, 0xff);
        p.badge = QColor(0xe4, 0x3c, 0x36);
        p.chatTop = QColor(0x1f, 0x1f, 0x21);
        p.chatBottom = QColor(0x1a, 0x1a, 0x1c);
        p.chatInfo = QColor(0x80, 0x80, 0x80);
        p.chatName = QColor(0x90, 0x90, 0x90);
        p.composerBg = QColor(0x2c, 0x2c, 0x2e);
        p.composerLine = QColor(0x14, 0x14, 0x14);
        p.ownTop = QColor(0x3f, 0x93, 0xf0);
        p.ownBottom = QColor(0x1f, 0x6f, 0xd6);
        p.ownBorder = QColor(0x12, 0x4a, 0x96);
        p.ownText = Qt::white;
        p.otherTop = QColor(0x4a, 0x4a, 0x4e);
        p.otherBottom = QColor(0x3a, 0x3a, 0x3e);
        p.otherBorder = QColor(0x22, 0x22, 0x24);
        p.otherText = QColor(0xf0, 0xf0, 0xf0);
        p.link = QColor(0xa8, 0xd2, 0xff);
        p.mentionBg = QColor(255, 255, 255, 40);
        p.mentionText = QColor(0xc4, 0xdf, 0xff);
        p.codeBg = QColor(0, 0, 0, 70);
        p.quoteBar = QColor(255, 255, 255, 80);
        p.spoiler = QColor(0x10, 0x10, 0x10);
        p.reactionBg = QColor(0x34, 0x34, 0x36);
        p.reactionBorder = QColor(0x4c, 0x4c, 0x50);
        p.reactionMineBg = QColor(0x24, 0x3c, 0x5c);
        p.reactionMineBorder = QColor(0x3d, 0x7f, 0xd8);
        p.reactionText = QColor(0xd8, 0xd8, 0xd8);
        p.embedBg = QColor(0, 0, 0, 60);
        p.embedBorder = QColor(255, 255, 255, 30);
        p.embedTitle = QColor(0xa8, 0xd2, 0xff);
        p.embedText = QColor(0xe0, 0xe0, 0xe0);
        p.failed = QColor(0xff, 0x55, 0x4a);
        p.divider = QColor(0x10, 0x10, 0x10);
    }
    m_p = p;
    emit changed();
}

QColor Style::nameColor(const QString &userId, int roleColor)
{
    if (roleColor)
        return QColor::fromRgb(QRgb(roleColor));
    const int hue = int(qHash(userId) % 360);
    return QColor::fromHsl(hue, 120, dark() ? 170 : 95);
}

Style::Bubble Style::bubbleFor(const QString &userId, int roleColor) const
{
    const Palette &p = m_p;
    Bubble b{p.otherTop, p.otherBottom, p.otherBorder, p.otherText};
    if (m_bubbles == Classic)
        return b;
    int hue, sat;
    if (m_bubbles == ByRole && roleColor) {
        const QColor rc = QColor::fromRgb(QRgb(roleColor));
        hue = rc.hslHue() < 0 ? 0 : rc.hslHue();
        sat = qMax(90, rc.hslSaturation());
    } else {
        static const int hues[] = {330, 100, 270, 28, 170, 300, 48, 140, 0, 250, 190, 75};
        hue = hues[qHash(userId) % 12];
        sat = 170;
    }
    if (!p.dark) {
        b.top = QColor::fromHsl(hue, sat, 226);
        b.bottom = QColor::fromHsl(hue, sat, 196);
        b.border = QColor::fromHsl(hue, sat * 2 / 3, 150);
        b.text = QColor(0x0d, 0x0d, 0x0d);
    } else {
        b.top = QColor::fromHsl(hue, sat * 2 / 3, 92);
        b.bottom = QColor::fromHsl(hue, sat * 2 / 3, 72);
        b.border = QColor::fromHsl(hue, sat / 2, 40);
        b.text = QColor(0xf4, 0xf4, 0xf4);
    }
    return b;
}

Style::Bubble Style::ownBubble() const
{
    return {m_p.ownTop, m_p.ownBottom, m_p.ownBorder, m_p.ownText};
}

static bool messagesMojave()
{
    const QString dir = Style::themeDirectory();
    if (dir.contains(QLatin1String("/mojave")))
        return true;
    QFile desk(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mavernix/desktop"));
    if (desk.open(QIODevice::ReadOnly))
        return QString::fromUtf8(desk.readLine()).trimmed().toLower().startsWith(QLatin1String("mojave"));
    return false;
}

QString Style::menuStyleSheet() const
{
    const Palette &p = m_p;
    const bool moj = messagesMojave();
    const QString selBg = moj
        ? (p.dark ? QStringLiteral("#1f5fc3") : QStringLiteral("#1268e0"))
        : QStringLiteral("qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #6d9ff6, stop:1 #2462e8)");
    return QStringLiteral(
               "QMenu { background: %1; border: 1px solid %2; border-radius: 5px; padding: 4px 0; color: %3; }"
               "QMenu::item { padding: 3px 22px 3px 20px; }"
               "QMenu::item:selected { background: %6; color: white; }"
               "QMenu::item:disabled { color: %4; }"
               "QMenu::separator { height: 1px; background: %5; margin: 5px 0; }"
               "QMenu::indicator { width: 12px; left: 5px; }")
        .arg(p.dark ? QStringLiteral("rgba(44,44,46,245)") : QStringLiteral("rgba(246,246,246,248)"),
             p.dark ? QStringLiteral("#151515") : QStringLiteral("#b4b4b4"), p.dark ? QStringLiteral("#eeeeee") : QStringLiteral("#111111"),
             p.dark ? QStringLiteral("#6a6a6a") : QStringLiteral("#a8a8a8"), p.dark ? QStringLiteral("#4a4a4a") : QStringLiteral("#dcdcdc"),
             selBg);
}

static QJsonObject messagesShellSettings()
{
    const QString cfgPath = messagesShellSettingsPath();
    if (cfgPath.isEmpty())
        return {};
    QFile f(cfgPath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString Style::themeDirectory()
{
    const QString dir = messagesShellSettings().value(QStringLiteral("theme_directory")).toString();
    if (!dir.isEmpty())
        return dir;
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + QStringLiteral("/mavernix/desktop"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QString desk = QString::fromUtf8(f.readLine()).trimmed();
    if (desk.isEmpty() || desk == QLatin1String("plain"))
        return {};
    const QString candidate = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/mavernix/themes/") + desk;
    return QFileInfo(candidate).isDir() ? candidate : QString();
}

bool Style::plain()
{
    const QJsonObject root = messagesShellSettings();
    const QString name = root.value(QStringLiteral("config")).toObject().value(QStringLiteral("theme")).toString();
    if (name == QLatin1String("plain"))
        return true;
    const QString dir = themeDirectory();
    return dir.isEmpty() || dir.endsWith(QLatin1String("/plain"));
}

QString Style::assetPath(const QString &relative)
{
    if (plain())
        return QString();
    const QString dir = themeDirectory();
    if (dir.isEmpty())
        return QString();
    const QString p = dir + QStringLiteral("/app-assets/") + relative;
    return QFile::exists(p) ? p : QString();
}

QString Style::appDisplayName(const QString &appId, const QString &plainFallback)
{
    const auto lookup = [&appId](const QJsonObject &names) -> QString {
        for (const QString &key : {appId, appId + QStringLiteral(".desktop")}) {
            const QString val = names.value(key).toString().trimmed();
            if (!val.isEmpty())
                return val;
        }
        return {};
    };
    const QJsonObject shell = messagesShellSettings();
    const QString choicesPath = shell.value(QStringLiteral("user_choices_file")).toString();
    if (!choicesPath.isEmpty()) {
        QFile cf(choicesPath);
        if (cf.open(QIODevice::ReadOnly)) {
            const QString chosen = lookup(QJsonDocument::fromJson(cf.readAll()).object()
                                              .value(QStringLiteral("app_names")).toObject());
            if (!chosen.isEmpty())
                return chosen;
        }
    }
    const QString fromConfig = lookup(shell.value(QStringLiteral("config")).toObject()
                                          .value(QStringLiteral("app_names")).toObject());
    if (!fromConfig.isEmpty())
        return fromConfig;
    const QString fromTheme = lookup(shell.value(QStringLiteral("theme")).toObject()
                                         .value(QStringLiteral("apps")).toObject()
                                         .value(QStringLiteral("names")).toObject());
    return fromTheme.isEmpty() ? plainFallback : fromTheme;
}

static bool messagesTransientScrollBars()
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

QString Style::styleSheet() const
{
    const Palette &p = m_p;
    const QString fam = m_family;
    const bool hideBars = messagesTransientScrollBars();
    const QString handleBg = hideBars ? QStringLiteral("transparent") : QStringLiteral("rgba(%5,0.45)");
    const bool moj = messagesMojave();
    const QString btnBg = moj
        ? (p.dark ? QStringLiteral("#6a6b6d") : QStringLiteral("#ffffff"))
        : QStringLiteral("qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %1, stop:1 %2)").arg(p.btnTop.name(), p.btnBottom.name());
    const QString btnDefBg = moj
        ? (p.dark ? QStringLiteral("#2c66d3") : QStringLiteral("#4096fc"))
        : QStringLiteral("qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #8ec1f7, stop:1 #3f8ff0)");
    const QString btnDefColor = moj ? QStringLiteral("white") : QStringLiteral("black");
    const QString btnDefBorder = moj ? QStringLiteral("#286ee6") : QStringLiteral("#3a6fbf");
    const QString selTextBg = moj
        ? (p.dark ? QStringLiteral("#3f638b") : QStringLiteral("#b3d7ff"))
        : QStringLiteral("#a9cbf7");
    const QString listSelBg = moj
        ? (p.dark ? QStringLiteral("#2c66d3") : QStringLiteral("#1268e0"))
        : QStringLiteral("#3d7fd8");
    return QStringLiteral(
               "* { font-family: \"%1\"; font-size: 13px; }"
               "QToolTip { color: %2; background: %3; border: 1px solid %4; padding: 2px 4px; }"
               "QScrollBar:vertical { background: transparent; width: 11px; margin: 2px 1px 2px 0; }"
               "QScrollBar::handle:vertical { background: ") + handleBg + QStringLiteral("; min-height: 24px; border-radius: 4px; margin: 0 1px; }"
               "QScrollBar::handle:vertical:hover { background: rgba(%5,0.6); }"
               "QScrollBar::handle:vertical:pressed { background: rgba(%5,0.75); }"
               "QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }"
               "QScrollBar::add-page, QScrollBar::sub-page { background: none; }"
               "QScrollBar:horizontal { height: 0; }"
               "QLineEdit, QPlainTextEdit, QTextEdit { color: %6; background: %7; selection-background-color: %12; selection-color: %13; }"
               "QPushButton { color: %6; background: %8; border: 1px solid %9;"
               " border-radius: 4px; padding: 3px 14px; min-height: 16px; }"
               "QPushButton:pressed { background: %10; }"
               "QPushButton:default { background: %14; border-color: %15; color: %16; }"
               "QDialog, QWidget#sheet { background: %11; color: %6; }"
               "QLabel { color: %6; }"
               "QCheckBox, QRadioButton { color: %6; }"
               "QComboBox { color: %6; background: %8; border: 1px solid %9;"
               " border-radius: 4px; padding: 2px 8px; }"
               "QComboBox QAbstractItemView { background: %7; color: %6; selection-background-color: %17; }"
               "QListWidget { background: %7; color: %6; border: 1px solid %9; }"
               "QTabBar::tab { color: %6; padding: 4px 12px; }")
        .arg(fam, p.dark ? QStringLiteral("#eee") : QStringLiteral("#111"), p.dark ? QStringLiteral("#3a3a3c") : QStringLiteral("#ffffe0"),
             p.dark ? QStringLiteral("#111") : QStringLiteral("#999"), p.dark ? QStringLiteral("200,200,200") : QStringLiteral("0,0,0"),
             p.fieldText.name(), p.fieldFill.name(), btnBg, p.btnBorder.name(), p.btnPressedTop.name(),
             p.dark ? QStringLiteral("#2d2d2f") : QStringLiteral("#ececec"))
        .arg(selTextBg, p.dark ? QStringLiteral("white") : QStringLiteral("black"),
             btnDefBg, btnDefBorder, btnDefColor, listSelBg);
}
