#ifndef TEMPEST_RENDER_SYSTEM_PASSES_GTAO_BLUR_PASS_HPP
#define TEMPEST_RENDER_SYSTEM_PASSES_GTAO_BLUR_PASS_HPP

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/expected.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/render_system/passes/pass_error.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/rhi.hpp>

namespace tempest::render_system
{
    struct gtao_blur_pass_data
    {
        render_graph::rg_texture_id linear_depth_tex;
        render_graph::rg_texture_id gtao_raw;
        render_graph::rg_texture_id gtao_blurred;
    };

    static constexpr float default_depth_discontinuity_threshold = 0.05F;
    static constexpr float default_blur_resolution_scale = 1.0F;

    TEMPEST_API auto add_gtao_blur_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                                        render_graph::rg_texture_id gtao_raw_tex,
                                        render_graph::rg_texture_id linear_depth_tex,
                                        float depth_discontinuity_threshold = default_depth_discontinuity_threshold,
                                        bool ssil_enabled = false,
                                        float resolution_scale = default_blur_resolution_scale,
                                        enum_mask<rhi::pipeline_statistic_flags> statistics =
                                            rhi::pipeline_statistic_flags::none)
        -> expected<const gtao_blur_pass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // TEMPEST_RENDER_SYSTEM_PASSES_GTAO_BLUR_PASS_HPP