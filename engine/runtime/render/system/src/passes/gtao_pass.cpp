#include <tempest/algorithm.hpp>
#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/math.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/gtao_pass.hpp>
#include <tempest/render_system/passes/linear_depth_pass.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/rhi.hpp>

namespace tempest::render_system
{
    // NOLINTNEXTLINE -- Align the struct to 16 bytes for GPU compatibility
    struct alignas(16) gtao_push_constants
    {
        static constexpr uint64_t default_address = 0ULL;
        static constexpr uint32_t default_uint = 0U;
        static constexpr float default_float = 0.0F;

        uint64_t scene_constants_address = default_address;
        uint32_t linear_depth_texture_id = default_uint;
        uint32_t point_clamp_sampler_index = default_uint;

        uint32_t slice_count = default_uint;
        uint32_t steps_per_slice = default_uint;

        float radius = default_float;
        float thickness = default_float;
        float power = default_float;

        float max_depth_mip = default_float;
        float target_width = default_float;
        float target_height = default_float;

        uint32_t prev_hdr_texture_index = default_uint;
        uint32_t prev_linear_depth_texture_index = default_uint;
        uint32_t linear_clamp_sampler_index = default_uint;
        float max_hdr_mip = default_float;

        float indirect_intensity = default_float;
        float max_luminance = default_float;
        float edge_fade_margin = default_float;
        float disocclusion_depth_tolerance = default_float;

        uint32_t frame_index = default_uint;
        float depth_mip_level = default_float;
        uint32_t _pad1 = default_uint;
        uint32_t _pad2 = default_uint;
    };

    // NOLINTNEXTLINE -- Ensure the size of the push constants struct is within Vulkan's 128-byte guarantee
    static_assert(sizeof(gtao_push_constants) == 96, "gtao_push_constants must be 96 bytes in size");
    static_assert(sizeof(gtao_push_constants) <= 128, "gtao_push_constants must fit within 128 bytes");

    auto add_gtao_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                       render_graph::rg_texture_id linear_depth_tex, uint32_t slice_count, uint32_t steps_per_slice,
                       float radius, float thickness, float power, const gtao_ssil_params& ssil_params,
                       enum_mask<rhi::pipeline_statistic_flags> pipeline_stats)
        -> expected<const gtao_pass_data&, pass_setup_error>
    {
        const auto ssil_enabled = ssil_params.enabled;
        const auto pipeline_name = ssil_enabled ? "gtao_ssil_pipeline" : "gtao_pipeline";
        const auto output_format = ssil_enabled ? rhi::data_format::rgba16_float : rhi::data_format::r16_float;
        const auto resolution_scale = ssil_enabled ? tempest::clamp(ssil_params.resolution_scale, 0.25F, 1.0F) : 1.0F;

        auto gtao_pipeline_handle_res = shaders.find_graphics_pipeline(pipeline_name);
        if (!gtao_pipeline_handle_res.has_value()) [[unlikely]]
        {
            if (gtao_pipeline_handle_res.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }

            const auto vert_name = ssil_enabled ? "gtao_ssil.vert.spv" : "gtao.vert.spv";
            const auto frag_name = ssil_enabled ? "gtao_ssil.frag.spv" : "gtao.frag.spv";
            const auto vert_shader_res = shaders.register_shader_module(vert_name, rhi::shader_stage::vertex, "VSMain");
            if (!vert_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }
            const auto frag_shader_res =
                shaders.register_shader_module(frag_name, rhi::shader_stage::fragment, "FSMain");
            if (!frag_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }
            const auto stages = array{*vert_shader_res, *frag_shader_res};
            const auto color_formats = array{
                output_format,
            };

            const auto tmpl = graphics_pipeline_template{
                .shader_modules = stages,
                .color_attachment_formats = color_formats,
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

            gtao_pipeline_handle_res = shaders.register_graphics_pipeline(pipeline_name, tmpl);
            if (!gtao_pipeline_handle_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto gtao_pipeline_handle = *gtao_pipeline_handle_res;

        const auto& pass_data = graph.add_graphics_pass<gtao_pass_data>(
            "GtaoPass",
            [linear_depth_tex, &pool, ssil_enabled, output_format, resolution_scale, ssil_params,
             pipeline_stats](render_graph::pass_builder& builder, gtao_pass_data& data) -> void {
                if (pipeline_stats != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(pipeline_stats);
                }

                data.linear_depth_texture =
                    builder.read(linear_depth_tex, enum_mask(rhi::pipeline_stage::fragment),
                                 enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                 render_graph::rg_subresource_range{
                                     .base_mip_level = 0,
                                     .mip_level_count = ~0U,
                                     .base_array_layer = 0,
                                     .array_layer_count = 1,
                                 });

                if (ssil_enabled && ssil_params.prev_hdr_tex.is_valid())
                {
                    data.prev_hdr_texture =
                        builder.read(ssil_params.prev_hdr_tex, enum_mask(rhi::pipeline_stage::fragment),
                                     enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                     render_graph::rg_subresource_range{
                                         .base_mip_level = 0,
                                         .mip_level_count = ~0U,
                                         .base_array_layer = 0,
                                         .array_layer_count = 1,
                                     });
                }

                if (ssil_enabled && ssil_params.prev_linear_depth_tex.is_valid())
                {
                    data.prev_linear_depth_texture =
                        builder.read(ssil_params.prev_linear_depth_tex, enum_mask(rhi::pipeline_stage::fragment),
                                     enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                     render_graph::rg_subresource_range{
                                         .base_mip_level = 0,
                                         .mip_level_count = ~0U,
                                         .base_array_layer = 0,
                                         .array_layer_count = 1,
                                     });
                }

                auto gtao_raw = builder.create_texture(render_graph::rg_texture_desc{
                    .size = render_graph::rg_texture_size::surface_relative(resolution_scale, resolution_scale),
                    .format = output_format,
                    .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                    .mip_levels = 1,
                    .array_layers = 1,
                    .name = "gtao_raw",
                });

                const auto clear_val =
                    ssil_enabled ? rhi::clear_color_value{.r = 0.0F, .g = 0.0F, .b = 0.0F, .a = 1.0F}
                                 : rhi::clear_color_value{.r = 1.0F, .g = 0.0F, .b = 0.0F, .a = 0.0F};

                data.gtao_raw =
                    builder.set_color_attachment(0, {
                                                        .texture = gtao_raw,
                                                        .load_op = rhi::load_op::clear,
                                                        .store_op = rhi::store_op::store,
                                                        .clear_value = clear_val,
                                                        .subresource =
                                                            render_graph::rg_subresource_range{
                                                                .base_mip_level = 0,
                                                                .mip_level_count = 1,
                                                                .base_array_layer = 0,
                                                                .array_layer_count = 1,
                                                            },
                                                    });

                auto scene_constants = builder.import_buffer(pool.get_scene_constants_buffer());

                data.scene_constants = builder.read(scene_constants, enum_mask(rhi::pipeline_stage::fragment),
                                                    enum_mask(rhi::resource_access::read));
            },
            [gtao_pipeline_handle, &shaders, &pool, slice_count, steps_per_slice, radius, thickness, power,
             ssil_params](const gtao_pass_data& data, render_graph::pass_execution_context& ctx,
                          rhi::command_list& pass_cmd) -> void {
                const auto rhi_pipeline = tempest::unwrap(shaders.get_rhi_pipeline(gtao_pipeline_handle));

                pass_cmd.bind_pipeline(rhi_pipeline);

                const auto linear_depth_desc_res = ctx.get_texture_descriptor(data.linear_depth_texture);
                const auto scene_constants_bda = pool.get_scene_constants_address();
                const auto linear_depth_size_res = ctx.get_resolved_size(data.linear_depth_texture);
                const auto target_size_res = ctx.get_resolved_size(data.gtao_raw);

                if (!linear_depth_desc_res.has_value() || !linear_depth_size_res.has_value() ||
                    !target_size_res.has_value()) [[unlikely]]
                {
                    return;
                }

                const auto linear_depth_desc_idx = *linear_depth_desc_res;
                const auto linear_depth_size = *linear_depth_size_res;
                const auto target_size = *target_size_res;

                // Ensure that the linear depth texture descriptor and scene constants buffer are valid before proceeding.
                if (linear_depth_desc_idx == ~0U || scene_constants_bda == 0 || linear_depth_size.width == 0U ||
                    linear_depth_size.height == 0U || target_size.width == 0U || target_size.height == 0U)
                {
                    return;
                }

                const auto max_dim = tempest::max(linear_depth_size.width, linear_depth_size.height);
                const auto max_possible_mips =
                    static_cast<uint32_t>(math::floor(math::log2(static_cast<float>(max_dim)))) + 1U;
                const auto depth_mip_count = tempest::min(max_linear_depth_mips, max_possible_mips);
                const auto max_depth_mip =
                    (depth_mip_count > 1U) ? static_cast<float>(depth_mip_count - 1U) : 0.0F;
                const auto max_hdr_mip =
                    (max_possible_mips > 1U) ? static_cast<float>(max_possible_mips - 1U) : 0.0F;

                auto prev_hdr_desc_idx = ~0U;
                if (data.prev_hdr_texture.is_valid())
                {
                    const auto prev_hdr_desc_res = ctx.get_texture_descriptor(data.prev_hdr_texture);
                    if (prev_hdr_desc_res.has_value())
                    {
                        prev_hdr_desc_idx = *prev_hdr_desc_res;
                    }
                }

                auto prev_linear_depth_desc_idx = ~0U;
                if (data.prev_linear_depth_texture.is_valid())
                {
                    const auto prev_linear_depth_desc_res = ctx.get_texture_descriptor(data.prev_linear_depth_texture);
                    if (prev_linear_depth_desc_res.has_value())
                    {
                        prev_linear_depth_desc_idx = *prev_linear_depth_desc_res;
                    }
                }
                const auto clamped_scale = tempest::clamp(ssil_params.resolution_scale, 0.25F, 1.0F);
                const auto depth_mip_level = (ssil_params.enabled && clamped_scale < 0.75F) ? 1.0F : 0.0F;

                const auto constants = gtao_push_constants{
                    .scene_constants_address = scene_constants_bda,
                    .linear_depth_texture_id = linear_depth_desc_idx,
                    .point_clamp_sampler_index = pool.get_point_clamp_sampler_descriptor().index,
                    .slice_count = slice_count,
                    .steps_per_slice = steps_per_slice,
                    .radius = radius,
                    .thickness = thickness,
                    .power = power,
                    .max_depth_mip = max_depth_mip,
                    .target_width = static_cast<float>(target_size.width),
                    .target_height = static_cast<float>(target_size.height),
                    .prev_hdr_texture_index = prev_hdr_desc_idx,
                    .prev_linear_depth_texture_index = prev_linear_depth_desc_idx,
                    .linear_clamp_sampler_index = pool.get_linear_clamp_sampler_descriptor().index,
                    .max_hdr_mip = max_hdr_mip,
                    .indirect_intensity = ssil_params.indirect_intensity,
                    .max_luminance = ssil_params.max_luminance,
                    .edge_fade_margin = ssil_params.edge_fade_margin,
                    .disocclusion_depth_tolerance = ssil_params.disocclusion_depth_tolerance,
                    .frame_index = ssil_params.frame_index,
                    .depth_mip_level = depth_mip_level,
                };

                pass_cmd.push_constants(rhi::shader_stage::fragment, 0, as_bytes(span(&constants, 1)));
                pass_cmd.draw(3, 1, 0, 0);
            });

        return pass_data;
    }
} // namespace tempest::render_system