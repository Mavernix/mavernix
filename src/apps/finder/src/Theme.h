#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>

class QProcess;

struct FinderColors {
    bool dark = false;
    bool snowLeopard = false;
    bool mojave = false;

    QColor windowHairline;
    QColor contentBase;

    QColor toolbarTop, toolbarBottom, toolbarHighlight, toolbarLine;
    QColor toolbarMid;
    QColor toolbarTopInactive, toolbarBottomInactive, toolbarLineInactive;
    QColor titleText, titleTextInactive;

    QColor btnBorderTop, btnBorderBottom, btnTop, btnBottom, btnUnderHighlight, btnDivider;
    QColor btnPressedTop, btnPressedBottom, btnPressedBorder, btnPressedShade;
    QColor glyph, glyphEmboss, glyphOn, glyphOnEmboss, glyphFullscreen;

    QColor fieldBorderTop, fieldBorderBottom, fieldFill, fieldShade, fieldText, fieldIcon;
    QColor focusRing;

    QColor tabTop, tabBottom, tabShade, tabLine, tabText, tabTextActive, tabActiveBottom;

    QColor sidebarTop, sidebarBottom, sidebarHeader, sidebarText, sidebarIcon, sidebarEmboss, sidebarBorder;
    QColor selTop, selBottom, selLineTop, selLineBottom;
    QColor selInactiveTop, selInactiveBottom, selInactiveLineTop, selInactiveLineBottom;
    QColor sidebarSelText;

    QColor listBase, listAlt, listText, listSecondary, listSel, listSelInactive, listSelText, listSelTextInactive;
    QColor headerBg, headerText, headerSep, headerLine;
    QColor headerBgBottom;
    QColor disclosure, columnLine;
    QColor iconSelBg, labelSel, labelSelInactive;

    QColor pathBg, pathLine, pathText, pathArrow;
    QColor statusTop, statusBottom, statusLine, statusHighlight, statusText;
    QColor statusTopInactive, statusBottomInactive;
    QColor scopeTop, scopeBottom, scopeLine, scopeText;

    QColor scrollTrack, scrollTrackLine, scrollThumb;

    QColor coverTop, coverBottom, coverText;
};

class Theme : public QObject {
    Q_OBJECT
public:
    enum Mode { Auto, Light, Dark };

    static Theme &instance();
    static const FinderColors &c() { return instance().m_colors; }
    static bool dark() { return instance().m_colors.dark; }
    static bool snowLeopard() { return instance().m_colors.snowLeopard; }
    static bool mountainLion();
    static bool mojave() { return instance().m_colors.mojave; }
    static bool plain();
    static QString themeDirectory();
    static QString assetPath(const QString &relative);
    static QString appDisplayName(const QString &appId, const QString &plainFallback);
    static int design() { return instance().m_design; }
    static QFont font(qreal px, bool bold = false);
    static QString styleSheet();
    static QString menuStyleSheet();
    static QString menuBarStyleSheet(bool roundedTop);
    static void setTranslucentMenus(bool on);
    static int listTextPx();
    static void setListTextPx(int px);
    static int rowHeight() { return qMax(18, listTextPx() + 6); }
    static bool isActive(const QWidget *w);
    static bool startSystemMove(QWidget *w);

    Mode mode() const { return m_mode; }
    void setMode(Mode m, bool persist = true);
    void reevaluate();

signals:
    void changed();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    Theme();
    bool systemPrefersDark() const;
    void startWatching();
    void readGSettings();
    void apply(bool dark, bool force = false);
    bool refreshFont();
    void watchDesign();
    int m_design = 1;
    QString m_sfFamily;

    Mode m_mode = Auto;
    FinderColors m_colors;
    QString m_family;
    QString m_colorScheme;
    QString m_gtkTheme;
    QProcess *m_monitor = nullptr;
    bool m_applying = false;
};
