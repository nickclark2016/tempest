#ifndef tempest_render_system_tonemapping_pass_hpp
#define tempest_render_system_tonemapping_pass_hpp

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/expected.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_system/passes/pass_error.hpp>
#include <tempest/render_system/renderer.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>

namespace tempest::render_system
{
    struct tonemapping_pass_data
    {
        render_graph::rg_texture_id hdr_color;
        render_graph::rg_texture_id tonemapped_output;
    };

    struct tonemapping_push_constants
    {
        static constexpr int32_t default_hdr_texture_index = -1;
        static constexpr int32_t default_sampler_index = 0;
        static constexpr float default_exposure = 0.0F;
        static constexpr uint32_t default_operator_type = 0U;
        static constexpr float default_pad = 0.0F;

        int32_t hdr_texture_index = default_hdr_texture_index;
        int32_t sampler_index = default_sampler_index;
        float exposure = default_exposure;
        uint32_t operator_type = default_operator_type;
        float shoulder_strength = uncharted2_params::default_shoulder_strength;
        float linear_strength = uncharted2_params::default_linear_strength;
        float linear_angle = uncharted2_params::default_linear_angle;
        float toe_strength = uncharted2_params::default_toe_strength;
        float toe_numerator = uncharted2_params::default_toe_numerator;
        float toe_denominator = uncharted2_params::default_toe_denominator;
        float white_point = uncharted2_params::default_white_point;
        float _pad = default_pad;
    };

    TEMPEST_API auto add_tonemapping_pass(
        render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
        render_graph::rg_texture_id hdr_color_tex, render_graph::rg_texture_id tonemapped_target,
        rhi::data_format target_format = rhi::data_format::rgba8_srgb, const tonemap_settings& settings = {},
        enum_mask<rhi::pipeline_statistic_flags> pipeline_stats = rhi::pipeline_statistic_flags::none)
        -> expected<const tonemapping_pass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // tempest_render_system_tonemapping_pass_hpp
