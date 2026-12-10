// The plugin "window-pictures": writes a small picture of one window (frame
// included, shadow left out) for the dock's miniatures. Clients can only
// capture whole outputs, and a minimised window is on none.
//
// IPC method "window-pictures/write": id, path (".png", or ".rgba" for plain
// pixels), largest_side; answers with the picture's "width" and "height".
// A ".rgba" file is the line "WINDOWPICTURE width height" followed by RGBA
// rows; it takes milliseconds where a PNG of a large window stalls the
// compositor for about 100 ms.
//
// (wayfire-plugins-extra's "view-shot" writes full size and is not packaged
// on Arch.)

#include <fstream>

#include <drm_fourcc.h>

#include <wayfire/img.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-helpers.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>
#include <wayfire/render.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/view.hpp>

#include "shrink.hpp"

namespace window_pictures
{
const std::string WRITE_METHOD = "window-pictures/write";
const std::string PNG_FILE_ENDING = ".png";
const std::string PLAIN_FILE_ENDING = ".rgba";
const std::string PLAIN_FILE_WORD = "WINDOWPICTURE_P";

static bool ends_with(const std::string& text, const std::string& ending)
{
    return (text.size() > ending.size()) && (text.compare(text.size() - ending.size(), std::string::npos, ending) == 0);
}

/** False if the file could not be written. */
static bool write_plain(const std::string& path, const picture_t& picture)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << PLAIN_FILE_WORD << " " << picture.width << " " << picture.height << "\n";
    file.write((const char*)picture.pixels.data(), (std::streamsize)picture.pixels.size());
    return file.good();
}

/** Reads premultiplied RGBA8888 pixels from an auxilliary buffer. */
static picture_t read_buffer_pixels(wf::auxilliary_buffer_t& buf)
{
    picture_t result;
    const auto size = buf.get_size();
    if ((size.width <= 0) || (size.height <= 0))
    {
        return result;
    }
    wlr_texture* tex = buf.get_texture();
    if (tex == nullptr)
    {
        return result;
    }

    result.width = size.width;
    result.height = size.height;
    result.pixels.resize(size_t(size.width) * size.height * 4);

    // Bytes R, G, B, A: DRM names formats from the least significant byte.
    wlr_texture_read_pixels_options options{};
    options.data = result.pixels.data();
    options.format = DRM_FORMAT_ABGR8888;
    options.stride = uint32_t(size.width) * 4;
    if (!wlr_texture_read_pixels(tex, &options))
    {
        return picture_t{};
    }
    return result;
}

/**
 * Crops [left, top, part_w, part_h] from `snapshot` and downscales progressively
 * on the GPU so wlr_texture_read_pixels only reads the small output texture.
 * Falls back to CPU shrink_part() if offscreen buffer allocation fails.
 */
static picture_t capture_scaled(wayfire_view view, int largest_side, bool unpremultiply)
{
    picture_t empty;
    if (!view->is_mapped() || (view->get_output() == nullptr))
    {
        return empty;
    }

    wf::auxilliary_buffer_t snapshot;
    view->take_snapshot(snapshot);
    const auto size = snapshot.get_size();
    if ((size.width <= 0) || (size.height <= 0) || (snapshot.get_texture() == nullptr))
    {
        return empty;
    }

    // Cut away the shadow. The rectangles are in points, the contents in pixels.
    const wf::geometry_t everything = view->get_surface_root_node()->get_bounding_box();
    wf::geometry_t window = everything;
    if (auto toplevel = wf::toplevel_cast(view))
    {
        window = toplevel->get_geometry();
    }

    const double pixels_per_point = size.width / std::max(1.0, double(everything.width));
    const int left = std::clamp(int((window.x - everything.x) * pixels_per_point), 0, size.width - 1);
    const int top = std::clamp(int((window.y - everything.y) * pixels_per_point), 0, size.height - 1);
    const int part_w = std::min(int(window.width * pixels_per_point), size.width - left);
    const int part_h = std::min(int(window.height * pixels_per_point), size.height - top);
    const int longer_side = std::max(part_w, part_h);
    if (longer_side <= 0)
    {
        return empty;
    }

    const int divisor = std::max(longer_side, largest_side);
    const int dst_w = std::max(1, part_w * largest_side / divisor);
    const int dst_h = std::max(1, part_h * largest_side / divisor);

    // Try GPU crop + progressive 2x bilinear downsample when cropping or shrinking.
    const bool needs_gpu_pass = (dst_w < part_w) || (dst_h < part_h) || (left != 0) || (top != 0) ||
                                (part_w != size.width) || (part_h != size.height);
    if (needs_gpu_pass)
    {
        wf::auxilliary_buffer_t ping, pong;
        wf::auxilliary_buffer_t* src_buf = &snapshot;
        int cur_left = left, cur_top = top, cur_w = part_w, cur_h = part_h;
        bool use_pong = false;
        bool gpu_ok = true;

        std::vector<wf::scene::render_instance_uptr> no_instances;
        while ((cur_w > dst_w) || (cur_h > dst_h) || (src_buf == &snapshot))
        {
            const int next_w = (cur_w > dst_w * 2) ? (cur_w / 2) : dst_w;
            const int next_h = (cur_h > dst_h * 2) ? (cur_h / 2) : dst_h;

            wf::auxilliary_buffer_t* dst_buf = use_pong ? &pong : &ping;
            if (dst_buf->allocate({next_w, next_h}) == wf::buffer_reallocation_result_t::FAILED)
            {
                gpu_ok = false;
                break;
            }

            auto src_tex = wf::texture_t::from_aux(*src_buf);
            if (!src_tex)
            {
                gpu_ok = false;
                break;
            }
            src_tex->set_source_box(wlr_fbox{double(cur_left), double(cur_top), double(cur_w), double(cur_h)});
            src_tex->set_filter_mode(WLR_SCALE_FILTER_BILINEAR);

            wf::render_pass_params_t params;
            params.instances = &no_instances;
            params.target = wf::render_target_t{*dst_buf};
            params.target.geometry = {0.0, 0.0, double(next_w), double(next_h)};
            params.damage = wf::regionf_t{params.target.geometry};
            params.background_color = {0.0, 0.0, 0.0, 0.0};
            params.reference_output = view->get_output();
            params.flags = wf::RPASS_CLEAR_BACKGROUND;

            wf::render_pass_t pass{params};
            pass.run_partial();
            pass.add_texture(src_tex, params.target, params.target.geometry, params.damage);
            if (!pass.submit())
            {
                gpu_ok = false;
                break;
            }

            src_buf = dst_buf;
            cur_left = 0;
            cur_top = 0;
            cur_w = next_w;
            cur_h = next_h;
            use_pong = !use_pong;

            if ((cur_w == dst_w) && (cur_h == dst_h))
            {
                break;
            }
        }

        if (gpu_ok)
        {
            picture_t small = read_buffer_pixels(*src_buf);
            if (!small.pixels.empty())
            {
                if (unpremultiply)
                {
                    unpremultiply_rgba(small);
                }
                return small;
            }
        }
    }

    // Fallback: read full snapshot (already exact size if uncropped 1:1) and shrink on CPU.
    const picture_t contents = read_buffer_pixels(snapshot);
    if (contents.pixels.empty())
    {
        return empty;
    }
    return shrink_part(contents, left, top, part_w, part_h, largest_side, unpremultiply);
}

class plugin_t : public wf::plugin_interface_t
{
    wf::shared_data::ref_ptr_t<wf::ipc::method_repository_t> methods;

    wf::ipc::method_callback write_picture = [](const wf::json_t& data) -> wf::json_t {
        auto view = wf::ipc::json_find_view_or_throw(data);
        const std::string path = wf::ipc::json_get_string(data, "path");
        const int largest_side = int(wf::ipc::json_get_int64(data, "largest_side"));

        const bool as_plain_pixels = ends_with(path, PLAIN_FILE_ENDING);
        if ((!as_plain_pixels && !ends_with(path, PNG_FILE_ENDING)) || (largest_side <= 0))
        {
            return wf::ipc::json_error(
                "window-pictures/write needs a path ending in .png or .rgba and a largest_side above 0");
        }

        picture_t small = capture_scaled(view, largest_side, !as_plain_pixels);
        if (small.pixels.empty())
        {
            return wf::ipc::json_error("the window has no contents to take a picture of");
        }

        if (as_plain_pixels)
        {
            if (!write_plain(path, small))
            {
                return wf::ipc::json_error("the picture could not be written to " + path);
            }
        }
        else
        {
            image_io::write_to_file(path, small.pixels.data(), small.width, small.height, "png");
        }

        auto answer = wf::ipc::json_ok();
        answer["width"] = small.width;
        answer["height"] = small.height;
        return answer;
    };

  public:
    void init() override { methods->register_method(WRITE_METHOD, write_picture); }

    void fini() override { methods->unregister_method(WRITE_METHOD); }
};
} // namespace window_pictures

DECLARE_WAYFIRE_PLUGIN(window_pictures::plugin_t);
