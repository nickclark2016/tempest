#include <tempest/array.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/gtao_upsample_pass.hpp>
#include <tempest/rhi.hpp>
#include <tempest/vec2.hpp>

namespace tempest::render_system
{
    struct gtao_upsample_push_constants
    {
        static constexpr uint32_t default_uint = 0U;
        static constexpr float default_float = 0.0F;

        uint32_t low_res_texture = default_uint;
        uint32_t linear_depth_texture = default_uint;
        uint32_t point_clamp_sampler_index = default_uint;
        float depth_discontinuity_threshold = default_float;
        math::float2 low_res_size = {};
        math::float2 inv_low_res_size = {};
        math::float2 full_res_size = {};
        math::float2 inv_full_res_size = {};
    };

    static_assert(sizeof(gtao_upsample_push_constants) == 48U, "gtao_upsample_push_constants must be 48 bytes");

    auto add_gtao_upsample_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                                render_graph::rg_texture_id low_res_tex,
                                render_graph::rg_texture_id linear_depth_tex, float depth_discontinuity_threshold,
                                enum_mask<rhi::pipeline_statistic_flags> statistics) -> const gtao_upsample_pass_data&
    {
        auto pipeline_res = shaders.find_graphics_pipeline("gtao_upsample_pipeline");
        if (!pipeline_res)
        {
            auto vert_shader =
                shaders.register_shader_module("gtao_upsample.vert.spv", rhi::shader_stage::vertex, "VSMain");
            auto frag_shader =
                shaders.register_shader_module("gtao_upsample.frag.spv", rhi::shader_stage::fragment, "FSMain");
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

            pipeline_res = shaders.register_graphics_pipeline("gtao_upsample_pipeline", tmpl);
        }
        TEMPEST_ASSERT(pipeline_res.has_value() && "Failed to find or register GTAO upsample pipeline");

        const auto upsample_pipeline = *pipeline_res;

        return graph.add_graphics_pass<gtao_upsample_pass_data>(
            "GtaoUpsamplePass",
            [low_res_tex, linear_depth_tex, statistics](render_graph::pass_builder& builder,
                                                        gtao_upsample_pass_data& data) -> void {
                if (statistics != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(statistics);
                }

                const auto upsampled = builder.create_texture(render_graph::rg_texture_desc{
                    .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                    .format = rhi::data_format::rgba16_float,
                    .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                    .mip_levels = 1,
                    .array_layers = 1,
                    .name = "gtao_upsampled",
                });

                data.gtao_upsampled =
                    builder.set_color_attachment(0, {
                                                        .texture = upsampled,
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

                data.low_res_tex = builder.read(low_res_tex, make_enum_mask(rhi::pipeline_stage::fragment),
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
            [&shaders, &pool, upsample_pipeline,
             depth_discontinuity_threshold](const gtao_upsample_pass_data& data,
                                            render_graph::pass_execution_context& ctx,
                                            rhi::command_list& pass_cmd) -> void {
                auto rhi_pipeline = shaders.get_rhi_pipeline(upsample_pipeline);
                if (rhi_pipeline.handle == 0)
                {
                    return;
                }

                pass_cmd.bind_pipeline(rhi_pipeline);

                const auto low_res_desc = ctx.get_texture_descriptor(data.low_res_tex);
                const auto depth_desc = ctx.get_texture_descriptor(data.linear_depth_tex);
                const auto low_res_size = ctx.get_resolved_size(data.low_res_tex);
                const auto linear_depth_size = ctx.get_resolved_size(data.linear_depth_tex);

                if (low_res_desc == ~0U || depth_desc == ~0U || low_res_size.width == 0U ||
                    low_res_size.height == 0U || linear_depth_size.width == 0U || linear_depth_size.height == 0U)
                {
                    return;
                }

                const auto low_w = static_cast<float>(low_res_size.width);
                const auto low_h = static_cast<float>(low_res_size.height);
                const auto full_w = static_cast<float>(linear_depth_size.width);
                const auto full_h = static_cast<float>(linear_depth_size.height);

                const auto constants = gtao_upsample_push_constants{
                    .low_res_texture = low_res_desc,
                    .linear_depth_texture = depth_desc,
                    .point_clamp_sampler_index = pool.get_point_clamp_sampler_descriptor().index,
                    .depth_discontinuity_threshold = depth_discontinuity_threshold,
                    .low_res_size = {low_w, low_h},
                    .inv_low_res_size = {1.0F / low_w, 1.0F / low_h},
                    .full_res_size = {full_w, full_h},
                    .inv_full_res_size = {1.0F / full_w, 1.0F / full_h},
                };

                pass_cmd.push_constants(rhi::shader_stage::fragment, 0, as_bytes(span(&constants, 1)));
                pass_cmd.draw(3, 1, 0, 0);
            });
    }
} // namespace tempest::render_system
