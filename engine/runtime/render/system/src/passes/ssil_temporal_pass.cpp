#include <tempest/algorithm.hpp>
#include <tempest/array.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/ssil_temporal_pass.hpp>
#include <tempest/rhi.hpp>
#include <tempest/vec2.hpp>

namespace tempest::render_system
{
    struct alignas(16) ssil_temporal_push_constants
    {
        static constexpr uint64_t default_address = 0ULL;
        static constexpr uint32_t default_uint = 0U;
        static constexpr float default_float = 0.0F;

        uint64_t scene_constants_address = default_address;
        uint32_t current_ssil_texture = default_uint;
        uint32_t history_ssil_texture = default_uint;
        uint32_t linear_depth_texture = default_uint;
        uint32_t prev_linear_depth_texture = default_uint;
        uint32_t point_clamp_sampler_index = default_uint;
        uint32_t linear_clamp_sampler_index = default_uint;
        float blend_alpha = default_float;
        float disocclusion_depth_tolerance = default_float;
        float depth_mip_level = default_float;
        uint32_t _pad0 = default_uint;
        math::float2 inv_target_size = {};
        math::float2 _pad1 = {};
    };

    static_assert(sizeof(ssil_temporal_push_constants) == 64U, "ssil_temporal_push_constants must be 64 bytes");

    auto add_ssil_temporal_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                                render_graph::rg_texture_id current_ssil_tex,
                                render_graph::rg_texture_id history_ssil_tex,
                                render_graph::rg_texture_id ssil_output_tex,
                                render_graph::rg_texture_id linear_depth_tex,
                                render_graph::rg_texture_id prev_linear_depth_tex, float resolution_scale,
                                float blend_alpha, float disocclusion_depth_tolerance,
                                enum_mask<rhi::pipeline_statistic_flags> statistics) -> const ssil_temporal_pass_data&
    {
        auto pipeline_res = shaders.find_graphics_pipeline("ssil_temporal_pipeline");
        if (!pipeline_res)
        {
            auto vert_shader =
                shaders.register_shader_module("ssil_temporal.vert.spv", rhi::shader_stage::vertex, "VSMain");
            auto frag_shader =
                shaders.register_shader_module("ssil_temporal.frag.spv", rhi::shader_stage::fragment, "FSMain");
            const auto stages = array{vert_shader, frag_shader};
            const auto color_formats = array{rhi::data_format::rgba16_float};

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

            pipeline_res = shaders.register_graphics_pipeline("ssil_temporal_pipeline", tmpl);
        }
        TEMPEST_ASSERT(pipeline_res.has_value() && "Failed to find or register SSIL temporal pipeline");

        const auto temporal_pipeline = *pipeline_res;
        const auto clamped_scale = tempest::clamp(resolution_scale, 0.25F, 1.0F);
        const auto depth_mip_level = (clamped_scale < 0.75F) ? 1.0F : 0.0F;

        return graph.add_graphics_pass<ssil_temporal_pass_data>(
            "SsilTemporalPass",
            [&pool, current_ssil_tex, history_ssil_tex, ssil_output_tex, linear_depth_tex, prev_linear_depth_tex,
             statistics](render_graph::pass_builder& builder, ssil_temporal_pass_data& data) -> void {
                if (statistics != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(statistics);
                }

                data.current_ssil =
                    builder.read(current_ssil_tex, enum_mask(rhi::pipeline_stage::fragment),
                                 enum_mask(rhi::resource_access::read), rhi::image_layout::general);

                if (history_ssil_tex.is_valid())
                {
                    data.history_ssil =
                        builder.read(history_ssil_tex, enum_mask(rhi::pipeline_stage::fragment),
                                     enum_mask(rhi::resource_access::read), rhi::image_layout::general);
                }

                data.linear_depth =
                    builder.read(linear_depth_tex, enum_mask(rhi::pipeline_stage::fragment),
                                 enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                 render_graph::rg_subresource_range{
                                     .base_mip_level = 0,
                                     .mip_level_count = ~0U,
                                     .base_array_layer = 0,
                                     .array_layer_count = 1,
                                 });

                if (prev_linear_depth_tex.is_valid())
                {
                    data.prev_linear_depth =
                        builder.read(prev_linear_depth_tex, enum_mask(rhi::pipeline_stage::fragment),
                                     enum_mask(rhi::resource_access::read), rhi::image_layout::general,
                                     render_graph::rg_subresource_range{
                                         .base_mip_level = 0,
                                         .mip_level_count = ~0U,
                                         .base_array_layer = 0,
                                         .array_layer_count = 1,
                                     });
                }

                data.ssil_accumulated = builder.set_color_attachment(
                    0, {
                           .texture = ssil_output_tex,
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

                const auto scene_buf = builder.import_buffer(pool.get_scene_constants_buffer());
                data.scene_constants = builder.read(scene_buf, enum_mask(rhi::pipeline_stage::fragment),
                                                    enum_mask(rhi::resource_access::read));
            },
            [&shaders, &pool, temporal_pipeline, blend_alpha, disocclusion_depth_tolerance,
             depth_mip_level](const ssil_temporal_pass_data& data, render_graph::pass_execution_context& ctx,
                              rhi::command_list& pass_cmd) -> void {
                const auto rhi_pipeline = shaders.get_rhi_pipeline(temporal_pipeline);
                if (rhi_pipeline.handle == 0)
                {
                    return;
                }

                pass_cmd.bind_pipeline(rhi_pipeline);

                const auto current_desc = ctx.get_texture_descriptor(data.current_ssil);
                const auto linear_depth_desc = ctx.get_texture_descriptor(data.linear_depth);
                const auto target_size = ctx.get_resolved_size(data.ssil_accumulated);
                const auto scene_bda = pool.get_scene_constants_address();

                if (current_desc == ~0U || linear_depth_desc == ~0U || target_size.width == 0U ||
                    target_size.height == 0U || scene_bda == 0ULL)
                {
                    return;
                }

                const auto history_desc =
                    data.history_ssil.is_valid() ? ctx.get_texture_descriptor(data.history_ssil) : ~0U;
                const auto prev_depth_desc =
                    data.prev_linear_depth.is_valid() ? ctx.get_texture_descriptor(data.prev_linear_depth) : ~0U;

                const auto constants = ssil_temporal_push_constants{
                    .scene_constants_address = scene_bda,
                    .current_ssil_texture = current_desc,
                    .history_ssil_texture = history_desc,
                    .linear_depth_texture = linear_depth_desc,
                    .prev_linear_depth_texture = prev_depth_desc,
                    .point_clamp_sampler_index = pool.get_point_clamp_sampler_descriptor().index,
                    .linear_clamp_sampler_index = pool.get_linear_clamp_sampler_descriptor().index,
                    .blend_alpha = blend_alpha,
                    .disocclusion_depth_tolerance = disocclusion_depth_tolerance,
                    .depth_mip_level = depth_mip_level,
                    .inv_target_size = {1.0F / static_cast<float>(target_size.width),
                                        1.0F / static_cast<float>(target_size.height)},
                };

                pass_cmd.push_constants(rhi::shader_stage::fragment, 0, as_bytes(span(&constants, 1)));
                pass_cmd.draw(3, 1, 0, 0);
            });
    }
} // namespace tempest::render_system
