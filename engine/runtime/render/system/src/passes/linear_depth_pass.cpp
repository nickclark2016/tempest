#include <tempest/algorithm.hpp>
#include <tempest/assert.hpp>
#include <tempest/math.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/linear_depth_pass.hpp>

namespace tempest::render_system
{
    struct alignas(16) linearize_depth_push_constants
    {
        static constexpr uint64_t default_address = 0ULL;
        static constexpr uint32_t default_uint = 0U;

        uint64_t scene_constants_address = default_address;
        uint32_t src_texture_index = default_uint;
        uint32_t dst_storage_index = default_uint;

        uint32_t src_width = default_uint;
        uint32_t src_height = default_uint;
        uint32_t dst_width = default_uint;
        uint32_t dst_height = default_uint;

        uint32_t mip_level = default_uint;
        uint32_t _pad0 = default_uint;
        uint32_t _pad1 = default_uint;
        uint32_t _pad2 = default_uint;
    };

    static_assert(sizeof(linearize_depth_push_constants) == 48U,
                  "linearize_depth_push_constants must be 48 bytes");

    auto add_linear_depth_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                               render_graph::rg_texture_id depth_tex, render_graph::rg_texture_id linear_depth_tex,
                               const render_graph::temporal_texture* linear_depth_temporal,
                               enum_mask<rhi::pipeline_statistic_flags> statistics)
        -> expected<const linear_depth_pass_data&, pass_setup_error>
    {
        auto pipe_h = shaders.find_compute_pipeline("linearize_depth_pipeline");
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }

            const auto cs_res =
                shaders.register_shader_module("linearize_depth.comp.spv", rhi::shader_stage::compute, "CSMain");
            if (!cs_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }
            const auto tmpl = compute_pipeline_template{
                .shader_module = *cs_res,
            };
            pipe_h = shaders.register_compute_pipeline("linearize_depth_pipeline", tmpl);
            if (!pipe_h.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto pipeline_handle = *pipe_h;

        const auto& pass_data = graph.add_compute_pass<linear_depth_pass_data>(
            "LinearDepthMipPass",
            [&pool, depth_tex, linear_depth_tex, statistics](render_graph::pass_builder& builder,
                                                             linear_depth_pass_data& data) -> void {
                builder.set_execution_queue(render_graph::queue_type::graphics);
                builder.mark_sink();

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

                data.linear_depth =
                    builder.write(linear_depth_tex, enum_mask(rhi::pipeline_stage::compute),
                                  enum_mask(rhi::resource_access::write), rhi::image_layout::general,
                                  render_graph::rg_subresource_range{
                                      .base_mip_level = 0,
                                      .mip_level_count = ~0U,
                                      .base_array_layer = 0,
                                      .array_layer_count = 1,
                                  });

                const auto scene_buf = builder.import_buffer(pool.get_scene_constants_buffer());
                data.scene_constants = builder.read(scene_buf, enum_mask(rhi::pipeline_stage::compute),
                                                    enum_mask(rhi::resource_access::read));
            },
            [&shaders, &pool, linear_depth_temporal, pipeline_handle](
                const linear_depth_pass_data& data, render_graph::pass_execution_context& ctx,
                rhi::command_list& cmd) -> void {
                const auto rhi_pipeline = tempest::unwrap(shaders.get_rhi_pipeline(pipeline_handle));
                const auto depth_desc_res = ctx.get_texture_descriptor(data.depth_texture);
                const auto base_size_res = ctx.get_resolved_size(data.linear_depth);
                const auto scene_constants_bda = pool.get_scene_constants_address();
                if (!depth_desc_res.has_value() || !base_size_res.has_value()) [[unlikely]]
                {
                    return;
                }

                const auto depth_desc = *depth_desc_res;
                const auto base_size = *base_size_res;
                if (depth_desc == ~0U || base_size.width == 0U || base_size.height == 0U ||
                    scene_constants_bda == 0ULL)
                {
                    return;
                }

                const auto use_temporal =
                    (linear_depth_temporal != nullptr) && linear_depth_temporal->is_allocated();

                auto mip_count = 1U;
                auto target_texture = rhi::texture_handle{};
                if (use_temporal)
                {
                    mip_count = linear_depth_temporal->get_mip_count();
                    const auto target_texture_res = linear_depth_temporal->get_write_texture();
                    if (!target_texture_res.has_value()) [[unlikely]]
                    {
                        return;
                    }
                    target_texture = *target_texture_res;
                }
                else
                {
                    const auto max_dim = tempest::max(base_size.width, base_size.height);
                    const auto max_possible_mips =
                        static_cast<uint32_t>(math::floor(math::log2(static_cast<float>(max_dim)))) + 1U;
                    mip_count = tempest::min(max_linear_depth_mips, max_possible_mips);
                    const auto target_texture_res = ctx.get_texture(data.linear_depth);
                    if (!target_texture_res.has_value()) [[unlikely]]
                    {
                        return;
                    }
                    target_texture = *target_texture_res;
                }

                if (mip_count == 0U || target_texture.handle == 0)
                {
                    return;
                }

                cmd.bind_pipeline(rhi_pipeline);

                auto src_width = base_size.width;
                auto src_height = base_size.height;

                for (uint32_t mip = 0U; mip < mip_count; ++mip)
                {
                    const auto dst_width = (mip == 0U) ? base_size.width : tempest::max(1U, src_width >> 1U);
                    const auto dst_height = (mip == 0U) ? base_size.height : tempest::max(1U, src_height >> 1U);

                    auto src_desc = depth_desc;
                    if (mip > 0U)
                    {
                        if (use_temporal)
                        {
                            const auto src_desc_res = linear_depth_temporal->get_write_mip_sampled_descriptor(mip - 1U);
                            if (!src_desc_res.has_value()) [[unlikely]]
                            {
                                break;
                            }
                            src_desc = src_desc_res->index;
                        }
                        else
                        {
                            const auto src_desc_res = ctx.get_texture_mip_descriptor(data.linear_depth, mip - 1U);
                            if (!src_desc_res.has_value()) [[unlikely]]
                            {
                                break;
                            }
                            src_desc = *src_desc_res;
                        }
                    }

                    auto dst_desc = ~0U;
                    if (use_temporal)
                    {
                        const auto dst_desc_res = linear_depth_temporal->get_write_mip_storage_descriptor(mip);
                        if (!dst_desc_res.has_value()) [[unlikely]]
                        {
                            break;
                        }
                        dst_desc = dst_desc_res->index;
                    }
                    else
                    {
                        const auto dst_desc_res = ctx.get_storage_texture_mip_descriptor(data.linear_depth, mip);
                        if (!dst_desc_res.has_value()) [[unlikely]]
                        {
                            break;
                        }
                        dst_desc = *dst_desc_res;
                    }

                    if (src_desc == ~0U || dst_desc == ~0U)
                    {
                        break;
                    }

                    const auto constants = linearize_depth_push_constants{
                        .scene_constants_address = scene_constants_bda,
                        .src_texture_index = src_desc,
                        .dst_storage_index = dst_desc,
                        .src_width = src_width,
                        .src_height = src_height,
                        .dst_width = dst_width,
                        .dst_height = dst_height,
                        .mip_level = mip,
                    };

                    cmd.push_constants(
                        rhi::shader_stage::compute, 0U,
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
