#include "tool-bar-watch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include <drm_fourcc.h>
#include <wayfire/nonstd/wlroots-full.hpp>

extern "C"
{
#include <wlr/types/wlr_xdg_shell.h>
}

// Reading a picture back makes the GPU finish first, so a window that draws
// all the time is looked at only this often.
const int PAUSE_MS = 250;
// The first row of a gradient is not quite its first colour.
const int COLOR_TOLERANCE = 4;
// A tool bar's row may be broken, by a handle at its end for example.
const double NEEDED_SHARE = 0.8;

tool_bar_watch_t::tool_bar_watch_t(wayfire_toplevel_view view, const themed::tool_bar_top_t& tool_bar,
    std::function<void(bool)> changed) :
    view(view), tool_bar(tool_bar), changed(std::move(changed))
{
    on_mapped = [this] (auto)
    {
        watch_surface();
    };
    view->connect(&on_mapped);
    watch_surface();
}

void tool_bar_watch_t::watch_surface()
{
    on_commit.disconnect();
    on_surface_destroyed.disconnect();
    wlr_surface *surface = view->get_wlr_surface();
    if (surface == nullptr)
    {
        return;
    }

    on_commit.set_callback([this, surface] (void*)
    {
        const pixman_box32_t *damage = pixman_region32_extents(&surface->buffer_damage);
        const bool top_drawn = (damage->x2 > damage->x1) && (damage->y1 <= 1);
        if (!top_drawn)
        {
            return;
        }

        if (pause.is_connected())
        {
            look_again = true;
        } else
        {
            look_and_pause();
        }
    });
    on_surface_destroyed.set_callback([this] (void*)
    {
        pause.disconnect();
        on_commit.disconnect();
        on_surface_destroyed.disconnect();
    });
    on_commit.connect(&surface->events.commit);
    on_surface_destroyed.connect(&surface->events.destroy);
    look();
}

void tool_bar_watch_t::look_and_pause()
{
    look_again = false;
    look();
    pause.set_timeout(PAUSE_MS, [this] ()
    {
        if (look_again)
        {
            look_and_pause();
        }
    });
}

void tool_bar_watch_t::look()
{
    wlr_surface *surface = view->get_wlr_surface();
    wlr_texture *texture = surface ? wlr_surface_get_texture(surface) : nullptr;
    if ((texture == nullptr) || (surface->current.height <= 0) || view->toplevel()->current().fullscreen)
    {
        return;
    }

    // The window can start below the picture's top, under a shadow of its own.
    int top = 0;
    if (wlr_xdg_surface *window = wlr_xdg_surface_try_from_wlr_surface(surface))
    {
        top = std::lround(double(window->geometry.y) * texture->height / surface->current.height);
    }

    if ((top < 0) || (top >= (int)texture->height))
    {
        return;
    }

    // Bytes R, G, B, A: DRM names formats from the least significant byte.
    std::vector<uint8_t> row(size_t(texture->width) * 4);
    const wlr_texture_read_pixels_options options = {
        .data    = row.data(),
        .format  = DRM_FORMAT_ABGR8888,
        .stride  = texture->width * 4,
        .src_box = {0, top, (int)texture->width, 1},
    };
    if (!wlr_texture_read_pixels(texture, &options))
    {
        return;
    }

    auto share_of = [&row] (const themed::rgba_t& color)
    {
        const double wanted[] = {color.red * 255, color.green * 255, color.blue * 255};
        size_t same = 0;
        for (size_t pixel = 0; pixel < row.size(); pixel += 4)
        {
            bool fits = true;
            for (size_t channel = 0; channel < 3; channel++)
            {
                fits = fits && (std::abs(row[pixel + channel] - wanted[channel]) <= COLOR_TOLERANCE);
            }

            same += fits;
        }

        return double(same) / (row.size() / 4);
    };

    const bool is_tool_bar =
        std::max(share_of(tool_bar.color), share_of(tool_bar.color_inactive)) >= NEEDED_SHARE;
    if (is_tool_bar != found)
    {
        found = is_tool_bar;
        changed(found);
    }
}
