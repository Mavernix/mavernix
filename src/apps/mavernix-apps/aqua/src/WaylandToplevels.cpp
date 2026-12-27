#include "WaylandToplevels.h"

#include <QGuiApplication>
#include <QList>
#include <QString>
#include <qpa/qplatformnativeinterface.h>

#include <wayland-client.h>

#include "wayland-wlr-foreign-toplevel-client-protocol.h"

#include <algorithm>
#include <cstring>

namespace {
struct Toplevel {
    zwlr_foreign_toplevel_handle_v1 *handle = nullptr;
    QString appId;
    bool minimized = false;
    bool closed = false;
};

struct Globals {
    bool tried = false;
    wl_display *display = nullptr;
    wl_event_queue *queue = nullptr;
    zwlr_foreign_toplevel_manager_v1 *manager = nullptr;
    QList<Toplevel *> toplevels;
};

Globals &g()
{
    static Globals globals;
    return globals;
}

Toplevel *find(zwlr_foreign_toplevel_handle_v1 *h)
{
    for (Toplevel *t : g().toplevels)
        if (t->handle == h)
            return t;
    return nullptr;
}

void onTitle(void *, zwlr_foreign_toplevel_handle_v1 *, const char *) {}
void onAppId(void *, zwlr_foreign_toplevel_handle_v1 *h, const char *id)
{
    if (Toplevel *t = find(h))
        t->appId = QString::fromUtf8(id);
}
void onOutputEnter(void *, zwlr_foreign_toplevel_handle_v1 *, wl_output *) {}
void onOutputLeave(void *, zwlr_foreign_toplevel_handle_v1 *, wl_output *) {}
void onState(void *, zwlr_foreign_toplevel_handle_v1 *h, wl_array *state)
{
    Toplevel *t = find(h);
    if (!t)
        return;
    t->minimized = false;
    const auto *s = static_cast<const uint32_t *>(state->data);
    for (size_t i = 0; i < state->size / sizeof(uint32_t); ++i)
        if (s[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED)
            t->minimized = true;
}
void onDone(void *, zwlr_foreign_toplevel_handle_v1 *) {}
void onClosed(void *, zwlr_foreign_toplevel_handle_v1 *h)
{
    if (Toplevel *t = find(h)) {
        t->closed = true;
        zwlr_foreign_toplevel_handle_v1_destroy(h);
        g().toplevels.removeAll(t);
        delete t;
    }
}
void onParent(void *, zwlr_foreign_toplevel_handle_v1 *, zwlr_foreign_toplevel_handle_v1 *) {}

const zwlr_foreign_toplevel_handle_v1_listener kHandle = {onTitle, onAppId, onOutputEnter, onOutputLeave,
                                                          onState, onDone,  onClosed,      onParent};

void onToplevel(void *, zwlr_foreign_toplevel_manager_v1 *, zwlr_foreign_toplevel_handle_v1 *h)
{
    auto *t = new Toplevel;
    t->handle = h;
    g().toplevels << t;
    zwlr_foreign_toplevel_handle_v1_add_listener(h, &kHandle, nullptr);
}
void onFinished(void *, zwlr_foreign_toplevel_manager_v1 *) {}

const zwlr_foreign_toplevel_manager_v1_listener kManager = {onToplevel, onFinished};

void global(void *, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    if (std::strcmp(interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0 && !g().manager) {
        g().manager = static_cast<zwlr_foreign_toplevel_manager_v1 *>(
            wl_registry_bind(registry, name, &zwlr_foreign_toplevel_manager_v1_interface, std::min<uint32_t>(version, 3)));
        zwlr_foreign_toplevel_manager_v1_add_listener(g().manager, &kManager, nullptr);
    }
}
void globalRemove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener kRegistry = {global, globalRemove};

bool init()
{
    Globals &s = g();
    if (s.tried)
        return s.manager != nullptr;
    s.tried = true;
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return false;
    QPlatformNativeInterface *ni = QGuiApplication::platformNativeInterface();
    s.display = ni ? static_cast<wl_display *>(ni->nativeResourceForIntegration("wl_display")) : nullptr;
    if (!s.display)
        return false;
    s.queue = wl_display_create_queue(s.display);
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(s.display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), s.queue);
    wl_registry *registry = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    wl_registry_add_listener(registry, &kRegistry, nullptr);
    wl_display_roundtrip_queue(s.display, s.queue);
    wl_display_roundtrip_queue(s.display, s.queue);
    wl_display_roundtrip_queue(s.display, s.queue);
    return s.manager != nullptr;
}

void refresh()
{
    wl_display_roundtrip_queue(g().display, g().queue);
}
}

namespace WaylandToplevels {
bool available()
{
    return init();
}

void hideOthers()
{
    if (!init())
        return;
    refresh();
    const QString own = QGuiApplication::desktopFileName();
    for (Toplevel *t : std::as_const(g().toplevels))
        if (!t->minimized && !t->appId.isEmpty() && t->appId != own && t->appId != own + QLatin1String(".desktop"))
            zwlr_foreign_toplevel_handle_v1_set_minimized(t->handle);
    wl_display_flush(g().display);
}

void showAll()
{
    if (!init())
        return;
    refresh();
    for (Toplevel *t : std::as_const(g().toplevels))
        if (t->minimized)
            zwlr_foreign_toplevel_handle_v1_unset_minimized(t->handle);
    wl_display_flush(g().display);
}
}
