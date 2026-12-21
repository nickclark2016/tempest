#include <tempest/render_system/passes/tonemapping_pass.hpp>

#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/format.hpp>

namespace tempest::render_system
{
    auto add_tonemapping_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                              render_graph::rg_texture_id hdr_color_tex, render_graph::rg_texture_id tonemapped_target,
                              rhi::data_format target_format, const tonemap_settings& settings,
                              enum_mask<rhi::pipeline_statistic_flags> pipeline_stats)
        -> expected<const tonemapping_pass_data&, pass_setup_error>
    {
        const auto pipeline_key = tempest::format("tonemap_pipeline_c{}", static_cast<uint32_t>(target_format));
        const auto pipeline_key_view = string_view{pipeline_key.data(), pipeline_key.size()};
        auto pipe_h = shaders.find_graphics_pipeline(pipeline_key_view);
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto vert_shader_res =
                shaders.register_shader_module("tonemap.vert.spv", rhi::shader_stage::vertex, "VSMain");
            if (!vert_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto frag_shader_res =
                shaders.register_shader_module("tonemap.frag.spv", rhi::shader_stage::fragment, "FSMain");
            if (!frag_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            auto stages = array{*vert_shader_res, *frag_shader_res};
            auto color_formats = array{target_format};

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

        const auto& pass_data = graph.add_graphics_pass<tonemapping_pass_data>(
            "TonemappingPass",
            [hdr_color_tex, tonemapped_target, pipeline_stats](render_graph::pass_builder& builder,
                                                               tonemapping_pass_data& data) -> void {
                if (pipeline_stats != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(pipeline_stats);
                }

                data.hdr_color = builder.read(hdr_color_tex, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                              rhi::image_layout::general);
                data.tonemapped_output = builder.set_color_attachment(0, render_graph::rg_color_attachment{
                                                                             .texture = tonemapped_target,
                                                                             .load_op = rhi::load_op::clear,
                                                                             .store_op = rhi::store_op::store,
                                                                             .clear_value = {.r=0.0F, .g=0.0F, .b=0.0F, .a=1.0F},
                                                                         });
                builder.mark_sink();
            },
            [&pool, &shaders, settings, pipe](const tonemapping_pass_data& data,
                                               render_graph::pass_execution_context& ctx, rhi::command_list& pass_cmd) -> void {
                const auto desc_res = ctx.get_texture_descriptor(data.hdr_color);
                const auto hdr_tex_idx =
                    (desc_res.has_value() && *desc_res != ~0U) ? static_cast<int32_t>(*desc_res) : -1;

                const auto rhi_pipe = tempest::unwrap(shaders.get_rhi_pipeline(pipe));

                pass_cmd.bind_pipeline(rhi_pipe);

                const auto constants = tonemapping_push_constants{
                    .hdr_texture_index = hdr_tex_idx,
                    .sampler_index = static_cast<int32_t>(pool.get_linear_sampler_descriptor().index),
                    .exposure = settings.exposure,
                    .operator_type = static_cast<uint32_t>(settings.operator_type),
                    .shoulder_strength = settings.uncharted2.shoulder_strength,
                    .linear_strength = settings.uncharted2.linear_strength,
                    .linear_angle = settings.uncharted2.linear_angle,
                    .toe_strength = settings.uncharted2.toe_strength,
                    .toe_numerator = settings.uncharted2.toe_numerator,
                    .toe_denominator = settings.uncharted2.toe_denominator,
                    .white_point = settings.uncharted2.white_point,
                };

                pass_cmd.push_constants(rhi::shader_stage::vertex | rhi::shader_stage::fragment, 0,
                                        span<const byte>{reinterpret_cast<const byte*>(&constants), sizeof(constants)});

                pass_cmd.draw(3, 1, 0, 0);
            });

        return pass_data;
    }
} // namespace tempest::render_system
