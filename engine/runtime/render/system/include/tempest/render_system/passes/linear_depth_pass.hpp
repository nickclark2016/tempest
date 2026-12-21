#ifndef TEMPEST_RENDER_SYSTEM_PASSES_LINEAR_DEPTH_PASS_HPP
#define TEMPEST_RENDER_SYSTEM_PASSES_LINEAR_DEPTH_PASS_HPP

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/enum.hpp>
#include <tempest/expected.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_graph/temporal_texture.hpp>
#include <tempest/render_system/passes/pass_error.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/rhi.hpp>

namespace tempest::render_system
{
    inline constexpr uint32_t max_linear_depth_mips = 6U;

    struct linear_depth_pass_data
    {
        render_graph::rg_texture_id depth_texture;
        render_graph::rg_texture_id linear_depth;
        render_graph::rg_buffer_id scene_constants;
    };

    TEMPEST_API auto add_linear_depth_pass(
        render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
        render_graph::rg_texture_id depth_tex, render_graph::rg_texture_id linear_depth_tex,
        const render_graph::temporal_texture* linear_depth_temporal = nullptr,
        enum_mask<rhi::pipeline_statistic_flags> statistics = rhi::pipeline_statistic_flags::none)
        -> expected<const linear_depth_pass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // TEMPEST_RENDER_SYSTEM_PASSES_LINEAR_DEPTH_PASS_HPP
