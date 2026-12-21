#include <tempest/render_system/passes/pbr_masked_pass.hpp>

#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/format.hpp>

namespace tempest::render_system
{
    namespace
    {
        struct pbr_masked_push_constants
        {
            uint64_t scene_constants_address{0};
            uint64_t objects_address{0};
            uint64_t instance_indices_address{0};
            uint64_t directional_shadow_address{0};
            uint64_t light_bitmask_address{0};
            int32_t ao_texture_address{-1};
            int32_t linear_sampler_index{-1};
            int32_t shadow_atlas_index{-1};
        };

        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, scene_constants_address) == 0U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, objects_address) == 8U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, instance_indices_address) == 16U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, directional_shadow_address) == 24U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, light_bitmask_address) == 32U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, ao_texture_address) == 40U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, linear_sampler_index) == 44U);
        static_assert(TEMPEST_OFFSETOF(pbr_masked_push_constants, shadow_atlas_index) == 48U);
    } // namespace

    auto add_pbr_masked_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                             pbr_masked_inputs inputs, rhi::data_format color_format, rhi::data_format depth_format,
                             enum_mask<rhi::pipeline_statistic_flags> pipeline_stats)
        -> expected<const pbr_masked_pass_data&, pass_setup_error>
    {
        const auto pipeline_key = tempest::format("pbr_masked_pipeline_c{}_d{}", static_cast<uint32_t>(color_format),
                                                  static_cast<uint32_t>(depth_format));
        const auto pipeline_key_view = string_view{pipeline_key.data(), pipeline_key.size()};
        auto pipe_h = shaders.find_graphics_pipeline(pipeline_key_view);
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }

            const auto vert_source_res =
                shaders.register_shader_module("pbr_masked.vert.spv", rhi::shader_stage::vertex, "VSMain");
            if (!vert_source_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }
            const auto frag_source_res =
                shaders.register_shader_module("pbr_masked.frag.spv", rhi::shader_stage::fragment, "FSMain");
            if (!frag_source_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }
            const auto stages = array{
                *vert_source_res,
                *frag_source_res,
            };

            const auto color_formats = array{
                color_format,
            };

            const auto tmpl = graphics_pipeline_template{
                .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
                .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
                .depth_stencil_attachment_format = depth_format,
                .primitive_topology = rhi::primitive_topology::triangle_list,
                .rasterization_state =
                    {
                        .polygon_mode = rhi::polygon_mode::fill,
                        .cull_mode = rhi::cull_mode::none,
                        .front_face = rhi::vertex_winding_order::clockwise,
                    },
                .depth_stencil_state =
                    {
                        .depth_test_enable = true,
                        .depth_write_enable = false,
                        .depth_compare_op = rhi::compare_op::greater_or_equal,
                    },
            };
            pipe_h = shaders.register_graphics_pipeline(pipeline_key_view, tmpl);
            if (!pipe_h.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::pipeline_creation_failed);
            }
        }

        const auto pipe = *pipe_h;

        const auto& pass_data = graph.add_graphics_pass<pbr_masked_pass_data>(
            "PBRMaskedPass",
            [&pool, inputs, pipeline_stats](render_graph::pass_builder& builder, pbr_masked_pass_data& data) -> void {
                if (pipeline_stats != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(pipeline_stats);
                }

                data.hdr_color = builder.set_color_attachment(0, render_graph::rg_color_attachment{
                                                                     .texture = inputs.hdr_color_tex,
                                                                     .load_op = rhi::load_op::load,
                                                                     .store_op = rhi::store_op::store,
                                                                 });

                data.depth_texture = builder.set_depth_stencil_attachment(render_graph::rg_depth_stencil_attachment{
                    .texture = inputs.depth_tex,
                    .depth_load_op = rhi::load_op::load,
                    .depth_store_op = rhi::store_op::store,
                });

                data.shadow_atlas = builder.read(inputs.shadow_atlas, rhi::pipeline_stage::fragment,
                                                 rhi::resource_access::read, rhi::image_layout::general);

                if (inputs.ao_texture.is_valid())
                {
                    data.ao_texture = builder.read(inputs.ao_texture, rhi::pipeline_stage::fragment,
                                                   rhi::resource_access::read, rhi::image_layout::general);
                }

                data.scene_constants = builder.import_buffer(pool.get_scene_constants_buffer());
                data.object_buffer = builder.import_buffer(pool.get_object_buffer());
                data.instance_buffer = builder.import_buffer(pool.get_instance_buffer());
                data.draw_commands = builder.import_buffer(pool.get_draw_commands_buffer());
                data.vertex_buffer = builder.import_buffer(pool.get_vertex_buffer());

                data.scene_constants =
                    builder.read(data.scene_constants, rhi::pipeline_stage::vertex | rhi::pipeline_stage::fragment,
                                 rhi::resource_access::read);
                data.object_buffer =
                    builder.read(data.object_buffer, rhi::pipeline_stage::vertex, rhi::resource_access::read);
                data.instance_buffer =
                    builder.read(data.instance_buffer, rhi::pipeline_stage::vertex, rhi::resource_access::read);
                data.draw_commands = builder.read(data.draw_commands, rhi::pipeline_stage::indirect_commands,
                                                  rhi::resource_access::read);
                data.vertex_buffer =
                    builder.read(data.vertex_buffer, rhi::pipeline_stage::vertex, rhi::resource_access::read);

                if (inputs.light_bitmask_buf.is_valid())
                {
                    data.light_bitmask_buffer = builder.read(inputs.light_bitmask_buf, rhi::pipeline_stage::fragment,
                                                             rhi::resource_access::read);
                }

                data.draw_count = inputs.draw_count;
                data.draw_offset = inputs.draw_offset;
            },
            [&pool, &shaders, pipe, inputs](const pbr_masked_pass_data& data, render_graph::pass_execution_context& ctx,
                                            rhi::command_list& pass_cmd) {
                if (data.draw_count == 0)
                {
                    return;
                }

                const auto rhi_pipe = tempest::unwrap(shaders.get_rhi_pipeline(pipe));

                pass_cmd.bind_pipeline(rhi_pipe);
                pass_cmd.bind_index_buffer(pool.get_vertex_buffer(), rhi::index_type::uint32, 0);

                const auto shadow_desc_res = ctx.get_texture_descriptor(data.shadow_atlas);
                const auto shadow_atlas_idx =
                    (shadow_desc_res.has_value() && *shadow_desc_res != ~0U)
                        ? static_cast<int32_t>(*shadow_desc_res)
                        : -1;
                const auto shadow_addr = (inputs.directional_shadow_address != 0)
                                             ? inputs.directional_shadow_address
                                             : pool.get_directional_shadow_address();

                const auto ao_desc_res = ctx.get_texture_descriptor(data.ao_texture);
                const auto ao_idx =
                    (ao_desc_res.has_value() && *ao_desc_res != ~0U) ? static_cast<int32_t>(*ao_desc_res) : -1;

                const auto light_bitmask_res = ctx.get_buffer_device_address(data.light_bitmask_buffer);
                const auto light_bitmask_address = light_bitmask_res.has_value() ? *light_bitmask_res : 0ULL;

                const auto constants = pbr_masked_push_constants{
                    .scene_constants_address = pool.get_scene_constants_address(),
                    .objects_address = pool.get_object_buffer_address(),
                    .instance_indices_address = pool.get_instance_buffer_address(),
                    .directional_shadow_address = shadow_addr,
                    .light_bitmask_address = light_bitmask_address,
                    .ao_texture_address = ao_idx,
                    .linear_sampler_index = static_cast<int32_t>(pool.get_linear_sampler_descriptor().index),
                    .shadow_atlas_index = shadow_atlas_idx,
                };

                pass_cmd.push_constants(rhi::shader_stage::vertex | rhi::shader_stage::fragment, 0,
                                        span<const byte>{reinterpret_cast<const byte*>(&constants), sizeof(constants)});

                const auto byte_offset = pool.get_draw_commands_buffer_offset() +
                                         (static_cast<uint64_t>(data.draw_offset) * sizeof(indexed_indirect_command));
                pass_cmd.draw_indexed_indirect(pool.get_draw_commands_buffer(), byte_offset, data.draw_count,
                                               sizeof(indexed_indirect_command));
            });

        return pass_data;
    }
} // namespace tempest::render_system
