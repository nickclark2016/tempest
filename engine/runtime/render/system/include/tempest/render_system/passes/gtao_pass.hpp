#ifndef tempest_render_system_gtao_pass_hpp
#define tempest_render_system_gtao_pass_hpp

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
    struct gtao_ssil_params
    {
        static constexpr bool default_enabled = false;
        static constexpr float default_resolution_scale = 0.5F;
        static constexpr float default_indirect_intensity = 1.0F;
        static constexpr float default_max_luminance = 10.0F;
        static constexpr float default_edge_fade_margin = 0.05F;
        static constexpr float default_disocclusion_depth_tolerance = 0.1F;

        bool enabled = default_enabled;
        float resolution_scale = default_resolution_scale;
        float indirect_intensity = default_indirect_intensity;
        float max_luminance = default_max_luminance;
        float edge_fade_margin = default_edge_fade_margin;
        float disocclusion_depth_tolerance = default_disocclusion_depth_tolerance;
        uint32_t frame_index = 0U;
        render_graph::rg_texture_id prev_hdr_tex{};
        render_graph::rg_texture_id prev_linear_depth_tex{};
    };

    struct gtao_pass_data
    {
        render_graph::rg_texture_id linear_depth_texture;
        render_graph::rg_texture_id prev_hdr_texture;
        render_graph::rg_texture_id prev_linear_depth_texture;
        render_graph::rg_texture_id gtao_raw;
        render_graph::rg_buffer_id scene_constants;
    };

    TEMPEST_API auto add_gtao_pass(render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
                                   render_graph::rg_texture_id linear_depth_tex, uint32_t slice_count,
                                   uint32_t steps_per_slice, float radius, float thickness, float power,
                                   const gtao_ssil_params& ssil_params = {},
                                   enum_mask<rhi::pipeline_statistic_flags> pipeline_stats =
                                       rhi::pipeline_statistic_flags::none)
        -> expected<const gtao_pass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // tempest_render_system_gtao_pass_hpp
