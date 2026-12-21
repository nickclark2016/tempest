#include <tempest/render_system/passes/skybox_pass.hpp>

#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/format.hpp>

namespace tempest::render_system
{
    auto add_skybox_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                         render_graph::rg_texture_id hdr_color_tex, int32_t skybox_tex_idx,
                         rhi::data_format color_format, enum_mask<rhi::pipeline_statistic_flags> pipeline_stats)
        -> expected<const skybox_pass_data&, pass_setup_error>
    {
        const auto pipeline_key = tempest::format("skybox_pipeline_c{}", static_cast<uint32_t>(color_format));
        const auto pipeline_key_view = string_view{pipeline_key.data(), pipeline_key.size()};
        auto pipe_h = shaders.find_graphics_pipeline(pipeline_key_view);
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto vert_shader_res =
                shaders.register_shader_module("skybox.vert.spv", rhi::shader_stage::vertex, "VSMain");
            if (!vert_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto frag_shader_res =
                shaders.register_shader_module("skybox.frag.spv", rhi::shader_stage::fragment, "FSMain");
            if (!frag_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            auto stages = array{*vert_shader_res, *frag_shader_res};
            auto color_formats = array{color_format};

            auto tmpl = graphics_pipeline_template{
                .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
                .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
                .primitive_topology = rhi::primitive_topology::triangle_list,
                .rasterization_state =
                    {
                        .polygon_mode = rhi::polygon_mode::fill,
                        .cull_mode = rhi::cull_mode::none,
                        .front_face = rhi::vertex_winding_order::counter_clockwise,
                    },
                .depth_stencil_state =
                    {
                        .depth_test_enable = false,
                        .depth_write_enable = false,
                    },
            };
            pipe_h = shaders.register_graphics_pipeline(pipeline_key_view, tmpl);
            if (!pipe_h.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto pipe = *pipe_h;

        const auto& pass_data = graph.add_graphics_pass<skybox_pass_data>(
            "SkyboxPass",
            [&pool, hdr_color_tex, pipeline_stats](render_graph::pass_builder& builder, skybox_pass_data& data) -> void {
                if (pipeline_stats != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(pipeline_stats);
                }

                data.hdr_color = builder.set_color_attachment(0, render_graph::rg_color_attachment{
                                                                     .texture = hdr_color_tex,
                                                                     .load_op = rhi::load_op::clear,
                                                                     .store_op = rhi::store_op::store,
                                                                     .clear_value = {.r=0.05F, .g=0.05F, .b=0.08F, .a=1.0F},
                                                                 });

                data.scene_constants = builder.import_buffer(pool.get_scene_constants_buffer());
                data.scene_constants =
                    builder.read(data.scene_constants, rhi::pipeline_stage::vertex, rhi::resource_access::read);
            },
            [&pool, &shaders, skybox_tex_idx, pipe]([[maybe_unused]] const skybox_pass_data& data,
                                                    [[maybe_unused]] render_graph::pass_execution_context& ctx,
                                                    rhi::command_list& pass_cmd) -> void {
                const auto rhi_pipe = tempest::unwrap(shaders.get_rhi_pipeline(pipe));

                pass_cmd.bind_pipeline(rhi_pipe);

                const auto constants = skybox_push_constants{
                    .scene_constants_address = pool.get_scene_constants_address(),
                    .skybox_texture_index = skybox_tex_idx,
                    .sampler_index = static_cast<int32_t>(pool.get_linear_sampler_descriptor().index),
                };

                pass_cmd.push_constants(rhi::shader_stage::vertex | rhi::shader_stage::fragment, 0,
                                        span<const byte>{reinterpret_cast<const byte*>(&constants), sizeof(constants)});

                pass_cmd.draw(3, 1, 0, 0);
            });

        return pass_data;
    }
} // namespace tempest::render_system
