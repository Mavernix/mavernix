// The plugin "fullscreen-desktops": a window that goes full screen gets a
// desktop of its own right after the current space, as on macOS from 10.7.
// When it leaves full screen, or goes away, that space goes too and the
// window is back on its origin desktop (or the nearest normal desktop if that
// one was removed).
//
// It also keeps the dock in front of the shell's overlays there, and exposes
// IPC methods so the shell's window overview can identify fullscreen spaces,
// remove normal desktops cleanly, and reorder spaces:
//   - "fullscreen-desktops/watch"
//   - "fullscreen-desktops/move-space"   (output-id, from, to)
//   - "fullscreen-desktops/remove-space" (output-id, index, first-desktop)
//
// The plugin is always loaded and has an option to switch it off: once a
// plugin sets the grid's size, Wayfire no longer follows vwidth itself, so
// this one has to go on doing it.

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <wayfire/core.hpp>
#include <wayfire/output-layout.hpp>
#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-helpers.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/util.hpp>
#include <wayfire/view-helpers.hpp>
#include <wayfire/workspace-set.hpp>

namespace fullscreen_desktops
{
// The slide back has ended by then, whatever the theme's timing.
constexpr int SLIDE_GIVEN_UP_MS = 400;

class screen_t : public wf::per_output_plugin_instance_t
{
    struct slot_t
    {
        // Empty once its window has left; the space stays until the slide away ends.
        std::weak_ptr<wf::toplevel_view_interface_t> view;
        // > 0 for a normal desktop, 0 for a fullscreen space.
        int desktop_id = 0;
        // For a fullscreen space: the desktop_id it should return to.
        int origin_desktop_id = 0;

        bool is_fullscreen() const { return desktop_id == 0; }
    };

    wf::option_wrapper_t<bool> enabled{"fullscreen-desktops/enabled"};
    wf::option_wrapper_t<int> wanted_count{"core/vwidth"};
    wf::option_wrapper_t<int> rows{"core/vheight"};

    // Ordered workspace columns from left to right.
    std::vector<slot_t> slots;
    int next_desktop_id = 1;
    // Wayfire looks after the grid until this plugin first changes it.
    bool took_over = false;
    // Column awaiting collapse after an animated exit transition; -1 if none.
    int pending_collapse_col = -1;
    wf::wl_timer<false> fit_timer;

    static std::vector<std::pair<wayfire_toplevel_view, wf::point_t>> snapshot_views(
        const std::shared_ptr<wf::workspace_set_t>& wset)
    {
        std::vector<std::pair<wayfire_toplevel_view, wf::point_t>> out;
        auto views = wset->get_views();
        out.reserve(views.size());
        for (auto& v : views)
        {
            out.emplace_back(v, wset->get_view_main_workspace(v));
        }
        return out;
    }

    static int map_move_col(int old_col, int from, int to)
    {
        if (old_col == from)
        {
            return to;
        }
        if ((from < to) && (old_col > from) && (old_col <= to))
        {
            return old_col - 1;
        }
        if ((from > to) && (old_col >= to) && (old_col < from))
        {
            return old_col + 1;
        }
        return old_col;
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

    int find(const wayfire_toplevel_view& view) const
    {
        for (size_t i = 0; i < slots.size(); i++)
        {
            if (slots[i].is_fullscreen() && (slots[i].view.lock().get() == view.get()))
            {
                return int(i);
            }
        }
        return -1;
    }

    int find_desktop_col(int desktop_id) const
    {
        if (desktop_id <= 0)
        {
            return -1;
        }
        for (size_t i = 0; i < slots.size(); i++)
        {
            if (slots[i].desktop_id == desktop_id)
            {
                return int(i);
            }
        }
        return -1;
    }

    int nearest_normal_col(int near_col, int exclude_col = -1, int min_col = 0) const
    {
        for (int dist = 1; dist < int(slots.size()); dist++)
        {
            const int left = near_col - dist;
            if ((left >= min_col) && (left != exclude_col) && (left < int(slots.size())) &&
                !slots[left].is_fullscreen())
            {
                return left;
            }
            const int right = near_col + dist;
            if ((right >= min_col) && (right != exclude_col) && (right < int(slots.size())) &&
                !slots[right].is_fullscreen())
            {
                return right;
            }
        }
        return -1;
    }

    void fit_grid()
    {
        took_over = true;
        output->wset()->set_workspace_grid_size({std::max(1, int(slots.size())), std::max(1, int(rows))});
    }

    void notify_changed()
    {
        if (on_changed)
        {
            on_changed();
        }
    }

    void collapse_column_views(int col)
    {
        auto wset = output->wset();
        const auto placed = snapshot_views(wset);
        for (const auto& [v, ws] : placed)
        {
            if (ws.x > col)
            {
                wset->move_to_workspace(v, {ws.x - 1, ws.y});
            }
        }
        const auto cur = wset->get_current_workspace();
        if (cur.x > col)
        {
            wset->set_workspace({cur.x - 1, cur.y});
        }
    }

    void finish_collapse()
    {
        if (pending_collapse_col < 0)
        {
            return;
        }
        const int col = pending_collapse_col;
        pending_collapse_col = -1;
        fit_timer.disconnect();

        collapse_column_views(col);
        fit_grid();
        notify_changed();
    }

    void sync_normal_count(bool apply_grid)
    {
        finish_collapse();

        auto wset = output->wset();
        bool changed = false;

        // Prune any fullscreen slots whose window vanished unexpectedly.
        for (int i = int(slots.size()) - 1; i >= 0; i--)
        {
            if (slots[i].is_fullscreen() && slots[i].view.expired())
            {
                slots.erase(slots.begin() + i);
                collapse_column_views(i);
                changed = true;
            }
        }

        int normal_count = 0;
        bool any_fullscreen = false;
        for (const auto& slot : slots)
        {
            if (slot.is_fullscreen())
            {
                any_fullscreen = true;
            }
            else
            {
                normal_count++;
            }
        }

        const int target = std::max(1, int(wanted_count));
        while (normal_count < target)
        {
            slots.push_back({{}, next_desktop_id++, 0});
            normal_count++;
            changed = true;
        }

        while (normal_count > target)
        {
            int idx = -1;
            for (int i = int(slots.size()) - 1; i >= 0; i--)
            {
                if (!slots[i].is_fullscreen())
                {
                    idx = i;
                    break;
                }
            }
            if (idx < 0)
            {
                break;
            }

            const int fallback = nearest_normal_col(idx, idx, 0);
            const auto placed = snapshot_views(wset);
            const int dest_fallback = (fallback > idx) ? (fallback - 1) : fallback;
            for (const auto& [v, ws] : placed)
            {
                if ((ws.x == idx) && (dest_fallback >= 0))
                {
                    wset->move_to_workspace(v, {dest_fallback, ws.y});
                }
                else if (ws.x > idx)
                {
                    wset->move_to_workspace(v, {ws.x - 1, ws.y});
                }
            }
            const auto cur = wset->get_current_workspace();
            if ((cur.x == idx) && (dest_fallback >= 0))
            {
                wset->set_workspace({dest_fallback, cur.y});
            }
            else if (cur.x > idx)
            {
                wset->set_workspace({cur.x - 1, cur.y});
            }

            slots.erase(slots.begin() + idx);
            normal_count--;
            changed = true;
        }

        if (apply_grid && (took_over || any_fullscreen))
        {
            fit_grid();
            if (changed)
            {
                notify_changed();
            }
        }
    }

    void enter(const wayfire_toplevel_view& view)
    {
        finish_collapse();
        sync_normal_count(false);

        auto wset = output->wset();
        const int max_col = std::max(0, int(slots.size()) - 1);
        const int cur_col = std::clamp(wset->get_current_workspace().x, 0, max_col);
        const int view_col = std::clamp(wset->get_view_main_workspace(view).x, 0, max_col);

        int origin_id =
            !slots[view_col].is_fullscreen() ? slots[view_col].desktop_id : slots[view_col].origin_desktop_id;
        if (find_desktop_col(origin_id) < 0)
        {
            const int fallback = nearest_normal_col(view_col, -1, 0);
            origin_id = (fallback >= 0) ? slots[fallback].desktop_id : 0;
        }

        const int insert_at = std::clamp(cur_col + 1, 1, int(slots.size()));
        const auto placed = snapshot_views(wset);
        const bool was_on_view_col = (cur_col == view_col);

        slots.insert(slots.begin() + insert_at, slot_t{view->weak_from_this(), 0, origin_id});
        fit_grid();

        for (const auto& [v, ws] : placed)
        {
            if ((topmost_parent(v).get() != view.get()) && (ws.x >= insert_at))
            {
                wset->move_to_workspace(v, {ws.x + 1, ws.y});
            }
        }

        const wf::point_t target{insert_at, 0};
        for (const auto& [v, ws] : placed)
        {
            if (topmost_parent(v).get() == view.get())
            {
                wset->move_to_workspace(v, target);
            }
        }
        wset->move_to_workspace(view, target);
        if (was_on_view_col)
        {
            wset->request_workspace(target);
        }
        notify_changed();
    }

    // `view` is the window that leaves; null when it is gone already.
    void leave(int index, const wayfire_toplevel_view& view)
    {
        if ((index < 0) || (index >= int(slots.size())))
        {
            return;
        }

        auto wset = output->wset();
        const int origin_id = slots[index].origin_desktop_id;
        int home_before = find_desktop_col(origin_id);
        if (home_before < 0)
        {
            const int min_normal = ((slots.size() > 2) && (index > 1)) ? 1 : 0;
            home_before = nearest_normal_col(index, index, min_normal);
            if (home_before < 0)
            {
                home_before = nearest_normal_col(index, index, 0);
            }
        }

        const bool was_there = (wset->get_current_workspace().x == index);
        if (home_before >= 0)
        {
            if (view)
            {
                wset->move_to_workspace(view, {home_before, 0});
                const auto placed = snapshot_views(wset);
                for (const auto& [v, ws] : placed)
                {
                    if ((v.get() != view.get()) && (topmost_parent(v).get() == view.get()))
                    {
                        wset->move_to_workspace(v, {home_before, 0});
                    }
                }
            }
        }

        slots.erase(slots.begin() + index);

        if (was_there && (home_before >= 0))
        {
            pending_collapse_col = index;
            wset->request_workspace({home_before, 0});
            fit_timer.set_timeout(SLIDE_GIVEN_UP_MS, [=]() { finish_collapse(); });
            notify_changed();
        }
        else
        {
            pending_collapse_col = index;
            finish_collapse();
        }
    }

    // Gives the window a desktop or takes it away, as its state asks for.
    void look_at(const wayfire_toplevel_view& window)
    {
        if (!window)
        {
            return;
        }
        finish_collapse();
        const int slot = find(window);
        const bool here = window->is_mapped() && !window->minimized && (window->get_output() == output) &&
                          (window->get_wset() == output->wset());
        const bool wants = enabled && here && !window->parent &&
                           (window->pending_fullscreen() || window->toplevel()->current().fullscreen);
        if (wants && (slot < 0))
        {
            enter(window);
        }
        else if (!wants && (slot >= 0))
        {
            leave(slot, here ? window : nullptr);
        }
        else
        {
            notify_changed();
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

    wf::signal::connection_t<wf::view_fullscreen_signal> on_fullscreen = [this](wf::view_fullscreen_signal* ev) {
        if (!ev->view || (ev->view->get_output() != output))
        {
            return;
        }
        finish_collapse();
        const int index = find(ev->view);
        if (enabled && ev->state && (index < 0) && ev->view->is_mapped() && !ev->view->minimized && !ev->view->parent)
        {
            enter(ev->view);
        }
        else if (!ev->state && (index >= 0))
        {
            leave(index, ev->view);
        }
        else
        {
            notify_changed();
        }
    };

    wf::signal::connection_t<wf::view_mapped_signal> on_mapped = [this](wf::view_mapped_signal* ev) {
        auto toplevel = wf::toplevel_cast(ev->view);
        if (toplevel && (toplevel->get_output() == output))
        {
            look_at(toplevel);
        }
        put_below_dock(ev->view);
    };

    wf::signal::connection_t<wf::view_minimized_signal> on_minimized = [this](wf::view_minimized_signal* ev) {
        look_at(ev->view);
    };

    // Closed, minimized or gone to another screen.
    wf::signal::connection_t<wf::view_disappeared_signal> on_disappeared = [this](wf::view_disappeared_signal* ev) {
        auto toplevel = wf::toplevel_cast(ev->view);
        if (!toplevel || (ev->view->get_output() != output))
        {
            return;
        }
        finish_collapse();
        const int index = find(toplevel);
        if (index >= 0)
        {
            leave(index, nullptr);
        }
    };

    wf::signal::connection_t<wf::view_moved_to_wset_signal> on_moved_to_screen =
        [this](wf::view_moved_to_wset_signal* ev) { look_at(ev->view); };

    // Keep pending_collapse_col intact until the slide timer finishes so
    // workspace changes don't snap the remaining columns mid-transition.
    wf::signal::connection_t<wf::workspace_changed_signal> on_workspace_changed =
        [this](wf::workspace_changed_signal*) { notify_changed(); };

  public:
    std::function<void()> on_changed;

    int column_shown() const { return output->wset()->get_current_workspace().x; }

    int slot_count() const { return int(slots.size()); }

    bool is_col_fullscreen(int col) const
    {
        return (col >= 0) && (col < int(slots.size())) && slots[col].is_fullscreen();
    }

    std::string output_name() const { return output->to_string(); }

    bool current_is_fullscreen() const
    {
        auto wset = output->wset();
        const int cur = wset->get_current_workspace().x;
        for (size_t i = 0; i < slots.size(); i++)
        {
            if (!slots[i].is_fullscreen())
            {
                continue;
            }
            int col = int(i);
            if ((pending_collapse_col >= 0) && (col >= pending_collapse_col))
            {
                col += 1;
            }
            if (col == cur)
            {
                return true;
            }
        }
        for (auto& v : wset->get_views(wf::WSET_MAPPED_ONLY | wf::WSET_CURRENT_WORKSPACE))
        {
            if (v->toplevel()->current().fullscreen)
            {
                return true;
            }
        }
        return false;
    }

    bool move_space(int from, int to)
    {
        finish_collapse();
        sync_normal_count(took_over);

        const int count = int(slots.size());
        if ((from < 0) || (from >= count) || (to < 0) || (to >= count) || (from == to))
        {
            return false;
        }

        slot_t moved = std::move(slots[from]);
        slots.erase(slots.begin() + from);
        slots.insert(slots.begin() + to, std::move(moved));

        auto wset = output->wset();
        const auto placed = snapshot_views(wset);
        for (const auto& [v, ws] : placed)
        {
            const int next_x = map_move_col(ws.x, from, to);
            if (next_x != ws.x)
            {
                wset->move_to_workspace(v, {next_x, ws.y});
            }
        }

        const auto cur = wset->get_current_workspace();
        const int next_cur = map_move_col(cur.x, from, to);
        if (next_cur != cur.x)
        {
            wset->set_workspace({next_cur, cur.y});
        }

        notify_changed();
        return true;
    }

    bool remove_space(int col, int first_desktop)
    {
        finish_collapse();
        sync_normal_count(took_over);

        if ((col < first_desktop) || (col < 0) || (col >= int(slots.size())) || slots[col].is_fullscreen())
        {
            return false;
        }

        // Prefer shifting this desktop's windows left to an earlier normal
        // desktop, falling back to the nearest later normal desktop.
        int target = -1;
        for (int i = col - 1; i >= first_desktop; i--)
        {
            if (!slots[i].is_fullscreen())
            {
                target = i;
                break;
            }
        }
        if (target < 0)
        {
            for (int i = col + 1; i < int(slots.size()); i++)
            {
                if (!slots[i].is_fullscreen())
                {
                    target = i;
                    break;
                }
            }
        }
        if (target < 0)
        {
            return false;
        }

        auto wset = output->wset();
        const auto placed = snapshot_views(wset);
        const auto cur = wset->get_current_workspace();

        slots.erase(slots.begin() + col);

        auto remap_removed = [col, target](int x) {
            if (x == col)
            {
                return (target > col) ? (target - 1) : target;
            }
            return (x > col) ? (x - 1) : x;
        };

        for (const auto& [v, ws] : placed)
        {
            const int dest = remap_removed(ws.x);
            if (dest != ws.x)
            {
                wset->move_to_workspace(v, {dest, ws.y});
            }
        }

        const int next_cur = remap_removed(cur.x);
        if (next_cur != cur.x)
        {
            wset->set_workspace({next_cur, cur.y});
        }

        fit_grid();
        notify_changed();
        return true;
    }

    wf::json_t state_json() const
    {
        auto wset = output->wset();
        const auto cur = wset->get_current_workspace();
        const auto grid = wset->get_workspace_grid_size();

        wf::json_t fs_cols = wf::json_t::array();
        bool cur_is_fs_slot = false;
        for (size_t i = 0; i < slots.size(); i++)
        {
            if (!slots[i].is_fullscreen())
            {
                continue;
            }
            int col = int(i);
            if ((pending_collapse_col >= 0) && (col >= pending_collapse_col))
            {
                col += 1;
            }
            fs_cols.append(col);
            if (col == cur.x)
            {
                cur_is_fs_slot = true;
            }
        }

        bool view_fs_on_cur = false;
        for (auto& v : wset->get_views(wf::WSET_MAPPED_ONLY | wf::WSET_CURRENT_WORKSPACE))
        {
            if (v->toplevel()->current().fullscreen)
            {
                view_fs_on_cur = true;
                break;
            }
        }

        wf::json_t msg;
        msg["event"] = "fullscreen-desktops-changed";
        msg["output-id"] = static_cast<int64_t>(output->get_id());
        msg["output"] = output->to_string();
        msg["current"] = cur.x;
        msg["count"] = grid.width;
        msg["fullscreen"] = std::move(fs_cols);
        msg["current-has-fullscreen"] = cur_is_fs_slot || view_fs_on_cur;
        return msg;
    }

    void init() override
    {
        const int initial = std::max(1, int(wanted_count));
        slots.reserve(initial);
        for (int i = 0; i < initial; i++)
        {
            slots.push_back({{}, next_desktop_id++, 0});
        }

        output->connect(&on_fullscreen);
        output->connect(&on_mapped);
        output->connect(&on_minimized);
        output->connect(&on_disappeared);
        output->connect(&on_workspace_changed);
        wf::get_core().connect(&on_moved_to_screen);
        wanted_count.set_callback([this]() { sync_normal_count(true); });
        enabled.set_callback([this]() { look_at_all(); });

        // Pick up any already-mapped fullscreen views (e.g. after output hotplug).
        look_at_all();
    }

    void fini() override
    {
        fit_timer.disconnect();
        on_workspace_changed.disconnect();
        on_fullscreen.disconnect();
        on_mapped.disconnect();
        on_minimized.disconnect();
        on_disappeared.disconnect();
        on_moved_to_screen.disconnect();
        if (took_over)
        {
            slots.clear();
            output->wset()->set_workspace_grid_size({std::max(1, int(wanted_count)), std::max(1, int(rows))});
        }
    }
};

class plugin_t : public wf::per_output_plugin_t<screen_t>
{
    wf::shared_data::ref_ptr_t<wf::ipc::method_repository_t> repo;
    std::vector<wf::ipc::client_interface_t*> watchers;

    void broadcast(screen_t* inst)
    {
        if (watchers.empty())
        {
            return;
        }
        const wf::json_t msg = inst->state_json();
        for (auto* client : watchers)
        {
            client->send_json(msg);
        }
    }

    screen_t* instance_for(const wf::json_t& data)
    {
        const auto id_opt = wf::ipc::json_get_optional_int64(data, "output-id");
        wf::output_t* out = nullptr;
        if (id_opt.has_value())
        {
            out = wf::ipc::find_output_by_id(int32_t(*id_opt));
        }
        else if (!wf::get_core().output_layout->get_outputs().empty())
        {
            out = wf::get_core().output_layout->get_outputs().front();
        }
        if (!out || !output_instance.count(out))
        {
            return nullptr;
        }
        return output_instance[out].get();
    }

    wf::ipc::method_callback_full on_watch = [=](const wf::json_t&, wf::ipc::client_interface_t* client) {
        if (std::find(watchers.begin(), watchers.end(), client) == watchers.end())
        {
            watchers.push_back(client);
            for (const auto& [output, inst] : output_instance)
            {
                client->send_json(inst->state_json());
            }
        }
        return wf::ipc::json_ok();
    };

    wf::ipc::method_callback on_move_space = [=](const wf::json_t& data) {
        auto* inst = instance_for(data);
        if (!inst)
        {
            return wf::ipc::json_error("unknown output");
        }
        const int from = int(wf::ipc::json_get_int64(data, "from"));
        const int to = int(wf::ipc::json_get_int64(data, "to"));
        if (!inst->move_space(from, to))
        {
            return wf::ipc::json_error("invalid move-space indices");
        }
        return wf::ipc::json_ok();
    };

    wf::ipc::method_callback on_remove_space = [=](const wf::json_t& data) {
        auto* inst = instance_for(data);
        if (!inst)
        {
            return wf::ipc::json_error("unknown output");
        }
        const int index = int(wf::ipc::json_get_int64(data, "index"));
        const int first_desktop = int(wf::ipc::json_get_optional_int64(data, "first-desktop").value_or(0));
        if (!inst->remove_space(index, first_desktop))
        {
            return wf::ipc::json_error("cannot remove space");
        }
        return wf::ipc::json_ok();
    };

    wf::signal::connection_t<wf::ipc::client_disconnected_signal> on_client_disconnected =
        [=](wf::ipc::client_disconnected_signal* ev) {
        watchers.erase(std::remove(watchers.begin(), watchers.end(), ev->client), watchers.end());
    };

  public:
    void handle_new_output(wf::output_t* output) override
    {
        per_output_plugin_t::handle_new_output(output);
        if (output_instance.count(output))
        {
            auto* inst = output_instance[output].get();
            inst->on_changed = [this, inst]() { broadcast(inst); };
        }
    }

    void init() override
    {
        per_output_plugin_t::init();
        repo->register_method("fullscreen-desktops/watch", on_watch);
        repo->register_method("fullscreen-desktops/move-space", on_move_space);
        repo->register_method("fullscreen-desktops/remove-space", on_remove_space);
        repo->connect(&on_client_disconnected);
    }

    void fini() override
    {
        on_client_disconnected.disconnect();
        repo->unregister_method("fullscreen-desktops/remove-space");
        repo->unregister_method("fullscreen-desktops/move-space");
        repo->unregister_method("fullscreen-desktops/watch");
        watchers.clear();
        per_output_plugin_t::fini();
    }
};
} // namespace fullscreen_desktops

DECLARE_WAYFIRE_PLUGIN(fullscreen_desktops::plugin_t);
