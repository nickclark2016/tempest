#include <tempest/render_system/passes/transparency_clear_pass.hpp>

#include <tempest/assert.hpp>

namespace tempest::render_system
{
    auto add_transparency_clear_pass(render_graph::render_graph& graph, shader_manager& shaders,
                                     render_graph::rg_texture_id moments_tex,
                                     render_graph::rg_texture_id zeroth_moment_tex, uint32_t width,
                                     uint32_t height)
        -> expected<const transparency_clear_pass_data&, pass_setup_error>
    {
        auto pipe_h = shaders.find_compute_pipeline("mboit_clear_pipeline");
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto cs_res =
                shaders.register_shader_module("mboit_clear.comp.spv", rhi::shader_stage::compute, "CSMain");
            if (!cs_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            auto tmpl = compute_pipeline_template{
                .shader_module = *cs_res,
            };
            pipe_h = shaders.register_compute_pipeline("mboit_clear_pipeline", tmpl);
            if (!pipe_h.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto pipe = *pipe_h;

        const auto& pass_data = graph.add_compute_pass<transparency_clear_pass_data>(
            "TransparencyClearPass",
            [moments_tex, zeroth_moment_tex, width, height](render_graph::pass_builder& builder,
                                                            transparency_clear_pass_data& data) {
                data.moments_texture = builder.write(moments_tex, rhi::pipeline_stage::compute,
                                                     rhi::resource_access::write, rhi::image_layout::general);
                data.zeroth_moment_texture = builder.write(zeroth_moment_tex, rhi::pipeline_stage::compute,
                                                           rhi::resource_access::write, rhi::image_layout::general);
                data.width = width;
                data.height = height;
            },
            [&shaders, pipe](const transparency_clear_pass_data& data,
                             render_graph::pass_execution_context& ctx, rhi::command_list& pass_cmd) {
                const auto rhi_pipe = tempest::unwrap(shaders.get_rhi_pipeline(pipe));

                pass_cmd.bind_pipeline(rhi_pipe);

                const auto moments_desc_res = ctx.get_storage_texture_descriptor(data.moments_texture);
                const auto moments_idx =
                    (moments_desc_res.has_value() && *moments_desc_res != ~0U)
                        ? static_cast<int32_t>(*moments_desc_res)
                        : -1;

                const auto zeroth_desc_res = ctx.get_storage_texture_descriptor(data.zeroth_moment_texture);
                const auto zeroth_idx =
                    (zeroth_desc_res.has_value() && *zeroth_desc_res != ~0U)
                        ? static_cast<int32_t>(*zeroth_desc_res)
                        : -1;

                const auto constants = transparency_clear_push_constants{
                    .moments_storage_index = moments_idx,
                    .zeroth_moment_storage_index = zeroth_idx,
                    .width = data.width,
                    .height = data.height,
                };

                pass_cmd.push_constants(rhi::shader_stage::compute, 0,
                                        span<const byte>{reinterpret_cast<const byte*>(&constants), sizeof(constants)});

                pass_cmd.dispatch((data.width + 15) / 16, (data.height + 15) / 16, 1);
            });

        return pass_data;
    }
} // namespace tempest::render_system
