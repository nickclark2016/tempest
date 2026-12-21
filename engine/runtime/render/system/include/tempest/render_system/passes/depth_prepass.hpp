#ifndef tempest_render_system_depth_prepass_hpp
#define tempest_render_system_depth_prepass_hpp

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/expected.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_system/passes/pass_error.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>

namespace tempest::render_system
{
    struct depth_prepass_data
    {
        render_graph::rg_texture_id depth_texture;
        render_graph::rg_buffer_id scene_constants;
        render_graph::rg_buffer_id object_buffer;
        render_graph::rg_buffer_id instance_buffer;
        render_graph::rg_buffer_id draw_commands;
        render_graph::rg_buffer_id vertex_buffer;
        uint32_t opaque_draw_count{0};
        uint32_t opaque_draw_offset{0};
        uint32_t alpha_masked_draw_count{0};
        uint32_t alpha_masked_draw_offset{0};
    };

    struct depth_prepass_push_constants
    {
        uint64_t scene_constants_address{0};
        uint64_t objects_address{0};
        uint64_t instance_indices_address{0};
        int32_t linear_sampler_index{0};
    };

    TEMPEST_API auto add_depth_prepass(
        render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
        render_graph::rg_texture_id depth_tex, uint32_t opaque_draw_count, uint32_t opaque_draw_offset = 0,
        uint32_t alpha_masked_draw_count = 0, uint32_t alpha_masked_draw_offset = 0,
        rhi::data_format depth_format = rhi::data_format::depth32_float,
        enum_mask<rhi::pipeline_statistic_flags> pipeline_stats = rhi::pipeline_statistic_flags::none)
        -> expected<const depth_prepass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // tempest_render_system_depth_prepass_hpp
