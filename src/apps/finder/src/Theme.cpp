#include "Theme.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QTimer>
#include <QFontDatabase>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QWidget>
#include <QWindow>

static QColor g(int v, int a = 255) { return QColor(v, v, v, a); }

static FinderColors lightColors()
{
    FinderColors c;
    c.dark = false;
    c.windowHairline = QColor(0, 0, 0, 95);
    c.contentBase = Qt::white;

    c.toolbarTop = g(232);
    c.toolbarBottom = g(175);
    c.toolbarHighlight = g(241);
    c.toolbarLine = g(100);
    c.toolbarTopInactive = g(246);
    c.toolbarBottomInactive = g(221);
    c.toolbarLineInactive = g(158);
    c.titleText = g(48);
    c.titleTextInactive = g(165);

    c.btnBorderTop = g(127);
    c.btnBorderBottom = g(108);
    c.btnTop = g(247);
    c.btnBottom = g(189);
    c.btnUnderHighlight = QColor(255, 255, 255, 95);
    c.btnDivider = g(168);
    c.btnPressedTop = g(114);
    c.btnPressedBottom = g(150);
    c.btnPressedBorder = g(87);
    c.btnPressedShade = g(102);
    c.glyph = g(28);
    c.glyphEmboss = QColor(255, 255, 255, 165);
    c.glyphOn = g(251);
    c.glyphOnEmboss = QColor(0, 0, 0, 80);
    c.glyphFullscreen = g(118);

    c.fieldBorderTop = g(142);
    c.fieldBorderBottom = g(166);
    c.fieldFill = Qt::white;
    c.fieldShade = g(222);
    c.fieldText = Qt::black;
    c.fieldIcon = g(88);
    c.focusRing = QColor(82, 150, 236, 175);

    c.tabTop = g(141);
    c.tabBottom = g(164);
    c.tabShade = g(118);
    c.tabLine = g(102);
    c.tabText = g(70);
    c.tabTextActive = g(52);
    c.tabActiveBottom = g(170);

    c.sidebarTop = QColor(232, 236, 241);
    c.sidebarBottom = QColor(210, 216, 224);
    c.sidebarHeader = QColor(113, 125, 140);
    c.sidebarText = Qt::black;
    c.sidebarIcon = QColor(116, 128, 144);
    c.sidebarEmboss = QColor(255, 255, 255, 150);
    c.sidebarBorder = g(183);
    c.selLineTop = QColor(93, 165, 224);
    c.selTop = QColor(110, 184, 236);
    c.selBottom = QColor(57, 137, 212);
    c.selLineBottom = QColor(49, 124, 192);
    c.selInactiveLineTop = g(180);
    c.selInactiveTop = g(192);
    c.selInactiveBottom = g(160);
    c.selInactiveLineBottom = g(148);
    c.sidebarSelText = Qt::white;

    c.listBase = Qt::white;
    c.listAlt = QColor(243, 246, 251);
    c.listText = Qt::black;
    c.listSecondary = g(127);
    c.listSel = QColor(56, 117, 215);
    c.listSelInactive = g(212);
    c.listSelText = Qt::white;
    c.listSelTextInactive = Qt::black;
    c.headerBg = Qt::white;
    c.headerText = QColor(113, 125, 140);
    c.headerSep = g(230);
    c.headerLine = g(204);
    c.disclosure = g(125);
    c.columnLine = g(222);
    c.iconSelBg = QColor(0, 0, 0, 38);
    c.labelSel = QColor(56, 117, 215);
    c.labelSelInactive = g(212);

    c.pathBg = QColor(211, 217, 225);
    c.pathLine = g(181);
    c.pathText = g(28);
    c.pathArrow = g(122);
    c.statusTop = g(214);
    c.statusBottom = g(176);
    c.statusLine = g(130);
    c.statusHighlight = g(226);
    c.statusText = g(48);
    c.statusTopInactive = g(240);
    c.statusBottomInactive = g(220);
    c.scopeTop = g(236);
    c.scopeBottom = g(218);
    c.scopeLine = g(176);
    c.scopeText = g(60);

    c.scrollTrack = g(250);
    c.scrollTrackLine = g(234);
    c.scrollThumb = g(194);

    c.coverTop = g(250);
    c.coverBottom = g(224);
    c.coverText = Qt::black;
    return c;
}

static FinderColors darkColors()
{
    FinderColors c;
    c.dark = true;
    c.windowHairline = QColor(0, 0, 0, 210);
    c.contentBase = g(40);

    c.toolbarTop = g(78);
    c.toolbarMid = g(50);
    c.toolbarBottom = g(40);
    c.toolbarHighlight = g(92);
    c.toolbarLine = g(19);
    c.toolbarTopInactive = g(62);
    c.toolbarBottomInactive = g(45);
    c.toolbarLineInactive = g(24);
    c.titleText = g(196);
    c.titleTextInactive = g(118);

    c.btnBorderTop = g(176);
    c.btnBorderBottom = g(148);
    c.btnTop = g(110);
    c.btnBottom = g(76);
    c.btnUnderHighlight = QColor(255, 255, 255, 18);
    c.btnDivider = g(62);
    c.btnPressedTop = g(46);
    c.btnPressedBottom = g(64);
    c.btnPressedBorder = g(150);
    c.btnPressedShade = g(34);
    c.glyph = g(224);
    c.glyphEmboss = QColor(0, 0, 0, 140);
    c.glyphOn = Qt::white;
    c.glyphOnEmboss = QColor(0, 0, 0, 170);
    c.glyphFullscreen = g(150);

    c.fieldBorderTop = g(24);
    c.fieldBorderBottom = g(34);
    c.fieldFill = g(45);
    c.fieldShade = g(34);
    c.fieldText = g(226);
    c.fieldIcon = g(160);
    c.focusRing = QColor(82, 150, 236, 175);

    c.tabTop = g(33);
    c.tabBottom = g(41);
    c.tabShade = g(25);
    c.tabLine = g(19);
    c.tabText = g(165);
    c.tabTextActive = g(214);
    c.tabActiveBottom = g(44);

    c.sidebarTop = QColor(35, 36, 39);
    c.sidebarBottom = QColor(28, 29, 32);
    c.sidebarHeader = QColor(132, 137, 145);
    c.sidebarText = g(218);
    c.sidebarIcon = QColor(152, 158, 168);
    c.sidebarEmboss = QColor(0, 0, 0, 120);
    c.sidebarBorder = g(17);
    c.selLineTop = QColor(84, 150, 222);
    c.selTop = QColor(66, 132, 210);
    c.selBottom = QColor(36, 96, 178);
    c.selLineBottom = QColor(28, 80, 156);
    c.selInactiveLineTop = g(92);
    c.selInactiveTop = g(78);
    c.selInactiveBottom = g(62);
    c.selInactiveLineBottom = g(52);
    c.sidebarSelText = Qt::white;

    c.listBase = g(40);
    c.listAlt = QColor(45, 46, 48);
    c.listText = g(226);
    c.listSecondary = g(150);
    c.listSel = QColor(45, 100, 196);
    c.listSelInactive = g(74);
    c.listSelText = Qt::white;
    c.listSelTextInactive = g(232);
    c.headerBg = g(43);
    c.headerText = QColor(150, 155, 162);
    c.headerSep = g(60);
    c.headerLine = g(22);
    c.disclosure = g(160);
    c.columnLine = g(28);
    c.iconSelBg = QColor(255, 255, 255, 38);
    c.labelSel = QColor(45, 100, 196);
    c.labelSelInactive = g(84);

    c.pathBg = QColor(34, 35, 38);
    c.pathLine = g(20);
    c.pathText = g(214);
    c.pathArrow = g(140);
    c.statusTop = g(66);
    c.statusBottom = g(45);
    c.statusLine = g(19);
    c.statusHighlight = g(84);
    c.statusText = g(196);
    c.statusTopInactive = g(56);
    c.statusBottomInactive = g(44);
    c.scopeTop = g(58);
    c.scopeBottom = g(49);
    c.scopeLine = g(20);
    c.scopeText = g(205);

    c.scrollTrack = g(38);
    c.scrollTrackLine = g(30);
    c.scrollThumb = g(98);

    c.coverTop = g(46);
    c.coverBottom = g(24);
    c.coverText = g(225);
    return c;
}

static FinderColors snowLeopardLight()
{
    FinderColors c = lightColors();
    c.snowLeopard = true;
    c.windowHairline = QColor(0, 0, 0, 110);
    c.toolbarTop = g(208);
    c.toolbarBottom = g(167);
    c.toolbarHighlight = g(226);
    c.toolbarLine = g(81);
    c.toolbarTopInactive = g(233);
    c.toolbarBottomInactive = g(208);
    c.toolbarLineInactive = g(135);
    c.titleText = g(10);
    c.titleTextInactive = g(140);

    c.btnBorderTop = g(96);
    c.btnBorderBottom = g(80);
    c.btnTop = g(248);
    c.btnBottom = g(206);
    c.btnUnderHighlight = QColor(255, 255, 255, 110);
    c.btnDivider = g(120);
    c.btnPressedTop = g(118);
    c.btnPressedBottom = g(160);
    c.btnPressedBorder = g(64);
    c.btnPressedShade = g(96);
    c.glyph = g(40);
    c.glyphEmboss = QColor(255, 255, 255, 170);
    c.glyphOn = g(250);
    c.glyphOnEmboss = QColor(0, 0, 0, 90);

    c.fieldBorderTop = g(120);
    c.fieldBorderBottom = g(170);

    c.sidebarTop = QColor(214, 221, 229);
    c.sidebarBottom = QColor(214, 221, 229);
    c.sidebarHeader = QColor(98, 112, 130);
    c.sidebarEmboss = QColor(255, 255, 255, 170);
    c.sidebarBorder = g(158);
    c.selLineTop = QColor(69, 128, 200);
    c.selTop = QColor(92, 147, 214);
    c.selBottom = QColor(22, 83, 170);
    c.selLineBottom = QColor(22, 83, 170);
    c.selInactiveLineTop = QColor(145, 160, 192);
    c.selInactiveTop = QColor(162, 177, 207);
    c.selInactiveBottom = QColor(116, 135, 173);
    c.selInactiveLineBottom = QColor(116, 135, 173);

    c.listAlt = QColor(237, 243, 254);
    c.headerBg = g(255);
    c.headerBgBottom = g(232);
    c.headerText = Qt::black;
    c.headerSep = g(196);
    c.headerLine = g(178);

    c.pathBg = g(232);
    c.statusTop = g(196);
    c.statusBottom = g(152);
    c.statusLine = g(81);
    c.statusHighlight = g(220);
    c.statusText = g(26);
    c.statusTopInactive = g(234);
    c.statusBottomInactive = g(212);
    return c;
}

static FinderColors snowLeopardDark()
{
    FinderColors c = darkColors();
    c.snowLeopard = true;
    c.headerBg = g(70);
    c.headerBgBottom = g(52);
    c.headerText = g(216);
    return c;
}

static FinderColors mojaveColors()
{
    FinderColors c = darkColors();
    c.mojave = true;
    c.windowHairline = QColor(0, 0, 0, 230);
    c.contentBase = QColor(31, 32, 34);

    c.toolbarTop = QColor(64, 64, 67);
    c.toolbarMid = QColor(60, 60, 63);
    c.toolbarBottom = QColor(56, 56, 59);
    c.toolbarHighlight = QColor(72, 72, 75);
    c.toolbarLine = QColor(22, 22, 24);
    c.toolbarTopInactive = c.toolbarBottomInactive = QColor(44, 45, 47);
    c.toolbarLineInactive = QColor(22, 22, 24);
    c.titleText = QColor(193, 193, 195);
    c.titleTextInactive = QColor(120, 120, 122);

    c.btnBorderTop = c.btnBorderBottom = QColor(0, 0, 0, 0);
    c.btnTop = QColor(110, 110, 113);
    c.btnBottom = QColor(103, 103, 105);
    c.btnUnderHighlight = QColor(0, 0, 0, 0);
    c.btnDivider = QColor(56, 56, 59);
    c.btnPressedTop = QColor(202, 203, 206);
    c.btnPressedBottom = QColor(195, 196, 198);
    c.btnPressedBorder = QColor(0, 0, 0, 0);
    c.btnPressedShade = QColor(0, 0, 0, 0);
    c.glyph = QColor(254, 254, 254);
    c.glyphEmboss = QColor(0, 0, 0, 0);
    c.glyphOn = QColor(57, 58, 60);
    c.glyphOnEmboss = QColor(0, 0, 0, 0);

    c.fieldBorderTop = c.fieldBorderBottom = QColor(74, 74, 78);
    c.fieldFill = QColor(70, 70, 73);
    c.fieldShade = QColor(70, 70, 73);
    c.fieldText = QColor(232, 232, 234);
    c.fieldIcon = QColor(160, 160, 164);
    c.focusRing = QColor(44, 102, 211, 200);

    c.tabTop = c.tabBottom = QColor(40, 40, 42);
    c.tabShade = QColor(34, 34, 36);
    c.tabLine = QColor(22, 22, 24);
    c.tabText = QColor(160, 160, 164);
    c.tabTextActive = QColor(225, 225, 227);
    c.tabActiveBottom = QColor(58, 59, 62);

    c.sidebarTop = c.sidebarBottom = QColor(44, 45, 48);
    c.sidebarHeader = QColor(140, 140, 145);
    c.sidebarText = QColor(223, 223, 225);
    c.sidebarIcon = QColor(160, 161, 166);
    c.sidebarEmboss = QColor(0, 0, 0, 0);
    c.sidebarBorder = QColor(22, 22, 24);
    c.selLineTop = c.selTop = c.selBottom = c.selLineBottom = QColor(44, 102, 211);
    c.selInactiveLineTop = c.selInactiveTop = c.selInactiveBottom = c.selInactiveLineBottom = QColor(70, 70, 74);
    c.sidebarSelText = Qt::white;

    c.listBase = QColor(31, 32, 34);
    c.listAlt = QColor(41, 42, 44);
    c.listText = QColor(223, 223, 225);
    c.listSecondary = QColor(152, 152, 157);
    c.listSel = QColor(44, 102, 211);
    c.listSelInactive = QColor(70, 70, 74);
    c.headerBg = QColor(31, 32, 34);
    c.headerText = QColor(175, 175, 180);
    c.headerSep = QColor(60, 60, 64);
    c.headerLine = QColor(50, 50, 53);
    c.disclosure = QColor(160, 160, 164);
    c.columnLine = QColor(50, 50, 53);
    c.iconSelBg = QColor(255, 255, 255, 30);
    c.labelSel = QColor(44, 102, 211);
    c.labelSelInactive = QColor(70, 70, 74);

    c.pathBg = QColor(40, 40, 42);
    c.pathLine = QColor(22, 22, 24);
    c.statusTop = c.statusBottom = QColor(52, 52, 55);
    c.statusTopInactive = c.statusBottomInactive = QColor(44, 45, 47);
    c.statusHighlight = QColor(56, 56, 59);
    c.statusLine = QColor(22, 22, 24);
    c.statusText = QColor(200, 200, 202);
    c.scopeTop = c.scopeBottom = QColor(44, 45, 48);

    c.scrollTrack = QColor(31, 32, 34);
    c.scrollTrackLine = QColor(31, 32, 34);
    c.scrollThumb = QColor(110, 110, 114);
    c.coverTop = QColor(40, 40, 42);
    c.coverBottom = QColor(24, 24, 26);
    return c;
}

static FinderColors mojaveLightColors()
{
    FinderColors c = lightColors();
    c.mojave = true;
    c.windowHairline = QColor(0, 0, 0, 60);
    c.contentBase = Qt::white;

    c.toolbarTop = QColor(230, 230, 230);
    c.toolbarMid = QColor(222, 222, 222);
    c.toolbarBottom = QColor(212, 212, 212);
    c.toolbarHighlight = QColor(236, 236, 236);
    c.toolbarLine = QColor(176, 176, 176);
    c.toolbarTopInactive = c.toolbarBottomInactive = QColor(246, 246, 246);
    c.toolbarLineInactive = QColor(200, 200, 200);
    c.titleText = QColor(77, 77, 77);
    c.titleTextInactive = QColor(178, 178, 178);

    c.btnBorderTop = QColor(195, 196, 197);
    c.btnBorderBottom = QColor(164, 164, 164);
    c.btnTop = QColor(252, 252, 252);
    c.btnBottom = QColor(243, 243, 243);
    c.btnUnderHighlight = QColor(0, 0, 0, 0);
    c.btnDivider = QColor(218, 218, 218);
    c.btnPressedTop = c.btnPressedBottom = QColor(106, 107, 107);
    c.btnPressedBorder = QColor(96, 96, 96);
    c.btnPressedShade = QColor(0, 0, 0, 0);
    c.glyph = QColor(86, 86, 86);
    c.glyphEmboss = QColor(0, 0, 0, 0);
    c.glyphOn = Qt::white;
    c.glyphOnEmboss = QColor(0, 0, 0, 0);

    c.fieldBorderTop = c.fieldBorderBottom = QColor(200, 200, 200);
    c.fieldFill = Qt::white;
    c.fieldShade = Qt::white;
    c.fieldText = QColor(38, 38, 38);
    c.fieldIcon = QColor(128, 128, 128);
    c.focusRing = QColor(38, 121, 246, 160);

    c.tabTop = c.tabBottom = QColor(186, 186, 186);
    c.tabShade = QColor(176, 176, 176);
    c.tabLine = QColor(160, 160, 160);
    c.tabText = QColor(57, 57, 59);
    c.tabTextActive = QColor(38, 38, 38);
    c.tabActiveBottom = QColor(209, 209, 208);

    c.sidebarTop = c.sidebarBottom = QColor(241, 239, 237);
    c.sidebarHeader = QColor(120, 118, 116);
    c.sidebarText = QColor(38, 38, 38);
    c.sidebarIcon = QColor(114, 112, 110);
    c.sidebarEmboss = QColor(0, 0, 0, 0);
    c.sidebarBorder = QColor(217, 215, 213);
    c.selLineTop = c.selTop = c.selBottom = c.selLineBottom = QColor(18, 104, 224);
    c.selInactiveLineTop = c.selInactiveTop = c.selInactiveBottom = c.selInactiveLineBottom = QColor(212, 210, 208);
    c.sidebarSelText = Qt::white;

    c.listBase = Qt::white;
    c.listAlt = QColor(245, 245, 245);
    c.listText = QColor(38, 38, 38);
    c.listSecondary = QColor(128, 128, 128);
    c.listSel = QColor(18, 104, 224);
    c.listSelInactive = QColor(220, 220, 220);
    c.headerBg = Qt::white;
    c.headerText = QColor(80, 80, 80);
    c.headerSep = QColor(222, 222, 222);
    c.headerLine = QColor(222, 222, 222);
    c.disclosure = QColor(128, 128, 128);
    c.columnLine = QColor(228, 228, 228);
    c.iconSelBg = QColor(0, 0, 0, 24);
    c.labelSel = QColor(18, 104, 224);
    c.labelSelInactive = QColor(212, 212, 212);

    c.pathBg = QColor(246, 246, 246);
    c.pathLine = QColor(222, 222, 222);
    c.statusTop = c.statusBottom = QColor(232, 232, 232);
    c.statusTopInactive = c.statusBottomInactive = QColor(246, 246, 246);
    c.statusHighlight = QColor(236, 236, 236);
    c.statusLine = QColor(196, 196, 196);
    c.statusText = QColor(77, 77, 77);
    c.scopeTop = c.scopeBottom = QColor(241, 239, 237);

    c.scrollTrack = Qt::white;
    c.scrollTrackLine = Qt::white;
    c.scrollThumb = QColor(194, 194, 194);
    return c;
}

static FinderColors colorsFor(bool dark, int design)
{
    if (design == 2)
        return dark ? mojaveColors() : mojaveLightColors();
    if (design == 0)
        return dark ? snowLeopardDark() : snowLeopardLight();
    return dark ? darkColors() : lightColors();
}

static QString designFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Mavernix/Design.conf");
}

static int designFrom(QString v)
{
    v = v.trimmed().toLower();
    if (v.startsWith(QLatin1String("moun")) || v == QLatin1String("ml") || v == QLatin1String("10.8") || v.startsWith(QLatin1String("snow"))
        || v == QLatin1String("10.6") || v == QLatin1String("sl"))
        return 1;
    if (v.startsWith(QLatin1String("moj")) || v == QLatin1String("10.14"))
        return 2;
    if (v.startsWith(QLatin1String("mav")) || v == QLatin1String("10.9"))
        return 1;
    return -1;
}

static bool g_lion = false;

static bool lionFrom(QString v)
{
    v = v.trimmed().toLower();
    return v.startsWith(QLatin1String("moun")) || v == QLatin1String("ml") || v == QLatin1String("10.8") || v.startsWith(QLatin1String("snow"))
        || v == QLatin1String("10.6") || v == QLatin1String("sl");
}

static QString desktopFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mavernix/desktop");
}

static int designFromDesktopName(QString d)
{
    d = d.trimmed().toLower();
    if (d.startsWith(QLatin1String("classic-")))
        d = d.mid(8);
    return d.startsWith(QLatin1String("mojave")) ? 2 : d.startsWith(QLatin1String("sea-lion")) ? 1 : -1;
}

static int desktopDesign()
{
    // Prefer the resolved theme directory so user-made setups like "my-mojave-dark"
    // still match their underlying theme ("mojave-dark").
    const QString dir = Theme::themeDirectory();
    if (!dir.isEmpty()) {
        const int fromTheme = designFromDesktopName(QFileInfo(dir).fileName());
        if (fromTheme >= 0)
            return fromTheme;
    }
    QFile f(desktopFile());
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    return designFromDesktopName(QString::fromUtf8(f.readLine()));
}

static QJsonObject finderShellSettings(bool forceReload = false);

static int desktopIsDark()
{
    const QString dir = Theme::themeDirectory();
    if (!dir.isEmpty()) {
        const QString name = QFileInfo(dir).fileName().toLower();
        if (name.endsWith(QLatin1String("-dark")))
            return 1;
        return 0;
    }
    QFile f(desktopFile());
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    const QString d = QString::fromUtf8(f.readLine()).trimmed().toLower();
    if (d.isEmpty())
        return -1;
    return d.endsWith(QLatin1String("-dark")) ? 1 : 0;
}

static int wantedDesign()
{
    {
        const QSettings s(designFile(), QSettings::IniFormat);
        const QString env = QString::fromLocal8Bit(qgetenv("MAVERNIX_FINDER_DESIGN"));
        const QString own = s.value(QStringLiteral("Apps/finder")).toString();
        const QString file = s.value(QStringLiteral("Design/Finder")).toString();
        g_lion = designFrom(env) >= 0 ? lionFrom(env) : designFrom(own) >= 0 ? lionFrom(own) : lionFrom(file);
    }
    if (qgetenv("MAVERNIX_FINDER_DESIGN") == "0")
        return 0;
    const int env = designFrom(QString::fromLocal8Bit(qgetenv("MAVERNIX_FINDER_DESIGN")));
    if (env >= 0)
        return env;
    const QSettings s(designFile(), QSettings::IniFormat);
    const int own = designFrom(s.value(QStringLiteral("Apps/finder")).toString());
    if (own >= 0)
        return own;
    const int file = designFrom(s.value(QStringLiteral("Design/Finder")).toString());
    if (file >= 0)
        return file;
    const int desk = desktopDesign();
    return desk >= 0 ? desk : 1;
}

bool Theme::mountainLion()
{
    return design() == 1 && g_lion;
}

Theme &Theme::instance()
{
    static Theme *t = new Theme;
    return *t;
}

Theme::Theme()
{
    refreshFont();

    const QString saved = QSettings().value(QStringLiteral("Appearance"), QStringLiteral("auto")).toString();
    m_mode = saved == QLatin1String("light") ? Light : saved == QLatin1String("dark") ? Dark : Auto;

    readGSettings();
    startWatching();
    qApp->installEventFilter(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Theme::reevaluate);
#endif
    const bool dark = m_mode == Dark || (m_mode == Auto && systemPrefersDark());
    m_design = wantedDesign();
    m_colors = colorsFor(dark, m_design);
    watchDesign();
}

static QString finderShellSettingsPath();

void Theme::watchDesign()
{
    if (qEnvironmentVariableIsSet("MAVERNIX_FINDER_DESIGN"))
        return;
    const QString file = designFile();
    const QString dir = QFileInfo(file).absolutePath();
    QDir().mkpath(dir);
    auto *watcher = new QFileSystemWatcher(this);
    watcher->addPath(dir);
    if (QFileInfo::exists(file))
        watcher->addPath(file);
    auto *settle = new QTimer(this);
    settle->setSingleShot(true);
    settle->setInterval(150);
    const QString desk = desktopFile();
    QDir().mkpath(QFileInfo(desk).absolutePath());
    watcher->addPath(QFileInfo(desk).absolutePath());
    if (QFileInfo::exists(desk))
        watcher->addPath(desk);
    const QString shellCfg = finderShellSettingsPath();
    if (!shellCfg.isEmpty()) {
        const QString shellDir = QFileInfo(shellCfg).absolutePath();
        if (QFileInfo(shellDir).isDir())
            watcher->addPath(shellDir);
        if (QFileInfo::exists(shellCfg))
            watcher->addPath(shellCfg);
    }
    auto recheck = [watcher, file, desk, shellCfg, settle] {
        for (const QString &f : {file, desk, shellCfg})
            if (!f.isEmpty() && QFileInfo::exists(f) && !watcher->files().contains(f))
                watcher->addPath(f);
        settle->start();
    };
    connect(watcher, &QFileSystemWatcher::directoryChanged, this, recheck);
    connect(watcher, &QFileSystemWatcher::fileChanged, this, recheck);
    connect(settle, &QTimer::timeout, this, [this] {
        finderShellSettings(true);
        const int d = wantedDesign();
        const bool wantDark = (m_mode == Dark) || (m_mode == Auto && systemPrefersDark());
        const QString prevTheme = QIcon::themeName();
        readGSettings();
        const bool iconsChanged = (QIcon::themeName() != prevTheme);
        if (d == m_design && wantDark == m_colors.dark && !iconsChanged)
            return;
        m_design = d;
        apply(wantDark, true);
    });
}

QFont Theme::font(qreal px, bool bold)
{
    QFont f(instance().m_colors.mojave ? instance().m_sfFamily : instance().m_family);
    f.setPixelSize(qRound(px));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

static QString arrowPicture(const char *name, Qt::ArrowType dir, bool dark)
{
    const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/scroller");
    const QString path = dirPath + QStringLiteral("/%1%2.png").arg(QLatin1String(name), dark ? QStringLiteral("-dark") : QString());
    if (QFileInfo::exists(path))
        return path;
    QDir().mkpath(dirPath);
    QImage img(14, 14, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(220, 220, 220) : QColor(70, 70, 70));
    QPolygonF tri;
    const QPointF c(7, 7);
    const qreal s = 3.5;
    switch (dir) {
    case Qt::UpArrow: tri << QPointF(c.x() - s, c.y() + s * 0.6) << QPointF(c.x() + s, c.y() + s * 0.6) << QPointF(c.x(), c.y() - s * 0.8); break;
    case Qt::DownArrow: tri << QPointF(c.x() - s, c.y() - s * 0.6) << QPointF(c.x() + s, c.y() - s * 0.6) << QPointF(c.x(), c.y() + s * 0.8); break;
    case Qt::LeftArrow: tri << QPointF(c.x() + s * 0.6, c.y() - s) << QPointF(c.x() + s * 0.6, c.y() + s) << QPointF(c.x() - s * 0.8, c.y()); break;
    default: tri << QPointF(c.x() - s * 0.6, c.y() - s) << QPointF(c.x() - s * 0.6, c.y() + s) << QPointF(c.x() + s * 0.8, c.y()); break;
    }
    p.drawPolygon(tri);
    p.end();
    img.save(path);
    return path;
}

static QString snowLeopardScrollBars(bool dark)
{
    const QString track = dark ? QStringLiteral("stop:0 #262626, stop:0.75 #3a3a3a, stop:1 #333333")
                               : QStringLiteral("stop:0 #c5c5c5, stop:0.75 #fdfdfd, stop:1 #f3f3f3");
    const QString glass = dark ? QStringLiteral("stop:0 #585858, stop:0.5 #5c5c5c, stop:0.501 #484848, stop:1 #585858")
                               : QStringLiteral("stop:0 #c7c7c7, stop:0.1 #dbdbdb, stop:0.2 #f5f5f5, stop:0.4 #fafafa, "
                                                "stop:0.49 #f8f8f8, stop:0.5 #e7e7e7, stop:0.8 #fdfdfd, stop:1 #f2f2f2");
    const QString blue = QStringLiteral("stop:0 #c6def9, stop:0.5 #90bff1, stop:0.501 #5697e6, stop:1 #aadeff");
    const QString white = dark ? QStringLiteral("stop:0 #767676, stop:0.5 #5c5c5c, stop:0.501 #484848, stop:1 #585858")
                               : QStringLiteral("stop:0 #ffffff, stop:0.5 #f3f3f3, stop:0.501 #e6e6e6, stop:1 #fefefe");
    QString s;
    for (const bool vert : {true, false}) {
        const QString o = vert ? QStringLiteral("vertical") : QStringLiteral("horizontal");
        const QString across = vert ? QStringLiteral("x1:0,y1:0,x2:1,y2:0") : QStringLiteral("x1:0,y1:0,x2:0,y2:1");
        s += QStringLiteral("QScrollBar:%1{background:qlineargradient(%2,%3);%4:15px;border:none;margin:%5;}")
                 .arg(o, across, track, vert ? QStringLiteral("width") : QStringLiteral("height"),
                      vert ? QStringLiteral("0 0 32px 0") : QStringLiteral("0 32px 0 0"));
        s += QStringLiteral("QScrollBar::handle:%1{background:qlineargradient(%2,%3);border:1px solid #305296;border-radius:6px;"
                            "%4:24px;margin:%5;}")
                 .arg(o, across, blue, vert ? QStringLiteral("min-height") : QStringLiteral("min-width"),
                      vert ? QStringLiteral("1px 1px 1px 2px") : QStringLiteral("2px 1px 1px 1px"));
        s += QStringLiteral("QScrollBar::handle:%1:!active{background:qlineargradient(%2,%3);border:1px solid %4;}")
                 .arg(o, across, white, dark ? QStringLiteral("#141414") : QStringLiteral("#8c8c8c"));
        for (const bool sub : {true, false}) {
            const QString part = sub ? QStringLiteral("sub-line") : QStringLiteral("add-line");
            s += QStringLiteral("QScrollBar::%1:%2{background:qlineargradient(%3,%4);subcontrol-origin:margin;"
                                "subcontrol-position:%5;%6:16px;%7:%8px;border:none;border-%9:1px solid %10;}")
                     .arg(part, o, across, glass, vert ? QStringLiteral("bottom") : QStringLiteral("right"),
                          vert ? QStringLiteral("height") : QStringLiteral("width"), vert ? QStringLiteral("bottom") : QStringLiteral("right"),
                          QString::number(sub ? 16 : 0), vert ? QStringLiteral("top") : QStringLiteral("left"),
                          dark ? QStringLiteral("#111111") : QStringLiteral("#a8a8a8"));
        }
        s += QStringLiteral("QScrollBar::sub-line:%1:pressed,QScrollBar::add-line:%1:pressed{background:%2;}")
                 .arg(o, dark ? QStringLiteral("#2a2a2a") : QStringLiteral("#bdbdbd"));
    }
    s += QStringLiteral("QScrollBar::up-arrow:vertical{image:url(%1);width:14px;height:14px;}"
                        "QScrollBar::down-arrow:vertical{image:url(%2);width:14px;height:14px;}"
                        "QScrollBar::left-arrow:horizontal{image:url(%3);width:14px;height:14px;}"
                        "QScrollBar::right-arrow:horizontal{image:url(%4);width:14px;height:14px;}"
                        "QScrollBar::add-page,QScrollBar::sub-page{background:none;}")
             .arg(arrowPicture("up", Qt::UpArrow, dark), arrowPicture("down", Qt::DownArrow, dark),
                  arrowPicture("left", Qt::LeftArrow, dark), arrowPicture("right", Qt::RightArrow, dark));
    return s;
}

static bool finderTransientScrollBars()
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

QString Theme::styleSheet()
{
    const FinderColors &k = c();
    if (finderTransientScrollBars()) {
        const QString thumbHover = k.dark ? QStringLiteral("rgba(255,255,255,0.48)") : QStringLiteral("rgba(0,0,0,0.42)");
        const QString thumbPress = k.dark ? QStringLiteral("rgba(255,255,255,0.65)") : QStringLiteral("rgba(0,0,0,0.58)");
        return QStringLiteral(
                   "QScrollBar:vertical{background:transparent;width:9px;margin:0;border:none;}"
                   "QScrollBar:horizontal{background:transparent;height:9px;margin:0;border:none;}"
                   "QScrollBar::handle:vertical{background:transparent;min-height:28px;border-radius:3px;margin:2px;}"
                   "QScrollBar::handle:horizontal{background:transparent;min-width:28px;border-radius:3px;margin:2px;}"
                   "QScrollBar::handle:vertical:hover,QScrollBar::handle:horizontal:hover{background:%1;}"
                   "QScrollBar::handle:vertical:pressed,QScrollBar::handle:horizontal:pressed{background:%2;}"
                   "QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;border:none;background:none;}"
                   "QScrollBar::add-page,QScrollBar::sub-page{background:none;}")
            .arg(thumbHover, thumbPress);
    }
    if (k.snowLeopard)
        return snowLeopardScrollBars(k.dark);
    return QStringLiteral(
               "QScrollBar:vertical{background:%1;width:15px;margin:0;border:none;border-left:1px solid %2;}"
               "QScrollBar:horizontal{background:%1;height:15px;margin:0;border:none;border-top:1px solid %2;}"
               "QScrollBar::handle:vertical{background:%3;min-height:28px;border-radius:4px;margin:3px 3px 3px 3px;}"
               "QScrollBar::handle:horizontal{background:%3;min-width:28px;border-radius:4px;margin:3px 3px 3px 3px;}"
               "QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;border:none;background:none;}"
               "QScrollBar::add-page,QScrollBar::sub-page{background:none;}")
        .arg(k.scrollTrack.name(), k.scrollTrackLine.name(), k.scrollThumb.name());
}

void Theme::setMode(Mode m, bool persist)
{
    m_mode = m;
    if (persist)
        QSettings().setValue(QStringLiteral("Appearance"),
                         m == Light ? QStringLiteral("light") : m == Dark ? QStringLiteral("dark") : QStringLiteral("auto"));
    reevaluate();
}

bool Theme::refreshFont()
{
    const QString oldFamily = m_family;
    const QString oldSf = m_sfFamily;
    const QStringList families = QFontDatabase().families();
    QString sysFont;
    {
        QFile plain(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/mavernix/plain.json"));
        if (plain.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(plain.readAll()).object();
            sysFont = root.value(QStringLiteral("fonts")).toObject().value(QStringLiteral("family")).toString().trimmed();
        }
        if (sysFont.isEmpty()) {
            const QString cfgPath = finderShellSettingsPath();
            QFile cfg(cfgPath);
            if (!cfgPath.isEmpty() && cfg.open(QIODevice::ReadOnly)) {
                const QJsonObject root = QJsonDocument::fromJson(cfg.readAll()).object();
                sysFont = root.value(QStringLiteral("theme")).toObject()
                              .value(QStringLiteral("fonts")).toObject()
                              .value(QStringLiteral("interface")).toObject()
                              .value(QStringLiteral("family")).toString().trimmed();
            }
        }
    }
    m_family.clear();
    m_sfFamily.clear();
    if (!sysFont.isEmpty()) {
        m_family = sysFont;
        m_sfFamily = sysFont;
    } else {
        const QStringList preferred = {QStringLiteral("Lucida Grande"), QStringLiteral("LucidaGrande"),
                                       QStringLiteral("Lucida Sans Unicode"), QStringLiteral("Lucida Sans")};
        for (const QString &f : preferred) {
            if (families.contains(f, Qt::CaseInsensitive)) {
                m_family = f;
                break;
            }
        }
        if (m_family.isEmpty())
            m_family = QApplication::font().family();
        for (const QString &f : {QStringLiteral(".SF NS Text"), QStringLiteral("SF Pro Text"), QStringLiteral("SF Pro"), QStringLiteral("San Francisco"),
                                 QStringLiteral("Inter"), QStringLiteral("Helvetica Neue"), QStringLiteral("Nimbus Sans")})
            if (m_sfFamily.isEmpty() && families.contains(f, Qt::CaseInsensitive))
                m_sfFamily = f;
        if (m_sfFamily.isEmpty())
            m_sfFamily = m_family;
    }
    return oldFamily != m_family || oldSf != m_sfFamily;
}

void Theme::reevaluate()
{
    const bool fontChanged = refreshFont();
    const bool dark = m_mode == Dark || (m_mode == Auto && systemPrefersDark());
    apply(dark, fontChanged);
}

void Theme::apply(bool dark, bool force)
{
    if (dark == m_colors.dark && !force)
        return;
    m_applying = true;
    m_colors = colorsFor(dark, m_design);
    for (QWidget *w : QApplication::allWidgets())
        if (auto *menu = qobject_cast<QMenu *>(w))
            menu->setStyleSheet(menuStyleSheet());
    emit changed();
    m_applying = false;
}

bool Theme::systemPrefersDark() const
{
    const QByteArray env = qgetenv("MAVERNIX_APPEARANCE").toLower();
    if (env == "dark")
        return true;
    if (env == "light")
        return false;
    const int deskDark = desktopIsDark();
    if (deskDark >= 0)
        return deskDark == 1;
    if (m_colorScheme == QLatin1String("prefer-dark") || m_gtkTheme.contains(QLatin1String("dark"), Qt::CaseInsensitive))
        return true;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const Qt::ColorScheme cs = QGuiApplication::styleHints()->colorScheme();
    if (cs != Qt::ColorScheme::Unknown)
        return cs == Qt::ColorScheme::Dark;
#endif
    if (m_colorScheme == QLatin1String("prefer-light"))
        return false;
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
}

static QString unquote(QString v)
{
    v = v.trimmed();
    if (v.size() >= 2 && (v.startsWith(QLatin1Char('\'')) || v.startsWith(QLatin1Char('"'))))
        v = v.mid(1, v.size() - 2);
    return v;
}

static QJsonObject finderShellSettings(bool forceReload);

static QString shellSettingsIconTheme()
{
    const QJsonObject root = finderShellSettings();
    return root.value(QStringLiteral("theme")).toObject()
        .value(QStringLiteral("icons")).toObject()
        .value(QStringLiteral("theme")).toString().trimmed();
}

static bool iconThemeExists(const QString &name)
{
    for (const QString &dir : QIcon::themeSearchPaths())
        if (QFileInfo::exists(dir + QLatin1Char('/') + name + QStringLiteral("/index.theme")))
            return true;
    return false;
}

static void adoptIconTheme(const QString &name)
{
    QStringList paths;
    for (const QString &existing : QIcon::themeSearchPaths()) {
        // Drop stale icon paths from previously active Mavernix themes so a
        // dark-mode theme switched to light cannot bleed through.
        if (existing.contains(QLatin1String("/mavernix/themes/")) && existing.endsWith(QLatin1String("/share/icons")))
            continue;
        paths.append(existing);
    }
    QStringList extra = {QDir::homePath() + QStringLiteral("/.icons")};
    const QString themeDir = Theme::themeDirectory();
    if (!themeDir.isEmpty())
        extra.prepend(themeDir + QStringLiteral("/share/icons"));
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        extra << d + QStringLiteral("/icons");
    for (int i = extra.size() - 1; i >= 0; --i)
        if (!paths.contains(extra[i]) && QFileInfo(extra[i]).isDir())
            paths.prepend(extra[i]);
    if (paths != QIcon::themeSearchPaths())
        QIcon::setThemeSearchPaths(paths);
    if (!name.isEmpty() && name != QIcon::themeName() && iconThemeExists(name))
        QIcon::setThemeName(name);
}

static QString gtkSettingsIconTheme()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/gtk-3.0/settings.ini"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QLatin1String("gtk-icon-theme-name")))
            return line.section(QLatin1Char('='), 1).trimmed().remove(QLatin1Char('"'));
    }
    return QString();
}

void Theme::readGSettings()
{
    const QString shellIcons = shellSettingsIconTheme();
    const QString gs = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (gs.isEmpty()) {
        adoptIconTheme(!shellIcons.isEmpty() ? shellIcons : gtkSettingsIconTheme());
        return;
    }
    auto get = [&](const QString &key) {
        QProcess p;
        p.start(gs, {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"), key});
        if (!p.waitForFinished(1500) || p.exitCode() != 0)
            return QString();
        return unquote(QString::fromUtf8(p.readAllStandardOutput()));
    };
    m_colorScheme = get(QStringLiteral("color-scheme"));
    m_gtkTheme = get(QStringLiteral("gtk-theme"));
    QString icons = shellIcons;
    if (icons.isEmpty())
        icons = get(QStringLiteral("icon-theme"));
    if (icons.isEmpty())
        icons = gtkSettingsIconTheme();
    adoptIconTheme(icons);
}

void Theme::startWatching()
{
    const QString gs = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (gs.isEmpty())
        return;
    m_monitor = new QProcess(this);
    connect(m_monitor, &QProcess::readyReadStandardOutput, this, [this] {
        bool iconsChanged = false;
        while (m_monitor->canReadLine()) {
            const QString line = QString::fromUtf8(m_monitor->readLine()).trimmed();
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon < 0)
                continue;
            const QString key = line.left(colon).trimmed();
            const QString value = unquote(line.mid(colon + 1));
            if (key == QLatin1String("color-scheme"))
                m_colorScheme = value;
            else if (key == QLatin1String("gtk-theme"))
                m_gtkTheme = value;
            else if (key == QLatin1String("icon-theme")) {
                adoptIconTheme(value);
                iconsChanged = true;
            }
        }
        const bool wasDark = m_colors.dark;
        reevaluate();
        if (iconsChanged && wasDark == m_colors.dark)
            emit changed();
    });
    connect(qApp, &QCoreApplication::aboutToQuit, m_monitor, [this] {
        m_monitor->kill();
        m_monitor->waitForFinished(500);
    });
    m_monitor->start(gs, {QStringLiteral("monitor"), QStringLiteral("org.gnome.desktop.interface")});
}

static bool s_translucentMenus = true;
static int s_listTextPx = 0;

void Theme::setTranslucentMenus(bool on)
{
    s_translucentMenus = on;
}

int Theme::listTextPx()
{
    if (s_listTextPx == 0)
        s_listTextPx = qBound(10, QSettings().value(QStringLiteral("View/TextSize"), 12).toInt(), 18);
    return s_listTextPx;
}

void Theme::setListTextPx(int px)
{
    s_listTextPx = qBound(10, px, 18);
    QSettings().setValue(QStringLiteral("View/TextSize"), s_listTextPx);
}

QString Theme::menuStyleSheet()
{
    const bool d = dark();
    const bool moj = mojave();
    const int radius = s_translucentMenus ? 5 : 0;
    const QString selBg = moj
        ? (d ? QStringLiteral("#1f5fc3") : QStringLiteral("#1268e0"))
        : QStringLiteral("qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #6492f4,stop:1 #2d63ec)");
    return QStringLiteral(
               "QMenu{background:%1;border:1px solid %2;border-radius:%3px;padding:4px 0px;color:%4;"
               "font-family:'%5';font-size:14px;}"
               "QMenu::item{padding:2px 24px 2px 21px;background:transparent;border:none;}"
               "QMenu::item:selected{background:%8;color:white;}"
               "QMenu::item:disabled{color:%6;}"
               "QMenu::item:disabled:selected{background:transparent;color:%6;}"
               "QMenu::separator{height:1px;background:%7;margin:5px 1px;}"
               "QMenu::indicator{width:14px;height:14px;left:4px;}"
               "QMenu::icon{padding-left:3px;}"
               "QMenu::right-arrow{width:8px;height:8px;right:8px;}")
        .arg(d ? QStringLiteral("rgba(42,42,44,245)") : QStringLiteral("rgba(255,255,255,246)"),
             d ? QStringLiteral("rgba(0,0,0,200)") : QStringLiteral("rgba(0,0,0,60)"), QString::number(radius),
             d ? QStringLiteral("#e8e8e8") : QStringLiteral("#000000"), instance().m_family,
             d ? QStringLiteral("#7a7a7a") : QStringLiteral("#a8a8a8"),
             d ? QStringLiteral("#535355") : QStringLiteral("#e3e3e3"), selBg);
}

QString Theme::menuBarStyleSheet(bool roundedTop)
{
    const bool d = dark();
    const bool moj = mojave();
    const QString selBg = moj
        ? (d ? QStringLiteral("#1f5fc3") : QStringLiteral("#1268e0"))
        : QStringLiteral("qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #6492f4,stop:1 #2d63ec)");
    return QStringLiteral(
               "QMenuBar{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %1,stop:1 %2);border-bottom:1px solid %3;"
               "border-top-left-radius:%5px;border-top-right-radius:%5px;color:%4;font-family:'%6';font-size:14px;"
               "padding:0px 8px;min-height:21px;}"
               "QMenuBar::item{padding:2px 10px;background:transparent;}"
               "QMenuBar::item:selected,QMenuBar::item:pressed{background:%7;color:white;}")
        .arg(d ? QStringLiteral("#3c3c3e") : QStringLiteral("#f9f9f9"), d ? QStringLiteral("#2c2c2e") : QStringLiteral("#e3e3e3"),
             d ? QStringLiteral("#151515") : QStringLiteral("#b4b4b4"), d ? QStringLiteral("#e8e8e8") : QStringLiteral("#000000"),
             QString::number(roundedTop ? 5 : 0), instance().m_family, selBg);
}

bool Theme::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Polish) {
        if (auto *menu = qobject_cast<QMenu *>(o)) {
            if (s_translucentMenus && !menu->testAttribute(Qt::WA_WState_Created))
                menu->setAttribute(Qt::WA_TranslucentBackground);
            const QString sheet = menuStyleSheet();
            if (menu->styleSheet() != sheet)
                menu->setStyleSheet(sheet);
        }
    }
    if (o == qApp && e->type() == QEvent::ApplicationPaletteChange && !m_applying && m_mode == Auto)
        reevaluate();
    return QObject::eventFilter(o, e);
}

static QString finderShellSettingsPath()
{
    QString cfgPath = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    if (cfgPath.isEmpty()) {
        const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (!runtimeDir.isEmpty())
            cfgPath = runtimeDir + QStringLiteral("/mavernix/shell.json");
    }
    return cfgPath;
}

static QJsonObject finderShellSettings(bool forceReload)
{
    static QString cachedPath;
    static QJsonObject cachedObj;
    static qint64 cachedMtime = -1;
    static qint64 cachedSize = -1;
    static QElapsedTimer lastStat;
    const QString cfgPath = finderShellSettingsPath();
    if (cfgPath.isEmpty())
        return {};
    if (!forceReload && cfgPath == cachedPath && lastStat.isValid() && lastStat.elapsed() < 500)
        return cachedObj;
    lastStat.restart();
    const QFileInfo fi(cfgPath);
    if (!fi.exists()) {
        cachedPath = cfgPath;
        cachedMtime = -1;
        cachedSize = -1;
        cachedObj = {};
        return cachedObj;
    }
    const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
    const qint64 sz = fi.size();
    if (cfgPath == cachedPath && mtime == cachedMtime && sz == cachedSize)
        return cachedObj;
    QFile f(cfgPath);
    if (!f.open(QIODevice::ReadOnly))
        return cachedObj;
    cachedPath = cfgPath;
    cachedMtime = mtime;
    cachedSize = sz;
    cachedObj = QJsonDocument::fromJson(f.readAll()).object();
    return cachedObj;
}

QString Theme::themeDirectory()
{
    const QString dir = finderShellSettings().value(QStringLiteral("theme_directory")).toString();
    if (!dir.isEmpty())
        return dir;
    QFile f(desktopFile());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QString desk = QString::fromUtf8(f.readLine()).trimmed();
    if (desk.isEmpty() || desk == QLatin1String("plain"))
        return {};
    const QString candidate = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/mavernix/themes/") + desk;
    return QFileInfo(candidate).isDir() ? candidate : QString();
}

bool Theme::plain()
{
    const QJsonObject root = finderShellSettings();
    const QString name = root.value(QStringLiteral("config")).toObject().value(QStringLiteral("theme")).toString();
    if (name == QLatin1String("plain"))
        return true;
    const QString dir = root.value(QStringLiteral("theme_directory")).toString();
    if (!dir.isEmpty())
        return dir.endsWith(QLatin1String("/plain"));
    const QString fallback = themeDirectory();
    return fallback.isEmpty() || fallback.endsWith(QLatin1String("/plain"));
}

QString Theme::assetPath(const QString &relative)
{
    if (plain())
        return QString();
    const QString dir = themeDirectory();
    if (dir.isEmpty())
        return QString();
    static QString cachedDir;
    static QHash<QString, QString> cache;
    if (dir != cachedDir) {
        cachedDir = dir;
        cache.clear();
    }
    auto it = cache.constFind(relative);
    if (it != cache.constEnd())
        return *it;
    const QString p = dir + QStringLiteral("/app-assets/") + relative;
    const QString found = QFile::exists(p) ? p : QString();
    cache.insert(relative, found);
    return found;
}

QString Theme::appDisplayName(const QString &appId, const QString &plainFallback)
{
    const auto lookup = [&appId](const QJsonObject &names) -> QString {
        for (const QString &key : {appId, appId + QStringLiteral(".desktop")}) {
            const QString val = names.value(key).toString().trimmed();
            if (!val.isEmpty())
                return val;
        }
        return {};
    };
    const QJsonObject shell = finderShellSettings();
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

bool Theme::isActive(const QWidget *w)
{
    if (!w)
        return false;
    const QWidget *win = w->window();
    if (!win)
        return false;
    if (win->isActiveWindow())
        return true;
    const QWindow *wh = win->windowHandle();
    return wh && wh->property("_mavernix_moving").toBool();
}

bool Theme::startSystemMove(QWidget *w)
{
    if (!w || !w->window() || !w->window()->windowHandle())
        return false;
    QWindow *win = w->window()->windowHandle();
    win->setProperty("_mavernix_moving", true);
    if (!win->startSystemMove()) {
        win->setProperty("_mavernix_moving", false);
        return false;
    }
    return true;
}
