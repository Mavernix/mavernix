// Composite a pre-blurred desktop wallpaper backdrop behind translucent window
// regions (such as Qt/GTK sidebars) in one texture lookup per pixel, avoiding
// per-frame Kawase blur passes on application windows.
#include <algorithm>
#include <cctype>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_set>
#include <wayfire/core.hpp>
#include <wayfire/opengl.hpp>
#include <wayfire/output.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/view-transform.hpp>

namespace wallpaper_vibrancy
{
struct state_t
{
    wf::auxilliary_buffer_t bg_capture;
    wf::auxilliary_buffer_t bg_small;
    wf::auxilliary_buffer_t bg_blur_a;
    wf::auxilliary_buffer_t bg_blur_b;
    wf::dimensions_t last_size{0, 0};
    bool dirty = true;
    bool ready = false;
    OpenGL::program_t blur_program;
    OpenGL::program_t composite_program;
};

static const char* blur_vertex = R"(#version 100
attribute vec2 position;
varying highp vec2 uv;
void main() {
    uv = position * 0.5 + 0.5;
    gl_Position = vec4(position, 0.0, 1.0);
}
)";

static const char* blur_fragment = R"(#version 100
precision highp float;
uniform sampler2D src_tex;
uniform vec2 step_dir;
varying highp vec2 uv;
void main() {
    vec4 sum = texture2D(src_tex, uv) * 0.227027;
    sum += texture2D(src_tex, clamp(uv + step_dir * 1.384615, vec2(0.0), vec2(1.0))) * 0.316216;
    sum += texture2D(src_tex, clamp(uv - step_dir * 1.384615, vec2(0.0), vec2(1.0))) * 0.316216;
    sum += texture2D(src_tex, clamp(uv + step_dir * 3.230769, vec2(0.0), vec2(1.0))) * 0.070270;
    sum += texture2D(src_tex, clamp(uv - step_dir * 3.230769, vec2(0.0), vec2(1.0))) * 0.070270;
    gl_FragColor = sum;
}
)";

static const char* comp_vertex = R"(#version 100
attribute vec2 position;
uniform mat4 mvp;
uniform vec4 view_box;
uniform vec4 output_box;
varying highp vec2 uv;
varying highp vec2 bg_uv;
void main() {
    uv = (position - view_box.xy) / max(view_box.zw, vec2(1.0));
    bg_uv = (position - output_box.xy) / max(output_box.zw, vec2(1.0));
    gl_Position = mvp * vec4(position, 0.0, 1.0);
}
)";

static const char* comp_fragment = R"(#version 100
@builtin_ext@
precision highp float;
@builtin@
uniform sampler2D bg_tex;
uniform float has_bg;
varying highp vec2 uv;
varying highp vec2 bg_uv;
void main() {
    vec4 fg = get_pixel(uv);
    float vibrancy = has_bg * smoothstep(0.30, 0.45, fg.a) * (1.0 - step(0.985, fg.a));
    if (vibrancy > 0.0) {
        vec4 bg = texture2D(bg_tex, clamp(vec2(bg_uv.x, 1.0 - bg_uv.y), vec2(0.0), vec2(1.0)));
        fg = vec4(fg.rgb + bg.rgb * (1.0 - fg.a) * vibrancy, mix(fg.a, 1.0, vibrancy));
    }
    gl_FragColor = fg;
}
)";

class node_t : public wf::scene::transformer_base_node_t
{
  public:
    std::shared_ptr<state_t> state;
    wf::output_t* output;

    node_t(std::shared_ptr<state_t> s, wf::output_t* out) : transformer_base_node_t(false), state(s), output(out) {}

    class instance_t : public wf::scene::transformer_render_instance_t<node_t>
    {
      public:
        instance_t(node_t* self, wf::scene::damage_callback damage, wf::output_t* output)
            : transformer_render_instance_t(self, damage, output)
        {}

        void schedule_instructions(std::vector<wf::scene::render_instruction_t>& instructions,
            const wf::render_target_t& target, wf::regionf_t& damage) override
        {
            auto box = self->get_bounding_box();
            auto repaint = damage & box;
            if (!repaint.empty())
                instructions.push_back({.instance = this, .target = target, .damage = repaint});
        }

        void render(const wf::scene::render_instruction_t& data) override
        {
            if (data.damage.empty())
                return;
            auto box = self->get_children_bounding_box();
            if (box.width <= 0 || box.height <= 0)
                return;

            auto tex = get_texture(data.target.scale);
            if (!tex)
                return;

            wf::gles_texture_t view_tex{tex};
            auto og = self->output->get_layout_geometry();

            data.pass->custom_gles_subpass([&] {
                wf::gles::bind_render_buffer(data.target);
                auto& s = *self->state;
                s.composite_program.use(view_tex.type);
                s.composite_program.set_active_texture(view_tex);
                s.composite_program.uniformMatrix4f(
                    "mvp", wf::gles::render_target_orthographic_projection(data.target));
                s.composite_program.uniform4f("view_box", glm::vec4(box.x, box.y, box.width, box.height));
                s.composite_program.uniform4f("output_box", glm::vec4(og.x, og.y, og.width, og.height));
                s.composite_program.uniform1f("has_bg", s.ready ? 1.0f : 0.0f);

                if (s.ready)
                {
                    auto bg_tex = wf::gles_texture_t::from_aux(s.bg_blur_b);
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D, bg_tex.tex_id);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    s.composite_program.uniform1i("bg_tex", 1);
                    glActiveTexture(GL_TEXTURE0);
                }

                const float quad[] = {float(box.x), float(box.y), float(box.x + box.width), float(box.y),
                    float(box.x + box.width), float(box.y + box.height), float(box.x), float(box.y + box.height)};
                s.composite_program.attrib_pointer("position", 2, 0, quad);
                wf::gles::for_each_scissor_rect(data.target, data.damage, [&] {
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
                });

                if (s.ready)
                {
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D, 0);
                    glActiveTexture(GL_TEXTURE0);
                }
                s.composite_program.deactivate();
            });
        }
    };

    void gen_render_instances(std::vector<wf::scene::render_instance_uptr>& out, wf::scene::damage_callback damage,
        wf::output_t* out_ptr) override
    {
        out.push_back(std::make_unique<instance_t>(this, damage, out_ptr));
    }
};

class output_t : public wf::per_output_plugin_instance_t
{
  public:
    std::shared_ptr<state_t> state = std::make_shared<state_t>();
    wf::option_wrapper_t<std::string> exclude_opt{"wallpaper-vibrancy/exclude"};
    std::unordered_set<std::string> excluded;

    wf::signal::connection_t<wf::scene::node_damage_signal> bg_damaged = [this](auto*) { state->dirty = true; };

    void parse_excludes()
    {
        excluded.clear();
        std::stringstream ss(exclude_opt.value());
        std::string item;
        while (std::getline(ss, item, ','))
        {
            auto start = item.find_first_not_of(" \t\r\n");
            if (start == std::string::npos)
                continue;
            auto end = item.find_last_not_of(" \t\r\n");
            excluded.insert(item.substr(start, end - start + 1));
        }
    }

    bool should_attach(wayfire_view view) const
    {
        if (!view || !view->is_mapped() || view->get_output() != output)
            return false;
        if (!wf::toplevel_cast(view))
            return false;
        return excluded.find(view->get_app_id()) == excluded.end();
    }

    void update_bg()
    {
        auto og = output->get_layout_geometry();
        if (og.width <= 0 || og.height <= 0)
            return;
        if (state->last_size.width != int(og.width) || state->last_size.height != int(og.height))
        {
            state->last_size = {int(og.width), int(og.height)};
            state->dirty = true;
        }
        if (!state->dirty)
            return;
        state->dirty = false;

        auto bg_node = output->node_for_layer(wf::scene::layer::BACKGROUND);
        if (!bg_node)
            return;

        wf::dimensions_t cap_dim{std::max(32, int(og.width) / 8), std::max(32, int(og.height) / 8)};
        wf::dimensions_t small_dim{std::max(16, cap_dim.width / 2), std::max(16, cap_dim.height / 2)};

        state->bg_capture.allocate(cap_dim);
        wf::render_target_t target{state->bg_capture};
        target.geometry = og;
        target.scale = 1.0f;

        std::vector<wf::scene::render_instance_uptr> instances;
        bg_node->gen_render_instances(instances, [](auto) {}, output);
        wf::render_pass_params_t params;
        params.background_color = {0, 0, 0, 1};
        params.damage = og;
        params.target = target;
        params.instances = &instances;
        params.flags = wf::RPASS_CLEAR_BACKGROUND;
        wf::render_pass_t::run(params);

        state->bg_small.allocate(small_dim);
        state->bg_blur_a.allocate(small_dim);
        state->bg_blur_b.allocate(small_dim);

        wf::gles::run_in_context_if_gles([&] {
            GLint readFbo, drawFbo;
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
            auto scissor = glIsEnabled(GL_SCISSOR_TEST);
            glDisable(GL_SCISSOR_TEST);

            auto cap_fb = wf::gles::ensure_render_buffer_fb_id(state->bg_capture.get_renderbuffer());
            auto small_fb = wf::gles::ensure_render_buffer_fb_id(state->bg_small.get_renderbuffer());
            glBindFramebuffer(GL_READ_FRAMEBUFFER, cap_fb);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, small_fb);
            glBlitFramebuffer(0, 0, state->bg_capture.get_size().width, state->bg_capture.get_size().height, 0, 0,
                small_dim.width, small_dim.height, GL_COLOR_BUFFER_BIT, GL_LINEAR);

            const float quad[] = {-1.f, -1.f, 1.f, -1.f, 1.f, 1.f, -1.f, 1.f};
            auto run_blur = [&](wf::auxilliary_buffer_t& src, wf::auxilliary_buffer_t& dst, float dx, float dy) {
                auto fb = wf::gles::ensure_render_buffer_fb_id(dst.get_renderbuffer());
                glBindFramebuffer(GL_FRAMEBUFFER, fb);
                glViewport(0, 0, small_dim.width, small_dim.height);
                auto tex = wf::gles_texture_t::from_aux(src);
                state->blur_program.use(wf::TEXTURE_TYPE_RGBA);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, tex.tex_id);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                state->blur_program.uniform1i("src_tex", 0);
                state->blur_program.uniform2f("step_dir", dx, dy);
                state->blur_program.attrib_pointer("position", 2, 0, quad);
                glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
                state->blur_program.deactivate();
            };

            glDisable(GL_BLEND);
            // Two separable passes at 1/16 res give a wide, smooth macOS-style vibrancy blur once.
            run_blur(state->bg_small, state->bg_blur_a, 2.5f / small_dim.width, 0.0f);
            run_blur(state->bg_blur_a, state->bg_blur_b, 0.0f, 2.5f / small_dim.height);

            glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
            if (scissor)
                glEnable(GL_SCISSOR_TEST);
        });
        state->ready = true;
    }

    wf::effect_hook_t prepare = [this] { update_bg(); };

    void sync_views()
    {
        for (auto view : wf::get_core().get_all_views())
        {
            if (view->get_output() != output)
                continue;
            auto manager = view->get_transformed_node();
            if (should_attach(view))
            {
                if (!manager->template get_transformer<node_t>())
                    manager->add_transformer(std::make_shared<node_t>(state, output), wf::TRANSFORMER_BLUR);
            }
            else
            {
                manager->rem_transformer<node_t>();
            }
        }
    }

    wf::signal::connection_t<wf::view_mapped_signal> on_mapped = [this](auto* ev) {
        if (should_attach(ev->view))
        {
            auto manager = ev->view->get_transformed_node();
            if (!manager->template get_transformer<node_t>())
                manager->add_transformer(std::make_shared<node_t>(state, output), wf::TRANSFORMER_BLUR);
        }
    };

    void init() override
    {
        wf::gles::run_in_context_if_gles([&] {
            state->blur_program.compile(blur_vertex, blur_fragment);
            state->composite_program.compile(comp_vertex, comp_fragment);
        });
        parse_excludes();
        exclude_opt.set_callback([this] {
            parse_excludes();
            sync_views();
        });
        if (auto bg = output->node_for_layer(wf::scene::layer::BACKGROUND))
            bg->connect(&bg_damaged);
        output->render->add_effect(&prepare, wf::OUTPUT_EFFECT_DAMAGE);
        output->connect(&on_mapped);
        sync_views();
    }

    void fini() override
    {
        output->render->rem_effect(&prepare);
        for (auto view : wf::get_core().get_all_views())
            if (view->get_output() == output)
                view->get_transformed_node()->rem_transformer<node_t>();
        wf::gles::run_in_context_if_gles([&] {
            state->blur_program.free_resources();
            state->composite_program.free_resources();
        });
    }
};

class plugin_t : public wf::plugin_interface_t, public wf::per_output_tracker_mixin_t<output_t>
{
  public:
    void init() override { init_output_tracking(); }
    void fini() override { fini_output_tracking(); }
};
} // namespace wallpaper_vibrancy

DECLARE_WAYFIRE_PLUGIN(wallpaper_vibrancy::plugin_t);
