// The plugin "fullscreen-desktops": a window that goes full screen gets a
// desktop of its own, as on macOS from 10.7. When it leaves full screen, or
// goes away, that desktop goes too and the window is back on the one it
// came from.
//
// These desktops stand after the ordinary ones, whose numbers and count
// ([core] vwidth) therefore never change. Every change ends in arrange(),
// which puts the grid and the windows where they belong and does nothing
// when they are there already.
//
// It also keeps the dock in front of the shell's overlays there.
//
// The plugin is always loaded and has an option to switch it off: once a
// plugin sets the grid's size, Wayfire no longer follows vwidth itself, so
// this one has to go on doing it.

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <wayfire/core.hpp>
#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-helpers.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/seat.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/util.hpp>
#include <wayfire/view-helpers.hpp>
#include <wayfire/workspace-set.hpp>
#include <wlr/types/wlr_pointer.h>

namespace fullscreen_desktops
{
// The slide back has ended by then, whatever the theme's timing.
constexpr int SLIDE_GIVEN_UP_MS = 2500;

class screen_t : public wf::per_output_plugin_instance_t
{
    struct own_desktop_t
    {
        // Empty once its window has left; the desktop stays until the slide
        // away from it has ended.
        std::weak_ptr<wf::toplevel_view_interface_t> window;
        // The ordinary desktop the window came from.
        int home = 0;
    };

    wf::option_wrapper_t<bool> enabled{"fullscreen-desktops/enabled"};
    wf::option_wrapper_t<int> wanted_count{"core/vwidth"};

    std::vector<own_desktop_t> own;
    // How many ordinary desktops the windows are arranged for.
    int ordinary = 1;
    // Wayfire looks after the grid until this plugin first changes it.
    bool took_over = false;

    wf::wl_idle_call soon;
    wf::wl_timer<false> slide_given_up;

    std::function<void(const std::string&, bool)> on_state_changed;

    int column_of(const wayfire_toplevel_view& window) const
    {
        return output->wset()->get_view_main_workspace(window).x;
    }

    int find(const wayfire_toplevel_view& window) const
    {
        for (size_t i = 0; i < own.size(); i++)
        {
            if (own[i].window.lock().get() == window.get())
            {
                return int(i);
            }
        }
        return -1;
    }

    void put(const wayfire_toplevel_view& window, int column) const
    {
        if (column_of(window) != column)
        {
            output->wset()->move_to_workspace(window, {column, 0});
        }
    }

    // A dialog goes where its window goes.
    static wayfire_toplevel_view topmost_parent(wayfire_toplevel_view window)
    {
        while (window->parent)
        {
            window = window->parent;
        }
        return window;
    }

    // Puts everything in its place: takes away the empty desktops nobody is
    // looking at, follows the number of ordinary ones, sizes the grid.
    void arrange()
    {
        const int now_ordinary = std::max(1, int(wanted_count));
        if (!took_over && own.empty())
        {
            ordinary = now_ordinary;
            return;
        }

        auto wset = output->wset();
        const int shown = column_shown();

        // Where each of the old own desktops is now; -1 for gone.
        std::vector<int> now_at;
        std::vector<own_desktop_t> kept;
        for (size_t i = 0; i < own.size(); i++)
        {
            own[i].home = std::min(own[i].home, now_ordinary - 1);
            if (own[i].window.expired() && (shown != ordinary + int(i)))
            {
                now_at.push_back(-1);
                continue;
            }
            now_at.push_back(now_ordinary + int(kept.size()));
            kept.push_back(own[i]);
        }

        // Which column each window goes to, noted before anything moves.
        std::vector<std::pair<wayfire_toplevel_view, int>> moves;
        for (const auto& window : wset->get_views())
        {
            const int column = column_of(window);
            const int slot = find(topmost_parent(window));
            if (slot >= 0)
            {
                moves.push_back({window, now_at[slot]});
            }
            else if ((column >= ordinary) && (column - ordinary < int(own.size())))
            {
                // Opened over a full-screen window.
                const int place = now_at[column - ordinary];
                moves.push_back({window, place >= 0 ? place : own[column - ordinary].home});
            }
            else if (column >= now_ordinary)
            {
                moves.push_back({window, now_ordinary - 1});
            }
        }

        int show = shown;
        if (shown >= ordinary)
        {
            const size_t slot = shown - ordinary;
            show = (slot < now_at.size()) && (now_at[slot] >= 0) ? now_at[slot] : now_ordinary - 1;
        }

        own = std::move(kept);
        ordinary = now_ordinary;
        const wf::dimensions_t before = wset->get_workspace_grid_size();
        const wf::dimensions_t after{ordinary + int(own.size()), before.height};

        // Columns must exist while something moves into or out of them.
        if (after.width > before.width)
        {
            wset->set_workspace_grid_size(after);
            took_over = true;
        }
        for (const auto& [window, column] : moves)
        {
            put(window, column);
        }
        if (show != shown)
        {
            wset->set_workspace({show, 0});
        }
        if (after.width < before.width)
        {
            wset->set_workspace_grid_size(after);
            took_over = true;
        }
        if (on_state_changed)
        {
            on_state_changed(output_name(), current_is_fullscreen());
        }
    }

    void give_desktop(const wayfire_toplevel_view& window)
    {
        arrange();
        const int from = std::max(0, column_of(window));
        const int home = from < ordinary                     ? from
                         : from - ordinary < int(own.size()) ? own[from - ordinary].home
                                                             : ordinary - 1;
        const bool in_view = from == column_shown();

        own.push_back({window->weak_from_this(), home});
        arrange();
        if (in_view)
        {
            output->wset()->request_workspace({ordinary + int(own.size()) - 1, 0});
        }
    }

    void take_desktop(int slot, const wayfire_toplevel_view& window)
    {
        const int home = std::min(own[slot].home, ordinary - 1);
        const bool in_view = column_shown() == ordinary + slot;

        own[slot].window.reset();
        if (window)
        {
            put(window, home);
        }
        if (in_view)
        {
            // The empty desktop goes when the slide away from it has ended.
            output->wset()->request_workspace({home, 0});
            slide_given_up.set_timeout(SLIDE_GIVEN_UP_MS, [this, home]() {
                const int slot = column_shown() - ordinary;
                if ((slot >= 0) && (slot < int(own.size())) && own[slot].window.expired())
                {
                    output->wset()->set_workspace({home, 0});
                }
                arrange();
            });
        }
        soon.run_once([this]() { arrange(); });
    }

    // Gives the window a desktop or takes it away, as its state asks for.
    void look_at(const wayfire_toplevel_view& window)
    {
        if (!window)
        {
            return;
        }
        const int slot = find(window);
        const bool here = window->is_mapped() && !window->minimized && (window->get_output() == output) &&
                          (window->get_wset() == output->wset());
        const bool wants = enabled && here && !window->parent && window->pending_fullscreen();
        if (wants && (slot < 0))
        {
            give_desktop(window);
        }
        else if (!wants && (slot >= 0))
        {
            take_desktop(slot, here ? window : nullptr);
        }
    }

    // Over a full-screen window the shell's overlays share the overlay layer
    // with the dock, which has to stay in front of them.
    void put_below_dock(const wayfire_view& surface) const
    {
        const std::string name = surface->get_app_id();
        const bool known =
            (name == "mavernix-app-grid") || (name == "mavernix-window-overview") || (name == "desktop-notifications");
        if (known && (wf::get_view_layer(surface) == wf::scene::layer::OVERLAY))
        {
            wf::scene::readd_back(output->node_for_layer(wf::scene::layer::OVERLAY), surface->get_root_node());
        }
    }

    void look_at_all()
    {
        for (const auto& window : output->wset()->get_views())
        {
            look_at(window);
        }
    }

    wf::signal::connection_t<wf::view_fullscreen_signal> on_fullscreen = [this](wf::view_fullscreen_signal* event) {
        look_at(event->view);
    };
    wf::signal::connection_t<wf::view_mapped_signal> on_mapped = [this](wf::view_mapped_signal* event) {
        look_at(wf::toplevel_cast(event->view));
        put_below_dock(event->view);
    };
    wf::signal::connection_t<wf::view_minimized_signal> on_minimized = [this](wf::view_minimized_signal* event) {
        look_at(event->view);
    };

    // Closed, minimized or gone to another screen.
    wf::signal::connection_t<wf::view_disappeared_signal> on_disappeared = [this](wf::view_disappeared_signal* event) {
        const auto window = wf::toplevel_cast(event->view);
        const int slot = window ? find(window) : -1;
        if (slot >= 0)
        {
            take_desktop(slot, nullptr);
        }
    };

    wf::signal::connection_t<wf::view_moved_to_wset_signal> on_moved_to_screen =
        [this](wf::view_moved_to_wset_signal* event) { look_at(event->view); };

    // Not at once: the plugin that slides between desktops is still at it.
    wf::signal::connection_t<wf::workspace_changed_signal> on_desktop_changed = [this](wf::workspace_changed_signal*) {
        if (on_state_changed)
        {
            on_state_changed(output_name(), current_is_fullscreen());
        }
        soon.run_once([this]() { arrange(); });
    };

  public:
    bool is_col_fullscreen(int col) const
    {
        return (col >= ordinary) && (col - ordinary < int(own.size())) && !own[col - ordinary].window.expired();
    }

    int slot_count() const { return ordinary + int(own.size()); }

    int column_shown() const { return output->wset()->get_current_workspace().x; }

    std::string output_name() const { return output->to_string(); }

    bool current_is_fullscreen() const { return is_col_fullscreen(column_shown()); }

    void set_state_callback(std::function<void(const std::string&, bool)> cb) { on_state_changed = std::move(cb); }

    void init() override
    {
        ordinary = std::max(1, int(wanted_count));
        output->connect(&on_fullscreen);
        output->connect(&on_mapped);
        output->connect(&on_minimized);
        output->connect(&on_disappeared);
        output->connect(&on_desktop_changed);
        wf::get_core().connect(&on_moved_to_screen);
        wanted_count.set_callback([this]() { arrange(); });
        enabled.set_callback([this]() { look_at_all(); });
        look_at_all();
    }

    void fini() override
    {
        on_fullscreen.disconnect();
        on_mapped.disconnect();
        on_minimized.disconnect();
        on_disappeared.disconnect();
        on_desktop_changed.disconnect();
        on_moved_to_screen.disconnect();
        soon.disconnect();
        slide_given_up.disconnect();
    }
};
class plugin_t : public wf::per_output_plugin_t<screen_t>
{
    wf::shared_data::ref_ptr_t<wf::ipc::method_repository_t> repo;
    std::vector<wf::ipc::client_interface_t*> watchers;

    wf::output_t* swipe_output = nullptr;
    int swipe_fingers = 0;
    double swipe_dx = 0.0;
    double swipe_dy = 0.0;
    double last_swipe_sunk = -1.0;

    void broadcast_state(const std::string& out_name, bool has_fullscreen)
    {
        if (watchers.empty())
        {
            return;
        }
        wf::json_t msg;
        msg["event"] = "fullscreen-desktops-changed";
        msg["output"] = out_name;
        msg["has-fullscreen"] = has_fullscreen;
        for (auto* client : watchers)
        {
            client->send_json(msg);
        }
    }

    void broadcast_swipe(const std::string& out_name, bool active, double sunk)
    {
        if (watchers.empty())
        {
            return;
        }
        wf::json_t msg;
        msg["event"] = "fullscreen-desktops-swipe";
        msg["output"] = out_name;
        msg["active"] = active;
        msg["sunk"] = sunk;
        for (auto* client : watchers)
        {
            client->send_json(msg);
        }
    }

    wf::ipc::method_callback_full on_watch = [=](const wf::json_t&, wf::ipc::client_interface_t* client) {
        if (std::find(watchers.begin(), watchers.end(), client) == watchers.end())
        {
            watchers.push_back(client);
            for (auto& [out, inst] : output_instance)
            {
                wf::json_t msg;
                msg["event"] = "fullscreen-desktops-changed";
                msg["output"] = out->to_string();
                msg["has-fullscreen"] = inst->current_is_fullscreen();
                client->send_json(msg);
            }
        }
        return wf::ipc::json_ok();
    };

    wf::signal::connection_t<wf::ipc::client_disconnected_signal> on_client_disconnected =
        [=](wf::ipc::client_disconnected_signal* ev) {
        watchers.erase(std::remove(watchers.begin(), watchers.end(), ev->client), watchers.end());
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_begin_event>> on_swipe_begin =
        [=](wf::input_event_signal<wlr_pointer_swipe_begin_event>* ev) {
        if (!ev->event || ev->event->fingers < 3)
        {
            swipe_fingers = 0;
            return;
        }
        swipe_output = wf::get_core().seat->get_active_output();
        swipe_fingers = ev->event->fingers;
        swipe_dx = 0.0;
        swipe_dy = 0.0;
        last_swipe_sunk = -1.0;
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_update_event>> on_swipe_update =
        [=](wf::input_event_signal<wlr_pointer_swipe_update_event>* ev) {
        if (!ev->event || swipe_fingers < 3 || !swipe_output || !output_instance.count(swipe_output))
        {
            return;
        }
        swipe_dx += ev->event->dx;
        swipe_dy += ev->event->dy;
        if (std::abs(swipe_dx) < 8.0 || std::abs(swipe_dx) < std::abs(swipe_dy) * 1.15)
        {
            return;
        }
        auto* inst = output_instance[swipe_output].get();
        const int cur = inst->column_shown();
        const bool cur_fs = inst->is_col_fullscreen(cur);
        const int target = swipe_dx < 0 ? cur + 1 : cur - 1;
        if (target < 0 || target >= inst->slot_count())
        {
            return;
        }
        const bool target_fs = inst->is_col_fullscreen(target);
        if (cur_fs == target_fs)
        {
            return;
        }
        const double p = std::clamp(std::abs(swipe_dx) / 320.0, 0.0, 1.0);
        const double sunk = cur_fs ? (1.0 - p) : p;
        if (last_swipe_sunk < 0.0 || std::abs(sunk - last_swipe_sunk) >= 0.008)
        {
            last_swipe_sunk = sunk;
            broadcast_swipe(inst->output_name(), true, sunk);
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_end_event>> on_swipe_end =
        [=](wf::input_event_signal<wlr_pointer_swipe_end_event>*) {
        if (swipe_output && last_swipe_sunk >= 0.0)
        {
            broadcast_swipe(swipe_output->to_string(), false, last_swipe_sunk);
        }
        swipe_output = nullptr;
        swipe_fingers = 0;
        swipe_dx = 0.0;
        swipe_dy = 0.0;
        last_swipe_sunk = -1.0;
    };

  public:
    void handle_new_output(wf::output_t* out) override
    {
        wf::per_output_plugin_t<screen_t>::handle_new_output(out);
        if (output_instance.count(out))
        {
            output_instance[out]->set_state_callback(
                [this](const std::string& name, bool has_fs) { broadcast_state(name, has_fs); });
        }
    }

    void init() override
    {
        wf::per_output_plugin_t<screen_t>::init();
        for (auto& [out, inst] : output_instance)
        {
            inst->set_state_callback([this](const std::string& name, bool has_fs) { broadcast_state(name, has_fs); });
        }
        repo->register_method("fullscreen-desktops/watch", on_watch);
        repo->connect(&on_client_disconnected);
        wf::get_core().connect(&on_swipe_begin);
        wf::get_core().connect(&on_swipe_update);
        wf::get_core().connect(&on_swipe_end);
    }

    void fini() override
    {
        on_swipe_end.disconnect();
        on_swipe_update.disconnect();
        on_swipe_begin.disconnect();
        on_client_disconnected.disconnect();
        repo->unregister_method("fullscreen-desktops/watch");
        watchers.clear();
        wf::per_output_plugin_t<screen_t>::fini();
    }
};
} // namespace fullscreen_desktops

DECLARE_WAYFIRE_PLUGIN(fullscreen_desktops::plugin_t);
