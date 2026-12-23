#ifndef tempest_render_system_light_clustering_pass_hpp
#define tempest_render_system_light_clustering_pass_hpp

#include <tempest/checked.hpp>
#include <tempest/expected.hpp>
#include <tempest/mat4.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_system/camera_system.hpp>
#include <tempest/render_system/passes/pass_error.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/vec4.hpp>

namespace tempest::render_system
{
    struct TEMPEST_RENDER_SYSTEM_API cluster_grid_create_info
    {
        math::mat4<float> inv_projection{1.0F};
        math::vec4<float> screen_bounds{1920.0F, 1080.0F, 0.1F, 1000.0F};
        math::vec4<uint32_t> workgroup_count_tile_size_px{16, 9, 24, 64};
    };

    struct TEMPEST_RENDER_SYSTEM_API cluster_bounds
    {
        math::vec4<float> min_corner{0.0F, 0.0F, 0.0F, 0.0F};
        math::vec4<float> max_corner{0.0F, 0.0F, 0.0F, 0.0F};
    };

    struct light_clustering_pass_data
    {
        render_graph::rg_buffer_id cluster_bounds_buffer;
        cluster_grid_create_info create_info{};
    };

    struct build_cluster_grid_push_constants
    {
        uint64_t clusters_buffer_address{0};
        cluster_grid_create_info create_info{};
    };

    TEMPEST_RENDER_SYSTEM_API auto compute_cluster_grid_dimensions(uint32_t width, uint32_t height) -> math::vec4<uint32_t>;

    TEMPEST_RENDER_SYSTEM_API auto add_light_clustering_pass(
        render_graph::render_graph& graph, resource_pool& pool, shader_manager& shaders,
        render_graph::rg_buffer_id cluster_bounds_buf, const render_camera& cam, uint32_t screen_width,
        uint32_t screen_height, float near_plane = 0.1F, float far_plane = 1000.0F,
        uint32_t cluster_count_x = 0, uint32_t cluster_count_y = 0,
        uint32_t cluster_count_z = 0,
        enum_mask<rhi::pipeline_statistic_flags> pipeline_stats = rhi::pipeline_statistic_flags::none)
        -> expected<const light_clustering_pass_data&, pass_setup_error>;
} // namespace tempest::render_system

#endif // tempest_render_system_light_clustering_pass_hpp
