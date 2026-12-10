// The plugin "screen-edges": paints black the pixels at a screen's right and
// bottom edges that no frame ever reaches.
//
// A screen's size in points is its size in pixels divided by its scale,
// rounded down: 2560x1600 at 150% is 1706x1066 points, which cover only
// 2559x1599 pixels. Wayfire draws nothing in the last column and row, so they
// keep whatever the buffer held before, a stray line along the Dock or the
// screen's side. After each frame this plugin fills every pixel the points
// do not wholly cover. At scales that divide the screen evenly there are
// none, and it draws nothing.

#include <cmath>

#include <wayfire/core.hpp>
#include <wayfire/nonstd/wlroots-full.hpp>
#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/render.hpp>

namespace screen_edges
{
class screen_t : public wf::per_output_plugin_instance_t
{
    // In the output's own orientation: whole pixels the points cover.
    static int covered(int points, float scale)
    {
        // A little slack, so 1706 x 1.5 = 2559 is not taken for 2558.9999.
        return (int)std::floor(points * (double)scale + 1e-3);
    }

    void fill(wlr_render_pass* pass, wlr_box box, int width, int height)
    {
        if ((box.width <= 0) || (box.height <= 0))
        {
            return;
        }

        // From the output's orientation to the buffer's, as wlroots does.
        wlr_box in_buffer;
        wlr_box_transform(&in_buffer, &box, wlr_output_transform_invert(output->handle->transform), width, height);

        wlr_render_rect_options options{};
        options.box = in_buffer;
        options.color = {0.0f, 0.0f, 0.0f, 1.0f};
        options.blend_mode = WLR_RENDER_BLEND_MODE_NONE;
        wlr_render_pass_add_rect(pass, &options);
    }

    wf::effect_hook_t paint_edges = [=]() {
        wf::render_pass_t* pass = output->render->get_current_pass();
        if ((pass == nullptr) || (pass->get_wlr_pass() == nullptr))
        {
            return;
        }

        int width, height;
        wlr_output_transformed_resolution(output->handle, &width, &height);
        const wf::render_target_t target = pass->get_target();
        const int right = covered(target.geometry.width, target.scale);
        const int bottom = covered(target.geometry.height, target.scale);
        if ((right >= width) && (bottom >= height))
        {
            return;
        }

        fill(pass->get_wlr_pass(), {right, 0, width - right, height}, width, height);
        fill(pass->get_wlr_pass(), {0, bottom, right, height - bottom}, width, height);
    };

  public:
    void init() override { output->render->add_effect(&paint_edges, wf::OUTPUT_EFFECT_OVERLAY); }

    void fini() override { output->render->rem_effect(&paint_edges); }
};
} // namespace screen_edges

DECLARE_WAYFIRE_PLUGIN(wf::per_output_plugin_t<screen_edges::screen_t>);
