// The plugin "scroll-momentum": adds macOS-like inertial deceleration after
// two-finger trackpad scrolling ends (`axis_stop` with `WL_POINTER_AXIS_SOURCE_FINGER`)
// for applications that lack client-side kinetic scrolling on Wayland (such as
// Qt Widgets/Quick, Electron, and XWayland clients), while leaving clients with
// native kinetic scroll (GTK 3/4, Firefox/Gecko) and shell layer surfaces alone.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <string>
#include <unordered_map>

#include <wayland-server-core.h>
extern "C"
{
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_seat.h>
}

#include <wayfire/core.hpp>
#include <wayfire/option-wrapper.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/seat.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/util.hpp>
#include <wayfire/view.hpp>

namespace scroll_momentum
{
const std::string PLUGIN_NAME = "scroll-momentum";
constexpr int TICK_MS = 8;
constexpr double STOP_VELOCITY = 35.0;
constexpr double MAX_VELOCITY = 4500.0;
constexpr double STALE_WINDOW_SEC = 0.090;
constexpr size_t MAX_CLIENT_CACHE = 128;

using clock_t = std::chrono::steady_clock;

static uint32_t now_msec(clock_t::time_point now)
{
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count());
}

static bool read_file_trimmed(const std::string& path, std::string& out)
{
    std::ifstream file(path);
    if (!file)
    {
        return false;
    }
    std::getline(file, out);
    return true;
}

class plugin_t : public wf::plugin_interface_t
{
    wf::option_wrapper_t<double> deceleration_ms{PLUGIN_NAME + "/deceleration_ms"};
    wf::option_wrapper_t<double> min_start_velocity{PLUGIN_NAME + "/min_start_velocity"};

    struct axis_state_t
    {
        double vel = 0.0;
        clock_t::time_point last_motion{};
        bool has_motion = false;

        bool coasting = false;
        double coast_vel = 0.0;
    };

    axis_state_t axes[2];
    wf::wl_timer<true> timer;
    clock_t::time_point last_tick{};
    bool timer_running = false;
    bool injecting = false;

    wlr_surface* target_surface = nullptr;
    // Cached per client PID: true if compositor should generate momentum for it.
    std::unordered_map<pid_t, bool> client_cache;

    bool client_needs_momentum(wlr_surface* surface)
    {
        if (!surface || !surface->resource)
        {
            return false;
        }
        wl_client* client = wl_resource_get_client(surface->resource);
        if (!client)
        {
            return false;
        }
        pid_t pid = 0;
        wl_client_get_credentials(client, &pid, nullptr, nullptr);
        if (pid <= 0)
        {
            return false;
        }
        auto cached = client_cache.find(pid);
        if (cached != client_cache.end())
        {
            return cached->second;
        }

        if (client_cache.size() >= MAX_CLIENT_CACHE)
        {
            client_cache.clear();
        }

        bool needs = true;
        std::string comm;
        if (read_file_trimmed("/proc/" + std::to_string(pid) + "/comm", comm) && (comm == "Xwayland"))
        {
            // XWayland never forwards axis_stop momentum to X11 clients.
            needs = true;
        }
        else
        {
            std::ifstream maps("/proc/" + std::to_string(pid) + "/maps");
            std::string line;
            bool has_gtk = false;
            bool has_xul = false;
            bool has_non_gtk_toolkit = false;
            while (std::getline(maps, line))
            {
                if (line.find("libxul.so") != std::string::npos)
                {
                    has_xul = true;
                    break;
                }
                if ((line.find("libgtk-3") != std::string::npos) || (line.find("libgtk-4") != std::string::npos))
                {
                    has_gtk = true;
                }
                if ((line.find("electron") != std::string::npos) || (line.find("chromium") != std::string::npos) ||
                    (line.find("libcef") != std::string::npos) || (line.find("libQt") != std::string::npos))
                {
                    has_non_gtk_toolkit = true;
                }
            }
            if (has_xul || (has_gtk && !has_non_gtk_toolkit))
            {
                // Firefox/Gecko and GTK 3/4 already implement native kinetic scrolling.
                needs = false;
            }
        }

        client_cache[pid] = needs;
        return needs;
    }

    wlr_surface* eligible_surface()
    {
        auto& core = wf::get_core();
        wlr_seat* seat = core.get_current_seat();
        if (!seat || (core.seat && (core.seat->get_keyboard_modifiers() != 0)))
        {
            return nullptr;
        }
        auto view = core.get_cursor_focus_view();
        if (!view || !wf::toplevel_cast(view))
        {
            return nullptr;
        }
        wlr_surface* surf = seat->pointer_state.focused_surface;
        if (!client_needs_momentum(surf))
        {
            return nullptr;
        }
        return surf;
    }

    void stop_momentum(bool send_axis_stop)
    {
        const bool was_coasting = axes[0].coasting || axes[1].coasting || timer_running;
        if (timer_running)
        {
            timer.disconnect();
            timer_running = false;
        }

        if (send_axis_stop && was_coasting && target_surface)
        {
            wlr_seat* seat = wf::get_core().get_current_seat();
            if (seat && (seat->pointer_state.focused_surface == target_surface))
            {
                const uint32_t ms = now_msec(clock_t::now());
                injecting = true;
                bool sent = false;
                for (int ori = 0; ori < 2; ori++)
                {
                    if (axes[ori].coasting)
                    {
                        wlr_seat_pointer_notify_axis(seat, ms, wl_pointer_axis(ori), 0.0, 0,
                            WL_POINTER_AXIS_SOURCE_FINGER, WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL);
                        sent = true;
                    }
                }
                if (sent)
                {
                    wlr_seat_pointer_notify_frame(seat);
                }
                injecting = false;
            }
        }

        axes[0].coasting = false;
        axes[1].coasting = false;
        target_surface = nullptr;
    }

    void start_timer()
    {
        if (timer_running)
        {
            return;
        }
        last_tick = clock_t::now();
        timer_running = true;
        timer.set_timeout(TICK_MS, [this]() -> bool {
            const auto now = clock_t::now();
            auto& core = wf::get_core();
            wlr_seat* seat = core.get_current_seat();
            if (!seat || !target_surface || (seat->pointer_state.focused_surface != target_surface) ||
                (core.seat && (core.seat->get_keyboard_modifiers() != 0)))
            {
                axes[0].coasting = false;
                axes[1].coasting = false;
                target_surface = nullptr;
                timer_running = false;
                return false;
            }

            const double dt = std::clamp(std::chrono::duration<double>(now - last_tick).count(), 0.001, 0.05);
            last_tick = now;
            const double tau = std::max(0.05, double(deceleration_ms) / 1000.0);
            const double decay = std::exp(-dt / tau);
            const uint32_t ms = now_msec(now);

            injecting = true;
            bool any_active = false;
            bool sent_any = false;
            for (int ori = 0; ori < 2; ori++)
            {
                if (!axes[ori].coasting)
                {
                    continue;
                }
                axes[ori].coast_vel *= decay;
                if (std::abs(axes[ori].coast_vel) < STOP_VELOCITY)
                {
                    wlr_seat_pointer_notify_axis(seat, ms, wl_pointer_axis(ori), 0.0, 0,
                        WL_POINTER_AXIS_SOURCE_FINGER, WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL);
                    axes[ori].coasting = false;
                    sent_any = true;
                }
                else
                {
                    wlr_seat_pointer_notify_axis(seat, ms, wl_pointer_axis(ori), axes[ori].coast_vel * dt, 0,
                        WL_POINTER_AXIS_SOURCE_FINGER, WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL);
                    any_active = true;
                    sent_any = true;
                }
            }
            if (sent_any)
            {
                wlr_seat_pointer_notify_frame(seat);
            }
            injecting = false;

            if (!any_active)
            {
                target_surface = nullptr;
                timer_running = false;
            }
            return any_active;
        });
    }

    wf::signal::connection_t<wf::post_input_event_signal<wlr_pointer_axis_event>> on_axis =
        [this](wf::post_input_event_signal<wlr_pointer_axis_event>* signal) {
        if (injecting || !signal || !signal->event)
        {
            return;
        }
        const auto* ev = signal->event;
        const int ori = (ev->orientation == WL_POINTER_AXIS_HORIZONTAL_SCROLL) ? 1 : 0;

        if (ev->source != WL_POINTER_AXIS_SOURCE_FINGER)
        {
            if (ev->delta != 0.0)
            {
                stop_momentum(true);
                axes[0].has_motion = false;
                axes[1].has_motion = false;
            }
            return;
        }

        const auto now = clock_t::now();
        if (ev->delta != 0.0)
        {
            if (axes[0].coasting || axes[1].coasting || timer_running)
            {
                stop_momentum(false);
            }

            wlr_surface* surf = eligible_surface();
            if (!surf)
            {
                axes[ori].has_motion = false;
                return;
            }

            if (axes[ori].has_motion)
            {
                const double dt = std::chrono::duration<double>(now - axes[ori].last_motion).count();
                if ((dt > 0.0) && (dt < STALE_WINDOW_SEC) &&
                    ((axes[ori].vel == 0.0) || ((axes[ori].vel > 0.0) == (ev->delta > 0.0))))
                {
                    const double inst = ev->delta / std::max(dt, 0.004);
                    axes[ori].vel = 0.65 * inst + 0.35 * axes[ori].vel;
                }
                else
                {
                    axes[ori].vel = ev->delta / 0.012;
                }
            }
            else
            {
                axes[ori].vel = ev->delta / 0.012;
            }
            axes[ori].last_motion = now;
            axes[ori].has_motion = true;
            target_surface = surf;
            return;
        }

        // ev->delta == 0.0: finger lift (axis_stop).
        if (!axes[ori].has_motion)
        {
            return;
        }
        const double age = std::chrono::duration<double>(now - axes[ori].last_motion).count();
        const double v = axes[ori].vel;
        axes[ori].has_motion = false;
        axes[ori].vel = 0.0;

        wlr_surface* surf = eligible_surface();
        if (!surf || (surf != target_surface) || (age >= STALE_WINDOW_SEC) ||
            (std::abs(v) < double(min_start_velocity)))
        {
            return;
        }

        axes[ori].coasting = true;
        axes[ori].coast_vel = std::clamp(v, -MAX_VELOCITY, MAX_VELOCITY);
        start_timer();
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_hold_begin_event>> on_hold_begin =
        [this](wf::input_event_signal<wlr_pointer_hold_begin_event>*) {
        stop_momentum(true);
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_begin_event>> on_swipe_begin =
        [this](wf::input_event_signal<wlr_pointer_swipe_begin_event>*) {
        stop_momentum(true);
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_pinch_begin_event>> on_pinch_begin =
        [this](wf::input_event_signal<wlr_pointer_pinch_begin_event>*) {
        stop_momentum(true);
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_button_event>> on_button =
        [this](wf::input_event_signal<wlr_pointer_button_event>*) {
        stop_momentum(true);
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_keyboard_key_event>> on_key =
        [this](wf::input_event_signal<wlr_keyboard_key_event>* signal) {
        if (signal && signal->event && (signal->event->state == WL_KEYBOARD_KEY_STATE_PRESSED))
        {
            stop_momentum(true);
        }
    };

    wf::signal::connection_t<wf::pointer_focus_changed_signal> on_focus_changed =
        [this](wf::pointer_focus_changed_signal*) {
        wlr_seat* seat = wf::get_core().get_current_seat();
        if (!seat || (seat->pointer_state.focused_surface != target_surface))
        {
            stop_momentum(false);
        }
    };

  public:
    void init() override
    {
        wf::get_core().connect(&on_axis);
        wf::get_core().connect(&on_hold_begin);
        wf::get_core().connect(&on_swipe_begin);
        wf::get_core().connect(&on_pinch_begin);
        wf::get_core().connect(&on_button);
        wf::get_core().connect(&on_key);
        wf::get_core().connect(&on_focus_changed);
    }

    void fini() override
    {
        stop_momentum(false);
        on_axis.disconnect();
        on_hold_begin.disconnect();
        on_swipe_begin.disconnect();
        on_pinch_begin.disconnect();
        on_button.disconnect();
        on_key.disconnect();
        on_focus_changed.disconnect();
    }
};
} // namespace scroll_momentum

DECLARE_WAYFIRE_PLUGIN(scroll_momentum::plugin_t);
