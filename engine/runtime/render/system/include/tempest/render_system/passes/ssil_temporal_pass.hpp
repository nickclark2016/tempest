#ifndef TEMPEST_RENDER_SYSTEM_PASSES_SSIL_TEMPORAL_PASS_HPP
#define TEMPEST_RENDER_SYSTEM_PASSES_SSIL_TEMPORAL_PASS_HPP

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/enum.hpp>
#include <tempest/expected.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_system/passes/pass_error.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/rhi.hpp>

namespace tempest::render_system
{
    struct ssil_temporal_pass_data
    {
        render_graph::rg_texture_id current_ssil;
        render_graph::rg_texture_id history_ssil;
        render_graph::rg_texture_id linear_depth;
        render_graph::rg_texture_id prev_linear_depth;
        render_graph::rg_texture_id ssil_accumulated;
        render_graph::rg_buffer_id scene_constants;
    };

    inline constexpr float default_ssil_temporal_blend_alpha = 0.12F;
    inline constexpr float default_ssil_temporal_disocclusion_tolerance = 0.1F;

    TEMPEST_API auto add_ssil_temporal_pass(
        render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
        render_graph::rg_texture_id current_ssil_tex, render_graph::rg_texture_id history_ssil_tex,
        render_graph::rg_texture_id ssil_output_tex, render_graph::rg_texture_id linear_depth_tex,
        render_graph::rg_texture_id prev_linear_depth_tex, float resolution_scale,
        float blend_alpha = default_ssil_temporal_blend_alpha,
        float disocclusion_depth_tolerance = default_ssil_temporal_disocclusion_tolerance,
        enum_mask<rhi::pipeline_statistic_flags> statistics = rhi::pipeline_statistic_flags::none)
        -> expected<const ssil_temporal_pass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // TEMPEST_RENDER_SYSTEM_PASSES_SSIL_TEMPORAL_PASS_HPP
