#include <tempest/render_system/passes/transparency_gather_pass.hpp>

#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/format.hpp>
#include <tempest/rhi.hpp>

namespace tempest::render_system
{
    namespace
    {
        struct transparency_gather_push_constants
        {
            uint64_t scene_constants_address{0};
            uint64_t objects_address{0};
            uint64_t instance_indices_address{0};
            uint64_t directional_shadow_address{0};
            int32_t moments_storage_index{-1};
            int32_t zeroth_moment_storage_index{-1};
            int32_t linear_sampler_index{0};
            int32_t point_sampler_index{-1};
            int32_t ao_texture_index{-1};
            int32_t shadow_atlas_index{-1};
        };
    } // namespace

    auto add_transparency_gather_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                                      transparency_gather_inputs inputs, rhi::data_format depth_format,
                                      enum_mask<rhi::pipeline_statistic_flags> pipeline_stats)
        -> expected<const transparency_gather_pass_data&, pass_setup_error>
    {
        const auto pipeline_key = tempest::format("pbr_oit_gather_pipeline_d{}", static_cast<uint32_t>(depth_format));
        const auto pipeline_key_view = string_view{pipeline_key.data(), pipeline_key.size()};
        auto pipe_h = shaders.find_graphics_pipeline(pipeline_key_view);
        if (!pipe_h.has_value()) [[unlikely]]
        {
            if (pipe_h.error() != shader_error::not_found)
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto vert_shader_res =
                shaders.register_shader_module("pbr_oit_gather.vert.spv", rhi::shader_stage::vertex, "VSMain");
            if (!vert_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            const auto frag_shader_res =
                shaders.register_shader_module("pbr_oit_gather.frag.spv", rhi::shader_stage::fragment, "FSMain");
            if (!frag_shader_res.has_value()) [[unlikely]]
            {
                return unexpected(pass_setup_error::shader_setup_failed);
            }

            auto stages = array{
                *vert_shader_res,
                *frag_shader_res,
            };

            auto tmpl = graphics_pipeline_template{
                .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
                .color_attachment_formats = {},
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

        const auto& pass_data = graph.add_graphics_pass<transparency_gather_pass_data>(
            "TransparencyGatherPass",
            [&pool, inputs, pipeline_stats](render_graph::pass_builder& builder,
                                            transparency_gather_pass_data& data) -> void {
                if (pipeline_stats != rhi::pipeline_statistic_flags::none)
                {
                    builder.enable_pipeline_statistics(pipeline_stats);
                }

                data.depth_texture = builder.set_depth_stencil_attachment(render_graph::rg_depth_stencil_attachment{
                    .texture = inputs.depth_texture,
                    .depth_load_op = rhi::load_op::load,
                    .depth_store_op = rhi::store_op::store,
                });

                if (inputs.ao_texture.is_valid())
                {
                    data.ao_texture = builder.read(inputs.ao_texture, rhi::pipeline_stage::fragment,
                                                   rhi::resource_access::read, rhi::image_layout::general);
                }

                data.moments_texture = builder.read_write(inputs.moments_texture, rhi::pipeline_stage::fragment,
                                                          rhi::resource_access::read | rhi::resource_access::write,
                                                          rhi::image_layout::general);
                data.zeroth_moment_texture = builder.read_write(
                    inputs.zeroth_moment_texture, rhi::pipeline_stage::fragment,
                    rhi::resource_access::read | rhi::resource_access::write, rhi::image_layout::general);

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
                data.draw_count = inputs.draw_count;
                data.draw_offset = inputs.draw_offset;
            },
            [&pool, &shaders, pipe, inputs](const transparency_gather_pass_data& data,
                                            render_graph::pass_execution_context& ctx,
                                            rhi::command_list& pass_cmd) -> void {
                if (data.draw_count == 0)
                {
                    return;
                }

                const auto rhi_pipe = tempest::unwrap(shaders.get_rhi_pipeline(pipe));

                pass_cmd.bind_pipeline(rhi_pipe);
                pass_cmd.bind_index_buffer(pool.get_vertex_buffer(), rhi::index_type::uint32, 0);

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

                const auto shadow_desc_res = ctx.get_texture_descriptor(inputs.shadow_atlas);
                const auto shadow_idx =
                    (shadow_desc_res.has_value() && *shadow_desc_res != ~0U)
                        ? static_cast<int32_t>(*shadow_desc_res)
                        : -1;

                const auto ao_desc_res = ctx.get_texture_descriptor(data.ao_texture);
                const auto ao_idx =
                    (ao_desc_res.has_value() && *ao_desc_res != ~0U) ? static_cast<int32_t>(*ao_desc_res) : -1;

                const auto constants = transparency_gather_push_constants{
                    .scene_constants_address = pool.get_scene_constants_address(),
                    .objects_address = pool.get_object_buffer_address(),
                    .instance_indices_address = pool.get_instance_buffer_address(),
                    .directional_shadow_address = pool.get_directional_shadow_address(),
                    .moments_storage_index = moments_idx,
                    .zeroth_moment_storage_index = zeroth_idx,
                    .linear_sampler_index = static_cast<int32_t>(pool.get_linear_sampler_descriptor().index),
                    .point_sampler_index = static_cast<int32_t>(pool.get_point_sampler_descriptor().index),
                    .ao_texture_index = ao_idx,
                    .shadow_atlas_index = shadow_idx,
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
