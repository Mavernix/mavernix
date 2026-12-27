#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>

class QProcess;
class QWidget;

namespace Aqua {
struct Colors {
    bool dark = false;
    bool mavericks = false;
    bool mojave = false;

    QColor window;
    QColor hairline;

    QColor barHighlight, barTop, barBottom, barLine;
    QColor barHighlightInactive, barTopInactive, barBottomInactive, barLineInactive;
    QColor titleText, titleTextInactive, titleShadow;
    QColor toolLabel, toolLabelShadow, toolLabelDisabled;

    QColor bottomLine, bottomHighlight, bottomTop, bottomBottom;
    QColor bottomLineInactive, bottomTopInactive, bottomBottomInactive;
    QColor bottomText;

    QColor text, secondaryText, disabledText, emboss;

    QColor ctrlBorderTop, ctrlBorderBottom, ctrlTop, ctrlMidTop, ctrlMidBottom, ctrlBottom, ctrlText;
    QColor ctrlPressedTop, ctrlPressedMidTop, ctrlPressedMidBottom, ctrlPressedBottom;
    QColor ctrlDisabledText;

    QColor blueBorder, blueTop, blueMidTop, blueMidBottom, blueBottom;
    QColor bluePressedTop, bluePressedMidTop, bluePressedMidBottom, bluePressedBottom;

    QColor texBorder, texTop, texBottom, texPressedTop, texPressedBottom, texGlyph, texGlyphShadow;

    QColor fieldBg, fieldBorderTop, fieldBorderSide, fieldBorderBottom, fieldInnerShadow, fieldText, placeholder;
    QColor focusRing;

    QColor listBase, listAlt, listText, listSel, listSelInactive, listSelText, listSelTextInactive, grid;
    QColor headerTop, headerBottom, headerLine, headerSep, headerText;
    QColor headerSortTop, headerSortBottom;

    QColor sideBg, sideBgInactive, sideHeader, sideHeaderShadow, sideText, sideBorder;
    QColor sideSelLine, sideSelTop, sideSelBottom;
    QColor sideSelLineU, sideSelTopU, sideSelBottomU;
    QColor sideSelLineI, sideSelTopI, sideSelBottomI;

    QColor trackTop, trackBottom, trackEdge, arrowGlyph;

    QColor menuBg, menuBorder, menuText, menuDisabled, menuSep, menuSelTop, menuSelBottom;

    QColor groupFill, groupBorder, groupTopShade;
};

enum class Mode { Auto, Light, Dark };

enum class Design { SnowLeopard, Mavericks, Mojave };

class Theme : public QObject {
    Q_OBJECT
public:
    static Theme &instance();
    static inline bool s_classicInLion = false;
    static inline bool s_snowLeopard = false;
    static const Colors &c() { return instance().m_colors; }
    static bool dark() { return instance().m_colors.dark; }
    static bool mavericks();
    static bool mountainLion();
    static void setClassicLayoutInMountainLion(bool on) { s_classicInLion = on; }
    static void setSnowLeopardInMountainLion(bool on) { s_snowLeopard = on; }
    static bool mojave() { return instance().m_colors.mojave; }
    static bool plain();
    static QString themeDirectory();
    static QString assetPath(const QString &relative);
    static QString appDisplayName(const QString &appId, const QString &plainFallback);
    static Design design() { return instance().m_design; }
    static bool designFileSaysMavericks(const QString &key, bool fallback);
    static QString designFile();
    static QString desktopFile();
    static int desktopDesign();
    static QString appKey();
    static Design designFromFile(const QString &app = QString());
    static int appEntry(const QString &app = QString());
    static void setAppEntry(int design, const QString &app = QString());
    static QString designName(Design d);
    static QString family() { return mojave() ? instance().m_sfFamily : instance().m_family; }
    static QFont font(qreal px, bool bold = false);
    static QString monoFamily();
    static QString helveticaFamily();
    static QFont helvetica(qreal px, bool bold = false);
    static bool isActive(const QWidget *w);
    static bool startSystemMove(QWidget *w);

    Mode mode() const { return m_mode; }
    void setMode(Mode m, bool persist = true);
    void reevaluate();

signals:
    void changed();
    void designChanged();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    Theme();
    bool systemPrefersDark() const;
    void readGSettings();
    void startWatching();
    void apply(bool dark, bool force = false);
    void watchDesign();

    Mode m_mode = Mode::Auto;
    Colors m_colors;
    QString m_family, m_sfFamily;
    QString m_colorScheme, m_gtkTheme;
    QProcess *m_monitor = nullptr;
    Design m_design = Design::SnowLeopard;
    bool m_applying = false;
};

QString firstInstalled(const QStringList &families, const QString &fallback = QString());
}
