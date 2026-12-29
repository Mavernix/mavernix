#ifndef TOOL_BAR_WATCH_HPP
#define TOOL_BAR_WATCH_HPP

#include <functional>

#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/util.hpp>

#include "theme-file.hpp"

/**
 * Tells whether a window's own top row is the theme's tool bar, so that the
 * title bar above it can join it. A program does not say so; its picture does:
 * the style draws every tool bar with the colours of [controls.tool_bar].
 */
class tool_bar_watch_t
{
  public:
    /** `changed` is called with the answer whenever it differs from the last; at first it is no. */
    tool_bar_watch_t(wayfire_toplevel_view view, const themed::tool_bar_top_t& tool_bar,
        std::function<void(bool)> changed);

  private:
    // Only used while the surface below exists, and so the window.
    wayfire_toplevel_view view;
    themed::tool_bar_top_t tool_bar;
    std::function<void(bool)> changed;
    bool found = false;
    bool look_again = false;

    wf::wl_listener_wrapper on_commit;
    wf::wl_listener_wrapper on_surface_destroyed;
    wf::signal::connection_t<wf::view_mapped_signal> on_mapped;
    wf::wl_timer<false> pause;

    void watch_surface();
    void look();
    void look_and_pause();
};

#endif
