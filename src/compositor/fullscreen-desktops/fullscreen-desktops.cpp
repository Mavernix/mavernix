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
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <wayfire/config/config-manager.hpp>
#include <wayfire/core.hpp>
#include <wayfire/output-layout.hpp>
#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/render.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-helpers.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/seat.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/txn/transaction-manager.hpp>
#include <wayfire/util.hpp>
#include <wayfire/util/duration.hpp>
#include <wayfire/view-transform.hpp>
#include <wayfire/view-helpers.hpp>
#include <wayfire/workspace-set.hpp>

namespace fullscreen_desktops
{
// The slide back has ended by then, whatever the theme's timing.
constexpr int SLIDE_GIVEN_UP_MS = 800;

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
    wf::wl_timer<false> restore_vswitch_timer;
    std::string saved_vswitch_duration;

    void restore_vswitch_duration_now()
    {
        restore_vswitch_timer.disconnect();
        if (!saved_vswitch_duration.empty())
        {
            if (auto opt = wf::get_core().config->get_option("vswitch/duration"))
            {
                opt->set_value_str(saved_vswitch_duration);
            }
            saved_vswitch_duration.clear();
        }
    }

    void request_workspace_slow(const wf::point_t& target, int ms)
    {
        if (auto opt = wf::get_core().config->get_option("vswitch/duration"))
        {
            if (saved_vswitch_duration.empty())
            {
                saved_vswitch_duration = opt->get_value_str();
            }
            opt->set_value_str(std::to_string(ms) + "ms cubic-bezier 0.3 0.525 0.25 1.0");
            output->wset()->request_workspace(target);
            restore_vswitch_timer.set_timeout(ms + 40, [this]() { restore_vswitch_duration_now(); });
            return;
        }
        output->wset()->request_workspace(target);
    }

    const std::string FS_TRANSFORMER = "fullscreen-desktops-fade-scale";
    const std::string FS_HIDE_TRANSFORMER = "fullscreen-desktops-hide";
    struct fs_anim_t
    {
        std::weak_ptr<wf::toplevel_view_interface_t> view;
        wf::animation::simple_animation_t progress;
        double start_scale_x = 0.88;
        double start_scale_y = 0.88;
        double start_tx = 0.0;
        double start_ty = 0.0;
        double start_alpha = 1.0;
        explicit fs_anim_t(int ms, wf::animation::smoothing::smooth_function curve = wf::animation::smoothing::linear,
            const char* curve_name = "linear")
            : progress(
                  wf::create_option<wf::animation_description_t>(wf::animation_description_t{ms, curve, curve_name}))
        {}
    };
    struct fs_overlay_anim_t
    {
        std::weak_ptr<wf::toplevel_view_interface_t> view;
        std::shared_ptr<wf::auxilliary_buffer_t> snapshot;
        std::shared_ptr<wf::auxilliary_buffer_t> new_snapshot;
        wf::geometry_t old_local{0, 0, 0, 0};
        wf::geometry_t new_local{0, 0, 0, 0};
        wf::animation::simple_animation_t progress;
        double progress_val = 0.0;
        bool refreshed = false;
        explicit fs_overlay_anim_t(int ms)
            : progress(wf::create_option<wf::animation_description_t>(
                  wf::animation_description_t{ms, wf::animation::smoothing::get_cubic_bezier(0.3, 0.525, 0.25, 1.0),
                      "cubic-bezier 0.3 0.525 0.25 1.0"}))
        {}
    };
    struct pending_zoom_t
    {
        wf::toplevel_view_interface_t* view;
        wf::geometry_t geom;
        std::chrono::steady_clock::time_point armed_at;
        int duration_ms = 160;
        double start_alpha = 1.0;
        bool linear = true;
        std::shared_ptr<wf::auxilliary_buffer_t> snapshot;
    };
    std::vector<std::unique_ptr<fs_anim_t>> active_anims;
    std::vector<std::unique_ptr<fs_overlay_anim_t>> active_overlays;
    std::vector<pending_zoom_t> pending_zooms;
    bool anim_hook_active = false;
    bool overlay_hook_active = false;

    void set_view_hidden(const wayfire_toplevel_view& view, bool hidden) const
    {
        if (!view)
        {
            return;
        }
        auto tnode = view->get_transformed_node();
        auto existing = tnode->get_transformer<wf::scene::view_2d_transformer_t>(FS_HIDE_TRANSFORMER);
        if (hidden && !existing)
        {
            auto tr = std::make_shared<wf::scene::view_2d_transformer_t>(view);
            tr->alpha = 0.0f;
            tnode->begin_transform_update();
            tnode->add_transformer(tr, wf::TRANSFORMER_HIGHLEVEL, FS_HIDE_TRANSFORMER);
            tnode->end_transform_update();
        }
        else if (!hidden && existing)
        {
            tnode->begin_transform_update();
            tnode->rem_transformer(FS_HIDE_TRANSFORMER);
            tnode->end_transform_update();
        }
    }

    std::shared_ptr<wf::auxilliary_buffer_t> capture_view_snapshot(wayfire_toplevel_view view) const
    {
        if (!view || !output || !view->is_mapped())
        {
            return nullptr;
        }
        const wf::geometry_t g = view->get_geometry();
        if (g.width <= 0 || g.height <= 0)
        {
            return nullptr;
        }
        auto buf = std::make_shared<wf::auxilliary_buffer_t>();
        const float scale = output->handle->scale;
        buf->allocate(wf::dimensions(g), scale, wf::buffer_allocation_hints_t{.hdr_linear = output->is_hdr()});
        if (!buf->get_buffer())
        {
            return nullptr;
        }

        auto root_node = view->get_surface_root_node();
        wf::render_target_t target{*buf};
        target.geometry = g;
        target.scale = scale;

        std::vector<wf::scene::render_instance_uptr> instances;
        root_node->gen_render_instances(instances, [](auto) {}, output);

        wf::render_pass_params_t params;
        params.background_color = {0, 0, 0, 0};
        params.damage = root_node->get_bounding_box();
        params.target = target;
        params.instances = &instances;
        params.flags = wf::RPASS_CLEAR_BACKGROUND;
        wf::render_pass_t::run(params);
        return buf;
    }

    wf::geometry_t workspace_local_geometry(wf::geometry_t g) const
    {
        const auto og = output->get_relative_geometry();
        if (og.width <= 0 || og.height <= 0)
        {
            return g;
        }
        const double cx = g.x + g.width * 0.5;
        const double cy = g.y + g.height * 0.5;
        const int col = int(std::floor(cx / double(og.width)));
        const int row = int(std::floor(cy / double(og.height)));
        g.x -= col * og.width;
        g.y -= row * og.height;
        return g;
    }

    void clear_pending_zoom(wf::toplevel_view_interface_t* ptr)
    {
        pending_zooms.erase(std::remove_if(pending_zooms.begin(), pending_zooms.end(),
                                [ptr](const pending_zoom_t& p) { return p.view == ptr; }),
            pending_zooms.end());
    }

    void cancel_active_anim(wayfire_toplevel_view view)
    {
        if (!view)
        {
            return;
        }
        active_anims.erase(std::remove_if(active_anims.begin(), active_anims.end(),
                               [&view](const std::unique_ptr<fs_anim_t>& a) {
            auto v = a->view.lock();
            return !v || v.get() == view.get();
        }),
            active_anims.end());
        auto tnode = view->get_transformed_node();
        if (tnode->get_transformer<wf::scene::view_2d_transformer_t>(FS_TRANSFORMER))
        {
            tnode->begin_transform_update();
            tnode->rem_transformer(FS_TRANSFORMER);
            tnode->end_transform_update();
        }
    }

    bool has_pending_zoom(wf::toplevel_view_interface_t* ptr)
    {
        const auto now = std::chrono::steady_clock::now();
        for (auto it = pending_zooms.begin(); it != pending_zooms.end();)
        {
            if (now - it->armed_at > std::chrono::milliseconds(1500))
            {
                it = pending_zooms.erase(it);
                continue;
            }
            if (it->view == ptr)
            {
                return true;
            }
            ++it;
        }
        return false;
    }

    void set_pending_zoom(wf::toplevel_view_interface_t* ptr, const wf::geometry_t& g, int duration_ms = 160,
        double start_alpha = 1.0, bool linear = true, std::shared_ptr<wf::auxilliary_buffer_t> snapshot = nullptr)
    {
        const auto now = std::chrono::steady_clock::now();
        for (auto& p : pending_zooms)
        {
            if (p.view == ptr)
            {
                p.geom = g;
                p.armed_at = now;
                p.duration_ms = duration_ms;
                p.start_alpha = start_alpha;
                p.linear = linear;
                p.snapshot = std::move(snapshot);
                return;
            }
        }
        pending_zooms.push_back({ptr, g, now, duration_ms, start_alpha, linear, std::move(snapshot)});
    }

    bool take_pending_zoom_if_resized(wf::toplevel_view_interface_t* ptr, const wf::geometry_t& ev_old_local,
        const wf::geometry_t& new_local, pending_zoom_t& out)
    {
        const auto now = std::chrono::steady_clock::now();
        for (auto it = pending_zooms.begin(); it != pending_zooms.end();)
        {
            if (now - it->armed_at > std::chrono::milliseconds(1500))
            {
                it = pending_zooms.erase(it);
                continue;
            }
            if (it->view == ptr)
            {
                const bool changed_from_armed =
                    (it->geom.width > 0 && it->geom.height > 0 &&
                        (new_local.width != it->geom.width || new_local.height != it->geom.height));
                const bool changed_from_ev =
                    (ev_old_local.width > 0 && ev_old_local.height > 0 &&
                        (new_local.width != ev_old_local.width || new_local.height != ev_old_local.height));
                if (changed_from_armed || changed_from_ev)
                {
                    out = std::move(*it);
                    out.geom = changed_from_armed ? out.geom : ev_old_local;
                    pending_zooms.erase(it);
                    return true;
                }
                return false;
            }
            ++it;
        }
        return false;
    }

    wf::effect_hook_t paint_fs_overlays = [this]() {
        wf::render_pass_t* pass = output->render->get_current_pass();
        if (!pass || active_overlays.empty())
        {
            return;
        }
        const wf::render_target_t target = pass->get_target();
        for (const auto& ov : active_overlays)
        {
            const bool has_old = ov->snapshot && ov->snapshot->get_buffer();
            const bool has_new = ov->new_snapshot && ov->new_snapshot->get_buffer();
            if (!has_old && !has_new)
            {
                continue;
            }
            const double t = std::clamp(ov->progress_val, 0.0, 1.0);
            const double cross_t = std::clamp(t / 0.72, 0.0, 1.0);
            const wf::geometry_t draw_g{
                target.geometry.x + ov->old_local.x + (ov->new_local.x - ov->old_local.x) * t,
                target.geometry.y + ov->old_local.y + (ov->new_local.y - ov->old_local.y) * t,
                std::max(1.0, ov->old_local.width + (ov->new_local.width - ov->old_local.width) * t),
                std::max(1.0, ov->old_local.height + (ov->new_local.height - ov->old_local.height) * t),
            };
            wf::regionf_t dmg{draw_g};
            if (has_new)
            {
                auto new_tex =
                    wf::texture_t::from_buffer(ov->new_snapshot->get_buffer(), ov->new_snapshot->get_texture());
                pass->add_texture(new_tex, target, draw_g, dmg, has_old ? 1.0f : float(cross_t));
            }
            if (has_old)
            {
                const float old_alpha = has_new ? float(1.0 - cross_t) : float(1.0 - std::pow(t, 1.35));
                if (old_alpha > 0.001f)
                {
                    auto old_tex = wf::texture_t::from_buffer(ov->snapshot->get_buffer(), ov->snapshot->get_texture());
                    pass->add_texture(old_tex, target, draw_g, dmg, old_alpha);
                }
            }
        }
    };

    wf::effect_hook_t step_fs_anims = [this]() {
        bool any = false;
        for (auto it = active_anims.begin(); it != active_anims.end();)
        {
            auto view = (*it)->view.lock();
            if (!view || !view->is_mapped())
            {
                it = active_anims.erase(it);
                continue;
            }
            auto tnode = view->get_transformed_node();
            auto tr = tnode->get_transformer<wf::scene::view_2d_transformer_t>(FS_TRANSFORMER);
            if (!tr)
            {
                it = active_anims.erase(it);
                continue;
            }
            const double t = double((*it)->progress);
            const bool running = (*it)->progress.running();
            const double sx = (*it)->start_scale_x + (1.0 - (*it)->start_scale_x) * t;
            const double sy = (*it)->start_scale_y + (1.0 - (*it)->start_scale_y) * t;
            const double tx = (*it)->start_tx * (1.0 - t);
            const double ty = (*it)->start_ty * (1.0 - t);
            const double a = (*it)->start_alpha + (1.0 - (*it)->start_alpha) * t;
            tnode->begin_transform_update();
            tr->scale_x = float(sx);
            tr->scale_y = float(sy);
            tr->translation_x = float(tx);
            tr->translation_y = float(ty);
            tr->alpha = float(a);
            if (!running)
            {
                tnode->rem_transformer(FS_TRANSFORMER);
            }
            tnode->end_transform_update();
            if (running)
            {
                any = true;
                ++it;
            }
            else
            {
                it = active_anims.erase(it);
            }
        }

        bool any_overlay = false;
        for (auto it = active_overlays.begin(); it != active_overlays.end();)
        {
            (*it)->progress_val = double((*it)->progress);
            if (!(*it)->refreshed && (*it)->progress_val >= 0.12)
            {
                (*it)->refreshed = true;
                if (auto v = (*it)->view.lock())
                {
                    if (auto refreshed_buf = capture_view_snapshot(v))
                    {
                        (*it)->new_snapshot = std::move(refreshed_buf);
                    }
                }
            }
            if ((*it)->progress.running())
            {
                any_overlay = true;
                any = true;
                ++it;
            }
            else
            {
                if (auto v = (*it)->view.lock())
                {
                    set_view_hidden(v, false);
                }
                it = active_overlays.erase(it);
            }
        }
        if (any_overlay)
        {
            output->render->damage_whole();
        }
        else if (overlay_hook_active)
        {
            output->render->rem_effect(&paint_fs_overlays);
            overlay_hook_active = false;
            output->render->damage_whole();
        }

        if (any)
        {
            output->render->schedule_redraw();
        }
        else if (anim_hook_active)
        {
            output->render->rem_effect(&step_fs_anims);
            anim_hook_active = false;
        }
    };

    void start_zoom_rect(wayfire_toplevel_view view, const wf::geometry_t& old_g, const wf::geometry_t& new_g,
        int duration_ms = 160, double start_alpha = 1.0, bool linear = true,
        std::shared_ptr<wf::auxilliary_buffer_t> snapshot = nullptr)
    {
        if (!view || !view->is_mapped() || old_g.width <= 0 || old_g.height <= 0 || new_g.width <= 0 ||
            new_g.height <= 0)
        {
            return;
        }
        if ((old_g.width == new_g.width) && (old_g.height == new_g.height))
        {
            return;
        }

        if (snapshot)
        {
            active_overlays.erase(std::remove_if(active_overlays.begin(), active_overlays.end(),
                                      [&view](const std::unique_ptr<fs_overlay_anim_t>& o) {
                auto v = o->view.lock();
                return !v || v.get() == view.get();
            }),
                active_overlays.end());

            auto new_snap = capture_view_snapshot(view);
            set_view_hidden(view, true);

            auto ov = std::make_unique<fs_overlay_anim_t>(duration_ms);
            ov->view = view->weak_from_this();
            ov->snapshot = std::move(snapshot);
            ov->new_snapshot = std::move(new_snap);
            ov->old_local = old_g;
            ov->new_local = new_g;
            ov->progress.animate(0.0, 1.0);
            active_overlays.push_back(std::move(ov));
            if (!overlay_hook_active)
            {
                output->render->add_effect(&paint_fs_overlays, wf::OUTPUT_EFFECT_OVERLAY);
                overlay_hook_active = true;
            }
            output->render->damage_whole();
        }
        else
        {
            auto tnode = view->get_transformed_node();
            const double sx = std::clamp(double(old_g.width) / double(new_g.width), 0.15, 6.0);
            const double sy = std::clamp(double(old_g.height) / double(new_g.height), 0.15, 6.0);
            const double old_cx = old_g.x + old_g.width * 0.5;
            const double old_cy = old_g.y + old_g.height * 0.5;
            const double new_cx = new_g.x + new_g.width * 0.5;
            const double new_cy = new_g.y + new_g.height * 0.5;
            const double tx = old_cx - new_cx;
            const double ty = old_cy - new_cy;

            auto tr = std::make_shared<wf::scene::view_2d_transformer_t>(view);
            tr->scale_x = float(sx);
            tr->scale_y = float(sy);
            tr->translation_x = float(tx);
            tr->translation_y = float(ty);
            tr->alpha = float(start_alpha);
            tnode->begin_transform_update();
            tnode->rem_transformer(FS_TRANSFORMER);
            tnode->add_transformer(tr, wf::TRANSFORMER_2D, FS_TRANSFORMER);
            tnode->end_transform_update();

            auto anim = std::make_unique<fs_anim_t>(duration_ms,
                linear ? wf::animation::smoothing::linear : wf::animation::smoothing::circle,
                linear ? "linear" : "circle");
            anim->view = view->weak_from_this();
            anim->start_scale_x = sx;
            anim->start_scale_y = sy;
            anim->start_tx = tx;
            anim->start_ty = ty;
            anim->start_alpha = start_alpha;
            anim->progress.animate(0.0, 1.0);
            active_anims.push_back(std::move(anim));
        }

        if (!anim_hook_active)
        {
            output->render->add_effect(&step_fs_anims, wf::OUTPUT_EFFECT_PRE);
            anim_hook_active = true;
        }
        output->render->schedule_redraw();
    }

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
            request_workspace_slow(target, 760);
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
            request_workspace_slow({home_before, 0}, 760);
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

    wf::signal::connection_t<wf::view_geometry_changed_signal> on_geom_changed =
        [this](wf::view_geometry_changed_signal* ev) {
        if (!ev->view || (ev->view->get_output() != output))
        {
            return;
        }
        const wf::geometry_t old_local = workspace_local_geometry(ev->old_geometry);
        const wf::geometry_t new_local = workspace_local_geometry(ev->view->get_geometry());
        pending_zoom_t pz;
        if (take_pending_zoom_if_resized(ev->view.get(), old_local, new_local, pz))
        {
            if ((pz.geom.width > 0) && (pz.geom.height > 0) && (new_local.width > 0) && (new_local.height > 0))
            {
                start_zoom_rect(
                    ev->view, pz.geom, new_local, pz.duration_ms, pz.start_alpha, pz.linear, std::move(pz.snapshot));
            }
        }
    };

    wf::signal::connection_t<wf::view_tile_request_signal> on_tile_request = [this](wf::view_tile_request_signal* ev) {
        if (!ev->view || (ev->view->get_output() != output) || ev->view->pending_fullscreen())
        {
            return;
        }
        if (ev->edges == ev->view->toplevel()->current().tiled_edges)
        {
            return;
        }
        set_pending_zoom(ev->view.get(), workspace_local_geometry(ev->view->get_geometry()), 160, 1.0, true);
    };

    wf::signal::connection_t<wf::view_fullscreen_request_signal> on_fullscreen_request =
        [this](wf::view_fullscreen_request_signal* ev) {
        if (!ev->view || (ev->view->get_output() != output))
        {
            return;
        }
        if (ev->state == ev->view->toplevel()->current().fullscreen)
        {
            return;
        }
        auto snap = capture_view_snapshot(ev->view);
        set_pending_zoom(
            ev->view.get(), workspace_local_geometry(ev->view->get_geometry()), 760, 1.0, false, std::move(snap));
    };

    wf::signal::connection_t<wf::txn::new_transaction_signal> on_new_tx = [this](wf::txn::new_transaction_signal* ev) {
        if (!ev->tx)
        {
            return;
        }
        auto views = output->wset()->get_views(wf::WSET_MAPPED_ONLY);
        for (const auto& obj : ev->tx->get_objects())
        {
            for (const auto& v : views)
            {
                if (v->toplevel().get() != obj.get())
                {
                    continue;
                }
                if (!has_pending_zoom(v.get()) &&
                    (v->toplevel()->pending().fullscreen != v->toplevel()->current().fullscreen))
                {
                    auto snap = capture_view_snapshot(v);
                    set_pending_zoom(
                        v.get(), workspace_local_geometry(v->get_geometry()), 760, 1.0, false, std::move(snap));
                }
                break;
            }
        }
    };

    wf::signal::connection_t<wf::view_move_request_signal> on_move_request = [this](wf::view_move_request_signal* ev) {
        if (!ev->view || (ev->view->get_output() != output))
        {
            return;
        }
        clear_pending_zoom(ev->view.get());
        cancel_active_anim(ev->view);
    };

    wf::signal::connection_t<wf::view_resize_request_signal> on_resize_request =
        [this](wf::view_resize_request_signal* ev) {
        if (!ev->view || (ev->view->get_output() != output))
        {
            return;
        }
        clear_pending_zoom(ev->view.get());
        cancel_active_anim(ev->view);
    };

    // Keep pending_collapse_col intact until the slide timer finishes so
    // workspace changes don't snap the remaining columns mid-transition.
    wf::signal::connection_t<wf::workspace_changed_signal> on_workspace_changed =
        [this](wf::workspace_changed_signal*) { notify_changed(); };

  public:
    std::function<void()> on_changed;

    int column_shown() const { return output->wset()->get_current_workspace().x; }

    int slot_count() const { return int(slots.size()); }

    int effective_slot_count() const { return output->wset()->get_workspace_grid_size().width; }

    bool is_col_fullscreen(int col) const
    {
        if (col < 0)
        {
            return false;
        }
        for (size_t i = 0; i < slots.size(); i++)
        {
            if (!slots[i].is_fullscreen())
            {
                continue;
            }
            int slot_col = int(i);
            if ((pending_collapse_col >= 0) && (slot_col >= pending_collapse_col))
            {
                slot_col += 1;
            }
            if (slot_col == col)
            {
                return true;
            }
        }
        if (col == column_shown())
        {
            for (auto& v : output->wset()->get_views(wf::WSET_MAPPED_ONLY | wf::WSET_CURRENT_WORKSPACE))
            {
                if (v->toplevel()->current().fullscreen)
                {
                    return true;
                }
            }
        }
        return false;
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

    wf::json_t state_json(bool vswipe_settled = false) const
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
        if (vswipe_settled)
        {
            msg["vswipe-settled"] = true;
        }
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
        output->connect(&on_geom_changed);
        output->connect(&on_tile_request);
        output->connect(&on_fullscreen_request);
        output->connect(&on_move_request);
        output->connect(&on_resize_request);
        wf::get_core().tx_manager->connect(&on_new_tx);
        wf::get_core().connect(&on_moved_to_screen);
        wanted_count.set_callback([this]() { sync_normal_count(true); });
        enabled.set_callback([this]() { look_at_all(); });

        // Pick up any already-mapped fullscreen views (e.g. after output hotplug).
        look_at_all();
    }

    void fini() override
    {
        restore_vswitch_duration_now();
        if (overlay_hook_active)
        {
            output->render->rem_effect(&paint_fs_overlays);
            overlay_hook_active = false;
        }
        if (anim_hook_active)
        {
            output->render->rem_effect(&step_fs_anims);
            anim_hook_active = false;
        }
        for (auto& ov : active_overlays)
        {
            if (auto v = ov->view.lock())
            {
                set_view_hidden(v, false);
            }
        }
        active_overlays.clear();
        active_anims.clear();
        on_new_tx.disconnect();
        on_resize_request.disconnect();
        on_move_request.disconnect();
        on_fullscreen_request.disconnect();
        on_tile_request.disconnect();
        on_geom_changed.disconnect();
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

    wf::wl_idle_call swipe_end_idle;
    wf::output_t* swipe_output = nullptr;
    int swipe_fingers = 0;
    double swipe_raw_dx = 0.0;
    double swipe_raw_dy = 0.0;
    double swipe_progress = 0.0;
    double last_swipe_sunk = -1.0;
    bool swipe_sent = false;
    bool swipe_start_fs = false;

    template<class T>
    T vswipe_option(const char* name, T fallback) const
    {
        if (auto opt = wf::get_core().config->get_option<T>(name))
        {
            return opt->get_value();
        }
        return fallback;
    }

    int vswipe_fingers() const { return vswipe_option<int>("vswipe/fingers", 4); }
    bool vswipe_enable_horizontal() const { return vswipe_option<bool>("vswipe/enable_horizontal", true); }
    double vswipe_speed_factor() const { return vswipe_option<double>("vswipe/speed_factor", 256.0); }
    double vswipe_speed_cap() const { return vswipe_option<double>("vswipe/speed_cap", 0.05); }

    void reset_swipe_state()
    {
        swipe_output = nullptr;
        swipe_fingers = 0;
        swipe_raw_dx = 0.0;
        swipe_raw_dy = 0.0;
        swipe_progress = 0.0;
        last_swipe_sunk = -1.0;
        swipe_sent = false;
        swipe_start_fs = false;
    }

    void broadcast(screen_t* inst, bool vswipe_settled = false)
    {
        if (watchers.empty())
        {
            return;
        }
        const wf::json_t msg = inst->state_json(vswipe_settled);
        for (auto* client : watchers)
        {
            client->send_json(msg);
        }
    }

    void broadcast_swipe(const std::string& out_name, bool active, double sunk, double target)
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
        msg["target"] = target;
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
        }
        // Always send a fresh snapshot so clients that switched target outputs
        // immediately learn the new output's fullscreen state.
        for (const auto& [output, inst] : output_instance)
        {
            client->send_json(inst->state_json());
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

    wf::signal::connection_t<wf::output_plugin_activated_changed_signal> on_plugin_activity =
        [=](wf::output_plugin_activated_changed_signal* ev) {
        if (!ev->activated && (ev->plugin_name == "vswipe") && ev->output && output_instance.count(ev->output))
        {
            broadcast(output_instance[ev->output].get(), true);
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_begin_event>> on_swipe_begin =
        [=](wf::input_event_signal<wlr_pointer_swipe_begin_event>* ev) {
        swipe_end_idle.disconnect();
        reset_swipe_state();
        if (!ev->event || !vswipe_enable_horizontal() || (int(ev->event->fingers) != vswipe_fingers()))
        {
            return;
        }
        swipe_output = wf::get_core().seat->get_active_output();
        swipe_fingers = ev->event->fingers;
        if (swipe_output && output_instance.count(swipe_output))
        {
            swipe_start_fs = output_instance[swipe_output]->current_is_fullscreen();
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_update_event>> on_swipe_update =
        [=](wf::input_event_signal<wlr_pointer_swipe_update_event>* ev) {
        if (!ev->event || (swipe_fingers <= 0) || !swipe_output || !output_instance.count(swipe_output))
        {
            return;
        }
        swipe_raw_dx += ev->event->dx;
        swipe_raw_dy += ev->event->dy;

        const double cap = std::max(0.005, vswipe_speed_cap());
        const double factor = std::max(1.0, vswipe_speed_factor());
        swipe_progress += std::clamp(ev->event->dx / factor, -cap, cap);

        if (!swipe_sent && ((std::abs(swipe_raw_dx) < 4.0) || (std::abs(swipe_raw_dx) < std::abs(swipe_raw_dy) * 1.15)))
        {
            return;
        }

        auto* inst = output_instance[swipe_output].get();
        const int cur = inst->column_shown();
        const bool cur_fs = inst->is_col_fullscreen(cur);
        const double val = (std::abs(swipe_progress) > 1e-6) ? swipe_progress : swipe_raw_dx;
        const int dir = (val < 0.0) ? -1 : 1;
        const int target_col = cur - dir;

        if ((target_col < 0) || (target_col >= inst->effective_slot_count()) ||
            (cur_fs == inst->is_col_fullscreen(target_col)))
        {
            if (swipe_sent)
            {
                const double origin_sunk = cur_fs ? 1.0 : 0.0;
                if (std::abs(origin_sunk - last_swipe_sunk) >= 0.005)
                {
                    last_swipe_sunk = origin_sunk;
                    broadcast_swipe(inst->output_name(), true, origin_sunk, -1.0);
                }
            }
            return;
        }

        const double p = std::clamp(std::abs(swipe_progress), 0.0, 1.0);
        const double sunk = cur_fs ? (1.0 - p) : p;
        if (!swipe_sent || (std::abs(sunk - last_swipe_sunk) >= 0.005))
        {
            last_swipe_sunk = sunk;
            swipe_sent = true;
            broadcast_swipe(inst->output_name(), true, sunk, -1.0);
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_end_event>> on_swipe_end =
        [=](wf::input_event_signal<wlr_pointer_swipe_end_event>*) {
        if (swipe_output && output_instance.count(swipe_output))
        {
            wf::output_t* out = swipe_output;
            const bool sent = swipe_sent;
            const double saved_sunk = last_swipe_sunk;
            const bool start_fs = swipe_start_fs;
            reset_swipe_state();
            // vswipe::on_swipe_end commits the real destination workspace synchronously
            // later in this same input dispatch turn; read it once idle runs.
            swipe_end_idle.run_once([this, out, sent, saved_sunk, start_fs]() {
                if (!out || !output_instance.count(out))
                {
                    return;
                }
                auto* inst = output_instance[out].get();
                const bool end_fs = inst->current_is_fullscreen();
                if (sent && (saved_sunk >= 0.0))
                {
                    broadcast_swipe(inst->output_name(), false, saved_sunk, end_fs ? 1.0 : 0.0);
                }
                else if (!sent && (end_fs != start_fs))
                {
                    broadcast_swipe(inst->output_name(), false, start_fs ? 1.0 : 0.0, end_fs ? 1.0 : 0.0);
                }
            });
            return;
        }
        reset_swipe_state();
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
        wf::get_core().connect(&on_plugin_activity);
        wf::get_core().connect(&on_swipe_begin);
        wf::get_core().connect(&on_swipe_update);
        wf::get_core().connect(&on_swipe_end);
    }

    void fini() override
    {
        swipe_end_idle.disconnect();
        on_swipe_end.disconnect();
        on_swipe_update.disconnect();
        on_swipe_begin.disconnect();
        on_plugin_activity.disconnect();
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
