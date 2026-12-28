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
#include <memory>
#include <string>
#include <vector>

#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/scene.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/util.hpp>
#include <wayfire/view.hpp>
#include <wayfire/view-helpers.hpp>
#include <wayfire/workspace-set.hpp>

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
    wf::wl_idle_call order_soon;
    wf::wl_timer<false> slide_given_up;

    int column_shown() const { return output->wset()->get_current_workspace().x; }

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
    // Surfaces come there by being mapped or, mapped already, by changing
    // their layer, which only the scene tells.
    void put_below_dock() const
    {
        const auto layer = output->node_for_layer(wf::scene::layer::OVERLAY);
        // The front one first, up to the dock.
        std::vector<wf::scene::node_ptr> above;
        for (const auto& node : layer->get_children())
        {
            const auto surface = wf::node_to_view(node);
            const std::string name = surface ? surface->get_app_id() : "";
            if (name == "mavernix-dock")
            {
                for (const auto& one : above)
                {
                    wf::scene::readd_back(layer, one);
                }
                return;
            }
            if ((name == "mavernix-app-grid") || (name == "mavernix-window-overview") ||
                (name == "desktop-notifications"))
            {
                above.push_back(node);
            }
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
    };
    // Not at once: the scene is still being changed.
    wf::signal::connection_t<wf::scene::root_node_update_signal> on_scene_changed =
        [this](wf::scene::root_node_update_signal* event) {
        if (event->flags & wf::scene::update_flag::CHILDREN_LIST)
        {
            order_soon.run_once([this]() { put_below_dock(); });
        }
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
        soon.run_once([this]() { arrange(); });
    };

  public:
    void init() override
    {
        ordinary = std::max(1, int(wanted_count));
        output->connect(&on_fullscreen);
        output->connect(&on_mapped);
        output->connect(&on_minimized);
        output->connect(&on_disappeared);
        output->connect(&on_desktop_changed);
        wf::get_core().scene()->connect(&on_scene_changed);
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
        on_scene_changed.disconnect();
        soon.disconnect();
        order_soon.disconnect();
        slide_given_up.disconnect();
    }
};
} // namespace fullscreen_desktops

DECLARE_WAYFIRE_PLUGIN(wf::per_output_plugin_t<fullscreen_desktops::screen_t>);
