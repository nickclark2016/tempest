#include <tempest/algorithm.hpp>
#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/math.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/gtao_blur_pass.hpp>
#include <tempest/rhi.hpp>
#include <tempest/vec2.hpp>

namespace tempest::render_system
{
    struct gtao_blur_push_constants
    {
        static constexpr uint32_t default_uint = 0U;
        static constexpr float default_float = 0.0F;

        uint32_t linear_depth_texture = default_uint;
        uint32_t gtao_blur_input_texture = default_uint;
        uint32_t point_clamp_sampler_index = default_uint;
        float depth_discontinuity_threshold = default_float;
        math::float2 blur_direction = {};
        float depth_mip_level = default_float;
        uint32_t _pad0 = default_uint;
        math::float2 full_res_size = {};
        math::float2 inv_full_res_size = {};
    };

    // NOLINTNEXTLINE -- Ensure the push constants struct has the expected size for GPU alignment.
    static_assert(sizeof(gtao_blur_push_constants) == 48U);

    auto add_gtao_blur_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                            render_graph::rg_texture_id gtao_raw_tex, render_graph::rg_texture_id linear_depth_tex,
                            float depth_discontinuity_threshold, bool ssil_enabled, float resolution_scale,
                            enum_mask<rhi::pipeline_statistic_flags> statistics)
        -> expected<const gtao_blur_pass_data&, pass_setup_error>
    {
        const auto pipeline_name = ssil_enabled ? "gtao_blur_ssil_pipeline" : "gtao_blur_pipeline";
        const auto target_format = ssil_enabled ? rhi::data_format::rgba16_float : rhi::data_format::r16_float;
        const auto scale = ssil_enabled ? tempest::clamp(resolution_scale, 0.25F, 1.0F) : 1.0F;
        const auto depth_mip_level = (scale < 0.75F) ? 1.0F : 0.0F;

        auto gtao_blur_pipeline_res = shaders.find_graphics_pipeline(pipeline_name);
        if (!gtao_blur_pipeline_res.has_value()) [[unlikely]]
        {
            if (gtao_blur_pipeline_res.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }

            const auto vert_name = ssil_enabled ? "gtao_blur_ssil.vert.spv" : "gtao_blur.vert.spv";
            const auto frag_name = ssil_enabled ? "gtao_blur_ssil.frag.spv" : "gtao_blur.frag.spv";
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
            const auto color_formats = array{target_format};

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

            gtao_blur_pipeline_res = shaders.register_graphics_pipeline(pipeline_name, tmpl);
            if (!gtao_blur_pipeline_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto gtao_blur_pipeline = *gtao_blur_pipeline_res;
        const auto clear_val =
            ssil_enabled ? rhi::clear_color_value{.r = 0.0F, .g = 0.0F, .b = 0.0F, .a = 1.0F}
                         : rhi::clear_color_value{.r = 1.0F, .g = 0.0F, .b = 0.0F, .a = 0.0F};

        const auto intermediate_pass = graph.add_graphics_pass<gtao_blur_pass_data>(
            "GtaoHorizontalBlurPass",
            [linear_depth_tex, gtao_raw_tex, target_format, scale, clear_val,
             statistics](render_graph::pass_builder& builder, gtao_blur_pass_data& data) -> void {
                if (statistics != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(statistics);
                }

                auto gtao_blurred = builder.create_texture(render_graph::rg_texture_desc{
                    .size = render_graph::rg_texture_size::surface_relative(scale, scale),
                    .format = target_format,
                    .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                    .mip_levels = 1,
                    .array_layers = 1,
                    .name = "gtao_blur_scratch_texture",
                });

                data.gtao_blurred = builder.set_color_attachment(0, {
                                                                        .texture = gtao_blurred,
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

                data.gtao_raw = builder.read(gtao_raw_tex, make_enum_mask(rhi::pipeline_stage::fragment),
                                             make_enum_mask(rhi::resource_access::read), rhi::image_layout::general);

                data.linear_depth_tex =
                    builder.read(linear_depth_tex, make_enum_mask(rhi::pipeline_stage::fragment),
                                 make_enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                 render_graph::rg_subresource_range{
                                     .base_mip_level = 0,
                                     .mip_level_count = ~0U,
                                     .base_array_layer = 0,
                                     .array_layer_count = 1,
                                 });
            },
            [&shaders, &pool, gtao_blur_pipeline, depth_discontinuity_threshold,
             depth_mip_level](const gtao_blur_pass_data& data, render_graph::pass_execution_context& ctx,
                              rhi::command_list& pass_cmd) -> void {
                const auto rhi_pipeline = tempest::unwrap(shaders.get_rhi_pipeline(gtao_blur_pipeline));

                pass_cmd.bind_pipeline(rhi_pipeline);

                const auto depth_desc_res = ctx.get_texture_descriptor(data.linear_depth_tex);
                const auto gtao_raw_desc_res = ctx.get_texture_descriptor(data.gtao_raw);
                const auto gtao_raw_size_res = ctx.get_resolved_size(data.gtao_raw);
                const auto linear_depth_size_res = ctx.get_resolved_size(data.linear_depth_tex);

                if (!depth_desc_res.has_value() || !gtao_raw_desc_res.has_value() || !gtao_raw_size_res.has_value() ||
                    !linear_depth_size_res.has_value()) [[unlikely]]
                {
                    return;
                }

                const auto depth_desc_idx = *depth_desc_res;
                const auto gtao_raw_desc_idx = *gtao_raw_desc_res;
                const auto gtao_raw_size = *gtao_raw_size_res;
                const auto linear_depth_size = *linear_depth_size_res;

                if (depth_desc_idx == ~0U || gtao_raw_desc_idx == ~0U || gtao_raw_size.width == 0 ||
                    gtao_raw_size.height == 0 || linear_depth_size.width == 0 || linear_depth_size.height == 0)
                {
                    return;
                }

                const auto full_w = static_cast<float>(linear_depth_size.width);
                const auto full_h = static_cast<float>(linear_depth_size.height);
                const auto constants = gtao_blur_push_constants{
                    .linear_depth_texture = depth_desc_idx,
                    .gtao_blur_input_texture = gtao_raw_desc_idx,
                    .point_clamp_sampler_index = pool.get_point_clamp_sampler_descriptor().index,
                    .depth_discontinuity_threshold = depth_discontinuity_threshold,
                    .blur_direction = {1.0F / static_cast<float>(gtao_raw_size.width), 0.0F},
                    .depth_mip_level = depth_mip_level,
                    .full_res_size = {full_w, full_h},
                    .inv_full_res_size = {1.0F / full_w, 1.0F / full_h},
                };

                pass_cmd.push_constants(rhi::shader_stage::fragment, 0, as_bytes(span(&constants, 1)));
                pass_cmd.draw(3, 1, 0, 0);
            });

        const auto& pass_data = graph.add_graphics_pass<gtao_blur_pass_data>(
            "GtaoVerticalBlurPass",
            [statistics, linear_depth_tex, target_format, scale,
             gtao_horizontal_blurred = intermediate_pass.gtao_blurred](render_graph::pass_builder& builder,
                                                                       gtao_blur_pass_data& data) -> void {
                if (statistics != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(statistics);
                }

                const auto gtao_final = builder.create_texture({
                    .size = render_graph::rg_texture_size::surface_relative(scale, scale),
                    .format = target_format,
                    .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                    .mip_levels = 1,
                    .array_layers = 1,
                    .name = "gtao_result",
                });

                data.gtao_blurred = builder.set_color_attachment(0, {
                                                                        .texture = gtao_final,
                                                                        .load_op = rhi::load_op::dont_care,
                                                                        .store_op = rhi::store_op::store,
                                                                        .subresource =
                                                                            {
                                                                                .base_mip_level = 0,
                                                                                .mip_level_count = 1,
                                                                                .base_array_layer = 0,
                                                                                .array_layer_count = 1,
                                                                            },
                                                                    });

                data.gtao_raw = builder.read(gtao_horizontal_blurred, make_enum_mask(rhi::pipeline_stage::fragment),
                                             make_enum_mask(rhi::resource_access::read), rhi::image_layout::general);

                data.linear_depth_tex =
                    builder.read(linear_depth_tex, make_enum_mask(rhi::pipeline_stage::fragment),
                                 make_enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                 render_graph::rg_subresource_range{
                                     .base_mip_level = 0,
                                     .mip_level_count = ~0U,
                                     .base_array_layer = 0,
                                     .array_layer_count = 1,
                                 });
            },
            [&shaders, &pool, gtao_blur_pipeline, depth_discontinuity_threshold,
             depth_mip_level](const gtao_blur_pass_data& data, render_graph::pass_execution_context& ctx,
                              rhi::command_list& pass_cmd) -> void {
                const auto rhi_pipeline = tempest::unwrap(shaders.get_rhi_pipeline(gtao_blur_pipeline));

                pass_cmd.bind_pipeline(rhi_pipeline);

                const auto depth_desc_res = ctx.get_texture_descriptor(data.linear_depth_tex);
                const auto gtao_raw_desc_res = ctx.get_texture_descriptor(data.gtao_raw);
                const auto gtao_raw_size_res = ctx.get_resolved_size(data.gtao_raw);
                const auto linear_depth_size_res = ctx.get_resolved_size(data.linear_depth_tex);

                if (!depth_desc_res.has_value() || !gtao_raw_desc_res.has_value() || !gtao_raw_size_res.has_value() ||
                    !linear_depth_size_res.has_value()) [[unlikely]]
                {
                    return;
                }

                const auto depth_desc_idx = *depth_desc_res;
                const auto gtao_raw_desc_idx = *gtao_raw_desc_res;
                const auto gtao_raw_size = *gtao_raw_size_res;
                const auto linear_depth_size = *linear_depth_size_res;

                if (depth_desc_idx == ~0U || gtao_raw_desc_idx == ~0U || gtao_raw_size.width == 0 ||
                    gtao_raw_size.height == 0 || linear_depth_size.width == 0 || linear_depth_size.height == 0)
                {
                    return;
                }

                const auto full_w = static_cast<float>(linear_depth_size.width);
                const auto full_h = static_cast<float>(linear_depth_size.height);
                const auto constants = gtao_blur_push_constants{
                    .linear_depth_texture = depth_desc_idx,
                    .gtao_blur_input_texture = gtao_raw_desc_idx,
                    .point_clamp_sampler_index = pool.get_point_clamp_sampler_descriptor().index,
                    .depth_discontinuity_threshold = depth_discontinuity_threshold,
                    .blur_direction = {0.0F, 1.0F / static_cast<float>(gtao_raw_size.height)},
                    .depth_mip_level = depth_mip_level,
                    .full_res_size = {full_w, full_h},
                    .inv_full_res_size = {1.0F / full_w, 1.0F / full_h},
                };

                pass_cmd.push_constants(rhi::shader_stage::fragment, 0, as_bytes(span(&constants, 1)));
                pass_cmd.draw(3, 1, 0, 0);
            });

        return pass_data;
    }
} // namespace tempest::render_system
