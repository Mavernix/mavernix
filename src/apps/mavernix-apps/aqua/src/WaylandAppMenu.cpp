#include "WaylandAppMenu.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>

#include <wayland-client.h>

#include "wayland-appmenu-client-protocol.h"

#include <cstring>
#include <unistd.h>

namespace {
struct Globals {
    bool tried = false;
    wl_display *display = nullptr;
    wl_event_queue *queue = nullptr;
    wl_registry *registry = nullptr;
    org_kde_kwin_appmenu_manager *manager = nullptr;
};

Globals &g()
{
    static Globals globals;
    return globals;
}

void global(void *, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    if (std::strcmp(interface, org_kde_kwin_appmenu_manager_interface.name) == 0 && !g().manager)
        g().manager = static_cast<org_kde_kwin_appmenu_manager *>(
            wl_registry_bind(registry, name, &org_kde_kwin_appmenu_manager_interface, version < 2 ? version : 2));
}

void globalRemove(void *, wl_registry *, uint32_t) {}

const wl_registry_listener kListener = {global, globalRemove};

QPlatformNativeInterface *native()
{
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return nullptr;
    return QGuiApplication::platformNativeInterface();
}

bool init()
{
    Globals &s = g();
    if (s.tried)
        return s.manager != nullptr;
    s.tried = true;
    QPlatformNativeInterface *ni = native();
    if (!ni) {
        WaylandAppMenu::note(QStringLiteral("not on Wayland (platform %1)").arg(QGuiApplication::platformName()));
        return false;
    }
    s.display = static_cast<wl_display *>(ni->nativeResourceForIntegration("wl_display"));
    if (!s.display) {
        WaylandAppMenu::note(QStringLiteral("Qt gave no wl_display"));
        return false;
    }
    s.queue = wl_display_create_queue(s.display);
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(s.display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), s.queue);
    s.registry = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    wl_registry_add_listener(s.registry, &kListener, nullptr);
    wl_display_roundtrip_queue(s.display, s.queue);
    WaylandAppMenu::note(s.manager ? QStringLiteral("the compositor offers org_kde_kwin_appmenu_manager")
                                   : QStringLiteral("the compositor does not offer org_kde_kwin_appmenu_manager"));
    return s.manager != nullptr;
}

struct Entry {
    wl_surface *surface = nullptr;
    org_kde_kwin_appmenu *menu = nullptr;
    QString address;
};

QHash<QWindow *, Entry> &entries()
{
    static QHash<QWindow *, Entry> e;
    return e;
}
}

namespace WaylandAppMenu {
bool available()
{
    return init();
}

bool publish(QWindow *window, const QString &service, const QString &path)
{
    if (!window || !init())
        return false;
    QPlatformNativeInterface *ni = native();
    auto *surface = ni ? static_cast<wl_surface *>(ni->nativeResourceForWindow("surface", window)) : nullptr;
    if (!surface) {
        WaylandAppMenu::note(QStringLiteral("window has no Wayland surface yet"));
        return false;
    }
    if (!entries().contains(window))
        QObject::connect(window, &QObject::destroyed, [window] { entries().remove(window); });
    Entry &e = entries()[window];
    if (e.surface != surface) {
        if (e.menu)
            org_kde_kwin_appmenu_release(e.menu);
        e.surface = surface;
        e.address.clear();
        e.menu = org_kde_kwin_appmenu_manager_create(g().manager, surface);
    }
    const QString address = service + QLatin1Char(' ') + path;
    org_kde_kwin_appmenu_set_address(e.menu, service.toUtf8().constData(), path.toUtf8().constData());
    wl_display_flush(g().display);
    const QString state = address + (window->isExposed() ? QStringLiteral(" on") : QStringLiteral(" off"));
    if (e.address != state) {
        e.address = state;
        WaylandAppMenu::note(QStringLiteral("told the compositor the menus are at %1 (window %2, %3)")
                                 .arg(address, window->title(), window->isExposed() ? QStringLiteral("on screen")
                                                                                      : QStringLiteral("not on screen yet")));
    }
    return true;
}

void note(const QString &text)
{
    static QString last;
    if (text == last)
        return;
    last = text;
    const QString line = QStringLiteral("%1 pid %2: %3")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")))
                             .arg(QCoreApplication::applicationPid())
                             .arg(text);
    qInfo("%s: top-bar menus: %s", qPrintable(QCoreApplication::applicationName()), qPrintable(text));
    const QString dir = QDir::homePath() + QStringLiteral("/.cache/mavernix");
    QDir().mkpath(dir);
    QFile f(dir + QStringLiteral("/") + QCoreApplication::applicationName().toLower().remove(QLatin1Char(' ')) + QStringLiteral("-menus.log"));
    if (f.size() > 200000)
        f.remove();
    if (f.open(QIODevice::Append | QIODevice::Text))
        f.write(line.toUtf8() + '\n');
}

QDBusConnection shellBus()
{
    const QByteArray mine = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    QByteArray theirs;
    for (const QFileInfo &proc : QDir(QStringLiteral("/proc")).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        proc.fileName().toInt(&numeric);
        if (!numeric || proc.ownerId() != getuid())
            continue;
        QFile comm(proc.absoluteFilePath() + QStringLiteral("/comm"));
        if (!comm.open(QIODevice::ReadOnly) || comm.readAll().trimmed() != "qs")
            continue;
        QFile env(proc.absoluteFilePath() + QStringLiteral("/environ"));
        if (env.open(QIODevice::ReadOnly))
            for (const QByteArray &kv : env.readAll().split('\0'))
                if (kv.startsWith("DBUS_SESSION_BUS_ADDRESS="))
                    theirs = kv.mid(25);
        break;
    }
    static QByteArray told;
    if (theirs.isEmpty() || theirs == mine || mine.startsWith(theirs + ',') || theirs.startsWith(mine + ',')) {
        if (told != "same") {
            told = "same";
            note(theirs.isEmpty() ? QStringLiteral("couldn't read the shell's D-Bus address; using the session bus")
                                                  : QStringLiteral("the shell is on the same D-Bus bus as the app"));
        }
        return QDBusConnection::sessionBus();
    }
    QDBusConnection bus = QDBusConnection::connectToBus(QString::fromUtf8(theirs), QStringLiteral("mavernix-shell-bus"));
    if (told != theirs) {
        told = theirs;
        note(QStringLiteral("the shell is on another D-Bus bus (%1; the app's is %2): %3")
                                 .arg(QString::fromUtf8(theirs), QString::fromUtf8(mine),
                                      bus.isConnected() ? QStringLiteral("publishing the menus there too")
                                                        : QStringLiteral("couldn't connect to it")));
    }
    return bus.isConnected() ? bus : QDBusConnection::sessionBus();
}
}
