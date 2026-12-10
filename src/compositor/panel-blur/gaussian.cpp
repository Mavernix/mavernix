#include "blur.hpp"
#include <algorithm>
#include <cmath>

static const char *gaussian_vertex_shader = R"(
#version 100
attribute highp vec2 position;
varying highp vec2 uv;
void main() {
    gl_Position = vec4(position, 0.0, 1.0);
    uv = (position + vec2(1.0)) * 0.5;
}
)";

static const char *gaussian_fragment_shader = R"(
#version 100
precision highp float;
uniform sampler2D bg_texture;
uniform vec2 direction;
uniform float sigma;
varying highp vec2 uv;
void main() {
    vec4 sum = texture2D(bg_texture, uv);
    float total = 1.0;
    float radius = ceil(3.0 * sigma);
    // Pair adjacent texels with linear filtering. Every source texel in the
    // kernel contributes, even when the requested blur radius is large.
    for (int pair = 0; pair < 32; ++pair) {
        float first = float(2 * pair + 1);
        if (first > radius) break;
        float second = first + 1.0;
        float a = exp(-0.5 * first * first / (sigma * sigma));
        float b = second <= radius ? exp(-0.5 * second * second / (sigma * sigma)) : 0.0;
        float weight = a + b;
        if (weight < 0.00000001) break;
        vec2 delta = direction * (first + b / weight);
        sum += (texture2D(bg_texture, uv + delta) + texture2D(bg_texture, uv - delta)) * weight;
        total += 2.0 * weight;
    }
    gl_FragColor = sum / total;
}
)";

class panel_dual_wf_gaussian_blur : public panel_dual_wf_blur_base
{
    // Reused between frames, including intermediate averaging levels.
    wf::auxilliary_buffer_t reduced[3];
    wf::auxilliary_buffer_t scratch;
    static constexpr double sigma_per_offset = 1.916;

  public:
    panel_dual_wf_gaussian_blur() : panel_dual_wf_blur_base("gaussian")
    {
        wf::gles::run_in_context_if_gles([&] {
            for (auto& shader : program)
                shader.set_simple(OpenGL::compile_program(gaussian_vertex_shader, gaussian_fragment_shader));
        });
    }

    int blur_fb0(const wf::region_t&, int width, int height) override
    {
        int iterations = iterations_opt;
        double sigma = double(offset_opt) * sigma_per_offset;
        if (iterations == 0 || sigma <= 0.0)
            return 0;

        wf::gles::run_in_context_if_gles([&] {
            glDisable(GL_BLEND);
            glDisable(GL_SCISSOR_TEST);
            wf::auxilliary_buffer_t *input = &fb[0];
            int levels = 0;
            while (levels < 3 && sigma / (1 << levels) > 4.0 &&
                   input->get_size().width > 2 && input->get_size().height > 2)
            {
                auto size = input->get_size();
                wf::dimensions_t small{(size.width + 1) / 2, (size.height + 1) / 2};
                auto& next = reduced[levels];
                next.allocate(small);
                auto from = wf::gles::ensure_render_buffer_fb_id(input->get_renderbuffer());
                auto to = wf::gles::ensure_render_buffer_fb_id(next.get_renderbuffer());
                glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
                // Repeated half-size averaging prevents stripes and pixelation.
                glBlitFramebuffer(0, 0, size.width, size.height, 0, 0, small.width, small.height,
                                  GL_COLOR_BUFFER_BIT, GL_LINEAR);
                input = &next;
                ++levels;
            }

            auto size = input->get_size();
            auto *temporary = levels ? &scratch : &fb[1];
            temporary->allocate(size);
            const float quad[] = {-1, -1, 1, -1, 1, 1, -1, 1};
            wf::region_t region{wf::geometry_t{0, 0, double(size.width), double(size.height)}};
            for (int axis = 0; axis < 2; ++axis)
            {
                program[axis].use(wf::TEXTURE_TYPE_RGBA);
                program[axis].uniform2f("direction", axis == 0 ? 1.0 / size.width : 0.0,
                                       axis == 1 ? 1.0 / size.height : 0.0);
                program[axis].uniform1f("sigma", sigma * (axis == 0 ? double(size.width) / width : double(size.height) / height));
                program[axis].attrib_pointer("position", 2, 0, quad);
            }
            for (int iteration = 0; iteration < iterations; ++iteration)
            {
                program[0].use(wf::TEXTURE_TYPE_RGBA);
                render_iteration(region, *input, *temporary, size.width, size.height);
                program[1].use(wf::TEXTURE_TYPE_RGBA);
                render_iteration(region, *temporary, *input, size.width, size.height);
            }
            if (levels)
            {
                glDisable(GL_SCISSOR_TEST);
                auto from = wf::gles::ensure_render_buffer_fb_id(input->get_renderbuffer());
                auto to = wf::gles::ensure_render_buffer_fb_id(fb[0].get_renderbuffer());
                glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
                glBlitFramebuffer(0, 0, size.width, size.height, 0, 0, width, height,
                                  GL_COLOR_BUFFER_BIT, GL_LINEAR);
            }
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glBindTexture(GL_TEXTURE_2D, 0);
            program[1].deactivate();
        });
        return 0;
    }

    int calculate_blur_radius() override
    {
        return std::ceil((3.0 * sigma_per_offset * double(offset_opt) + 1.0) *
                         std::max(1, int(iterations_opt)) * int(degrade_opt) + 8.0);
    }
};

std::unique_ptr<panel_dual_wf_blur_base> panel_dual_create_gaussian_blur()
{
    return std::make_unique<panel_dual_wf_gaussian_blur>();
}
