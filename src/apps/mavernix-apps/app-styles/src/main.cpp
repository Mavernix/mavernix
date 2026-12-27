#include "AquaApp.h"
#include "AquaPopUp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"
#include "AquaWindow.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QPainter>
#include <QScrollArea>
#include <QSettings>
#include <QVBoxLayout>

using namespace Aqua;

namespace {
struct App {
    const char *key;
    const char *name;
    const char *icon;
};

const App kApps[] = {
    {"finder", "Finder", "mavernix-finder"},
    {"textedit", "TextEdit", "mavernix-textedit"},
    {"terminal", "Terminal", "mavernix-terminal"},
    {"activity-monitor", "Activity Monitor", "mavernix-activity-monitor"},
    {"preview", "Preview", "mavernix-preview"},
    {"font-book", "Font Book", "mavernix-font-book"},
    {"ical", "iCal", "mavernix-ical"},
    {"mail", "Mail", "mavernix-mail"},
    {"notes", "Notes", "mavernix-notes"},
    {"stickies", "Stickies", "mavernix-stickies"},
    {"itunes", "iTunes", "mavernix-itunes"},
    {"quicktime-player", "QuickTime Player", "mavernix-quicktime"},
};

const char *const kLabels[] = {"Mountain Lion (10.8)", "Mavericks (10.9)", "Mojave (10.14)"};

int parse(QString v)
{
    v = v.trimmed().toLower();
    if (v.startsWith(QLatin1String("moj")) || v == QLatin1String("10.14"))
        return 2;
    if (v.startsWith(QLatin1String("mav")) || v == QLatin1String("10.9"))
        return 1;
    if (v.startsWith(QLatin1String("moun")) || v == QLatin1String("ml") || v == QLatin1String("10.8") || v.startsWith(QLatin1String("snow"))
        || v == QLatin1String("sl") || v == QLatin1String("10.6"))
        return 0;
    return -1;
}

int current(const QString &key)
{
    const QSettings s(Theme::designFile(), QSettings::IniFormat);
    const int own = parse(s.value(QStringLiteral("Apps/") + key).toString());
    if (own >= 0)
        return own;
    if (key == QLatin1String("finder")) {
        const int f = parse(s.value(QStringLiteral("Design/Finder")).toString());
        if (f >= 0)
            return f;
        const int desk = Theme::desktopDesign();
        return desk == int(Design::Mojave) ? 2 : 1;
    }
    const int all = parse(s.value(QStringLiteral("Design/Apps")).toString());
    if (all >= 0)
        return all;
    const int desk = Theme::desktopDesign();
    return desk == int(Design::Mojave) ? 2 : desk == int(Design::Mavericks) ? 1 : 0;
}

void store(const QString &key, int design)
{
    QDir().mkpath(QFileInfo(Theme::designFile()).absolutePath());
    QSettings s(Theme::designFile(), QSettings::IniFormat);
    s.setValue(QStringLiteral("Apps/") + key, Theme::designName(Design(design)));
    s.sync();
}

class Row : public QWidget {
public:
    PopUp *popup;
    bool odd;
    Row(const App &a, bool odd, QWidget *parent = nullptr)
        : QWidget(parent)
        , odd(odd)
    {
        setFixedHeight(44);
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(14, 0, 14, 0);
        h->setSpacing(10);
        auto *icon = new QLabel;
        icon->setPixmap(appIcon({QString::fromLatin1(a.icon)}).pixmap(32, 32));
        icon->setFixedSize(32, 32);
        h->addWidget(icon);
        auto *name = new QLabel(QString::fromLatin1(a.name));
        name->setFont(Theme::font(13));
        h->addWidget(name, 1);
        popup = new PopUp;
        for (const char *l : kLabels)
            popup->addItem(qstrcmp(a.key, "itunes") == 0 && l == kLabels[0] ? QApplication::translate("AppStyles", "Snow Leopard (10.6)")
                                                                            : QApplication::translate("AppStyles", l));
        popup->setMinimumTextWidth(150);
        h->addWidget(popup);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = Theme::dark();
        QColor bg = Theme::c().listBase;
        if (odd)
            bg = dark ? bg.lighter(115) : Theme::c().listAlt;
        p.fillRect(rect(), bg);
    }
};

class StylesWindow : public Window {
public:
    StylesWindow()
    {
        setTitle(QApplication::translate("AppStyles", "App Styles"));
        auto *page = new QWidget;
        auto *v = new QVBoxLayout(page);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);

        auto *top = new QWidget;
        auto *th = new QHBoxLayout(top);
        th->setContentsMargins(14, 12, 14, 10);
        th->addStretch(1);
        m_all = new PopUp;
        auto *allMenu = new QMenu(m_all);
        for (int d = 0; d < 3; ++d)
            allMenu->addAction(QApplication::translate("AppStyles", kLabels[d]), this, [this, d] {
                for (const auto &r : std::as_const(m_rows))
                    store(r.first, d);
                refresh();
            });
        allMenu->addSeparator();
        allMenu->addAction(QApplication::translate("AppStyles", "Match Desktop"), this, [this] {
            QSettings s(Theme::designFile(), QSettings::IniFormat);
            s.remove(QStringLiteral("Apps"));
            s.setValue(QStringLiteral("Design/Apps"), QStringLiteral("auto"));
            s.setValue(QStringLiteral("Design/Finder"), QStringLiteral("auto"));
            s.sync();
            refresh();
        });
        m_all->setPullDown(QApplication::translate("AppStyles", "Set All To"), allMenu);
        th->addWidget(m_all);
        v->addWidget(top);

        auto *list = new QWidget;
        auto *lv = new QVBoxLayout(list);
        lv->setContentsMargins(0, 0, 0, 0);
        lv->setSpacing(0);
        int i = 0;
        for (const App &a : kApps) {
            auto *row = new Row(a, i++ % 2);
            const QString key = QString::fromLatin1(a.key);
            m_rows << qMakePair(key, row->popup);
            connect(row->popup, &PopUp::activated, this, [this, key](int d) {
                store(key, d);
                refresh();
            });
            lv->addWidget(row);
        }
        lv->addStretch();
        auto *scroll = new QScrollArea;
        scroll->setWidget(list);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *frame = new QFrame;
        frame->setFrameShape(QFrame::StyledPanel);
        auto *fv = new QVBoxLayout(frame);
        fv->setContentsMargins(1, 1, 1, 1);
        fv->addWidget(scroll);
        auto *pad = new QWidget;
        auto *pv = new QVBoxLayout(pad);
        pv->setContentsMargins(14, 0, 14, 14);
        pv->addWidget(frame);
        v->addWidget(pad, 1);
        setCentralWidget(page);

        m_watch.addPath(QFileInfo(Theme::designFile()).absolutePath());
        if (QFileInfo::exists(Theme::designFile()))
            m_watch.addPath(Theme::designFile());
        auto changed = [this] {
            if (QFileInfo::exists(Theme::designFile()) && !m_watch.files().contains(Theme::designFile()))
                m_watch.addPath(Theme::designFile());
            refresh();
        };
        connect(&m_watch, &QFileSystemWatcher::fileChanged, this, changed);
        connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, changed);
        refresh();

        AppInfo info;
        info.name = QStringLiteral("App Styles");
        info.version = QApplication::applicationVersion();
        info.copyright = QStringLiteral("Mavernix");
        info.icon = QApplication::windowIcon();
        QMenuBar *bar = menuBar();
        addAppMenu(bar, this, info);
        addWindowMenu(bar, this);
        publishMenus();
        restoreFrame(QStringLiteral("Window"), QSize(460, 520));
        setMinimumSize(380, 260);
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        saveFrame(QStringLiteral("Window"));
        Window::closeEvent(e);
    }

private:
    void refresh()
    {
        for (const auto &r : std::as_const(m_rows))
            r.second->setCurrentIndex(current(r.first));
    }
    QList<QPair<QString, PopUp *>> m_rows;
    PopUp *m_all = nullptr;
    QFileSystemWatcher m_watch;
};
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("App Styles"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-app-styles"));
    Aqua::install();
    QApplication::setWindowIcon(appIcon({QStringLiteral("preferences-desktop-theme"), QStringLiteral("preferences-desktop")}));
    SingleInstance single;
    if (!single.claim(QStringLiteral("app-styles"), {}))
        return 0;
    auto *w = new StylesWindow;
    QObject::connect(&single, &SingleInstance::received, w, [w] {
        w->showNormal();
        w->raise();
        w->activateWindow();
    });
    w->show();
    return app.exec();
}
