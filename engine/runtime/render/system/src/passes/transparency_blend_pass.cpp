#include <tempest/render_system/passes/transparency_blend_pass.hpp>

#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/format.hpp>

namespace tempest::render_system
{
    auto add_transparency_blend_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                                     render_graph::rg_texture_id hdr_color_tex, render_graph::rg_texture_id accum_tex,
                                     render_graph::rg_texture_id zeroth_moment_tex, rhi::data_format target_format,
                                     enum_mask<rhi::pipeline_statistic_flags> pipeline_stats)
        -> expected<const transparency_blend_pass_data&, pass_setup_error>
    {
        const auto pipeline_key = tempest::format("pbr_oit_blend_pipeline_c{}", static_cast<uint32_t>(target_format));
        const auto pipeline_key_view = string_view{pipeline_key.data(), pipeline_key.size()};
        auto pipe_h = shaders.find_graphics_pipeline(pipeline_key_view);
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto vert_shader_res =
                shaders.register_shader_module("pbr_oit_blend.vert.spv", rhi::shader_stage::vertex, "VSMain");
            if (!vert_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto frag_shader_res =
                shaders.register_shader_module("pbr_oit_blend.frag.spv", rhi::shader_stage::fragment, "FSMain");
            if (!frag_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            auto stages = array{*vert_shader_res, *frag_shader_res};
            auto color_formats = array{target_format};

            auto blend_states = array{
                rhi::attachment_blend_state{
                    .blend_enable = true,
                    .src_color_blend_factor = rhi::blend_factor::one,
                    .dst_color_blend_factor = rhi::blend_factor::one_minus_src_alpha,
                    .src_alpha_blend_factor = rhi::blend_factor::one,
                    .dst_alpha_blend_factor = rhi::blend_factor::one_minus_src_alpha,
                },
            };

            auto tmpl = graphics_pipeline_template{
                .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
                .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
                .depth_stencil_attachment_format = nullopt,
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
                .color_attachment_blend_states =
                    span<const rhi::attachment_blend_state>{blend_states.data(), blend_states.size()},
            };
            pipe_h = shaders.register_graphics_pipeline(pipeline_key_view, tmpl);
            if (!pipe_h.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto pipe = *pipe_h;

        const auto& pass_data = graph.add_graphics_pass<transparency_blend_pass_data>(
            "TransparencyBlendPass",
            [hdr_color_tex, accum_tex, zeroth_moment_tex, pipeline_stats](render_graph::pass_builder& builder,
                                                                          transparency_blend_pass_data& data) {
                if (pipeline_stats != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(pipeline_stats);
                }

                data.hdr_color = builder.set_color_attachment(0, render_graph::rg_color_attachment{
                                                                     .texture = hdr_color_tex,
                                                                     .load_op = rhi::load_op::load,
                                                                     .store_op = rhi::store_op::store,
                                                                 });
                data.accum_texture = builder.read(accum_tex, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                                  rhi::image_layout::general);
                data.zeroth_moment_texture = builder.read(zeroth_moment_tex, rhi::pipeline_stage::fragment,
                                                          rhi::resource_access::read, rhi::image_layout::general);
            },
            [&pool, &shaders, pipe](const transparency_blend_pass_data& data, render_graph::pass_execution_context& ctx,
                                    rhi::command_list& pass_cmd) {
                const auto accum_desc_res = ctx.get_texture_descriptor(data.accum_texture);
                const auto accum_idx =
                    (accum_desc_res.has_value() && *accum_desc_res != ~0U)
                        ? static_cast<int32_t>(*accum_desc_res)
                        : -1;

                const auto zeroth_desc_res = ctx.get_storage_texture_descriptor(data.zeroth_moment_texture);
                const auto zeroth_idx =
                    (zeroth_desc_res.has_value() && *zeroth_desc_res != ~0U)
                        ? static_cast<int32_t>(*zeroth_desc_res)
                        : -1;

                const auto rhi_pipe = tempest::unwrap(shaders.get_rhi_pipeline(pipe));

                pass_cmd.bind_pipeline(rhi_pipe);

                const auto constants = transparency_blend_push_constants{
                    .accumulation_texture_index = accum_idx,
                    .zeroth_moment_storage_index = zeroth_idx,
                    .linear_sampler_index = static_cast<int32_t>(pool.get_linear_sampler_descriptor().index),
                    .padding = 0,
                };

                pass_cmd.push_constants(rhi::shader_stage::vertex | rhi::shader_stage::fragment, 0,
                                        span<const byte>{reinterpret_cast<const byte*>(&constants), sizeof(constants)});

                pass_cmd.draw(3, 1, 0, 0);
            });

        return pass_data;
    }
} // namespace tempest::render_system
