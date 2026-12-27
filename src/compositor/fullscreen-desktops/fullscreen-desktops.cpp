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
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <wayfire/config/config-manager.hpp>
#include <wayfire/core.hpp>
#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-helpers.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/render.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/seat.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/txn/transaction-manager.hpp>
#include <wayfire/util.hpp>
#include <wayfire/util/duration.hpp>
#include <wayfire/view-helpers.hpp>
#include <wayfire/view-transform.hpp>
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
            request_workspace_slow({ordinary + int(own.size()) - 1, 0}, 760);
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
            request_workspace_slow({home, 0}, 760);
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
        output->connect(&on_geom_changed);
        output->connect(&on_tile_request);
        output->connect(&on_fullscreen_request);
        output->connect(&on_move_request);
        output->connect(&on_resize_request);
        wf::get_core().tx_manager->connect(&on_new_tx);
        wf::get_core().connect(&on_moved_to_screen);
        wanted_count.set_callback([this]() { arrange(); });
        enabled.set_callback([this]() { look_at_all(); });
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
