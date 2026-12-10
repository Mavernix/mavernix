// The plugin "touchpad-gestures": runs a command when three or four
// fingers swipe or pinch on a touchpad (Wayfire binds touchpad swipes only
// to vswipe). A gesture fires once, as soon as the fingers have gone far
// enough. Two fingers are left to programs for scrolling and zooming.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <wayfire/core.hpp>
#include <wayfire/option-wrapper.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/signal-definitions.hpp>

#include "gesture-reading.hpp"

namespace touchpad_gestures
{
const std::string PLUGIN_NAME = "touchpad-gestures";
const int FEWEST_FINGERS = 3;
const int MOST_FINGERS = 4;

class plugin_t : public wf::plugin_interface_t
{
    wf::option_wrapper_t<double> swipe_distance{PLUGIN_NAME + "/swipe_distance"};
    wf::option_wrapper_t<double> pinch_change{PLUGIN_NAME + "/pinch_change"};
    // By option name ("swipe_up_3").
    std::map<std::string, wf::option_wrapper_t<std::string>> commands;

    // The gesture under way.
    int fingers = 0;
    double travelled_right = 0;
    double travelled_down = 0;
    bool acted = false;
    bool overview_scrub = false;
    bool overview_was_open = false;
    double overview_progress = 0.0;
    double peak_progress = 0.0;
    double min_progress = 1.0;
    std::chrono::steady_clock::time_point gesture_start{};
    int overview_sock = -1;
    std::string overview_sock_path;
    std::string overview_open_path;

    static bool is_overview_command(const std::string& cmd) { return cmd.find("window_overview") != std::string::npos; }

    bool overview_scrub_available(int finger_count) const
    {
        if (overview_sock < 0 || overview_sock_path.empty() || ::access(overview_sock_path.c_str(), F_OK) != 0)
        {
            return false;
        }
        const auto it = commands.find(option_name(gesture_t::SWIPE_UP, finger_count));
        return it != commands.end() && is_overview_command(std::string(it->second));
    }

    bool is_overview_open() const
    {
        return !overview_open_path.empty() && ::access(overview_open_path.c_str(), F_OK) == 0;
    }

    void send_overview(const std::string& msg) const
    {
        if (overview_sock < 0 || overview_sock_path.empty())
        {
            return;
        }
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (overview_sock_path.size() >= sizeof(addr.sun_path))
        {
            return;
        }
        std::memcpy(addr.sun_path, overview_sock_path.data(), overview_sock_path.size());
        ::sendto(overview_sock, msg.data(), msg.size(), MSG_DONTWAIT, reinterpret_cast<const sockaddr*>(&addr),
            sizeof(addr));
    }

    void send_progress(double p) const
    {
        const int permille = int(std::lround(std::clamp(p, 0.0, 1.0) * 1000.0));
        send_overview("U " + std::to_string(permille));
    }

    void begin(uint32_t finger_count)
    {
        fingers = int(finger_count);
        travelled_right = 0;
        travelled_down = 0;
        acted = false;
        overview_scrub = false;
        overview_was_open = is_overview_open();
        overview_progress = overview_was_open ? 1.0 : 0.0;
        peak_progress = overview_progress;
        min_progress = overview_progress;
        gesture_start = std::chrono::steady_clock::now();
    }

    bool listens() const { return !acted && (fingers >= FEWEST_FINGERS) && (fingers <= MOST_FINGERS); }

    void act_on(gesture_t gesture)
    {
        if (gesture == gesture_t::NONE)
        {
            return;
        }

        acted = true;
        const auto command = commands.find(option_name(gesture, fingers));
        if ((command != commands.end()) && !std::string(command->second).empty())
        {
            wf::get_core().run(command->second);
        }
    }

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_begin_event>> on_swipe_begin =
        [=](wf::input_event_signal<wlr_pointer_swipe_begin_event>* signal) { begin(signal->event->fingers); };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_update_event>> on_swipe_update =
        [=](wf::input_event_signal<wlr_pointer_swipe_update_event>* signal) {
        if (overview_scrub)
        {
            travelled_right += signal->event->dx;
            travelled_down += signal->event->dy;
            const double scrub_range = std::max(280.0, double(swipe_distance) * 3.5);
            overview_progress = overview_was_open ? std::clamp(1.0 - travelled_down / scrub_range, 0.0, 1.0)
                                                  : std::clamp(-travelled_down / scrub_range, 0.0, 1.0);
            peak_progress = std::max(peak_progress, overview_progress);
            min_progress = std::min(min_progress, overview_progress);
            send_progress(overview_progress);
            return;
        }
        if (!listens())
        {
            return;
        }

        travelled_right += signal->event->dx;
        travelled_down += signal->event->dy;
        if (std::abs(travelled_down) > 6.0 && std::abs(travelled_down) > std::abs(travelled_right) &&
            overview_scrub_available(fingers) &&
            ((!overview_was_open && travelled_down < -6.0) || (overview_was_open && travelled_down > 6.0)))
        {
            overview_scrub = true;
            acted = true;
            gesture_start = std::chrono::steady_clock::now();
            const double scrub_range = std::max(280.0, double(swipe_distance) * 3.5);
            overview_progress = overview_was_open ? std::clamp(1.0 - travelled_down / scrub_range, 0.0, 1.0)
                                                  : std::clamp(-travelled_down / scrub_range, 0.0, 1.0);
            peak_progress = std::max(peak_progress, overview_progress);
            min_progress = std::min(min_progress, overview_progress);
            send_overview("B");
            send_progress(overview_progress);
            return;
        }
        act_on(read_swipe(travelled_right, travelled_down, swipe_distance));
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_end_event>> on_swipe_end =
        [=](wf::input_event_signal<wlr_pointer_swipe_end_event>* signal) {
        if (!overview_scrub)
        {
            return;
        }
        const double elapsed_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - gesture_start).count();
        bool commit = overview_was_open;
        if (!signal->event->cancelled)
        {
            if (!overview_was_open)
            {
                const bool reversed_down = (peak_progress - overview_progress) > 0.08;
                const bool quick_flick = (elapsed_ms < 220.0) && (peak_progress >= 0.14);
                const bool dragged_enough = (overview_progress >= 0.30);
                commit = !reversed_down && (quick_flick || dragged_enough);
            }
            else
            {
                const bool reversed_up = (overview_progress - min_progress) > 0.08;
                const bool quick_flick = (elapsed_ms < 220.0) && (min_progress <= 0.86);
                const bool dragged_enough = (overview_progress <= 0.70);
                commit = !(!reversed_up && (quick_flick || dragged_enough));
            }
        }
        send_overview(commit ? "E 1" : "E 0");
        overview_scrub = false;
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_pinch_begin_event>> on_pinch_begin =
        [=](wf::input_event_signal<wlr_pointer_pinch_begin_event>* signal) { begin(signal->event->fingers); };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_pinch_update_event>> on_pinch_update =
        [=](wf::input_event_signal<wlr_pointer_pinch_update_event>* signal) {
        if (!listens())
        {
            return;
        }

        act_on(read_pinch(signal->event->scale, pinch_change));
    };

  public:
    void init() override
    {
        const gesture_t gestures[] = {
            gesture_t::SWIPE_UP,
            gesture_t::SWIPE_DOWN,
            gesture_t::SWIPE_LEFT,
            gesture_t::SWIPE_RIGHT,
            gesture_t::PINCH_IN,
            gesture_t::PINCH_OUT,
        };
        for (gesture_t gesture : gestures)
        {
            for (int finger_count = FEWEST_FINGERS; finger_count <= MOST_FINGERS; finger_count++)
            {
                const std::string name = option_name(gesture, finger_count);
                commands[name].load_option(PLUGIN_NAME + "/" + name);
            }
        }

        if (const char* runtime = std::getenv("XDG_RUNTIME_DIR"))
        {
            overview_sock_path = std::string(runtime) + "/mavernix/overview-gesture.sock";
            overview_open_path = std::string(runtime) + "/mavernix/overview-open";
            overview_sock = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        }

        wf::get_core().connect(&on_swipe_begin);
        wf::get_core().connect(&on_swipe_update);
        wf::get_core().connect(&on_swipe_end);
        wf::get_core().connect(&on_pinch_begin);
        wf::get_core().connect(&on_pinch_update);
    }

    void fini() override
    {
        on_swipe_begin.disconnect();
        on_swipe_update.disconnect();
        on_swipe_end.disconnect();
        on_pinch_begin.disconnect();
        on_pinch_update.disconnect();
        if (overview_sock >= 0)
        {
            ::close(overview_sock);
            overview_sock = -1;
        }
    }
};
} // namespace touchpad_gestures

DECLARE_WAYFIRE_PLUGIN(touchpad_gestures::plugin_t);
