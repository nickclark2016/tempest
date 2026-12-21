#include <tempest/algorithm.hpp>
#include <tempest/assert.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/hdr_mipmap_pass.hpp>

namespace tempest::render_system
{
    struct alignas(16) downsample_hdr_push_constants
    {
        uint32_t src_texture_index = 0U;
        uint32_t dst_storage_index = 0U;
        uint32_t depth_texture_index = 0U;
        uint32_t linear_clamp_sampler_index = 0U;

        uint32_t src_width = 0U;
        uint32_t src_height = 0U;
        uint32_t dst_width = 0U;
        uint32_t dst_height = 0U;

        uint32_t mip_level = 0U;
        float max_luminance = 0.0F;
        uint32_t _pad0 = 0U;
        uint32_t _pad1 = 0U;
    };

    static_assert(sizeof(downsample_hdr_push_constants) == 48U, "downsample_hdr_push_constants must be 48 bytes");

    auto add_hdr_mipmap_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                             render_graph::rg_texture_id hdr_color_tex, render_graph::rg_texture_id depth_tex,
                             const render_graph::temporal_texture& hdr_temporal, float max_luminance,
                             enum_mask<rhi::pipeline_statistic_flags> statistics)
        -> expected<const hdr_mipmap_pass_data&, pass_setup_error>
    {
        auto pipe_h = shaders.find_compute_pipeline("downsample_hdr_pipeline");
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }

            const auto cs_res =
                shaders.register_shader_module("downsample_hdr.comp.spv", rhi::shader_stage::compute, "CSMain");
            if (!cs_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }
            const auto tmpl = compute_pipeline_template{
                .shader_module = *cs_res,
            };
            pipe_h = shaders.register_compute_pipeline("downsample_hdr_pipeline", tmpl);
            if (!pipe_h.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto pipeline_handle = *pipe_h;

        const auto& pass_data = graph.add_compute_pass<hdr_mipmap_pass_data>(
            "HdrMipGenPass",
            [hdr_color_tex, depth_tex, statistics](render_graph::pass_builder& builder,
                                                   hdr_mipmap_pass_data& data) -> void {
                builder.set_execution_queue(render_graph::queue_type::graphics);

                if (statistics != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(statistics);
                }

                data.depth_texture = builder.read(depth_tex, enum_mask(rhi::pipeline_stage::compute),
                                                  enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                                  render_graph::rg_subresource_range{
                                                      .base_mip_level = 0,
                                                      .mip_level_count = 1,
                                                      .base_array_layer = 0,
                                                      .array_layer_count = 1,
                                                  });

                data.hdr_color =
                    builder.read_write(hdr_color_tex, enum_mask(rhi::pipeline_stage::compute),
                                       rhi::resource_access::read_write, rhi::image_layout::general,
                                       render_graph::rg_subresource_range{
                                           .base_mip_level = 0,
                                           .mip_level_count = ~0U,
                                           .base_array_layer = 0,
                                           .array_layer_count = 1,
                                       });
            },
            [&shaders, &pool, &hdr_temporal, pipeline_handle, max_luminance](
                const hdr_mipmap_pass_data& data, render_graph::pass_execution_context& ctx,
                rhi::command_list& cmd) -> void {
                const auto mip_count = hdr_temporal.get_mip_count();
                if (mip_count <= 1U)
                {
                    return;
                }

                const auto rhi_pipeline = tempest::unwrap(shaders.get_rhi_pipeline(pipeline_handle));
                const auto depth_desc_res = ctx.get_texture_descriptor(data.depth_texture);
                const auto base_size_res = ctx.get_resolved_size(data.hdr_color);
                if (!depth_desc_res.has_value() || !base_size_res.has_value()) [[unlikely]]
                {
                    return;
                }

                const auto depth_desc = *depth_desc_res;
                const auto base_size = *base_size_res;
                if (depth_desc == ~0U || base_size.width == 0U || base_size.height == 0U)
                {
                    return;
                }

                const auto target_texture = tempest::unwrap(hdr_temporal.get_write_texture());
                const auto sampler_idx = pool.get_linear_clamp_sampler_descriptor().index;

                cmd.bind_pipeline(rhi_pipeline);

                auto src_width = base_size.width;
                auto src_height = base_size.height;

                for (uint32_t mip = 1U; mip < mip_count; ++mip)
                {
                    const auto dst_width = tempest::max(1U, src_width >> 1U);
                    const auto dst_height = tempest::max(1U, src_height >> 1U);

                    const auto src_desc_res = hdr_temporal.get_write_mip_sampled_descriptor(mip - 1U);
                    const auto dst_desc_res = hdr_temporal.get_write_mip_storage_descriptor(mip);
                    if (!src_desc_res.has_value() || !dst_desc_res.has_value()) [[unlikely]]
                    {
                        break;
                    }

                    const auto src_desc = src_desc_res->index;
                    const auto dst_desc = dst_desc_res->index;
                    if (src_desc == ~0U || dst_desc == ~0U)
                    {
                        break;
                    }

                    const auto constants = downsample_hdr_push_constants{
                        .src_texture_index = src_desc,
                        .dst_storage_index = dst_desc,
                        .depth_texture_index = depth_desc,
                        .linear_clamp_sampler_index = sampler_idx,
                        .src_width = src_width,
                        .src_height = src_height,
                        .dst_width = dst_width,
                        .dst_height = dst_height,
                        .mip_level = mip,
                        .max_luminance = max_luminance,
                    };

                    cmd.push_constants(rhi::shader_stage::compute, 0U,
                                       span<const byte>{reinterpret_cast<const byte*>(&constants), sizeof(constants)});

                    const auto groups_x = (dst_width + 7U) / 8U;
                    const auto groups_y = (dst_height + 7U) / 8U;
                    cmd.dispatch(groups_x, groups_y, 1U);

                    if (mip + 1U < mip_count)
                    {
                        const auto mip_barrier = rhi::texture_barrier{
                            .texture = target_texture,
                            .src =
                                {
                                    .stages = rhi::pipeline_stage::compute,
                                    .access = rhi::resource_access::write,
                                    .layout = rhi::image_layout::general,
                                },
                            .dst =
                                {
                                    .stages = rhi::pipeline_stage::compute,
                                    .access = rhi::resource_access::read,
                                    .layout = rhi::image_layout::general,
                                },
                            .base_mip_level = mip,
                            .mip_level_count = 1U,
                            .base_array_layer = 0U,
                            .array_layer_count = 1U,
                        };
                        cmd.pipeline_barrier(span<const rhi::texture_barrier>{&mip_barrier, 1U}, {});
                    }

                    src_width = dst_width;
                    src_height = dst_height;
                }
            });

        return pass_data;
    }
} // namespace tempest::render_system
