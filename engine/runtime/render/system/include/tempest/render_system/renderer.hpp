#ifndef tempest_render_system_renderer_hpp
#define tempest_render_system_renderer_hpp

#include <tempest/algorithm.hpp>
#include <tempest/checked.hpp>
#include <tempest/ecs_events.hpp>
#include <tempest/flat_unordered_map.hpp>
#include <tempest/functional.hpp>
#include <tempest/inplace_vector.hpp>
#include <tempest/logger.hpp>
#include <tempest/memory.hpp>
#include <tempest/optional.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_graph/temporal_texture.hpp>
#include <tempest/render_system/camera_system.hpp>
#include <tempest/render_system/render_components.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/render_system/shelf_allocator.hpp>
#include <tempest/rhi.hpp>
#include <tempest/texture.hpp>
#include <tempest/transform_component.hpp>
#include <tempest/vector.hpp>
#include <tempest/window_handle.hpp>

#include <tempest/profiler/profiler.hpp>

namespace tempest::render_system
{
    static constexpr auto full_pipeline_statistics = rhi::pipeline_statistic_flags::input_assembly_vertices |
                                                     rhi::pipeline_statistic_flags::input_assembly_primitives |
                                                     rhi::pipeline_statistic_flags::vertex_shader_invocations |
                                                     rhi::pipeline_statistic_flags::clipping_input_primitives |
                                                     rhi::pipeline_statistic_flags::clipping_output_primitives |
                                                     rhi::pipeline_statistic_flags::fragment_shader_invocations |
                                                     rhi::pipeline_statistic_flags::compute_shader_invocations;
    static constexpr auto all_pipeline_statistics = full_pipeline_statistics;

    struct gtao_settings
    {
        uint32_t slice_count;
        uint32_t steps_per_slice;
        float radius;
        float thickness;
        float power;
        float depth_discontinuity_threshold;

        [[nodiscard]] friend auto operator==(const gtao_settings&, const gtao_settings&) noexcept -> bool = default;
    };

    inline constexpr auto low_gtao_settings = gtao_settings{
        .slice_count = 2,
        .steps_per_slice = 4,
        .radius = 0.75F,
        .thickness = 0.3F,
        .power = 1.0F,
        .depth_discontinuity_threshold = 0.05F,
    };

    inline constexpr auto medium_gtao_settings = gtao_settings{
        .slice_count = 3,
        .steps_per_slice = 6,
        .radius = 0.75F,
        .thickness = 0.3F,
        .power = 1.0F,
        .depth_discontinuity_threshold = 0.05F,
    };

    inline constexpr auto high_gtao_settings = gtao_settings{
        .slice_count = 4,
        .steps_per_slice = 6,
        .radius = 0.75F,
        .thickness = 0.3F,
        .power = 1.0F,
        .depth_discontinuity_threshold = 0.05F,
    };

    struct ambient_occlusion_off {};

    using ambient_occlusion_settings = variant<ambient_occlusion_off, gtao_settings>;

    struct ssil_settings
    {
        static constexpr float default_resolution_scale = 0.5F;
        static constexpr float default_indirect_intensity = 0.85F;
        static constexpr float default_max_luminance = 10.0F;
        static constexpr float default_edge_fade_margin = 0.05F;
        static constexpr float default_disocclusion_depth_tolerance = 0.1F;

        float resolution_scale = default_resolution_scale;
        float indirect_intensity = default_indirect_intensity;
        float max_luminance = default_max_luminance;
        float edge_fade_margin = default_edge_fade_margin;
        float disocclusion_depth_tolerance = default_disocclusion_depth_tolerance;

        [[nodiscard]] friend auto operator==(const ssil_settings&, const ssil_settings&) noexcept -> bool = default;
    };

    inline constexpr auto low_ssil_settings = ssil_settings{
        .resolution_scale = 0.5F,
        .indirect_intensity = 0.85F,
        .max_luminance = 10.0F,
        .edge_fade_margin = 0.05F,
        .disocclusion_depth_tolerance = 0.1F,
    };

    inline constexpr auto medium_ssil_settings = ssil_settings{
        .resolution_scale = 0.5F,
        .indirect_intensity = 0.85F,
        .max_luminance = 10.0F,
        .edge_fade_margin = 0.05F,
        .disocclusion_depth_tolerance = 0.1F,
    };

    inline constexpr auto high_ssil_settings = ssil_settings{
        .resolution_scale = 1.0F,
        .indirect_intensity = 0.85F,
        .max_luminance = 12.0F,
        .edge_fade_margin = 0.05F,
        .disocclusion_depth_tolerance = 0.1F,
    };

    struct ssil_off {};

    using screen_space_indirect_settings = variant<ssil_off, ssil_settings>;

    enum class far_field_gi_mode : uint8_t
    {
        sky_ambient = 0,
    };

    enum class tonemap_operator : uint8_t
    {
        aces = 0,
        uncharted2 = 1,
        none = 2,
    };

    struct uncharted2_params
    {
        static constexpr float default_shoulder_strength = 0.15F;
        static constexpr float default_linear_strength = 0.50F;
        static constexpr float default_linear_angle = 0.10F;
        static constexpr float default_toe_strength = 0.20F;
        static constexpr float default_toe_numerator = 0.02F;
        static constexpr float default_toe_denominator = 0.30F;
        static constexpr float default_white_point = 11.2F;

        float shoulder_strength = default_shoulder_strength;
        float linear_strength = default_linear_strength;
        float linear_angle = default_linear_angle;
        float toe_strength = default_toe_strength;
        float toe_numerator = default_toe_numerator;
        float toe_denominator = default_toe_denominator;
        float white_point = default_white_point;
    };

    struct tonemap_settings
    {
        static constexpr float default_exposure = 0.0F;
        static constexpr tonemap_operator default_operator = tonemap_operator::aces;

        float exposure = default_exposure;
        tonemap_operator operator_type = default_operator;
        uncharted2_params uncharted2 = {};
    };

    struct indirect_lighting_settings
    {
        static constexpr far_field_gi_mode default_far_field_mode = far_field_gi_mode::sky_ambient;

        ambient_occlusion_settings ao = ambient_occlusion_off{};
        screen_space_indirect_settings ssil = ssil_off{};
        far_field_gi_mode far_field_mode = default_far_field_mode;
    };

    struct TEMPEST_RENDER_SYSTEM_API renderer_config
    {
        static constexpr float default_cluster_far_plane = 1000.0F;
        static constexpr uint32_t default_max_shadow_atlas_dimension = 16384U;

        uint32_t render_width = 1920;
        uint32_t render_height = 1080;
        rhi::data_format hdr_color_format = rhi::data_format::rgba16_float;
        rhi::data_format depth_format = rhi::data_format::depth32_float;
        rhi::data_format tonemapped_color_format = rhi::data_format::rgba8_srgb;
        ambient_occlusion_settings ao_settings = ambient_occlusion_off{};
        screen_space_indirect_settings ssil_settings = ssil_off{};
        far_field_gi_mode far_field_mode = far_field_gi_mode::sky_ambient;
        shadow_debug_mode shadow_debug = shadow_debug_mode::none;
        float cluster_far_plane = default_cluster_far_plane;
        resource_pool_config pool_config = {};
        enum_mask<rhi::pipeline_statistic_flags> pipeline_statistics = rhi::pipeline_statistic_flags::none;
        uint32_t max_shadow_atlas_dimension = default_max_shadow_atlas_dimension;
        tonemap_settings tonemap = {};
    };

    enum class renderer_error : uint8_t
    {
        missing_inputs,
        device_not_initialized,
        surface_not_found,
        surface_creation_failed,
        swapchain_error,
        invalid_format,
        slot_out_of_bounds,
    };

    struct TEMPEST_RENDER_SYSTEM_API renderer_inputs
    {
        ecs::registry* entity_registry{nullptr};
        camera_system* camera_sys{nullptr};
        const core::mesh_registry* meshes{nullptr};
        const core::texture_registry* textures{nullptr};
        const core::material_registry* materials{nullptr};
        non_null<assets::asset_database> asset_db;
        profiler::profiler_session* profiler{nullptr};
    };

    class TEMPEST_RENDER_SYSTEM_API renderer
    {
      public:
        class TEMPEST_RENDER_SYSTEM_API builder
        {
          public:
            builder() = default;

            builder& set_config(const renderer_config& cfg)
            {
                _cfg = cfg;
                return *this;
            }

            builder& set_inputs(const renderer_inputs& inputs)
            {
                _inputs = inputs;
                return *this;
            }

            [[nodiscard]] auto build(rhi::device& dev, logger& log)
                -> expected<unique_ptr<renderer>, renderer_error>;

          private:
            renderer_config _cfg{};
            optional<renderer_inputs> _inputs{};
        };

        renderer(rhi::device& dev, logger& log, renderer_config cfg, renderer_inputs inputs,
                 unique_ptr<camera_system> camera_sys = nullptr);
        ~renderer();

        renderer(const renderer&) = delete;
        renderer& operator=(const renderer&) = delete;
        renderer(renderer&&) noexcept;
        renderer& operator=(renderer&&) noexcept;

        using ui_render_callback = function<void(rhi::command_list& cmd, uint32_t width, uint32_t height)>;

        struct surface_state
        {
            window_handle window{null_window_handle};
            rhi::raw_surface_handle raw_surface{};
            unique_ptr<rhi::render_surface> render_surface{};
            uint32_t width{0};
            uint32_t height{0};
            rhi::present_mode present_mode{rhi::present_mode::vsync};
            bool need_recreate{false};
            vector<rhi::semaphore_handle> acquire_semaphores{};
            vector<rhi::semaphore_handle> render_semaphores{};
            optional<rhi::swapchain_image> current_sc_image{nullopt};
            rhi::semaphore_handle current_acquire_semaphore{};
            rhi::semaphore_handle current_render_semaphore{};
        };

        // Surface Lifecycle Management
        auto register_surface(window_handle win, rhi::raw_surface_handle raw_surface, uint32_t width, uint32_t height,
                              rhi::present_mode mode = rhi::present_mode::vsync) -> expected<void, renderer_error>;
        void unregister_surface(window_handle win);
        void resize_surface(window_handle win, uint32_t width, uint32_t height);
        void drain_retired_surfaces(window_handle win);
        void drain_retired_surfaces(rhi::raw_surface_handle raw_surface);
        void clear_retired_surfaces();

        [[nodiscard]] auto get_render_surface(window_handle win = null_window_handle) const noexcept
            -> expected<const rhi::render_surface&, renderer_error>;
        [[nodiscard]] auto get_render_surface(window_handle win = null_window_handle) noexcept
            -> expected<rhi::render_surface&, renderer_error>;
        [[nodiscard]] auto get_surface_format(window_handle win = null_window_handle) const noexcept
            -> expected<rhi::render_surface_format, renderer_error>;

        /// @brief Paces CPU with GPU by waiting for the active flight slot to complete, and prepares allocators.
        auto begin_frame(window_handle win = null_window_handle) -> expected<void, renderer_error>;

        /// @brief Builds the complete Render Graph DAG for the frame.
        auto prepare_frame(uint32_t width, uint32_t height, optional<rhi::texture_handle> swapchain_tex = nullopt,
                           optional<rhi::texture_view_handle> swapchain_view = nullopt,
                           optional<render_camera> camera_override = nullopt, ui_render_callback ui_callback = nullptr)
            -> expected<void, renderer_error>;

        /// @brief Executes the compiled Render Graph DAG on the GPU.
        auto render(const render_graph::frame_sync_options& sync = {}) -> expected<void, render_graph::execution_error>;

        /// @brief Presents the acquired swapchain image for the specified window surface.
        auto present(window_handle win = null_window_handle) -> expected<void, rhi::swapchain_error>;

        /// @brief Complete frame execution: begins frame, prepares DAG, renders, and presents to window surface.
        auto render_frame(window_handle win = null_window_handle, optional<render_camera> camera_override = nullopt,
                          ui_render_callback ui_callback = nullptr, optional<uint64_t> frame_index = nullopt,
                          optional<render_graph::pass_dispatcher_fn> pass_dispatcher = nullopt)
            -> expected<void, render_graph::execution_error>;

        /// @brief Resizes default render target configuration.
        void resize(uint32_t width, uint32_t height);

        [[nodiscard]] auto get_config() const noexcept -> const renderer_config&
        {
            return _cfg;
        }

        auto set_pipeline_statistics(enum_mask<rhi::pipeline_statistic_flags> stats) noexcept -> void
        {
            _pipeline_statistics = stats;
        }

        [[nodiscard]] auto get_pipeline_statistics() const noexcept -> enum_mask<rhi::pipeline_statistic_flags>
        {
            return _pipeline_statistics;
        }

        [[nodiscard]] auto get_tracked_renderable_count() const noexcept -> size_t
        {
            return _tracked_entities.size();
        }

        [[nodiscard]] auto get_active_renderable_count() const noexcept -> size_t
        {
            return _active_renderables.size();
        }

        [[nodiscard]] auto get_device() noexcept -> rhi::device&
        {
            return *_device;
        }

        [[nodiscard]] auto get_camera_system() noexcept -> camera_system&
        {
            return *_camera_system;
        }

        [[nodiscard]] auto get_resource_pool() noexcept -> resource_pool&
        {
            return _pool;
        }

        [[nodiscard]] auto get_shader_manager() noexcept -> shader_manager&
        {
            return _shaders;
        }

        [[nodiscard]] auto get_render_graph() noexcept -> render_graph::render_graph&
        {
            return _graph;
        }

        [[nodiscard]] auto get_directional_shadow_atlas_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _directional_shadow_atlas_target;
        }

        [[nodiscard]] auto get_directional_shadow_atlas_physical_texture() const noexcept -> rhi::texture_handle
        {
            return _directional_shadow_atlas_texture;
        }

        [[nodiscard]] auto get_directional_shadow_atlas_view() const noexcept -> rhi::texture_view_handle
        {
            return _directional_shadow_atlas_view;
        }

        [[nodiscard]] auto get_directional_shadow_atlas_descriptor() const noexcept -> rhi::descriptor_handle
        {
            return _directional_shadow_atlas_descriptor;
        }

        [[nodiscard]] auto get_retired_texture_count() const noexcept -> size_t
        {
            return _retired_textures.size();
        }

        [[nodiscard]] auto get_punctual_shadow_atlas_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _punctual_shadow_atlas_target;
        }

        [[nodiscard]] auto get_tonemapped_color_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _tonemapped_color_target;
        }

        [[nodiscard]] auto get_moments_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _moments_target;
        }

        [[nodiscard]] auto get_zeroth_moment_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _zeroth_moment_target;
        }

        [[nodiscard]] auto get_transparency_accum_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _transparency_accum_target;
        }

        [[nodiscard]] auto get_cluster_bounds_buffer() const noexcept -> render_graph::rg_buffer_id
        {
            return _cluster_bounds_target;
        }

        [[nodiscard]] auto get_light_bitmask_buffer() const noexcept -> render_graph::rg_buffer_id
        {
            return _light_bitmask_target;
        }

        [[nodiscard]] auto get_active_draw_count() const noexcept -> uint32_t
        {
            return _active_draw_count;
        }

        [[nodiscard]] auto get_opaque_draw_count() const noexcept -> uint32_t
        {
            return _opaque_draw_count;
        }

        [[nodiscard]] auto get_alpha_masked_draw_count() const noexcept -> uint32_t
        {
            return _alpha_masked_draw_count;
        }

        [[nodiscard]] auto get_transparent_draw_count() const noexcept -> uint32_t
        {
            return _transparent_draw_count;
        }

        [[nodiscard]] auto get_opaque_draw_offset() const noexcept -> uint32_t
        {
            return _opaque_draw_offset;
        }

        [[nodiscard]] auto get_alpha_masked_draw_offset() const noexcept -> uint32_t
        {
            return _alpha_masked_draw_offset;
        }

        [[nodiscard]] auto get_transparent_draw_offset() const noexcept -> uint32_t
        {
            return _transparent_draw_offset;
        }

        void set_shadow_debug_mode(shadow_debug_mode mode) noexcept
        {
            _shadow_debug_mode = mode;
        }

        [[nodiscard]] auto get_shadow_debug_mode() const noexcept -> shadow_debug_mode
        {
            return _shadow_debug_mode;
        }

        void set_ssil_settings(const screen_space_indirect_settings& settings);

        [[nodiscard]] auto get_ssil_settings() const noexcept -> const screen_space_indirect_settings&
        {
            return _cfg.ssil_settings;
        }

        void set_indirect_lighting_settings(const indirect_lighting_settings& settings);

        [[nodiscard]] auto get_indirect_lighting_settings() const noexcept -> indirect_lighting_settings
        {
            return indirect_lighting_settings{
                .ao = _cfg.ao_settings,
                .ssil = _cfg.ssil_settings,
                .far_field_mode = _cfg.far_field_mode,
            };
        }

        static constexpr float min_cluster_far_plane = 0.1F;
        static constexpr uint32_t min_shadow_atlas_dimension = 1U;

        void set_cluster_far_plane(float far_plane) noexcept
        {
            _cfg.cluster_far_plane = tempest::max(min_cluster_far_plane, far_plane);
        }

        [[nodiscard]] auto get_cluster_far_plane() const noexcept -> float
        {
            return _cfg.cluster_far_plane;
        }

        void set_max_shadow_atlas_dimension(uint32_t max_dim) noexcept
        {
            _cfg.max_shadow_atlas_dimension = tempest::max(min_shadow_atlas_dimension, max_dim);
        }

        [[nodiscard]] auto get_max_shadow_atlas_dimension() const noexcept -> uint32_t
        {
            return _cfg.max_shadow_atlas_dimension;
        }

        void set_tonemap_settings(const tonemap_settings& settings) noexcept
        {
            _cfg.tonemap = settings;
        }

        auto set_formats(rhi::data_format hdr_color_format, rhi::data_format depth_format,
                         rhi::data_format tonemapped_color_format) -> expected<void, renderer_error>;

        [[nodiscard]] auto get_hdr_color_format() const noexcept -> rhi::data_format
        {
            return _cfg.hdr_color_format;
        }

        [[nodiscard]] auto get_depth_format() const noexcept -> rhi::data_format
        {
            return _cfg.depth_format;
        }

        [[nodiscard]] auto get_tonemapped_color_format() const noexcept -> rhi::data_format
        {
            return _cfg.tonemapped_color_format;
        }

        [[nodiscard]] auto get_tonemap_settings() const noexcept -> const tonemap_settings&
        {
            return _cfg.tonemap;
        }

        [[nodiscard]] auto has_hdr_temporal_allocated() const noexcept -> bool
        {
            return _hdr_color_temporal != nullptr && _hdr_color_temporal->is_allocated();
        }

        [[nodiscard]] auto get_hdr_temporal_mip_count() const noexcept -> uint32_t
        {
            return (_hdr_color_temporal != nullptr) ? _hdr_color_temporal->get_mip_count() : 0U;
        }

        [[nodiscard]] auto has_linear_depth_temporal_allocated() const noexcept -> bool
        {
            return _linear_depth_temporal != nullptr && _linear_depth_temporal->is_allocated();
        }

        [[nodiscard]] auto get_linear_depth_temporal_mip_count() const noexcept -> uint32_t
        {
            return (_linear_depth_temporal != nullptr) ? _linear_depth_temporal->get_mip_count() : 0U;
        }

        [[nodiscard]] auto get_linear_depth_texture() const noexcept -> render_graph::rg_texture_id
        {
            return _linear_depth_target;
        }

        [[nodiscard]] auto get_tracked_point_light_count() const noexcept -> size_t
        {
            return _point_light_entities.size();
        }

        [[nodiscard]] auto get_cached_lights() const noexcept -> span<const light_payload>
        {
            return _cached_lights;
        }

        [[nodiscard]] auto get_current_flight_slot() const noexcept -> uint32_t
        {
            return static_cast<uint32_t>(_frame_index % _frames_in_flight);
        }

        [[nodiscard]] auto get_current_timeline_semaphore() const noexcept
            -> expected<rhi::semaphore_handle, renderer_error>
        {
            if (_flight_slots.empty())
            {
                return unexpected(renderer_error::slot_out_of_bounds);
            }
            return _flight_slots[get_current_flight_slot()].timeline_sem;
        }

        [[nodiscard]] auto get_current_timeline_value() const noexcept -> uint64_t
        {
            return _flight_slots.empty() ? 0ULL : _flight_slots[get_current_flight_slot()].timeline_value;
        }

        [[nodiscard]] auto get_flight_slot_timeline_semaphore(uint32_t slot) const noexcept
            -> expected<rhi::semaphore_handle, renderer_error>
        {
            if (slot >= _flight_slots.size())
            {
                return unexpected(renderer_error::slot_out_of_bounds);
            }
            return _flight_slots[slot].timeline_sem;
        }

        [[nodiscard]] auto get_flight_slot_timeline_value(uint32_t slot) const noexcept
            -> expected<uint64_t, renderer_error>
        {
            if (slot >= _flight_slots.size())
            {
                return unexpected(renderer_error::slot_out_of_bounds);
            }
            return _flight_slots[slot].timeline_value;
        }

        auto set_flight_slot_timeline_value(uint32_t slot, uint64_t value) noexcept -> void
        {
            if (slot < _flight_slots.size())
            {
                _flight_slots[slot].timeline_value = value;
            }
        }

        [[nodiscard]] auto get_frames_in_flight() const noexcept -> uint32_t
        {
            return _frames_in_flight;
        }

        [[nodiscard]] auto get_frame_index() const noexcept -> uint64_t
        {
            return _frame_index;
        }

        /// \brief Invalidate temporal camera/radiance history (e.g. on camera teleport or scene cut).
        auto invalidate_temporal_history() noexcept -> void;

        [[nodiscard]] auto has_valid_temporal_history() const noexcept -> bool
        {
            return _has_prev_camera;
        }

        [[nodiscard]] auto get_prev_view_proj() const noexcept -> const math::mat4<float>&
        {
            return _prev_view_proj;
        }

      private:
        struct flight_slot
        {
            rhi::semaphore_handle timeline_sem{};
            uint64_t timeline_value{0};
        };

        rhi::device* _device{nullptr};
        logger* _log{nullptr};
        renderer_config _cfg;
        renderer_inputs _inputs;
        unique_ptr<camera_system> _owned_camera_system;
        camera_system* _camera_system{nullptr};

        uint32_t _frames_in_flight{2};
        uint64_t _frame_index{0};
        vector<flight_slot> _flight_slots{};
        bool _frame_begun{false};

        static constexpr bool default_has_prev_camera = false;
        static constexpr bool default_prev_used_camera_override = false;
        static constexpr uint32_t default_render_dimension = 0U;
        math::mat4<float> _prev_view_proj = math::mat4<float>{1.0F};
        bool _has_prev_camera = default_has_prev_camera;
        optional<ecs::entity> _prev_camera_entity = nullopt;
        bool _prev_used_camera_override = default_prev_used_camera_override;
        uint32_t _last_render_width = default_render_dimension;
        uint32_t _last_render_height = default_render_dimension;

        vector<surface_state> _surfaces{};
        window_handle _active_surface_window{null_window_handle};

        [[nodiscard]] auto _find_surface(window_handle win) noexcept -> surface_state*;
        [[nodiscard]] auto _find_surface(window_handle win) const noexcept -> const surface_state*;

        resource_pool _pool;
        shader_manager _shaders;
        profiler::profiler_session _fallback_profiler{false};
        render_graph::render_graph _graph;

        // Persistent Directional Shadow Atlas
        rhi::texture_handle _directional_shadow_atlas_texture{};
        rhi::texture_view_handle _directional_shadow_atlas_view{};
        rhi::descriptor_handle _directional_shadow_atlas_descriptor{};
        uint32_t _directional_shadow_atlas_width{0};
        uint32_t _directional_shadow_atlas_height{0};

        // Persistent Temporal HDR Color (allocated only when SSIL is enabled)
        unique_ptr<render_graph::temporal_texture> _hdr_color_temporal{nullptr};
        uint32_t _hdr_temporal_width = default_render_dimension;
        uint32_t _hdr_temporal_height = default_render_dimension;

        // Persistent Temporal Linear Depth (allocated only when SSIL is enabled)
        unique_ptr<render_graph::temporal_texture> _linear_depth_temporal{nullptr};
        uint32_t _linear_depth_temporal_width = default_render_dimension;
        uint32_t _linear_depth_temporal_height = default_render_dimension;

        // Persistent Temporal SSIL Accumulation (allocated only when SSIL is enabled)
        static constexpr float default_ssil_temporal_scale = 0.5F;
        unique_ptr<render_graph::temporal_texture> _ssil_temporal{nullptr};
        uint32_t _ssil_temporal_width = default_render_dimension;
        uint32_t _ssil_temporal_height = default_render_dimension;
        float _ssil_temporal_scale = default_ssil_temporal_scale;

        // Render Targets (Transient in Render Graph)
        render_graph::rg_texture_id _directional_shadow_atlas_target{};
        render_graph::rg_texture_id _punctual_shadow_atlas_target{};
        render_graph::rg_texture_id _hdr_color_target{};
        render_graph::rg_texture_id _prev_hdr_color_target{};
        render_graph::rg_texture_id _depth_target{};
        render_graph::rg_texture_id _linear_depth_target{};
        render_graph::rg_texture_id _prev_linear_depth_target{};
        render_graph::rg_texture_id _ssil_target{};
        render_graph::rg_texture_id _prev_ssil_target{};
        render_graph::rg_texture_id _ao_target{};
        render_graph::rg_texture_id _moments_target{};
        render_graph::rg_texture_id _zeroth_moment_target{};
        render_graph::rg_texture_id _transparency_accum_target{};
        render_graph::rg_texture_id _tonemapped_color_target{};
        render_graph::rg_buffer_id _cluster_bounds_target{};
        render_graph::rg_buffer_id _light_bitmask_target{};

        shelf_allocator _directional_shadow_allocator{};
        shelf_allocator _punctual_shadow_allocator{};
        vector<ecs::entity> _tracked_entities{};
        vector<ecs::entity> _active_renderables{};
        uint32_t _active_draw_count{0};
        uint32_t _opaque_draw_count{0};
        uint32_t _opaque_draw_offset{0};
        uint32_t _alpha_masked_draw_count{0};
        uint32_t _alpha_masked_draw_offset{0};
        uint32_t _transparent_draw_count{0};
        uint32_t _transparent_draw_offset{0};
        shadow_debug_mode _shadow_debug_mode{shadow_debug_mode::none};
        enum_mask<rhi::pipeline_statistic_flags> _pipeline_statistics{rhi::pipeline_statistic_flags::none};

        // Renderable Tracking & ECS Subscriptions
        flat_unordered_map<ecs::entity, size_t> _renderable_indices{};
        uint32_t _renderables_dirty_count{0};

        event::event_registry* _events{nullptr};
        event::subscription_handle<ecs::component_added_event<ecs::entity, core::mesh_component>> _mesh_added_sub{};
        event::subscription_handle<ecs::component_replaced_event<ecs::entity, core::mesh_component>>
            _mesh_replaced_sub{};
        event::subscription_handle<ecs::component_removed_event<ecs::entity, core::mesh_component>> _mesh_removed_sub{};
        event::subscription_handle<ecs::component_added_event<ecs::entity, core::material_component>>
            _material_added_sub{};
        event::subscription_handle<ecs::component_replaced_event<ecs::entity, core::material_component>>
            _material_replaced_sub{};
        event::subscription_handle<ecs::component_removed_event<ecs::entity, core::material_component>>
            _material_removed_sub{};

        // Light Tracking & ECS Subscriptions
        flat_unordered_map<ecs::entity, size_t> _point_light_indices{};
        vector<ecs::entity> _point_light_entities{};
        vector<light_payload> _cached_lights{};
        uint32_t _lights_dirty_count{0};
        static constexpr bool default_lights_reconciled = false;
        bool _lights_reconciled = default_lights_reconciled;

        event::subscription_handle<ecs::component_added_event<ecs::entity, point_light_component>>
            _point_light_added_sub{};
        event::subscription_handle<ecs::component_replaced_event<ecs::entity, point_light_component>>
            _point_light_replaced_sub{};
        event::subscription_handle<ecs::component_removed_event<ecs::entity, point_light_component>>
            _point_light_removed_sub{};
        event::subscription_handle<ecs::component_added_event<ecs::entity, directional_light_component>>
            _dir_light_added_sub{};
        event::subscription_handle<ecs::component_replaced_event<ecs::entity, directional_light_component>>
            _dir_light_replaced_sub{};
        event::subscription_handle<ecs::component_removed_event<ecs::entity, directional_light_component>>
            _dir_light_removed_sub{};
        event::subscription_handle<ecs::component_replaced_event<ecs::entity, ecs::transform_component>>
            _transform_replaced_sub{};
        event::subscription_handle<ecs::entity_destroyed_event<ecs::entity>> _entity_destroyed_sub{};

        void _subscribe_events();
        void _unsubscribe_events();
        void _init_renderables_from_registry();
        void _init_lights_from_registry();
        void _ensure_assets_loaded();
        void _update_renderable_commands();

        struct retired_texture_entry
        {
            vector<rhi::texture_handle> textures{};
            vector<rhi::texture_view_handle> views{};
            vector<rhi::descriptor_handle> descriptors{};
            vector<rhi::descriptor_handle> storage_descriptors{};
            inplace_vector<rhi::host_sync_point, 3> required_sync_points{};
        };

        vector<retired_texture_entry> _retired_textures{};

        void enqueue_texture_retirement(render_graph::temporal_resources res);
        void process_deferred_texture_retirements();
        void clear_retired_textures();
        void _retire_hdr_temporal();
        void _retire_linear_depth_temporal();
        void _retire_ssil_temporal();

        struct retired_surface_entry
        {
            window_handle window = null_window_handle;
            rhi::raw_surface_handle raw_surface = {};
            unique_ptr<rhi::render_surface> surface = nullptr;
            vector<rhi::semaphore_handle> render_semaphores{};
            inplace_vector<rhi::host_sync_point, 3> required_sync_points{};
            uint32_t frames_remaining = 0;
        };

        vector<retired_surface_entry> _retired_surfaces{};

        void enqueue_surface_retirement(window_handle win, rhi::raw_surface_handle raw_surface,
                                        unique_ptr<rhi::render_surface> surface,
                                        vector<rhi::semaphore_handle> render_semaphores);
        void process_deferred_surface_retirements();
    };
} // namespace tempest::render_system

#endif // tempest_render_system_renderer_hpp
