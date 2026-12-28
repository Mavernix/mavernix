#include "AquaTheme.h"
#include "AquaStyle.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QTimer>
#include <QFontDatabase>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleHints>
#include <QWidget>
#include <QWindow>

namespace Aqua {
static QJsonObject shellSettingsObject(bool forceReload = false);

static QString aquaShellSettingsPath()
{
    QString cfgPath = qEnvironmentVariable("DESKTOP_SHELL_SETTINGS");
    if (cfgPath.isEmpty()) {
        const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (!runtimeDir.isEmpty())
            cfgPath = runtimeDir + QStringLiteral("/mavernix/shell.json");
    }
    return cfgPath;
}

static QColor g(int v, int a = 255) { return QColor(v, v, v, a); }

static Colors lightColors()
{
    Colors c;
    c.dark = false;
    c.window = g(237);
    c.hairline = QColor(0, 0, 0, 110);

    c.barHighlight = g(226);
    c.barTop = g(208);
    c.barBottom = g(167);
    c.barLine = g(81);
    c.barHighlightInactive = g(240);
    c.barTopInactive = g(233);
    c.barBottomInactive = g(208);
    c.barLineInactive = g(135);
    c.titleText = g(10);
    c.titleTextInactive = g(140);
    c.titleShadow = QColor(255, 255, 255, 170);
    c.toolLabel = g(20);
    c.toolLabelShadow = QColor(255, 255, 255, 150);
    c.toolLabelDisabled = g(130);

    c.bottomLine = g(81);
    c.bottomHighlight = g(220);
    c.bottomTop = g(196);
    c.bottomBottom = g(152);
    c.bottomLineInactive = g(135);
    c.bottomTopInactive = g(234);
    c.bottomBottomInactive = g(212);
    c.bottomText = g(26);

    c.text = Qt::black;
    c.secondaryText = g(110);
    c.disabledText = g(150);
    c.emboss = QColor(255, 255, 255, 160);

    c.ctrlBorderTop = g(150);
    c.ctrlBorderBottom = g(110);
    c.ctrlTop = g(255);
    c.ctrlMidTop = g(243);
    c.ctrlMidBottom = g(230);
    c.ctrlBottom = g(254);
    c.ctrlText = Qt::black;
    c.ctrlPressedTop = g(210);
    c.ctrlPressedMidTop = g(196);
    c.ctrlPressedMidBottom = g(180);
    c.ctrlPressedBottom = g(222);
    c.ctrlDisabledText = g(150);

    c.blueBorder = QColor(48, 82, 150);
    c.blueTop = QColor(198, 222, 249);
    c.blueMidTop = QColor(144, 191, 241);
    c.blueMidBottom = QColor(86, 151, 230);
    c.blueBottom = QColor(170, 222, 255);
    c.bluePressedTop = QColor(150, 182, 226);
    c.bluePressedMidTop = QColor(94, 140, 210);
    c.bluePressedMidBottom = QColor(40, 98, 196);
    c.bluePressedBottom = QColor(110, 170, 236);

    c.texBorder = g(88);
    c.texTop = g(248);
    c.texBottom = g(208);
    c.texPressedTop = g(150);
    c.texPressedBottom = g(178);
    c.texGlyph = g(52);
    c.texGlyphShadow = QColor(255, 255, 255, 150);

    c.fieldBg = Qt::white;
    c.fieldBorderTop = g(140);
    c.fieldBorderSide = g(178);
    c.fieldBorderBottom = g(196);
    c.fieldInnerShadow = g(228);
    c.fieldText = Qt::black;
    c.placeholder = g(128);
    c.focusRing = QColor(84, 145, 222, 190);

    c.listBase = Qt::white;
    c.listAlt = QColor(237, 243, 254);
    c.listText = Qt::black;
    c.listSel = QColor(56, 117, 215);
    c.listSelInactive = g(212);
    c.listSelText = Qt::white;
    c.listSelTextInactive = Qt::black;
    c.grid = g(217);
    c.headerTop = g(255);
    c.headerBottom = g(232);
    c.headerLine = g(178);
    c.headerSep = g(196);
    c.headerText = Qt::black;
    c.headerSortTop = QColor(200, 222, 246);
    c.headerSortBottom = QColor(142, 184, 234);

    c.sideBg = QColor(214, 221, 229);
    c.sideBgInactive = g(232);
    c.sideHeader = QColor(98, 112, 130);
    c.sideHeaderShadow = QColor(255, 255, 255, 170);
    c.sideText = Qt::black;
    c.sideBorder = g(158);
    c.sideSelLine = QColor(69, 128, 200);
    c.sideSelTop = QColor(92, 147, 214);
    c.sideSelBottom = QColor(22, 83, 170);
    c.sideSelLineU = QColor(145, 160, 192);
    c.sideSelTopU = QColor(162, 177, 207);
    c.sideSelBottomU = QColor(116, 135, 173);
    c.sideSelLineI = g(151);
    c.sideSelTopI = g(180);
    c.sideSelBottomI = g(138);

    c.trackTop = g(197);
    c.trackBottom = g(253);
    c.trackEdge = g(160);
    c.arrowGlyph = g(30);

    c.menuBg = QColor(255, 255, 255, 242);
    c.menuBorder = QColor(0, 0, 0, 55);
    c.menuText = Qt::black;
    c.menuDisabled = g(160);
    c.menuSep = g(225);
    c.menuSelTop = QColor(99, 149, 243);
    c.menuSelBottom = QColor(30, 91, 235);

    c.groupFill = QColor(0, 0, 0, 14);
    c.groupBorder = QColor(0, 0, 0, 46);
    c.groupTopShade = QColor(0, 0, 0, 20);
    return c;
}

static Colors darkColors()
{
    Colors c;
    c.dark = true;
    c.window = g(46);
    c.hairline = QColor(0, 0, 0, 220);

    c.barHighlight = g(104);
    c.barTop = g(80);
    c.barBottom = g(42);
    c.barLine = g(16);
    c.barHighlightInactive = g(82);
    c.barTopInactive = g(64);
    c.barBottomInactive = g(46);
    c.barLineInactive = g(22);
    c.titleText = g(214);
    c.titleTextInactive = g(120);
    c.titleShadow = QColor(0, 0, 0, 160);
    c.toolLabel = g(222);
    c.toolLabelShadow = QColor(0, 0, 0, 150);
    c.toolLabelDisabled = g(110);

    c.bottomLine = g(16);
    c.bottomHighlight = g(84);
    c.bottomTop = g(66);
    c.bottomBottom = g(42);
    c.bottomLineInactive = g(22);
    c.bottomTopInactive = g(56);
    c.bottomBottomInactive = g(44);
    c.bottomText = g(208);

    c.text = g(228);
    c.secondaryText = g(150);
    c.disabledText = g(105);
    c.emboss = QColor(0, 0, 0, 140);

    c.ctrlBorderTop = g(24);
    c.ctrlBorderBottom = g(14);
    c.ctrlTop = g(118);
    c.ctrlMidTop = g(92);
    c.ctrlMidBottom = g(72);
    c.ctrlBottom = g(88);
    c.ctrlText = g(234);
    c.ctrlPressedTop = g(78);
    c.ctrlPressedMidTop = g(62);
    c.ctrlPressedMidBottom = g(50);
    c.ctrlPressedBottom = g(64);
    c.ctrlDisabledText = g(110);

    c.blueBorder = QColor(14, 40, 92);
    c.blueTop = QColor(140, 180, 232);
    c.blueMidTop = QColor(84, 138, 214);
    c.blueMidBottom = QColor(36, 92, 186);
    c.blueBottom = QColor(96, 156, 226);
    c.bluePressedTop = QColor(100, 138, 196);
    c.bluePressedMidTop = QColor(56, 100, 172);
    c.bluePressedMidBottom = QColor(22, 66, 150);
    c.bluePressedBottom = QColor(64, 116, 190);

    c.texBorder = g(18);
    c.texTop = g(108);
    c.texBottom = g(70);
    c.texPressedTop = g(44);
    c.texPressedBottom = g(60);
    c.texGlyph = g(228);
    c.texGlyphShadow = QColor(0, 0, 0, 150);

    c.fieldBg = g(34);
    c.fieldBorderTop = g(14);
    c.fieldBorderSide = g(20);
    c.fieldBorderBottom = g(26);
    c.fieldInnerShadow = g(28);
    c.fieldText = g(232);
    c.placeholder = g(115);
    c.focusRing = QColor(84, 145, 222, 190);

    c.listBase = g(38);
    c.listAlt = QColor(44, 45, 48);
    c.listText = g(226);
    c.listSel = QColor(45, 100, 196);
    c.listSelInactive = g(74);
    c.listSelText = Qt::white;
    c.listSelTextInactive = g(232);
    c.grid = g(56);
    c.headerTop = g(70);
    c.headerBottom = g(52);
    c.headerLine = g(20);
    c.headerSep = g(30);
    c.headerText = g(216);
    c.headerSortTop = QColor(76, 116, 176);
    c.headerSortBottom = QColor(40, 80, 148);

    c.sideBg = QColor(36, 38, 42);
    c.sideBgInactive = g(40);
    c.sideHeader = QColor(140, 148, 160);
    c.sideHeaderShadow = QColor(0, 0, 0, 150);
    c.sideText = g(220);
    c.sideBorder = g(16);
    c.sideSelLine = QColor(84, 150, 222);
    c.sideSelTop = QColor(66, 132, 210);
    c.sideSelBottom = QColor(30, 88, 170);
    c.sideSelLineU = QColor(96, 112, 140);
    c.sideSelTopU = QColor(80, 96, 124);
    c.sideSelBottomU = QColor(58, 72, 98);
    c.sideSelLineI = g(92);
    c.sideSelTopI = g(80);
    c.sideSelBottomI = g(60);

    c.trackTop = g(30);
    c.trackBottom = g(44);
    c.trackEdge = g(18);
    c.arrowGlyph = g(220);

    c.menuBg = QColor(42, 42, 44, 245);
    c.menuBorder = QColor(0, 0, 0, 200);
    c.menuText = g(232);
    c.menuDisabled = g(122);
    c.menuSep = g(83);
    c.menuSelTop = QColor(99, 149, 243);
    c.menuSelBottom = QColor(30, 91, 235);

    c.groupFill = QColor(0, 0, 0, 50);
    c.groupBorder = QColor(0, 0, 0, 120);
    c.groupTopShade = QColor(0, 0, 0, 60);
    return c;
}

static Colors mavericksLight()
{
    Colors c = lightColors();
    c.mavericks = true;
    c.barHighlight = g(240);
    c.barTop = g(232);
    c.barBottom = g(180);
    c.barLine = g(106);
    c.barHighlightInactive = g(250);
    c.barTopInactive = g(246);
    c.barBottomInactive = g(221);
    c.barLineInactive = g(158);
    c.titleText = g(48);
    c.titleTextInactive = g(165);
    c.titleShadow = QColor(255, 255, 255, 150);
    c.toolLabel = g(52);

    c.bottomLine = g(130);
    c.bottomHighlight = g(226);
    c.bottomTop = g(214);
    c.bottomBottom = g(176);
    c.bottomLineInactive = g(158);
    c.bottomTopInactive = g(240);
    c.bottomBottomInactive = g(220);
    c.bottomText = g(48);

    c.ctrlBorderTop = g(160);
    c.ctrlBorderBottom = g(118);
    c.ctrlTop = g(255);
    c.ctrlMidTop = g(246);
    c.ctrlMidBottom = g(236);
    c.ctrlBottom = g(242);
    c.ctrlPressedTop = g(226);
    c.ctrlPressedMidTop = g(216);
    c.ctrlPressedMidBottom = g(206);
    c.ctrlPressedBottom = g(214);

    c.blueBorder = QColor(86, 110, 150);
    c.blueTop = QColor(207, 232, 254);
    c.blueMidTop = QColor(186, 217, 245);
    c.blueMidBottom = QColor(134, 196, 246);
    c.blueBottom = QColor(206, 240, 250);
    c.bluePressedTop = QColor(150, 190, 236);
    c.bluePressedMidTop = QColor(120, 170, 228);
    c.bluePressedMidBottom = QColor(80, 146, 226);
    c.bluePressedBottom = QColor(150, 206, 244);

    c.texBorder = g(118);
    c.texTop = g(247);
    c.texBottom = g(189);
    c.texPressedTop = g(107);
    c.texPressedBottom = g(150);
    c.texGlyph = g(28);

    c.fieldBorderTop = g(162);
    c.fieldBorderSide = g(170);
    c.fieldBorderBottom = g(214);
    c.fieldInnerShadow = g(232);

    c.listAlt = QColor(243, 246, 250);
    c.headerTop = g(255);
    c.headerBottom = g(236);
    c.headerLine = g(212);
    c.headerSep = g(222);
    c.headerSortTop = QColor(189, 217, 242);
    c.headerSortBottom = QColor(143, 194, 240);

    c.sideBg = QColor(232, 236, 241);
    c.sideBgInactive = g(240);
    c.sideHeader = QColor(113, 125, 140);
    c.sideHeaderShadow = QColor(255, 255, 255, 150);
    c.sideBorder = g(183);
    c.sideSelLine = QColor(93, 165, 224);
    c.sideSelTop = QColor(110, 184, 236);
    c.sideSelBottom = QColor(57, 137, 212);
    c.sideSelLineU = g(180);
    c.sideSelTopU = g(192);
    c.sideSelBottomU = g(160);
    c.sideSelLineI = g(180);
    c.sideSelTopI = g(192);
    c.sideSelBottomI = g(160);

    c.trackTop = g(250);
    c.trackBottom = g(250);
    c.trackEdge = g(234);

    c.groupFill = QColor(0, 0, 0, 20);
    c.groupBorder = QColor(0, 0, 0, 70);
    c.groupTopShade = QColor(0, 0, 0, 26);
    return c;
}

static Colors mavericksDark()
{
    Colors c = darkColors();
    c.mavericks = true;
    c.trackTop = g(40);
    c.trackBottom = g(40);
    c.trackEdge = g(30);
    return c;
}

static Colors mojaveColors()
{
    Colors c = darkColors();
    c.mavericks = true;
    c.mojave = true;
    c.window = QColor(50, 50, 52);
    c.hairline = QColor(0, 0, 0, 230);

    c.barHighlight = QColor(72, 72, 75);
    c.barTop = QColor(64, 64, 67);
    c.barBottom = QColor(56, 56, 59);
    c.barLine = QColor(22, 22, 24);
    c.barHighlightInactive = QColor(48, 49, 51);
    c.barTopInactive = QColor(44, 45, 47);
    c.barBottomInactive = QColor(44, 45, 47);
    c.barLineInactive = QColor(22, 22, 24);
    c.titleText = QColor(193, 193, 195);
    c.titleTextInactive = QColor(120, 120, 122);
    c.titleShadow = QColor(0, 0, 0, 0);
    c.toolLabel = QColor(214, 214, 216);
    c.toolLabelShadow = QColor(0, 0, 0, 0);
    c.toolLabelDisabled = QColor(110, 110, 112);

    c.bottomLine = QColor(22, 22, 24);
    c.bottomHighlight = QColor(56, 56, 59);
    c.bottomTop = QColor(52, 52, 55);
    c.bottomBottom = QColor(52, 52, 55);
    c.bottomLineInactive = QColor(22, 22, 24);
    c.bottomTopInactive = QColor(44, 45, 47);
    c.bottomBottomInactive = QColor(44, 45, 47);
    c.bottomText = QColor(200, 200, 202);

    c.text = QColor(223, 223, 225);
    c.secondaryText = QColor(152, 152, 157);
    c.disabledText = QColor(100, 100, 104);
    c.emboss = QColor(0, 0, 0, 0);

    c.ctrlBorderTop = QColor(120, 120, 124);
    c.ctrlBorderBottom = QColor(96, 96, 100);
    c.ctrlTop = c.ctrlMidTop = c.ctrlMidBottom = c.ctrlBottom = QColor(106, 107, 109);
    c.ctrlText = QColor(230, 230, 232);
    c.ctrlPressedTop = c.ctrlPressedMidTop = c.ctrlPressedMidBottom = c.ctrlPressedBottom = QColor(130, 130, 134);
    c.ctrlDisabledText = QColor(110, 110, 114);

    c.blueBorder = QColor(40, 110, 230);
    c.blueTop = c.blueMidTop = c.blueMidBottom = c.blueBottom = QColor(44, 102, 211);
    c.bluePressedTop = c.bluePressedMidTop = c.bluePressedMidBottom = c.bluePressedBottom = QColor(30, 84, 186);

    c.texBorder = QColor(0, 0, 0, 0);
    c.texTop = c.texBottom = QColor(106, 107, 109);
    c.texPressedTop = c.texPressedBottom = QColor(132, 132, 136);
    c.texGlyph = QColor(253, 254, 255);
    c.texGlyphShadow = QColor(0, 0, 0, 0);

    c.fieldBg = QColor(64, 64, 67);
    c.fieldBorderTop = c.fieldBorderSide = c.fieldBorderBottom = QColor(78, 78, 82);
    c.fieldInnerShadow = QColor(64, 64, 67);
    c.fieldText = QColor(232, 232, 234);
    c.placeholder = QColor(143, 143, 146);
    c.focusRing = QColor(38, 121, 246, 200);

    c.listBase = QColor(31, 32, 34);
    c.listAlt = QColor(41, 42, 44);
    c.listText = QColor(223, 223, 225);
    c.listSel = QColor(44, 102, 211);
    c.listSelInactive = QColor(70, 70, 73);
    c.listSelText = Qt::white;
    c.listSelTextInactive = QColor(232, 232, 234);
    c.grid = QColor(56, 56, 59);
    c.headerTop = c.headerBottom = QColor(45, 46, 49);
    c.headerLine = QColor(71, 72, 75);
    c.headerSep = QColor(71, 72, 75);
    c.headerText = Qt::white;
    c.headerSortTop = c.headerSortBottom = c.headerTop;

    c.sideBg = QColor(44, 45, 48);
    c.sideBgInactive = QColor(40, 41, 43);
    c.sideHeader = QColor(166, 166, 171);
    c.sideHeaderShadow = QColor(0, 0, 0, 0);
    c.sideText = QColor(223, 223, 225);
    c.sideBorder = QColor(22, 22, 24);
    c.sideSelLine = c.sideSelTop = c.sideSelBottom = QColor(46, 117, 229);
    c.sideSelLineU = c.sideSelTopU = c.sideSelBottomU = QColor(86, 86, 88);
    c.sideSelLineI = c.sideSelTopI = c.sideSelBottomI = QColor(70, 70, 72);

    c.trackTop = c.trackBottom = QColor(36, 37, 39);
    c.trackEdge = QColor(28, 28, 30);
    c.arrowGlyph = QColor(220, 220, 222);

    c.menuBg = QColor(40, 40, 42, 250);
    c.menuBorder = QColor(0, 0, 0, 200);
    c.menuText = QColor(232, 232, 234);
    c.menuDisabled = QColor(118, 118, 122);
    c.menuSep = QColor(70, 70, 73);
    c.menuSelTop = c.menuSelBottom = QColor(31, 95, 195);

    c.groupFill = QColor(255, 255, 255, 10);
    c.groupBorder = QColor(255, 255, 255, 22);
    c.groupTopShade = QColor(0, 0, 0, 0);
    return c;
}

static Colors mojaveLightColors()
{
    Colors c = mavericksLight();
    c.dark = false;
    c.mavericks = true;
    c.mojave = true;
    c.window = QColor(236, 236, 236);
    c.hairline = QColor(0, 0, 0, 60);

    c.barHighlight = QColor(236, 236, 236);
    c.barTop = QColor(230, 230, 230);
    c.barBottom = QColor(212, 212, 212);
    c.barLine = QColor(176, 176, 176);
    c.barHighlightInactive = QColor(246, 246, 246);
    c.barTopInactive = QColor(246, 246, 246);
    c.barBottomInactive = QColor(246, 246, 246);
    c.barLineInactive = QColor(200, 200, 200);
    c.titleText = QColor(81, 81, 81);
    c.titleTextInactive = QColor(178, 178, 178);
    c.titleShadow = QColor(0, 0, 0, 0);
    c.toolLabel = QColor(77, 77, 77);
    c.toolLabelShadow = QColor(0, 0, 0, 0);
    c.toolLabelDisabled = QColor(178, 178, 178);

    c.bottomLine = QColor(196, 196, 196);
    c.bottomHighlight = QColor(236, 236, 236);
    c.bottomTop = QColor(232, 232, 232);
    c.bottomBottom = QColor(232, 232, 232);
    c.bottomLineInactive = QColor(210, 210, 210);
    c.bottomTopInactive = QColor(246, 246, 246);
    c.bottomBottomInactive = QColor(246, 246, 246);
    c.bottomText = QColor(77, 77, 77);

    c.text = QColor(38, 38, 38);
    c.secondaryText = QColor(128, 128, 128);
    c.disabledText = QColor(178, 178, 178);
    c.emboss = QColor(0, 0, 0, 0);

    c.ctrlBorderTop = QColor(200, 200, 200);
    c.ctrlBorderBottom = QColor(170, 170, 170);
    c.ctrlTop = c.ctrlMidTop = QColor(255, 255, 255);
    c.ctrlMidBottom = c.ctrlBottom = QColor(248, 248, 248);
    c.ctrlText = QColor(38, 38, 38);
    c.ctrlPressedTop = c.ctrlPressedMidTop = c.ctrlPressedMidBottom = c.ctrlPressedBottom = QColor(222, 222, 222);
    c.ctrlDisabledText = QColor(178, 178, 178);

    c.blueBorder = QColor(20, 110, 240);
    c.blueTop = c.blueMidTop = QColor(64, 150, 252);
    c.blueMidBottom = c.blueBottom = QColor(18, 116, 246);
    c.bluePressedTop = c.bluePressedMidTop = c.bluePressedMidBottom = c.bluePressedBottom = QColor(12, 90, 210);

    c.texBorder = QColor(195, 196, 197);
    c.texTop = QColor(252, 252, 252);
    c.texBottom = QColor(243, 243, 243);
    c.texPressedTop = c.texPressedBottom = QColor(106, 107, 107);
    c.texGlyph = QColor(86, 86, 86);
    c.texGlyphShadow = QColor(0, 0, 0, 0);

    c.fieldBg = QColor(255, 255, 255);
    c.fieldBorderTop = c.fieldBorderSide = c.fieldBorderBottom = QColor(200, 200, 200);
    c.fieldInnerShadow = QColor(255, 255, 255);
    c.fieldText = QColor(38, 38, 38);
    c.placeholder = QColor(170, 170, 170);
    c.focusRing = QColor(38, 121, 246, 160);

    c.listBase = QColor(255, 255, 255);
    c.listAlt = QColor(245, 245, 245);
    c.listText = QColor(38, 38, 38);
    c.listSel = QColor(18, 104, 224);
    c.listSelInactive = QColor(220, 220, 220);
    c.listSelText = Qt::white;
    c.listSelTextInactive = QColor(38, 38, 38);
    c.grid = QColor(230, 230, 230);
    c.headerTop = c.headerBottom = QColor(240, 240, 240);
    c.headerLine = QColor(199, 199, 199);
    c.headerSep = QColor(214, 214, 214);
    c.headerText = QColor(23, 23, 23);
    c.headerSortTop = c.headerSortBottom = c.headerTop;

    c.sideBg = QColor(238, 237, 236);
    c.sideBgInactive = QColor(246, 246, 246);
    c.sideHeader = QColor(108, 108, 108);
    c.sideHeaderShadow = QColor(0, 0, 0, 0);
    c.sideText = QColor(38, 38, 38);
    c.sideBorder = QColor(214, 213, 212);
    c.sideSelLine = c.sideSelTop = c.sideSelBottom = QColor(18, 104, 224);
    c.sideSelLineU = c.sideSelTopU = c.sideSelBottomU = QColor(204, 203, 202);
    c.sideSelLineI = c.sideSelTopI = c.sideSelBottomI = QColor(220, 220, 220);

    c.trackTop = c.trackBottom = QColor(250, 250, 250);
    c.trackEdge = QColor(232, 232, 232);
    c.arrowGlyph = QColor(86, 86, 86);

    c.menuBg = QColor(246, 246, 246, 250);
    c.menuBorder = QColor(0, 0, 0, 60);
    c.menuText = QColor(38, 38, 38);
    c.menuDisabled = QColor(178, 178, 178);
    c.menuSep = QColor(220, 220, 220);
    c.menuSelTop = c.menuSelBottom = QColor(18, 104, 224);

    c.groupFill = QColor(0, 0, 0, 8);
    c.groupBorder = QColor(0, 0, 0, 24);
    c.groupTopShade = QColor(0, 0, 0, 0);
    return c;
}

static Colors colorsFor(bool dark, Design d)
{
    if (d == Design::Mojave)
        return dark ? mojaveColors() : mojaveLightColors();
    if (d == Design::Mavericks || !Theme::s_snowLeopard)
        return dark ? mavericksDark() : mavericksLight();
    return dark ? darkColors() : lightColors();
}

QString Theme::designFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Mavernix/Design.conf");
}

bool Theme::designFileSaysMavericks(const QString &key, bool fallback)
{
    const QString v = QSettings(designFile(), QSettings::IniFormat).value(QStringLiteral("Design/") + key).toString().toLower();
    if (v.startsWith(QLatin1String("mav")))
        return true;
    if (v.startsWith(QLatin1String("snow")))
        return false;
    return fallback;
}

static int parseDesign(QString v)
{
    v = v.trimmed().toLower();
    if (v.startsWith(QLatin1String("moj")) || v == QLatin1String("10.14"))
        return int(Design::Mojave);
    if (v.startsWith(QLatin1String("mav")) || v == QLatin1String("10.9"))
        return int(Design::Mavericks);
    if (v.startsWith(QLatin1String("moun")) || v == QLatin1String("ml") || v == QLatin1String("10.8") || v.startsWith(QLatin1String("snow"))
        || v.startsWith(QLatin1String("sl")) || v == QLatin1String("10.6") || v == QLatin1String("lion"))
        return int(Design::SnowLeopard);
    return -1;
}

bool Theme::mountainLion()
{
    return instance().m_design == Design::SnowLeopard && !s_snowLeopard;
}

bool Theme::mavericks()
{
    const Theme &t = instance();
    if (t.m_design == Design::SnowLeopard)
        return !s_snowLeopard && !s_classicInLion;
    return t.m_colors.mavericks;
}

QString Theme::designName(Design d)
{
    return d == Design::Mojave ? QStringLiteral("mojave") : d == Design::Mavericks ? QStringLiteral("mavericks")
                                                                                     : QStringLiteral("mountain-lion");
}

QString Theme::appKey()
{
    return QCoreApplication::applicationName().toLower().replace(QLatin1Char(' '), QLatin1Char('-'));
}

int Theme::appEntry(const QString &app)
{
    QSettings s(designFile(), QSettings::IniFormat);
    return parseDesign(s.value(QStringLiteral("Apps/") + (app.isEmpty() ? appKey() : app)).toString());
}

QString Theme::desktopFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mavernix/desktop");
}

static int designFromDesktopName(QString d)
{
    d = d.trimmed().toLower();
    if (d.startsWith(QLatin1String("classic-")))
        d = d.mid(8);
    if (d.startsWith(QLatin1String("mojave")))
        return int(Design::Mojave);
    if (d.startsWith(QLatin1String("sea-lion")))
        return int(Design::Mavericks);
    return -1;
}

int Theme::desktopDesign()
{
    // Prefer the resolved theme directory so user-made setups like "my-mojave-dark"
    // still match their underlying theme ("mojave-dark").
    const QString dir = themeDirectory();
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

static int desktopIsDark()
{
    const QString dir = Theme::themeDirectory();
    if (!dir.isEmpty()) {
        const QString name = QFileInfo(dir).fileName().toLower();
        if (name.endsWith(QLatin1String("-dark")))
            return 1;
        return 0;
    }
    QFile f(Theme::desktopFile());
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    const QString d = QString::fromUtf8(f.readLine()).trimmed().toLower();
    if (d.isEmpty())
        return -1;
    return d.endsWith(QLatin1String("-dark")) ? 1 : 0;
}

Design Theme::designFromFile(const QString &app)
{
    const int own = appEntry(app);
    if (own >= 0)
        return Design(own);
    QSettings s(designFile(), QSettings::IniFormat);
    const int all = parseDesign(s.value(QStringLiteral("Design/Apps")).toString());
    if (all >= 0)
        return Design(all);
    const int desk = desktopDesign();
    return desk >= 0 ? Design(desk) : Design::SnowLeopard;
}

void Theme::setAppEntry(int design, const QString &app)
{
    QDir().mkpath(QFileInfo(designFile()).absolutePath());
    QSettings s(designFile(), QSettings::IniFormat);
    const QString key = QStringLiteral("Apps/") + (app.isEmpty() ? appKey() : app);
    if (design < 0)
        s.remove(key);
    else
        s.setValue(key, designName(Design(design)));
    s.sync();
}

static Design appsDesign()
{
    const int env = parseDesign(QString::fromLocal8Bit(qgetenv("MAVERNIX_DESIGN")));
    if (env >= 0)
        return Design(env);
    return Theme::designFromFile();
}

QString firstInstalled(const QStringList &families, const QString &fallback)
{
    const QStringList have = QFontDatabase::families();
    for (const QString &f : families)
        for (const QString &h : have)
            if (h.compare(f, Qt::CaseInsensitive) == 0)
                return h;
    return fallback;
}

Theme &Theme::instance()
{
    static Theme *t = new Theme;
    return *t;
}

Theme::Theme()
{
    const QStringList families = QFontDatabase().families();
    QString sysFont;
    {
        QFile plain(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/mavernix/plain.json"));
        if (plain.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(plain.readAll()).object();
            sysFont = root.value(QStringLiteral("fonts")).toObject().value(QStringLiteral("family")).toString().trimmed();
        }
        if (sysFont.isEmpty()) {
            const QString cfgPath = aquaShellSettingsPath();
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
    m_family = sysFont.isEmpty()
        ? firstInstalled({QStringLiteral("Lucida Grande"), QStringLiteral("LucidaGrande"),
                          QStringLiteral("Lucida Sans Unicode"), QStringLiteral("Lucida Sans")},
                         QApplication::font().family())
        : sysFont;
    m_sfFamily = sysFont.isEmpty()
        ? firstInstalled({QStringLiteral("SF Pro Text"), QStringLiteral("SF Pro"), QStringLiteral("San Francisco"),
                          QStringLiteral("SF NS"), QStringLiteral("Inter"), QStringLiteral("Helvetica Neue"),
                          QStringLiteral("Nimbus Sans")},
                         QApplication::font().family())
        : sysFont;
    const QString saved = QSettings(QStringLiteral("Mavernix"), QStringLiteral("Appearance"))
                              .value(QCoreApplication::applicationName(), QStringLiteral("auto"))
                              .toString();
    m_mode = saved == QLatin1String("light") ? Mode::Light : saved == QLatin1String("dark") ? Mode::Dark : Mode::Auto;
    if (qEnvironmentVariableIsSet("MAVERNIX_APPEARANCE_ONCE")) {
        const QByteArray once = qgetenv("MAVERNIX_APPEARANCE_ONCE");
        m_mode = once == "dark" ? Mode::Dark : once == "light" ? Mode::Light : Mode::Auto;
    }
    readGSettings();
    startWatching();
    qApp->installEventFilter(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Theme::reevaluate);
#endif
    const bool d = m_mode == Mode::Dark || (m_mode == Mode::Auto && systemPrefersDark());
    m_design = appsDesign();
    m_colors = colorsFor(d, m_design);
    watchDesign();
}

void Theme::watchDesign()
{
    if (qEnvironmentVariableIsSet("MAVERNIX_DESIGN"))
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
    const QString deskDir = QFileInfo(desk).absolutePath();
    QDir().mkpath(deskDir);
    watcher->addPath(deskDir);
    if (QFileInfo::exists(desk))
        watcher->addPath(desk);
    const QString shellCfg = aquaShellSettingsPath();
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
        shellSettingsObject(true);
        const Design m = appsDesign();
        const bool wantDark = (m_mode == Mode::Dark) || (m_mode == Mode::Auto && systemPrefersDark());
        const QString prevTheme = QIcon::themeName();
        readGSettings();
        const bool iconsChanged = (QIcon::themeName() != prevTheme);
        if (m == m_design && wantDark == m_colors.dark && !iconsChanged)
            return;
        const bool designChangedNow = (m != m_design);
        m_design = m;
        apply(wantDark, true);
        if (designChangedNow)
            emit designChanged();
    });
}

QFont Theme::font(qreal px, bool bold)
{
    QFont f(family());
    f.setPixelSize(qRound(px));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

QString Theme::monoFamily()
{
    static const QString f = firstInstalled({QStringLiteral("Monaco"), QStringLiteral("Menlo"), QStringLiteral("DejaVu Sans Mono"),
                                             QStringLiteral("Liberation Mono")},
                                            QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    return f;
}

QString Theme::helveticaFamily()
{
    static const QString f = firstInstalled({QStringLiteral("Helvetica Neue"), QStringLiteral("HelveticaNeue"), QStringLiteral("Helvetica"),
                                             QStringLiteral("Nimbus Sans"), QStringLiteral("Nimbus Sans L"), QStringLiteral("TeX Gyre Heros"),
                                             QStringLiteral("Arimo"), QStringLiteral("Liberation Sans")},
                                            instance().m_family);
    return f;
}

QFont Theme::helvetica(qreal px, bool bold)
{
    QFont f(helveticaFamily());
    f.setPixelSize(qRound(px));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

void Theme::setMode(Mode m, bool persist)
{
    m_mode = m;
    if (persist)
        QSettings(QStringLiteral("Mavernix"), QStringLiteral("Appearance"))
            .setValue(QCoreApplication::applicationName(),
                      m == Mode::Light ? QStringLiteral("light") : m == Mode::Dark ? QStringLiteral("dark") : QStringLiteral("auto"));
    reevaluate();
}

void Theme::reevaluate()
{
    const QString oldFamily = m_family;
    const QString oldSf = m_sfFamily;
    QString sysFont;
    const QString cfgPath = aquaShellSettingsPath();
    QFile cfg(cfgPath);
    if (!cfgPath.isEmpty() && cfg.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(cfg.readAll()).object();
        sysFont = root.value(QStringLiteral("theme")).toObject()
                      .value(QStringLiteral("fonts")).toObject()
                      .value(QStringLiteral("interface")).toObject()
                      .value(QStringLiteral("family")).toString().trimmed();
    }
    if (!sysFont.isEmpty()) {
        m_family = sysFont;
        m_sfFamily = sysFont;
    }
    apply(m_mode == Mode::Dark || (m_mode == Mode::Auto && systemPrefersDark()),
          oldFamily != m_family || oldSf != m_sfFamily);
}

void Theme::apply(bool d, bool force)
{
    if (d == m_colors.dark && !force && (m_design == Design::Mojave) == m_colors.mojave)
        return;
    m_applying = true;
    m_colors = colorsFor(d, m_design);
    applyPalette();
    for (QWidget *w : QApplication::allWidgets())
        w->update();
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
    return false;
}

static QString unquote(QString v)
{
    v = v.trimmed();
    if (v.size() >= 2 && (v.startsWith(QLatin1Char('\'')) || v.startsWith(QLatin1Char('"'))))
        v = v.mid(1, v.size() - 2);
    return v;
}

static QString shellSettingsIconTheme()
{
    const QString cfgPath = aquaShellSettingsPath();
    if (cfgPath.isEmpty())
        return {};
    QFile cfg(cfgPath);
    if (!cfg.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject root = QJsonDocument::fromJson(cfg.readAll()).object();
    return root.value(QStringLiteral("theme")).toObject()
        .value(QStringLiteral("icons")).toObject()
        .value(QStringLiteral("theme")).toString().trimmed();
}

static void adoptIconTheme(const QString &name)
{
    QStringList paths;
    for (const QString &existing : QIcon::themeSearchPaths()) {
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
    if (name.isEmpty() || name == QIcon::themeName())
        return;
    for (const QString &dir : QIcon::themeSearchPaths())
        if (QFileInfo::exists(dir + QLatin1Char('/') + name + QStringLiteral("/index.theme"))) {
            QIcon::setThemeName(name);
            return;
        }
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
        const bool was = m_colors.dark;
        reevaluate();
        if (iconsChanged && was == m_colors.dark)
            emit changed();
    });
    connect(qApp, &QCoreApplication::aboutToQuit, m_monitor, [this] {
        m_monitor->kill();
        m_monitor->waitForFinished(500);
    });
    m_monitor->start(gs, {QStringLiteral("monitor"), QStringLiteral("org.gnome.desktop.interface")});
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

static QJsonObject shellSettingsObject(bool forceReload)
{
    static QString cachedPath;
    static QJsonObject cachedObj;
    static qint64 cachedMtime = -1;
    static qint64 cachedSize = -1;
    static QElapsedTimer lastStat;
    const QString cfgPath = aquaShellSettingsPath();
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
    const QJsonObject root = shellSettingsObject();
    const QString dir = root.value(QStringLiteral("theme_directory")).toString();
    if (!dir.isEmpty())
        return dir;
    QFile f(desktopFile());
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    const QString desk = QString::fromUtf8(f.readLine()).trimmed();
    if (desk.isEmpty() || desk == QLatin1String("plain"))
        return QString();
    const QString candidate = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/mavernix/themes/") + desk;
    return QFileInfo(candidate).isDir() ? candidate : QString();
}

bool Theme::plain()
{
    const QJsonObject root = shellSettingsObject();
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
    QString found = QFile::exists(p) ? p : QString();
    if (found.isEmpty()) {
        // Fallback for themes whose generated app art lives under images/apps/
        // (e.g. imported before app-assets mirroring ran).
        const QString appsBase = dir + QStringLiteral("/images/apps/");
        QStringList candidates;
        if (relative.startsWith(QLatin1String("itunes/"))) {
            const QString rest = relative.mid(7);
            candidates << (appsBase + QStringLiteral("music/") + rest)
                       << (appsBase + QStringLiteral("itunes/") + rest);
        } else if (relative.startsWith(QLatin1String("mail/"))
                   || relative.startsWith(QLatin1String("ical/"))
                   || relative.startsWith(QLatin1String("notes/"))) {
            candidates << (appsBase + relative);
        } else if (relative.startsWith(QLatin1String("aqua/art/"))) {
            const QString rest = relative.mid(9);
            for (const char *sub : {"notes", "preview", "font-book", "activity-monitor", "textedit"})
                candidates << (appsBase + QLatin1String(sub) + QLatin1Char('/') + rest);
        } else if (relative.startsWith(QLatin1String("music/"))
                   || relative.startsWith(QLatin1String("panel-logo"))) {
            candidates << (dir + QStringLiteral("/images/") + relative);
        }
        for (const QString &cand : candidates) {
            if (QFile::exists(cand)) {
                found = cand;
                break;
            }
        }
    }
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
    const QJsonObject shell = shellSettingsObject();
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

bool Theme::eventFilter(QObject *o, QEvent *e)
{
    if (o == qApp && e->type() == QEvent::ApplicationPaletteChange && !m_applying && m_mode == Mode::Auto)
        reevaluate();
    return QObject::eventFilter(o, e);
}
}
