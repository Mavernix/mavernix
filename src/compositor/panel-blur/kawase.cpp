#include "blur.hpp"
#include <algorithm>
#include <cmath>

static const char *kawase_vertex_shader =
    R"(
#version 100
attribute highp vec2 position;

varying highp vec2 uv;

void main() {
    gl_Position = vec4(position.xy, 0.0, 1.0);
    uv = (position.xy + vec2(1.0, 1.0)) / 2.0;
})";

static const char *kawase_fragment_shader_down =
    R"(
#version 100
precision highp float;

uniform float offset;
uniform vec2 halfpixel;
uniform sampler2D bg_texture;

varying highp vec2 uv;

void main()
{
    vec4 sum = texture2D(bg_texture, uv) * 4.0;
    sum += texture2D(bg_texture, uv - halfpixel.xy * offset);
    sum += texture2D(bg_texture, uv + halfpixel.xy * offset);
    sum += texture2D(bg_texture, uv + vec2(halfpixel.x, -halfpixel.y) * offset);
    sum += texture2D(bg_texture, uv - vec2(halfpixel.x, -halfpixel.y) * offset);
    gl_FragColor = sum / 8.0;
})";

static const char *kawase_fragment_shader_up =
    R"(
#version 100
precision highp float;

uniform float offset;
uniform vec2 halfpixel;
uniform sampler2D bg_texture;

varying highp vec2 uv;

void main()
{
    vec4 sum = texture2D(bg_texture, uv + vec2(-halfpixel.x * 2.0, 0.0) * offset);
    sum += texture2D(bg_texture, uv + vec2(-halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture2D(bg_texture, uv + vec2(0.0, halfpixel.y * 2.0) * offset);
    sum += texture2D(bg_texture, uv + vec2(halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture2D(bg_texture, uv + vec2(halfpixel.x * 2.0, 0.0) * offset);
    sum += texture2D(bg_texture, uv + vec2(halfpixel.x, -halfpixel.y) * offset) * 2.0;
    sum += texture2D(bg_texture, uv + vec2(0.0, -halfpixel.y * 2.0) * offset);
    sum += texture2D(bg_texture, uv + vec2(-halfpixel.x, -halfpixel.y) * offset) * 2.0;
    gl_FragColor = sum / 12.0;
})";

class panel_dual_wf_kawase_blur : public panel_dual_wf_blur_base
{
  public:
    panel_dual_wf_kawase_blur() : panel_dual_wf_blur_base("kawase")
    {
        wf::gles::run_in_context_if_gles([&]
        {
            program[0].set_simple(OpenGL::compile_program(kawase_vertex_shader,
                kawase_fragment_shader_down));
            program[1].set_simple(OpenGL::compile_program(kawase_vertex_shader,
                kawase_fragment_shader_up));
        });
    }

    wf::auxilliary_buffer_t down[8];
    wf::auxilliary_buffer_t up[8];

    int blur_fb0(const wf::region_t&, int width, int height) override
    {
        const int requested = std::clamp(int(iterations_opt), 0, 8);
        if (requested == 0 || double(offset_opt) <= 0.0) return 0;
        const float quad[] = {-1, -1, 1, -1, 1, 1, -1, 1};
        glDisable(GL_BLEND);
        wf::auxilliary_buffer_t *input = &fb[0];
        int levels = 0;
        program[0].use(wf::TEXTURE_TYPE_RGBA);
        program[0].attrib_pointer("position", 2, 0, quad);
        program[0].uniform1f("offset", offset_opt);
        while (levels < requested)
        {
            auto size = input->get_size();
            if (size.width < 2 || size.height < 2) break;
            const int w = std::max(1, size.width / 2), h = std::max(1, size.height / 2);
            program[0].uniform2f("halfpixel", 0.5f / size.width, 0.5f / size.height);
            render_iteration(wf::region_t{wf::geometry_t{0, 0, double(w), double(h)}},
                             *input, down[levels], w, h);
            input = &down[levels++];
        }
        program[0].deactivate();
        program[1].use(wf::TEXTURE_TYPE_RGBA);
        program[1].attrib_pointer("position", 2, 0, quad);
        program[1].uniform1f("offset", offset_opt);
        for (int level = levels - 1; level >= 0; --level)
        {
            const auto size = input->get_size();
            auto *target = level == 0 ? &fb[0] : &up[level - 1];
            const auto targetSize = level == 0 ? wf::dimensions_t{width, height} : down[level - 1].get_size();
            program[1].uniform2f("halfpixel", 0.5f / size.width, 0.5f / size.height);
            render_iteration(level == 0 ? final_region
                             : wf::region_t{wf::geometry_t{0, 0, double(targetSize.width), double(targetSize.height)}},
                             *input, *target, targetSize.width, targetSize.height);
            input = target;
        }
        program[1].deactivate();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, 0);
        return 0;
    }

    int calculate_blur_radius() override
    {
        const int levels = std::clamp(int(iterations_opt), 0, 8);
        return std::ceil((2.5 * double(offset_opt) + 1.5) * ((1 << levels) - 1) * int(degrade_opt));
    }

};

std::unique_ptr<panel_dual_wf_blur_base> panel_dual_create_kawase_blur()
{
    return std::make_unique<panel_dual_wf_kawase_blur>();
}
