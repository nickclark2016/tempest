#include <tempest/render_system/renderer.hpp>

#include <tempest/algorithm.hpp>
#include <tempest/bit.hpp>
#include <tempest/format.hpp>
#include <tempest/limits.hpp>
#include <tempest/math_utils.hpp>
#include <tempest/relationship_component.hpp>
#include <tempest/render_system/passes/depth_prepass.hpp>
#include <tempest/render_system/passes/frame_upload_pass.hpp>
#include <tempest/render_system/passes/gtao_blur_pass.hpp>
#include <tempest/render_system/passes/gtao_pass.hpp>
#include <tempest/render_system/passes/gtao_upsample_pass.hpp>
#include <tempest/render_system/passes/hdr_mipmap_pass.hpp>
#include <tempest/render_system/passes/linear_depth_pass.hpp>
#include <tempest/render_system/passes/light_clustering_pass.hpp>
#include <tempest/render_system/passes/light_culling_pass.hpp>
#include <tempest/render_system/passes/pbr_masked_pass.hpp>
#include <tempest/render_system/passes/pbr_opaque_pass.hpp>
#include <tempest/render_system/passes/shadow_pass.hpp>
#include <tempest/render_system/passes/skybox_pass.hpp>
#include <tempest/render_system/passes/ssao_blur_pass.hpp>
#include <tempest/render_system/passes/ssao_pass.hpp>
#include <tempest/render_system/passes/ssil_temporal_pass.hpp>
#include <tempest/render_system/passes/tonemapping_pass.hpp>
#include <tempest/render_system/passes/transparency_blend_pass.hpp>
#include <tempest/render_system/passes/transparency_clear_pass.hpp>
#include <tempest/render_system/passes/transparency_gather_pass.hpp>
#include <tempest/render_system/passes/transparency_resolve_pass.hpp>
#include <tempest/render_system/shadow_atlas_math.hpp>
#include <tempest/transform_component.hpp>
#include <tempest/transformations.hpp>
#include <tempest/utility.hpp>

namespace tempest::render_system
{
    namespace
    {
        auto compute_world_matrix(const ecs::archetype_registry& reg, ecs::entity ent) -> math::mat4<float>
        {
            auto world = math::mat4<float>{1.0F};
            auto curr = ent;
            while (curr != ecs::tombstone)
            {
                if (const auto* tx = reg.try_get<ecs::transform_component>(curr))
                {
                    world = tx->matrix() * world;
                }
                if (const auto* rel = reg.try_get<ecs::relationship_component<ecs::entity>>(curr))
                {
                    curr = rel->parent;
                }
                else
                {
                    break;
                }
            }
            return world;
        }

        auto calculate_directional_shadow_atlas_dimensions(const ecs::archetype_registry* registry,
                                                           uint32_t max_atlas_dim, logger* log) -> shadow_atlas_plan
        {
            constexpr auto shadow_padding = 4U;

            if (registry != nullptr)
            {
                auto best_priority = numeric_limits<uint32_t>::max();
                auto has_caster = false;
                auto cascade_res = 2048U;
                auto cascade_count = 4U;

                for (const auto [self, dl, tx] :
                     registry->with<ecs::self_component, directional_light_component, ecs::transform_component>())
                {
                    const auto* sc = registry->try_get<shadow_caster_component>(self.entity);
                    const auto priority = (sc != nullptr) ? sc->priority : 0U;

                    if (!has_caster || priority < best_priority)
                    {
                        has_caster = true;
                        best_priority = priority;
                        if (sc != nullptr)
                        {
                            cascade_res = sc->resolution;
                            cascade_count = math::clamp(sc->num_cascades, 1U, 4U);
                        }
                    }
                }

                if (has_caster && cascade_res > 0 && cascade_count > 0)
                {
                    const auto plan_res = calculate_directional_shadow_atlas_plan(
                        cascade_res, cascade_count, max_atlas_dim, shadow_padding);
                    if (plan_res.has_value())
                    {
                        const auto& plan = *plan_res;
                        if ((log != nullptr) && plan.was_clamped)
                        {
                            const auto msg = tempest::format(
                                "Directional shadow cascade resolution clamped from {} to {} to satisfy device limit {}.",
                                cascade_res, plan.effective_cascade_resolution, max_atlas_dim);
                            log->warn(string_view{msg.data(), msg.size()});
                        }
                        return plan;
                    }
                }
            }

            const auto fallback_size = max_atlas_dim > 0 ? tempest::min(max_atlas_dim, 512U) : 512U;
            return shadow_atlas_plan{
                .atlas_size = {fallback_size, fallback_size},
                .effective_cascade_resolution = 0,
                .was_clamped = false,
            };
        }
    } // namespace

    auto renderer::builder::build(rhi::device& dev, logger& log) -> expected<unique_ptr<renderer>, renderer_error>
    {
        if (!_inputs.has_value())
        {
            return unexpected(renderer_error::missing_inputs);
        }
        auto owned_camera_sys = unique_ptr<camera_system>{};
        if (_inputs->camera_sys == nullptr && _inputs->entity_registry != nullptr)
        {
            owned_camera_sys = make_unique<camera_system>(*_inputs->entity_registry);
            _inputs->camera_sys = owned_camera_sys.get();
        }

        return make_unique<renderer>(dev, log, _cfg, *_inputs, tempest::move(owned_camera_sys));
    }

    renderer::renderer(rhi::device& dev, logger& log, renderer_config cfg, renderer_inputs inputs,
                       unique_ptr<camera_system> camera_sys)
        : _device{&dev}, _log{&log}, _cfg{cfg}, _inputs{inputs}, _owned_camera_system{tempest::move(camera_sys)},
          _camera_system{(_inputs.camera_sys != nullptr) ? _inputs.camera_sys : _owned_camera_system.get()},
          _frames_in_flight{math::max(1U, cfg.pool_config.frames_in_flight)}, _pool{dev, cfg.pool_config},
          _shaders{dev, inputs.asset_db}, _fallback_profiler{false}, _graph{cfg.render_width, cfg.render_height},
          _shadow_debug_mode{cfg.shadow_debug}, _pipeline_statistics{cfg.pipeline_statistics}
    {
        _flight_slots.resize(_frames_in_flight);
        for (auto& slot : _flight_slots)
        {
            slot.timeline_sem = tempest::unwrap(_device->create_timeline_semaphore());
            slot.timeline_value = 0;
        }

        _graph.get_allocator().set_frames_in_flight(_frames_in_flight);
        if (_inputs.entity_registry != nullptr)
        {
            _events = &_inputs.entity_registry->event_registry();
            _subscribe_events();
            _init_renderables_from_registry();
            _init_lights_from_registry();
        }
    }

    renderer::~renderer()
    {
        _unsubscribe_events();
        if (_device != nullptr)
        {
            _device->wait_idle();
            for (auto& surf : _surfaces)
            {
                for (auto sem : surf.acquire_semaphores)
                {
                    _device->destroy_semaphore(sem);
                }
                surf.acquire_semaphores.clear();

                for (auto sem : surf.render_semaphores)
                {
                    _device->destroy_semaphore(sem);
                }
                surf.render_semaphores.clear();

                if (surf.render_surface)
                {
                    _device->destroy_render_surface(tempest::move(surf.render_surface));
                }
            }
            _surfaces.clear();

            for (auto& slot : _flight_slots)
            {
                if (slot.timeline_sem.handle != 0)
                {
                    _device->destroy_semaphore(slot.timeline_sem);
                    slot.timeline_sem = {};
                }
            }
            clear_retired_textures();
            clear_retired_surfaces();
            if (_hdr_color_temporal != nullptr)
            {
                _hdr_color_temporal->release(*_device);
                _hdr_color_temporal.reset();
            }
            if (_linear_depth_temporal != nullptr)
            {
                _linear_depth_temporal->release(*_device);
                _linear_depth_temporal.reset();
            }
            if (_ssil_temporal != nullptr)
            {
                _ssil_temporal->release(*_device);
                _ssil_temporal.reset();
            }
            if (_directional_shadow_atlas_descriptor.index != render_graph::invalid_descriptor_index)
            {
                _device->free_descriptor(rhi::descriptor_type::sampled_image, _directional_shadow_atlas_descriptor);
                _directional_shadow_atlas_descriptor = {};
            }
            if (_directional_shadow_atlas_view.handle != 0)
            {
                _device->destroy_texture_view(_directional_shadow_atlas_view);
                _directional_shadow_atlas_view = {};
            }
            if (_directional_shadow_atlas_texture.handle != 0)
            {
                _device->destroy_texture(_directional_shadow_atlas_texture);
                _directional_shadow_atlas_texture = {};
            }
            _directional_shadow_atlas_width = 0;
            _directional_shadow_atlas_height = 0;
            _graph.get_allocator().release_all(*_device);
        }
    }

    renderer::renderer(renderer&& other) noexcept
        : _device{tempest::exchange(other._device, nullptr)}, _log{tempest::exchange(other._log, nullptr)},
          _cfg{tempest::exchange(other._cfg, renderer_config{})}, _inputs{other._inputs},
          _owned_camera_system{tempest::move(other._owned_camera_system)},
          _camera_system{tempest::exchange(other._camera_system, nullptr)},
          _frames_in_flight{tempest::exchange(other._frames_in_flight, 0)},
          _frame_index{tempest::exchange(other._frame_index, 0)}, _flight_slots{tempest::move(other._flight_slots)},
          _frame_begun{tempest::exchange(other._frame_begun, false)},
          _prev_view_proj{tempest::exchange(other._prev_view_proj, math::mat4<float>{1.0F})},
          _has_prev_camera{tempest::exchange(other._has_prev_camera, default_has_prev_camera)},
          _prev_camera_entity{tempest::exchange(other._prev_camera_entity, nullopt)},
          _prev_used_camera_override{tempest::exchange(other._prev_used_camera_override, default_prev_used_camera_override)},
          _last_render_width{tempest::exchange(other._last_render_width, default_render_dimension)},
          _last_render_height{tempest::exchange(other._last_render_height, default_render_dimension)},
          _surfaces{tempest::move(other._surfaces)},
          _active_surface_window{tempest::exchange(other._active_surface_window, window_handle{})},
          _pool{tempest::move(other._pool)}, _shaders{tempest::move(other._shaders)}, _fallback_profiler{false},
          _graph{tempest::move(other._graph)},
          _directional_shadow_atlas_texture{tempest::exchange(other._directional_shadow_atlas_texture, {})},
          _directional_shadow_atlas_view{tempest::exchange(other._directional_shadow_atlas_view, {})},
          _directional_shadow_atlas_descriptor{tempest::exchange(other._directional_shadow_atlas_descriptor, {})},
          _directional_shadow_atlas_width{tempest::exchange(other._directional_shadow_atlas_width, 0)},
          _directional_shadow_atlas_height{tempest::exchange(other._directional_shadow_atlas_height, 0)},
          _hdr_color_temporal{tempest::move(other._hdr_color_temporal)},
          _hdr_temporal_width{tempest::exchange(other._hdr_temporal_width, default_render_dimension)},
          _hdr_temporal_height{tempest::exchange(other._hdr_temporal_height, default_render_dimension)},
          _linear_depth_temporal{tempest::move(other._linear_depth_temporal)},
          _linear_depth_temporal_width{tempest::exchange(other._linear_depth_temporal_width, default_render_dimension)},
          _linear_depth_temporal_height{
              tempest::exchange(other._linear_depth_temporal_height, default_render_dimension)},
          _ssil_temporal{tempest::move(other._ssil_temporal)},
          _ssil_temporal_width{tempest::exchange(other._ssil_temporal_width, default_render_dimension)},
          _ssil_temporal_height{tempest::exchange(other._ssil_temporal_height, default_render_dimension)},
          _ssil_temporal_scale{tempest::exchange(other._ssil_temporal_scale, default_ssil_temporal_scale)},
          _directional_shadow_atlas_target{tempest::exchange(other._directional_shadow_atlas_target, {})},
          _punctual_shadow_atlas_target{tempest::exchange(other._punctual_shadow_atlas_target, {})},
          _hdr_color_target{tempest::exchange(other._hdr_color_target, {})},
          _prev_hdr_color_target{tempest::exchange(other._prev_hdr_color_target, {})},
          _depth_target{tempest::exchange(other._depth_target, {})},
          _linear_depth_target{tempest::exchange(other._linear_depth_target, {})},
          _prev_linear_depth_target{tempest::exchange(other._prev_linear_depth_target, {})},
          _ssil_target{tempest::exchange(other._ssil_target, {})},
          _prev_ssil_target{tempest::exchange(other._prev_ssil_target, {})},
          _ao_target{tempest::exchange(other._ao_target, {})},
          _moments_target{tempest::exchange(other._moments_target, {})},
          _zeroth_moment_target{tempest::exchange(other._zeroth_moment_target, {})},
          _transparency_accum_target{tempest::exchange(other._transparency_accum_target, {})},
          _tonemapped_color_target{tempest::exchange(other._tonemapped_color_target, {})},
          _cluster_bounds_target{tempest::exchange(other._cluster_bounds_target, {})},
          _light_bitmask_target{tempest::exchange(other._light_bitmask_target, {})},
          _directional_shadow_allocator{tempest::move(other._directional_shadow_allocator)},
          _punctual_shadow_allocator{tempest::move(other._punctual_shadow_allocator)},
          _tracked_entities{tempest::move(other._tracked_entities)},
          _active_renderables{tempest::move(other._active_renderables)},
          _active_draw_count{tempest::exchange(other._active_draw_count, 0)},
          _opaque_draw_count{tempest::exchange(other._opaque_draw_count, 0)},
          _opaque_draw_offset{tempest::exchange(other._opaque_draw_offset, 0)},
          _alpha_masked_draw_count{tempest::exchange(other._alpha_masked_draw_count, 0)},
          _alpha_masked_draw_offset{tempest::exchange(other._alpha_masked_draw_offset, 0)},
          _transparent_draw_count{tempest::exchange(other._transparent_draw_count, 0)},
          _transparent_draw_offset{tempest::exchange(other._transparent_draw_offset, 0)},
          _shadow_debug_mode{tempest::exchange(other._shadow_debug_mode, shadow_debug_mode::none)},
          _pipeline_statistics{tempest::exchange(other._pipeline_statistics, rhi::pipeline_statistic_flags::none)},
          _renderable_indices{tempest::move(other._renderable_indices)},
          _renderables_dirty_count{tempest::exchange(other._renderables_dirty_count, 0)},
          _events{tempest::exchange(other._events, nullptr)},
          _point_light_indices{tempest::move(other._point_light_indices)},
          _point_light_entities{tempest::move(other._point_light_entities)},
          _cached_lights{tempest::move(other._cached_lights)},
          _lights_dirty_count{tempest::exchange(other._lights_dirty_count, 0)},
          _lights_reconciled{tempest::exchange(other._lights_reconciled, default_lights_reconciled)},
          _retired_textures{tempest::move(other._retired_textures)},
          _retired_surfaces{tempest::move(other._retired_surfaces)}
    {
        other._unsubscribe_events();
        other._inputs.entity_registry = nullptr;
        other._inputs.camera_sys = nullptr;
        other._inputs.meshes = nullptr;
        other._inputs.textures = nullptr;
        other._inputs.materials = nullptr;
        other._inputs.profiler = nullptr;
        _subscribe_events();
    }

    auto renderer::operator=(renderer&& other) noexcept -> renderer&
    {
        if (this == &other)
        {
            return *this;
        }

        _unsubscribe_events();
        if (_device != nullptr)
        {
            if (_hdr_color_temporal != nullptr)
            {
                _hdr_color_temporal->release(*_device);
                _hdr_color_temporal.reset();
            }
            if (_linear_depth_temporal != nullptr)
            {
                _linear_depth_temporal->release(*_device);
                _linear_depth_temporal.reset();
            }
            if (_ssil_temporal != nullptr)
            {
                _ssil_temporal->release(*_device);
                _ssil_temporal.reset();
            }
            for (auto& surf : _surfaces)
            {
                for (auto sem : surf.acquire_semaphores)
                {
                    _device->destroy_semaphore(sem);
                }
                surf.acquire_semaphores.clear();

                for (auto sem : surf.render_semaphores)
                {
                    _device->destroy_semaphore(sem);
                }
                surf.render_semaphores.clear();

                if (surf.render_surface)
                {
                    _device->destroy_render_surface(tempest::move(surf.render_surface));
                }
            }
            _surfaces.clear();

            for (auto& slot : _flight_slots)
            {
                if (slot.timeline_sem.handle != 0)
                {
                    _device->destroy_semaphore(slot.timeline_sem);
                    slot.timeline_sem = {};
                }
            }
            clear_retired_surfaces();
            clear_retired_textures();
            if (_directional_shadow_atlas_descriptor.index != render_graph::invalid_descriptor_index)
            {
                _device->free_descriptor(rhi::descriptor_type::sampled_image, _directional_shadow_atlas_descriptor);
                _directional_shadow_atlas_descriptor = {};
            }
            if (_directional_shadow_atlas_view.handle != 0)
            {
                _device->destroy_texture_view(_directional_shadow_atlas_view);
                _directional_shadow_atlas_view = {};
            }
            if (_directional_shadow_atlas_texture.handle != 0)
            {
                _device->destroy_texture(_directional_shadow_atlas_texture);
                _directional_shadow_atlas_texture = {};
            }
            _directional_shadow_atlas_width = 0;
            _directional_shadow_atlas_height = 0;
            _graph.get_allocator().release_all(*_device);
        }

        other._unsubscribe_events();

        _device = tempest::exchange(other._device, nullptr);
        _log = tempest::exchange(other._log, nullptr);
        _cfg = tempest::exchange(other._cfg, renderer_config{});
        _inputs = other._inputs;
        other._inputs.entity_registry = nullptr;
        other._inputs.camera_sys = nullptr;
        other._inputs.meshes = nullptr;
        other._inputs.textures = nullptr;
        other._inputs.materials = nullptr;
        other._inputs.profiler = nullptr;
        _owned_camera_system = tempest::move(other._owned_camera_system);
        _camera_system = tempest::exchange(other._camera_system, nullptr);
        _frames_in_flight = tempest::exchange(other._frames_in_flight, 0);
        _frame_index = tempest::exchange(other._frame_index, 0);
        _flight_slots = tempest::move(other._flight_slots);
        _frame_begun = tempest::exchange(other._frame_begun, false);
        _prev_view_proj = tempest::exchange(other._prev_view_proj, math::mat4<float>{1.0F});
        _has_prev_camera = tempest::exchange(other._has_prev_camera, default_has_prev_camera);
        _prev_camera_entity = tempest::exchange(other._prev_camera_entity, nullopt);
        _prev_used_camera_override =
            tempest::exchange(other._prev_used_camera_override, default_prev_used_camera_override);
        _last_render_width = tempest::exchange(other._last_render_width, default_render_dimension);
        _last_render_height = tempest::exchange(other._last_render_height, default_render_dimension);
        _surfaces = tempest::move(other._surfaces);
        _active_surface_window = tempest::exchange(other._active_surface_window, window_handle{});
        _pool = tempest::move(other._pool);
        _shaders = tempest::move(other._shaders);
        _graph = tempest::move(other._graph);
        _directional_shadow_atlas_texture = tempest::exchange(other._directional_shadow_atlas_texture, {});
        _directional_shadow_atlas_view = tempest::exchange(other._directional_shadow_atlas_view, {});
        _directional_shadow_atlas_descriptor = tempest::exchange(other._directional_shadow_atlas_descriptor, {});
        _directional_shadow_atlas_width = tempest::exchange(other._directional_shadow_atlas_width, 0);
        _directional_shadow_atlas_height = tempest::exchange(other._directional_shadow_atlas_height, 0);
        _hdr_color_temporal = tempest::move(other._hdr_color_temporal);
        _hdr_temporal_width = tempest::exchange(other._hdr_temporal_width, default_render_dimension);
        _hdr_temporal_height = tempest::exchange(other._hdr_temporal_height, default_render_dimension);
        _linear_depth_temporal = tempest::move(other._linear_depth_temporal);
        _linear_depth_temporal_width = tempest::exchange(other._linear_depth_temporal_width, default_render_dimension);
        _linear_depth_temporal_height =
            tempest::exchange(other._linear_depth_temporal_height, default_render_dimension);
        _ssil_temporal = tempest::move(other._ssil_temporal);
        _ssil_temporal_width = tempest::exchange(other._ssil_temporal_width, default_render_dimension);
        _ssil_temporal_height = tempest::exchange(other._ssil_temporal_height, default_render_dimension);
        _ssil_temporal_scale = tempest::exchange(other._ssil_temporal_scale, default_ssil_temporal_scale);
        _retired_textures = tempest::move(other._retired_textures);
        _retired_surfaces = tempest::move(other._retired_surfaces);
        _directional_shadow_atlas_target = tempest::exchange(other._directional_shadow_atlas_target, {});
        _punctual_shadow_atlas_target = tempest::exchange(other._punctual_shadow_atlas_target, {});
        _hdr_color_target = tempest::exchange(other._hdr_color_target, {});
        _prev_hdr_color_target = tempest::exchange(other._prev_hdr_color_target, {});
        _depth_target = tempest::exchange(other._depth_target, {});
        _linear_depth_target = tempest::exchange(other._linear_depth_target, {});
        _prev_linear_depth_target = tempest::exchange(other._prev_linear_depth_target, {});
        _ssil_target = tempest::exchange(other._ssil_target, {});
        _prev_ssil_target = tempest::exchange(other._prev_ssil_target, {});
        _ao_target = tempest::exchange(other._ao_target, {});
        _moments_target = tempest::exchange(other._moments_target, {});
        _zeroth_moment_target = tempest::exchange(other._zeroth_moment_target, {});
        _transparency_accum_target = tempest::exchange(other._transparency_accum_target, {});
        _tonemapped_color_target = tempest::exchange(other._tonemapped_color_target, {});
        _cluster_bounds_target = tempest::exchange(other._cluster_bounds_target, {});
        _light_bitmask_target = tempest::exchange(other._light_bitmask_target, {});
        _directional_shadow_allocator = tempest::move(other._directional_shadow_allocator);
        _punctual_shadow_allocator = tempest::move(other._punctual_shadow_allocator);
        _tracked_entities = tempest::move(other._tracked_entities);
        _active_renderables = tempest::move(other._active_renderables);
        _active_draw_count = tempest::exchange(other._active_draw_count, 0);
        _opaque_draw_count = tempest::exchange(other._opaque_draw_count, 0);
        _opaque_draw_offset = tempest::exchange(other._opaque_draw_offset, 0);
        _alpha_masked_draw_count = tempest::exchange(other._alpha_masked_draw_count, 0);
        _alpha_masked_draw_offset = tempest::exchange(other._alpha_masked_draw_offset, 0);
        _transparent_draw_count = tempest::exchange(other._transparent_draw_count, 0);
        _transparent_draw_offset = tempest::exchange(other._transparent_draw_offset, 0);
        _shadow_debug_mode = tempest::exchange(other._shadow_debug_mode, shadow_debug_mode::none);
        _pipeline_statistics = tempest::exchange(other._pipeline_statistics, rhi::pipeline_statistic_flags::none);
        _renderable_indices = tempest::move(other._renderable_indices);
        _renderables_dirty_count = tempest::exchange(other._renderables_dirty_count, 0);
        _point_light_indices = tempest::move(other._point_light_indices);
        _point_light_entities = tempest::move(other._point_light_entities);
        _cached_lights = tempest::move(other._cached_lights);
        _lights_dirty_count = tempest::exchange(other._lights_dirty_count, 0);
        _lights_reconciled = tempest::exchange(other._lights_reconciled, default_lights_reconciled);
        _events = tempest::exchange(other._events, nullptr);

        _subscribe_events();
        return *this;
    }

    void renderer::_ensure_assets_loaded()
    {
        if (_inputs.entity_registry == nullptr)
        {
            return;
        }

        auto mesh_ids = vector<guid>{};
        auto mat_ids = vector<guid>{};

        for (const auto entity : _tracked_entities)
        {
            if (const auto* mc = _inputs.entity_registry->try_get<core::mesh_component>(entity))
            {
                if (!_pool.get_mesh_layout(mc->mesh_id).has_value())
                {
                    mesh_ids.push_back(mc->mesh_id);
                }
            }

            if (const auto* matc = _inputs.entity_registry->try_get<core::material_component>(entity))
            {
                if (!_pool.get_material(matc->material_id).has_value())
                {
                    mat_ids.push_back(matc->material_id);
                }
            }
        }

        auto tex_ids = vector<guid>{};
        if (_inputs.materials != nullptr)
        {
            for (const auto& mat_id : mat_ids)
            {
                auto mat_opt = _inputs.materials->find(mat_id);
                if (!mat_opt.has_value() && _inputs.asset_db != nullptr)
                {
                    if (_inputs.asset_db->ensure_asset_loaded(mat_id))
                    {
                        mat_opt = _inputs.materials->find(mat_id);
                    }
                }
                if (mat_opt.has_value())
                {
                    const auto& m = *mat_opt;
                    auto check_tex = [&](const string& tex_name) -> void {
                        if (auto t = m.get_texture(tex_name))
                        {
                            if (!_pool.get_texture_descriptor_index(*t).has_value())
                            {
                                tex_ids.push_back(*t);
                            }
                        }
                    };
                    check_tex(core::material::base_color_texture_name);
                    check_tex(core::material::normal_texture_name);
                    check_tex(core::material::metallic_roughness_texture_name);
                    check_tex(core::material::emissive_texture_name);
                    check_tex(core::material::occlusion_texture_name);
                    check_tex(core::material::transmissive_texture_name);
                    check_tex(core::material::volume_thickness_texture_name);
                }
            }
        }

        if (!tex_ids.empty() && (_inputs.textures != nullptr))
        {
            [[maybe_unused]] const auto load_tex_res = _pool.load_textures(tex_ids, *_inputs.textures, _graph);
        }
        if (!mat_ids.empty() && (_inputs.materials != nullptr))
        {
            [[maybe_unused]] const auto load_mat_res = _pool.load_materials(mat_ids, *_inputs.materials, _graph);
        }
        if (!mesh_ids.empty() && (_inputs.meshes != nullptr))
        {
            [[maybe_unused]] const auto load_mesh_res = _pool.load_meshes(mesh_ids, *_inputs.meshes, _graph);
        }
    }

    void renderer::_update_renderable_commands()
    {
        if (_inputs.entity_registry == nullptr)
        {
            return;
        }

        // Partition entities into Opaque, Alpha-Masked, and Transparent batches based on material type
        auto opaque_entities = vector<ecs::entity>{};
        auto alpha_masked_entities = vector<ecs::entity>{};
        auto transparent_entities = vector<ecs::entity>{};
        opaque_entities.reserve(_tracked_entities.size());
        alpha_masked_entities.reserve(_tracked_entities.size());
        transparent_entities.reserve(_tracked_entities.size());

        for (const auto entity : _tracked_entities)
        {
            const auto* mesh_comp = _inputs.entity_registry->try_get<core::mesh_component>(entity);
            if (mesh_comp == nullptr)
            {
                continue;
            }

            if (_inputs.entity_registry->try_get<ecs::transform_component>(entity) == nullptr)
            {
                continue;
            }

            const auto mesh_id = mesh_comp->mesh_id;
            if (!_pool.get_mesh_layout(mesh_id).has_value())
            {
                continue;
            }

            const auto* material_comp = _inputs.entity_registry->try_get<core::material_component>(entity);
            if (material_comp == nullptr)
            {
                continue;
            }

            const auto mat_id = material_comp->material_id;
            const auto mat_type_opt = _pool.get_material_type(mat_id);
            if (!mat_type_opt.has_value())
            {
                continue;
            }

            const auto mat_type = *mat_type_opt;
            if (mat_type == material_type::blend || mat_type == material_type::transmissive)
            {
                transparent_entities.push_back(entity);
            }
            else if (mat_type == material_type::mask)
            {
                alpha_masked_entities.push_back(entity);
            }
            else
            {
                opaque_entities.push_back(entity);
            }
        }

        _active_renderables.clear();
        _active_renderables.reserve(opaque_entities.size() + alpha_masked_entities.size() +
                                    transparent_entities.size());
        _active_renderables.insert(_active_renderables.end(), opaque_entities.begin(), opaque_entities.end());
        _active_renderables.insert(_active_renderables.end(), alpha_masked_entities.begin(),
                                   alpha_masked_entities.end());
        _active_renderables.insert(_active_renderables.end(), transparent_entities.begin(), transparent_entities.end());

        // Build dynamic Instance Indices and Indirect Draw Commands
        auto instances = vector<uint32_t>{};
        instances.reserve(_active_renderables.size());
        auto commands = vector<indexed_indirect_command>{};
        commands.reserve(_active_renderables.size());

        for (const auto entity : _active_renderables)
        {
            auto mesh_id = guid{};
            if (const auto* mesh_comp = _inputs.entity_registry->try_get<core::mesh_component>(entity))
            {
                mesh_id = mesh_comp->mesh_id;
            }

            const auto layout_opt = _pool.get_mesh_layout(mesh_id);
            if (!layout_opt)
            {
                continue;
            }
            const auto& mesh_layout = *layout_opt;

            const auto instance_index = static_cast<uint32_t>(instances.size());
            instances.push_back(instance_index);

            auto command = indexed_indirect_command{
                .index_count = mesh_layout.index_count,
                .instance_count = 1,
                .first_index = (mesh_layout.mesh_start_offset + mesh_layout.index_offset) /
                               static_cast<uint32_t>(sizeof(uint32_t)),
                .vertex_offset = 0,
                .first_instance = instance_index,
            };
            commands.push_back(command);
        }

        _opaque_draw_count = static_cast<uint32_t>(opaque_entities.size());
        _opaque_draw_offset = 0;
        _alpha_masked_draw_count = static_cast<uint32_t>(alpha_masked_entities.size());
        _alpha_masked_draw_offset = _opaque_draw_count;
        _transparent_draw_count = static_cast<uint32_t>(transparent_entities.size());
        _transparent_draw_offset = _opaque_draw_count + _alpha_masked_draw_count;
        _active_draw_count = static_cast<uint32_t>(commands.size());

        [[maybe_unused]] const auto write_inst_res = _pool.write_instances(instances);
        [[maybe_unused]] const auto write_cmd_res = _pool.write_draw_commands(commands);
        --_renderables_dirty_count;
    }

    void renderer::invalidate_temporal_history() noexcept
    {
        _has_prev_camera = false;
        _prev_view_proj = math::mat4<float>{1.0F};
        if (_hdr_color_temporal != nullptr)
        {
            _hdr_color_temporal->invalidate();
        }
        if (_linear_depth_temporal != nullptr)
        {
            _linear_depth_temporal->invalidate();
        }
        if (_ssil_temporal != nullptr)
        {
            _ssil_temporal->invalidate();
        }
    }

    void renderer::set_ssil_settings(const screen_space_indirect_settings& settings)
    {
        _cfg.ssil_settings = settings;
        const auto ssil_enabled = visit(
            visitor_set{
                [](const ssil_settings&) -> bool { return true; },
                [](const auto&) -> bool { return false; },
            },
            _cfg.ssil_settings);

        if (!ssil_enabled)
        {
            _retire_hdr_temporal();
            _retire_linear_depth_temporal();
            _retire_ssil_temporal();
        }
        invalidate_temporal_history();
    }

    void renderer::set_indirect_lighting_settings(const indirect_lighting_settings& settings)
    {
        _cfg.ao_settings = settings.ao;
        _cfg.far_field_mode = settings.far_field_mode;
        set_ssil_settings(settings.ssil);
    }

    auto renderer::set_formats(rhi::data_format hdr_color_format, rhi::data_format depth_format,
                               rhi::data_format tonemapped_color_format) -> expected<void, renderer_error>
    {
        const auto valid_hdr_color =
            hdr_color_format != rhi::data_format::unknown && !rhi::is_depth_format(hdr_color_format);
        const auto valid_depth = rhi::is_depth_format(depth_format);
        const auto valid_tonemapped =
            tonemapped_color_format != rhi::data_format::unknown && !rhi::is_depth_format(tonemapped_color_format);

        if (!valid_hdr_color || !valid_depth || !valid_tonemapped)
        {
            return unexpected(renderer_error::invalid_format);
        }

        if (hdr_color_format != _cfg.hdr_color_format)
        {
            _cfg.hdr_color_format = hdr_color_format;
            _retire_hdr_temporal();
            invalidate_temporal_history();
        }

        _cfg.depth_format = depth_format;
        _cfg.tonemapped_color_format = tonemapped_color_format;
        return {};
    }

    void renderer::_retire_hdr_temporal()
    {
        if (_hdr_color_temporal != nullptr)
        {
            enqueue_texture_retirement(_hdr_color_temporal->extract_resources());
            _hdr_color_temporal.reset();
        }
        _hdr_temporal_width = default_render_dimension;
        _hdr_temporal_height = default_render_dimension;
        _prev_hdr_color_target = {};
    }

    void renderer::_retire_linear_depth_temporal()
    {
        if (_linear_depth_temporal != nullptr)
        {
            enqueue_texture_retirement(_linear_depth_temporal->extract_resources());
            _linear_depth_temporal.reset();
        }
        _linear_depth_temporal_width = default_render_dimension;
        _linear_depth_temporal_height = default_render_dimension;
        _prev_linear_depth_target = {};
    }

    void renderer::_retire_ssil_temporal()
    {
        if (_ssil_temporal != nullptr)
        {
            enqueue_texture_retirement(_ssil_temporal->extract_resources());
            _ssil_temporal.reset();
        }
        _ssil_temporal_width = default_render_dimension;
        _ssil_temporal_height = default_render_dimension;
        _ssil_temporal_scale = default_ssil_temporal_scale;
        _prev_ssil_target = {};
    }

    void renderer::enqueue_texture_retirement(render_graph::temporal_resources res)
    {
        if ((_device == nullptr) || (res.textures.empty() && res.views.empty() && res.sampled_descriptors.empty() &&
                                     res.storage_descriptors.empty()))
        {
            return;
        }

        auto entry = retired_texture_entry{
            .textures = tempest::move(res.textures),
            .views = tempest::move(res.views),
            .descriptors = tempest::move(res.sampled_descriptors),
            .storage_descriptors = tempest::move(res.storage_descriptors),
        };

        // Snapshot current timeline sync points from all execution ports
        auto& gfx_port = _device->get_graphics_execution_port();
        entry.required_sync_points.push_back(gfx_port.get_timeline_sync_point());

        auto& comp_port = _device->get_async_compute_execution_port();
        entry.required_sync_points.push_back(comp_port.get_timeline_sync_point());

        auto& xfer_port = _device->get_async_transfer_execution_port();
        entry.required_sync_points.push_back(xfer_port.get_timeline_sync_point());

        _retired_textures.push_back(tempest::move(entry));
    }

    void renderer::process_deferred_texture_retirements()
    {
        if (_device == nullptr)
        {
            return;
        }

        for (auto* it = _retired_textures.begin(); it != _retired_textures.end();)
        {
            bool all_queues_completed = true;
            for (const auto& sync_point : it->required_sync_points)
            {
                if (sync_point.semaphore.handle != 0 && sync_point.value > 0)
                {
                    const auto current_val = _device->get_semaphore_value(sync_point.semaphore);
                    if (current_val < sync_point.value)
                    {
                        all_queues_completed = false;
                        break;
                    }
                }
            }

            if (all_queues_completed)
            {
                for (const auto desc : it->descriptors)
                {
                    if (desc.index != ~0U)
                    {
                        _device->free_descriptor(rhi::descriptor_type::sampled_image, desc);
                    }
                }
                for (const auto desc : it->storage_descriptors)
                {
                    if (desc.index != ~0U)
                    {
                        _device->free_descriptor(rhi::descriptor_type::storage_image, desc);
                    }
                }
                for (const auto view : it->views)
                {
                    if (view.handle != 0)
                    {
                        _device->destroy_texture_view(view);
                    }
                }
                for (const auto tex : it->textures)
                {
                    if (tex.handle != 0)
                    {
                        _device->destroy_texture(tex);
                    }
                }
                it = _retired_textures.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void renderer::clear_retired_textures()
    {
        if (_device != nullptr)
        {
            for (const auto& it : _retired_textures)
            {
                for (const auto desc : it.descriptors)
                {
                    if (desc.index != ~0U)
                    {
                        _device->free_descriptor(rhi::descriptor_type::sampled_image, desc);
                    }
                }
                for (const auto desc : it.storage_descriptors)
                {
                    if (desc.index != ~0U)
                    {
                        _device->free_descriptor(rhi::descriptor_type::storage_image, desc);
                    }
                }
                for (const auto view : it.views)
                {
                    if (view.handle != 0)
                    {
                        _device->destroy_texture_view(view);
                    }
                }
                for (const auto tex : it.textures)
                {
                    if (tex.handle != 0)
                    {
                        _device->destroy_texture(tex);
                    }
                }
            }
        }
        _retired_textures.clear();
    }

    void renderer::enqueue_surface_retirement(window_handle win, rhi::raw_surface_handle raw_surface,
                                              unique_ptr<rhi::render_surface> surface,
                                              vector<rhi::semaphore_handle> render_semaphores)
    {
        if (_device == nullptr || surface == nullptr)
        {
            return;
        }

        auto entry = retired_surface_entry{
            .window = win,
            .raw_surface = raw_surface,
            .surface = tempest::move(surface),
            .render_semaphores = tempest::move(render_semaphores),
            .frames_remaining = _frames_in_flight,
        };

        auto& gfx_port = _device->get_graphics_execution_port();
        entry.required_sync_points.push_back(gfx_port.get_timeline_sync_point());

        auto& comp_port = _device->get_async_compute_execution_port();
        entry.required_sync_points.push_back(comp_port.get_timeline_sync_point());

        auto& xfer_port = _device->get_async_transfer_execution_port();
        entry.required_sync_points.push_back(xfer_port.get_timeline_sync_point());

        _retired_surfaces.push_back(tempest::move(entry));
    }

    void renderer::process_deferred_surface_retirements()
    {
        if (_device == nullptr)
        {
            return;
        }

        for (auto* it = _retired_surfaces.begin(); it != _retired_surfaces.end();)
        {
            if (it->frames_remaining > 0)
            {
                --it->frames_remaining;
            }

            auto all_queues_completed = true;
            for (const auto& sync_point : it->required_sync_points)
            {
                if (sync_point.semaphore.handle != 0 && sync_point.value > 0)
                {
                    const auto current_val = _device->get_semaphore_value(sync_point.semaphore);
                    if (current_val < sync_point.value)
                    {
                        all_queues_completed = false;
                        break;
                    }
                }
            }

            if (all_queues_completed && it->frames_remaining == 0)
            {
                for (const auto sem : it->render_semaphores)
                {
                    if (sem.handle != 0)
                    {
                        _device->destroy_semaphore(sem);
                    }
                }
                it->render_semaphores.clear();

                if (it->surface)
                {
                    _device->destroy_render_surface(tempest::move(it->surface));
                }
                it = _retired_surfaces.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void renderer::drain_retired_surfaces(window_handle win)
    {
        if (_device == nullptr || !win.is_valid())
        {
            return;
        }

        for (auto* entry_iter = _retired_surfaces.begin(); entry_iter != _retired_surfaces.end();)
        {
            if (entry_iter->window == win)
            {
                for (const auto sem_handle : entry_iter->render_semaphores)
                {
                    if (sem_handle.handle != 0)
                    {
                        _device->destroy_semaphore(sem_handle);
                    }
                }
                entry_iter->render_semaphores.clear();

                if (entry_iter->surface)
                {
                    _device->destroy_render_surface(tempest::move(entry_iter->surface));
                }
                entry_iter = _retired_surfaces.erase(entry_iter);
            }
            else
            {
                ++entry_iter;
            }
        }
    }

    void renderer::drain_retired_surfaces(rhi::raw_surface_handle raw_surface)
    {
        if (_device == nullptr || raw_surface.handle == 0)
        {
            return;
        }

        for (auto* entry_iter = _retired_surfaces.begin(); entry_iter != _retired_surfaces.end();)
        {
            if (entry_iter->raw_surface.handle == raw_surface.handle)
            {
                for (const auto sem_handle : entry_iter->render_semaphores)
                {
                    if (sem_handle.handle != 0)
                    {
                        _device->destroy_semaphore(sem_handle);
                    }
                }
                entry_iter->render_semaphores.clear();

                if (entry_iter->surface)
                {
                    _device->destroy_render_surface(tempest::move(entry_iter->surface));
                }
                entry_iter = _retired_surfaces.erase(entry_iter);
            }
            else
            {
                ++entry_iter;
            }
        }
    }

    void renderer::clear_retired_surfaces()
    {
        if (_device != nullptr)
        {
            for (auto& entry : _retired_surfaces)
            {
                for (const auto sem : entry.render_semaphores)
                {
                    if (sem.handle != 0)
                    {
                        _device->destroy_semaphore(sem);
                    }
                }
                entry.render_semaphores.clear();

                if (entry.surface)
                {
                    _device->destroy_render_surface(tempest::move(entry.surface));
                }
            }
        }
        _retired_surfaces.clear();
    }

    auto renderer::_find_surface(window_handle win) noexcept -> surface_state*
    {
        if (win.is_valid())
        {
            for (auto& s : _surfaces)
            {
                if (s.window == win)
                {
                    return &s;
                }
            }
            return nullptr;
        }
        return _surfaces.empty() ? nullptr : &_surfaces.front();
    }

    auto renderer::_find_surface(window_handle win) const noexcept -> const surface_state*
    {
        if (win.is_valid())
        {
            for (const auto& s : _surfaces)
            {
                if (s.window == win)
                {
                    return &s;
                }
            }
            return nullptr;
        }
        return _surfaces.empty() ? nullptr : &_surfaces.front();
    }

    auto renderer::register_surface(window_handle win, rhi::raw_surface_handle raw_surface, uint32_t width,
                                    uint32_t height, rhi::present_mode mode) -> expected<void, renderer_error>
    {
        if (_device == nullptr)
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        if (!win.is_valid())
        {
            return unexpected(renderer_error::surface_not_found);
        }

        unregister_surface(win);

        auto state = surface_state{
            .window = win,
            .raw_surface = raw_surface,
            .render_surface = nullptr,
            .width = width,
            .height = height,
            .present_mode = mode,
            .need_recreate = false,
        };

        if (raw_surface.handle != 0 && width > 0 && height > 0)
        {
            auto caps = _device->get_surface_capabilities(raw_surface);
            auto selected_format = optional<rhi::surface_format>{};
            for (const auto& fmt : caps.supported_formats)
            {
                if (fmt.color_space == rhi::surface_color_space::srgb_nonlinear &&
                    (fmt.format == rhi::render_surface_format::bgra8_srgb ||
                     fmt.format == rhi::render_surface_format::rgba8_srgb))
                {
                    selected_format = fmt;
                    break;
                }
            }
            if (!selected_format)
            {
                selected_format = caps.supported_formats.empty()
                                      ? rhi::surface_format{
                                            .format = rhi::render_surface_format::bgra8_srgb,
                                            .color_space = rhi::surface_color_space::srgb_nonlinear,
                                        }
                                      : caps.supported_formats[0];
            }

            auto desc = rhi::render_surface_desc{
                .raw_surface = raw_surface,
                .present_mode = mode,
                .format = *selected_format,
                .width = width,
                .height = height,
                .min_image_count = caps.min_image_count,
                .preferred_image_count = caps.min_image_count + 1,
            };
            auto surf_res = _device->create_render_surface(desc);
            if (!surf_res.has_value()) [[unlikely]]
            {
                return unexpected(renderer_error::surface_creation_failed);
            }
            state.render_surface = tempest::move(*surf_res);
        }

        _surfaces.push_back(tempest::move(state));
        if (!_active_surface_window.is_valid())
        {
            _active_surface_window = win;
        }
        return {};
    }

    void renderer::unregister_surface(window_handle win)
    {
        for (auto* surface_iter = _surfaces.begin(); surface_iter != _surfaces.end(); ++surface_iter)
        {
            if (surface_iter->window == win)
            {
                if (_device != nullptr)
                {
                    _device->wait_idle();

                    for (const auto acquire_sem : surface_iter->acquire_semaphores)
                    {
                        if (acquire_sem.handle != 0)
                        {
                            _device->destroy_semaphore(acquire_sem);
                        }
                    }
                    surface_iter->acquire_semaphores.clear();

                    for (const auto render_sem : surface_iter->render_semaphores)
                    {
                        if (render_sem.handle != 0)
                        {
                            _device->destroy_semaphore(render_sem);
                        }
                    }
                    surface_iter->render_semaphores.clear();

                    surface_iter->current_sc_image = nullopt;
                    surface_iter->current_acquire_semaphore = {};
                    surface_iter->current_render_semaphore = {};

                    const auto target_raw_surface = surface_iter->raw_surface;

                    if (surface_iter->render_surface)
                    {
                        _device->destroy_render_surface(tempest::move(surface_iter->render_surface));
                    }

                    drain_retired_surfaces(target_raw_surface);
                    drain_retired_surfaces(win);
                }

                _surfaces.erase(surface_iter);
                if (_active_surface_window == win)
                {
                    _active_surface_window = _surfaces.empty() ? null_window_handle : _surfaces.front().window;
                }
                break;
            }
        }
    }

    void renderer::resize_surface(window_handle win, uint32_t width, uint32_t height)
    {
        if (auto* surf = _find_surface(win))
        {
            surf->width = width;
            surf->height = height;
            surf->need_recreate = true;
        }
    }

    auto renderer::get_render_surface(window_handle win) const noexcept
        -> expected<const rhi::render_surface&, renderer_error>
    {
        const auto* surf = _find_surface(win);
        if (surf == nullptr || !surf->render_surface)
        {
            return unexpected(renderer_error::surface_not_found);
        }
        return *surf->render_surface;
    }

    auto renderer::get_render_surface(window_handle win) noexcept
        -> expected<rhi::render_surface&, renderer_error>
    {
        auto* surf = _find_surface(win);
        if (surf == nullptr || !surf->render_surface)
        {
            return unexpected(renderer_error::surface_not_found);
        }
        return *surf->render_surface;
    }

    auto renderer::get_surface_format(window_handle win) const noexcept
        -> expected<rhi::render_surface_format, renderer_error>
    {
        const auto surf_res = get_render_surface(win);
        if (!surf_res.has_value()) [[unlikely]]
        {
            return unexpected(surf_res.error());
        }
        return surf_res->get_format();
    }

    auto renderer::begin_frame(window_handle win) -> expected<void, renderer_error>
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{_inputs.profiler, "renderer::begin_frame"};
        const auto slot_idx = get_current_flight_slot();
        if ((_device != nullptr) && !_flight_slots.empty())
        {
            auto& slot = _flight_slots[slot_idx];
            if (slot.timeline_value > 0)
            {
                _device->wait_for_sync(rhi::host_sync_point{
                    .semaphore = slot.timeline_sem,
                    .value = slot.timeline_value,
                });
            }
        }

        _shaders.process_deferred_retirements();
        process_deferred_texture_retirements();
        process_deferred_surface_retirements();
        if (_device != nullptr)
        {
            _device->process_deferred_retirements();
        }
        while (_pool.get_frame_slot() != slot_idx)
        {
            _pool.advance_frame();
        }
        _graph.get_allocator().set_frames_in_flight(_frames_in_flight);
        _graph.get_allocator().set_frame_slot(slot_idx);
        _graph.reset();

        auto target_win = win.is_valid() ? win : _active_surface_window;
        if (!target_win.is_valid() && !_surfaces.empty())
        {
            target_win = _surfaces.front().window;
        }
        _active_surface_window = target_win;

        if (auto* surf = _find_surface(target_win))
        {
            if ((_device != nullptr) && surf->render_surface && surf->raw_surface.handle != 0)
            {
                if (surf->width == 0 || surf->height == 0)
                {
                    surf->current_sc_image = nullopt;
                    surf->need_recreate = true;
                    _frame_begun = true;
                    return {};
                }

                if (surf->width > 0 && surf->height > 0 &&
                    (surf->width != surf->render_surface->get_width() ||
                     surf->height != surf->render_surface->get_height() || surf->need_recreate))
                {
                    auto caps = _device->get_surface_capabilities(surf->raw_surface);
                    auto new_desc = rhi::render_surface_desc{
                        .raw_surface = surf->raw_surface,
                        .present_mode = surf->present_mode,
                        .format =
                            rhi::surface_format{
                                .format = surf->render_surface->get_format(),
                                .color_space = rhi::surface_color_space::srgb_nonlinear,
                            },
                        .width = surf->width,
                        .height = surf->height,
                        .min_image_count = caps.min_image_count,
                        .preferred_image_count = caps.min_image_count + 1,
                        .old_surface = surf->render_surface.get(),
                    };
                    auto new_surf_res = _device->create_render_surface(new_desc);
                    if (new_surf_res.has_value())
                    {
                        enqueue_surface_retirement(surf->window, surf->raw_surface, tempest::move(surf->render_surface),
                                                   tempest::move(surf->render_semaphores));
                        surf->render_surface = tempest::move(*new_surf_res);
                        surf->render_semaphores.clear();
                        surf->need_recreate = false;
                    }
                }

                while (slot_idx >= surf->acquire_semaphores.size())
                {
                    surf->acquire_semaphores.push_back(tempest::unwrap(_device->create_binary_semaphore()));
                }
                const auto acquire_sem = surf->acquire_semaphores[slot_idx];

                auto acquire_res = surf->render_surface->acquire_next_image(rhi::device_sync_point{
                    .semaphore = acquire_sem,
                    .value = 0,
                    .stages = rhi::pipeline_stage::attachment_output,
                });

                if (acquire_res.has_value()) [[likely]]
                {
                    surf->current_sc_image = acquire_res.value();
                    surf->current_acquire_semaphore = acquire_sem;

                    while (surf->current_sc_image->swapchain_image_index >= surf->render_semaphores.size())
                    {
                        surf->render_semaphores.push_back(tempest::unwrap(_device->create_binary_semaphore()));
                    }
                    surf->current_render_semaphore =
                        surf->render_semaphores[surf->current_sc_image->swapchain_image_index];
                }
                else
                {
                    surf->current_sc_image = nullopt;
                    if (acquire_res.error() == rhi::swapchain_error::out_of_date ||
                        acquire_res.error() == rhi::swapchain_error::suboptimal)
                    {
                        surf->need_recreate = true;
                    }
                }
            }
        }

        _frame_begun = true;
        return {};
    }

    auto renderer::prepare_frame(uint32_t width, uint32_t height, optional<rhi::texture_handle> swapchain_tex,
                                 optional<rhi::texture_view_handle> swapchain_view,
                                 optional<render_camera> camera_override, ui_render_callback ui_callback)
        -> expected<void, renderer_error>
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{_inputs.profiler, "renderer::prepare_frame"};
        if (!_frame_begun)
        {
            const auto begin_res = begin_frame(_active_surface_window);
            if (!begin_res.has_value()) [[unlikely]]
            {
                return begin_res;
            }
        }
        _frame_begun = false;

        auto effective_sc_tex = tempest::move(swapchain_tex);
        auto effective_sc_view = tempest::move(swapchain_view);

        if (!effective_sc_tex.has_value() && _active_surface_window.is_valid())
        {
            const auto* surf = _find_surface(_active_surface_window);
            if ((surf != nullptr) && surf->current_sc_image.has_value())
            {
                effective_sc_tex = surf->current_sc_image->texture;
                effective_sc_view = surf->current_sc_image->view;
            }
        }

        _graph.set_surface_size(width, height);

        // Automatically load any missing mesh/material/texture assets needed by tracked renderables
        _ensure_assets_loaded();

        // Automatically update draw commands and instance buffer if renderables changed
        if (_renderables_dirty_count > 0 && _inputs.entity_registry != nullptr)
        {
            _update_renderable_commands();
        }

        // Automatically update dynamic object transforms from entity registry
        if ((_inputs.entity_registry != nullptr) && !_active_renderables.empty())
        {
            auto objects = vector<object_payload>{};
            objects.reserve(_active_renderables.size());

            for (const auto entity : _active_renderables)
            {
                auto mesh_id = guid{};
                auto mat_id = guid{};

                if (const auto* mesh_comp = _inputs.entity_registry->try_get<core::mesh_component>(entity))
                {
                    mesh_id = mesh_comp->mesh_id;
                    if (const auto* material_comp = _inputs.entity_registry->try_get<core::material_component>(entity))
                    {
                        mat_id = material_comp->material_id;
                    }
                }
                else
                {
                    continue;
                }

                const auto* transform_comp = _inputs.entity_registry->try_get<ecs::transform_component>(entity);
                if (transform_comp == nullptr)
                {
                    continue;
                }

                const auto mesh_gpu_addr = _pool.get_mesh_address(mesh_id).value_or(0ULL);
                const auto mat_gpu_addr = _pool.get_material_address(mat_id).value_or(0ULL);

                const auto model_mat = compute_world_matrix(*_inputs.entity_registry, entity);
                const auto inv_model = math::inverse(model_mat);
                const auto inv_trans = math::transpose(inv_model);

                auto payload = object_payload{
                    .model = model_mat,
                    .inv_transpose_model = inv_trans,
                    .mesh_gpu_address = mesh_gpu_addr,
                    .material_gpu_address = mat_gpu_addr,
                    .parent_gpu_address = 0,
                    .self_id = static_cast<uint32_t>(entity),
                    .padding = 0,
                };

                objects.push_back(payload);
            }

            [[maybe_unused]] const auto write_obj_res = _pool.write_objects(objects);
        }

        // Automatically update dynamic lights from entity registry
        if (_point_light_entities.empty() && !_lights_reconciled && _inputs.entity_registry != nullptr)
        {
            auto has_point_lights = false;
            _inputs.entity_registry->each(
                [&has_point_lights](const ecs::self_component&, const point_light_component&) {
                    has_point_lights = true;
                });
            if (has_point_lights)
            {
                _init_lights_from_registry();
            }
            _lights_reconciled = true;
        }

        auto needs_light_update = (_lights_dirty_count > 0);
        if (!needs_light_update && _inputs.entity_registry != nullptr && !_point_light_entities.empty())
        {
            if (_cached_lights.size() != _point_light_entities.size())
            {
                needs_light_update = true;
                _lights_dirty_count = _cfg.pool_config.frames_in_flight;
            }
            else
            {
                for (auto i = size_t{0}; i < _point_light_entities.size(); ++i)
                {
                    const auto entity = _point_light_entities[i];
                    if (_inputs.entity_registry->try_get<ecs::transform_component>(entity) != nullptr)
                    {
                        const auto world_mat = compute_world_matrix(*_inputs.entity_registry, entity);
                        const auto world_pos = math::vec3<float>{world_mat[3][0], world_mat[3][1], world_mat[3][2]};
                        if (world_pos.x != _cached_lights[i].position_falloff.x ||
                            world_pos.y != _cached_lights[i].position_falloff.y ||
                            world_pos.z != _cached_lights[i].position_falloff.z)
                        {
                            needs_light_update = true;
                            _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                            break;
                        }
                    }
                    else if (_cached_lights[i].position_falloff.x != 0.0F ||
                             _cached_lights[i].position_falloff.y != 0.0F ||
                             _cached_lights[i].position_falloff.z != 0.0F)
                    {
                        needs_light_update = true;
                        _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                        break;
                    }

                    const auto* const pl = _inputs.entity_registry->try_get<point_light_component>(entity);
                    if (pl != nullptr)
                    {
                        if (pl->color.x != _cached_lights[i].color_intensity.x ||
                            pl->color.y != _cached_lights[i].color_intensity.y ||
                            pl->color.z != _cached_lights[i].color_intensity.z ||
                            pl->intensity != _cached_lights[i].color_intensity.w ||
                            pl->range != _cached_lights[i].position_falloff.w)
                        {
                            needs_light_update = true;
                            _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                            break;
                        }
                    }
                }
            }
        }

        if (needs_light_update && _inputs.entity_registry != nullptr)
        {
            _cached_lights.clear();
            _cached_lights.reserve(_point_light_entities.size());

            for (const auto entity : _point_light_entities)
            {
                const auto* const pl = _inputs.entity_registry->try_get<point_light_component>(entity);
                if (pl == nullptr)
                {
                    continue;
                }

                auto world_pos = math::vec3<float>{0.0F, 0.0F, 0.0F};
                if (_inputs.entity_registry->try_get<ecs::transform_component>(entity) != nullptr)
                {
                    const auto world_mat = compute_world_matrix(*_inputs.entity_registry, entity);
                    world_pos = math::vec3<float>{world_mat[3][0], world_mat[3][1], world_mat[3][2]};
                }

                auto payload = light_payload{
                    .color_intensity = {pl->color.x, pl->color.y, pl->color.z, pl->intensity},
                    .position_falloff = {world_pos.x, world_pos.y, world_pos.z, pl->range},
                    .direction_angle = {0.0F, -1.0F, 0.0F, 0.0F},
                    .type = 1,
                    .enabled = 1,
                    .padding = {0, 0},
                };
                _cached_lights.push_back(payload);
            }

            [[maybe_unused]] const auto write_lights_res = _pool.write_lights(_cached_lights);
            --_lights_dirty_count;
        }

        // Update Scene Globals
        const auto current_cam_entity =
            (!camera_override.has_value() && _camera_system != nullptr) ? _camera_system->get_active_camera_entity()
                                                                        : optional<ecs::entity>{nullopt};
        const auto used_override = camera_override.has_value();
        const auto size_changed = (width != _last_render_width || height != _last_render_height);
        const auto camera_switched = (used_override != _prev_used_camera_override) ||
                                     (!used_override && current_cam_entity != _prev_camera_entity);

        if (size_changed || camera_switched)
        {
            invalidate_temporal_history();
        }

        auto scene = scene_constants{
            .projection = math::mat4<float>{1.0F},
            .inv_projection = math::mat4<float>{1.0F},
            .view = math::mat4<float>{1.0F},
            .inv_view = math::mat4<float>{1.0F},
            .prev_view_proj = math::mat4<float>{1.0F},
            .camera_position = {0.0F, 0.0F, 0.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };

        auto near_plane = 0.1F;
        auto active_cam_opt =
            camera_override.has_value()
                ? camera_override
                : ((_camera_system != nullptr) ? _camera_system->get_active_camera() : tempest::nullopt);

        if (active_cam_opt.has_value())
        {
            const auto& cam = *active_cam_opt;
            scene.view = cam.view;
            scene.inv_view = cam.inv_view;
            scene.projection = cam.proj;
            scene.inv_projection = cam.inv_proj;
            scene.camera_position = cam.eye_position;
        }

        const auto had_prev_camera = _has_prev_camera;
        const auto current_view_proj = scene.projection * scene.view;
        scene.prev_view_proj = had_prev_camera ? _prev_view_proj : current_view_proj;

        // Commit camera history for the next frame
        _prev_view_proj = current_view_proj;
        _has_prev_camera = true;
        _prev_camera_entity = current_cam_entity;
        _prev_used_camera_override = used_override;
        _last_render_width = width;
        _last_render_height = height;

        if (camera_override.has_value() && camera_override->proj[3][2] > 0.0F)
        {
            near_plane = camera_override->proj[3][2];
        }
        else if (!camera_override.has_value() && (_camera_system != nullptr) && (_inputs.entity_registry != nullptr))
        {
            auto cam_ent_opt = _camera_system->get_active_camera_entity();
            if (cam_ent_opt.has_value())
            {
                if (const auto* c = _inputs.entity_registry->try_get<camera_component>(*cam_ent_opt))
                {
                    near_plane = c->near_plane;
                }
            }
        }

        const auto far_plane = _cfg.cluster_far_plane;
        const auto valid_near = near_plane > 0.0F ? near_plane : 0.1F;
        const auto log_far_near = math::log(far_plane / valid_near);

        const auto grid_dims = compute_cluster_grid_dimensions(width, height);
        const auto total_clusters = grid_dims.x * grid_dims.y * grid_dims.z;
        const auto words_per_cluster = (static_cast<uint32_t>(_cached_lights.size()) + 31U) / 32U;

        scene.lights_address = _pool.get_lights_buffer_address();
        scene.light_bitmask_address = 0;
        scene.light_count = static_cast<uint32_t>(_cached_lights.size());
        scene.words_per_cluster = words_per_cluster;
        scene.cluster_counts_tile_size = grid_dims;
        scene.cluster_depth_params = {valid_near, far_plane, log_far_near, 0.0F};

        // Query directional sun light
        if (_inputs.entity_registry != nullptr)
        {
            _inputs.entity_registry->each([&scene]([[maybe_unused]] const ecs::self_component& self,
                                                   const directional_light_component& dl,
                                                   const ecs::transform_component& tx) -> void {
                const auto rot = math::quat(tx.rotation());
                const auto forward = math::extract_forward(rot);
                scene.sun_direction = {forward.x, forward.y, forward.z, 0.0F};
                scene.sun_color_intensity = {dl.color.x, dl.color.y, dl.color.z, dl.intensity};
            });
        }

        auto active_ssil_settings = optional<ssil_settings>{nullopt};
        visit(visitor_set{
                  [&](const ssil_settings& settings) -> void { active_ssil_settings = settings; },
                  [](const auto&) -> void {},
              },
              _cfg.ssil_settings);

        const auto gtao_enabled = visit(
            visitor_set{
                [](const gtao_settings&) -> bool { return true; },
                [](const auto&) -> bool { return false; },
            },
            _cfg.ao_settings);

        auto hdr_mip_levels = 1U;
        auto linear_depth_mip_levels = 1U;
        if (active_ssil_settings.has_value() && _device != nullptr)
        {
            const auto max_dim = tempest::max(width, height);
            hdr_mip_levels = static_cast<uint32_t>(math::floor(math::log2(static_cast<float>(max_dim)))) + 1U;
            linear_depth_mip_levels = tempest::min(max_linear_depth_mips, hdr_mip_levels);

            if (_hdr_color_temporal == nullptr || _hdr_temporal_width != width || _hdr_temporal_height != height)
            {
                _retire_hdr_temporal();
                const auto hdr_temporal_desc = render_graph::temporal_texture_desc{
                    .desc =
                        render_graph::rg_texture_desc{
                            .size = render_graph::rg_texture_size::absolute(width, height),
                            .format = _cfg.hdr_color_format,
                            .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled |
                                     rhi::texture_usage::storage,
                            .mip_levels = hdr_mip_levels,
                            .array_layers = 1,
                            .name = "HDRColorTemporalTarget",
                        },
                    .history_count = 1,
                };
                const auto min_slots = tempest::max(2U, _frames_in_flight + 1U);
                _hdr_color_temporal = tempest::unwrap(
                    render_graph::temporal_texture::create(*_device, hdr_temporal_desc, width, height, min_slots));
                _hdr_temporal_width = width;
                _hdr_temporal_height = height;
            }

            if (_linear_depth_temporal == nullptr || _linear_depth_temporal_width != width ||
                _linear_depth_temporal_height != height)
            {
                _retire_linear_depth_temporal();
                const auto linear_depth_temporal_desc = render_graph::temporal_texture_desc{
                    .desc =
                        render_graph::rg_texture_desc{
                            .size = render_graph::rg_texture_size::absolute(width, height),
                            .format = rhi::data_format::r32_float,
                            .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage,
                            .mip_levels = linear_depth_mip_levels,
                            .array_layers = 1,
                            .name = "LinearDepthTemporalTarget",
                        },
                    .history_count = 1,
                };
                const auto min_slots = tempest::max(2U, _frames_in_flight + 1U);
                _linear_depth_temporal = tempest::unwrap(render_graph::temporal_texture::create(
                    *_device, linear_depth_temporal_desc, width, height, min_slots));
                _linear_depth_temporal_width = width;
                _linear_depth_temporal_height = height;
            }

            const auto clamped_ssil_scale = tempest::clamp(active_ssil_settings->resolution_scale, 0.25F, 1.0F);
            const auto ssil_size =
                render_graph::rg_texture_size::surface_relative(clamped_ssil_scale, clamped_ssil_scale)
                    .evaluate(width, height);
            const auto ssil_width = ssil_size.width;
            const auto ssil_height = ssil_size.height;
            if (_ssil_temporal == nullptr || _ssil_temporal_width != ssil_width ||
                _ssil_temporal_height != ssil_height)
            {
                _retire_ssil_temporal();
                const auto ssil_temporal_desc = render_graph::temporal_texture_desc{
                    .desc =
                        render_graph::rg_texture_desc{
                            .size = render_graph::rg_texture_size::absolute(ssil_width, ssil_height),
                            .format = rhi::data_format::rgba16_float,
                            .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                            .mip_levels = 1,
                            .array_layers = 1,
                            .name = "SsilTemporalTarget",
                        },
                    .history_count = 1,
                };
                const auto min_slots = tempest::max(2U, _frames_in_flight + 1U);
                _ssil_temporal = tempest::unwrap(render_graph::temporal_texture::create(
                    *_device, ssil_temporal_desc, ssil_width, ssil_height, min_slots));
                _ssil_temporal_width = ssil_width;
                _ssil_temporal_height = ssil_height;
                _ssil_temporal_scale = clamped_ssil_scale;
            }

            if (active_ssil_settings.has_value())
            {
                scene.indirect_lighting_flags |= scene_constants::indirect_flag_ssil_enabled;
            }
            if (_hdr_color_temporal->is_allocated() && _hdr_color_temporal->is_history_valid(1) && had_prev_camera)
            {
                scene.indirect_lighting_flags |= scene_constants::indirect_flag_prev_hdr_valid;
            }
        }
        else
        {
            if (_hdr_color_temporal != nullptr)
            {
                _retire_hdr_temporal();
            }
            if (_linear_depth_temporal != nullptr)
            {
                _retire_linear_depth_temporal();
            }
            if (_ssil_temporal != nullptr)
            {
                _retire_ssil_temporal();
            }
        }

        scene.shadow_comparison_sampler_index =
            static_cast<int32_t>(_pool.get_shadow_comparison_sampler_descriptor().index);
        [[maybe_unused]] const auto write_scene_res = _pool.write_scene_constants(scene);

        // Create Transient Render Targets
        const auto device_max_dim =
            (_device != nullptr) ? _device->get_device_desc().limits.max_image_dimension_2d : 8192U;
        const auto max_image_dim = tempest::min(device_max_dim, _cfg.max_shadow_atlas_dimension);
        const auto dir_shadow_plan =
            calculate_directional_shadow_atlas_dimensions(_inputs.entity_registry, max_image_dim, _log);
        _directional_shadow_allocator.reset(dir_shadow_plan.atlas_size.x, dir_shadow_plan.atlas_size.y, 4);
        if (_device != nullptr && dir_shadow_plan.atlas_size.x > 0 && dir_shadow_plan.atlas_size.y > 0)
        {
            if (_directional_shadow_atlas_texture.handle == 0 ||
                _directional_shadow_atlas_width != dir_shadow_plan.atlas_size.x ||
                _directional_shadow_atlas_height != dir_shadow_plan.atlas_size.y)
            {
                if (_directional_shadow_atlas_texture.handle != 0)
                {
                    auto res = render_graph::temporal_resources{};
                    res.textures.push_back(_directional_shadow_atlas_texture);
                    res.views.push_back(_directional_shadow_atlas_view);
                    res.sampled_descriptors.push_back(_directional_shadow_atlas_descriptor);
                    enqueue_texture_retirement(tempest::move(res));
                    _directional_shadow_atlas_texture = {};
                    _directional_shadow_atlas_view = {};
                    _directional_shadow_atlas_descriptor = {};
                }

                const auto req_desc = rhi::texture_desc{
                    .width = dir_shadow_plan.atlas_size.x,
                    .height = dir_shadow_plan.atlas_size.y,
                    .depth = 1,
                    .mip_levels = 1,
                    .array_layers = 1,
                    .format = rhi::data_format::depth32_float,
                    .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                    .name = "DirectionalShadowAtlasTarget",
                };

                _directional_shadow_atlas_texture = tempest::unwrap(_device->create_texture(req_desc));
                _directional_shadow_atlas_view = tempest::unwrap(
                    _device->create_texture_view(_directional_shadow_atlas_texture, rhi::texture_view_desc{
                                                                                        .override_format = nullopt,
                                                                                        .base_mip_level = 0,
                                                                                        .mip_level_count = 1,
                                                                                        .base_array_layer = 0,
                                                                                        .array_layer_count = 1,
                                                                                    }));
                _directional_shadow_atlas_descriptor =
                    tempest::unwrap(_device->allocate_descriptor(rhi::descriptor_type::sampled_image));
                _device->write_sampled_image_descriptor(_directional_shadow_atlas_descriptor,
                                                        _directional_shadow_atlas_view, rhi::image_layout::general);
                _directional_shadow_atlas_width = dir_shadow_plan.atlas_size.x;
                _directional_shadow_atlas_height = dir_shadow_plan.atlas_size.y;
            }

            const auto atlas_desc = render_graph::rg_texture_desc{
                .size =
                    render_graph::rg_texture_size::absolute(dir_shadow_plan.atlas_size.x, dir_shadow_plan.atlas_size.y),
                .format = rhi::data_format::depth32_float,
                .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                .mip_levels = 1,
                .array_layers = 1,
                .name = "DirectionalShadowAtlasTarget",
            };

            _directional_shadow_atlas_target =
                _graph.import_texture(_directional_shadow_atlas_texture, _directional_shadow_atlas_view,
                                      rhi::image_layout::undefined, _directional_shadow_atlas_descriptor, atlas_desc);
        }
        else
        {
            if (_device != nullptr && _directional_shadow_atlas_texture.handle != 0)
            {
                auto res = render_graph::temporal_resources{};
                res.textures.push_back(_directional_shadow_atlas_texture);
                res.views.push_back(_directional_shadow_atlas_view);
                res.sampled_descriptors.push_back(_directional_shadow_atlas_descriptor);
                enqueue_texture_retirement(tempest::move(res));
                _directional_shadow_atlas_texture = {};
                _directional_shadow_atlas_view = {};
                _directional_shadow_atlas_descriptor = {};
                _directional_shadow_atlas_width = 0;
                _directional_shadow_atlas_height = 0;
            }

            _directional_shadow_atlas_target = _graph.create_texture(render_graph::rg_texture_desc{
                .size =
                    render_graph::rg_texture_size::absolute(dir_shadow_plan.atlas_size.x, dir_shadow_plan.atlas_size.y),
                .format = rhi::data_format::depth32_float,
                .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                .mip_levels = 1,
                .array_layers = 1,
                .name = "DirectionalShadowAtlasTarget",
            });
        }

        const auto punctual_atlas_dim = max_image_dim > 0 ? tempest::min(max_image_dim, 4096U) : 4096U;
        _punctual_shadow_allocator.reset(punctual_atlas_dim, punctual_atlas_dim, 4);
        _punctual_shadow_atlas_target = _graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(punctual_atlas_dim, punctual_atlas_dim),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "PunctualShadowAtlasTarget",
        });

        if (_hdr_color_temporal != nullptr && _hdr_color_temporal->is_allocated())
        {
            const auto hdr_desc = _hdr_color_temporal->get_desc().desc;
            const auto write_h = tempest::unwrap(_hdr_color_temporal->get_write_texture());
            const auto write_v = tempest::unwrap(_hdr_color_temporal->get_write_view());
            const auto write_att_v = tempest::unwrap(_hdr_color_temporal->get_write_attachment_view());
            const auto write_desc = tempest::unwrap(_hdr_color_temporal->get_write_sampled_descriptor());

            _hdr_color_target = _graph.import_texture(write_h, write_v, rhi::image_layout::undefined,
                                                      write_desc, hdr_desc, write_att_v);
            _graph.track_temporal_resource(_hdr_color_temporal.get());

            if (_hdr_color_temporal->is_history_valid(1) && had_prev_camera)
            {
                const auto hist_h = tempest::unwrap(_hdr_color_temporal->get_history_texture(1));
                const auto hist_v = tempest::unwrap(_hdr_color_temporal->get_history_view(1));
                const auto hist_desc = tempest::unwrap(_hdr_color_temporal->get_history_sampled_descriptor(1));
                _prev_hdr_color_target = _graph.import_texture(hist_h, hist_v, rhi::image_layout::general,
                                                               hist_desc, hdr_desc);
            }
            else
            {
                _prev_hdr_color_target = {};
            }
        }
        else
        {
            _hdr_color_target = _graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = _cfg.hdr_color_format,
                .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                .mip_levels = 1,
                .array_layers = 1,
                .name = "HDRColorTarget",
            });
            _prev_hdr_color_target = {};
        }

        _depth_target = _graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
            .format = _cfg.depth_format,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        if (_linear_depth_temporal != nullptr && _linear_depth_temporal->is_allocated())
        {
            const auto lin_desc = _linear_depth_temporal->get_desc().desc;
            const auto write_h = tempest::unwrap(_linear_depth_temporal->get_write_texture());
            const auto write_v = tempest::unwrap(_linear_depth_temporal->get_write_view());
            const auto write_desc = tempest::unwrap(_linear_depth_temporal->get_write_sampled_descriptor());

            _linear_depth_target = _graph.import_texture(write_h, write_v, rhi::image_layout::undefined,
                                                         write_desc, lin_desc);
            _graph.track_temporal_resource(_linear_depth_temporal.get());

            if (_linear_depth_temporal->is_history_valid(1) && had_prev_camera)
            {
                const auto hist_h = tempest::unwrap(_linear_depth_temporal->get_history_texture(1));
                const auto hist_v = tempest::unwrap(_linear_depth_temporal->get_history_view(1));
                const auto hist_desc = tempest::unwrap(_linear_depth_temporal->get_history_sampled_descriptor(1));
                _prev_linear_depth_target = _graph.import_texture(hist_h, hist_v, rhi::image_layout::general,
                                                                  hist_desc, lin_desc);
            }
            else
            {
                _prev_linear_depth_target = {};
            }
        }
        else if (gtao_enabled)
        {
            const auto max_dim = tempest::max(width, height);
            const auto max_possible_mips =
                static_cast<uint32_t>(math::floor(math::log2(static_cast<float>(max_dim)))) + 1U;
            const auto transient_lin_mips = tempest::min(max_linear_depth_mips, max_possible_mips);

            _linear_depth_target = _graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = rhi::data_format::r32_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage,
                .mip_levels = transient_lin_mips,
                .array_layers = 1,
                .name = "LinearDepthTarget",
            });
            _prev_linear_depth_target = {};
        }
        else
        {
            _linear_depth_target = {};
            _prev_linear_depth_target = {};
        }

        if (_ssil_temporal != nullptr && _ssil_temporal->is_allocated())
        {
            const auto ssil_desc = _ssil_temporal->get_desc().desc;
            const auto write_h = tempest::unwrap(_ssil_temporal->get_write_texture());
            const auto write_v = tempest::unwrap(_ssil_temporal->get_write_view());
            const auto write_att_v = tempest::unwrap(_ssil_temporal->get_write_attachment_view());
            const auto write_desc = tempest::unwrap(_ssil_temporal->get_write_sampled_descriptor());

            _ssil_target = _graph.import_texture(write_h, write_v, rhi::image_layout::undefined,
                                                 write_desc, ssil_desc, write_att_v);
            _graph.track_temporal_resource(_ssil_temporal.get());

            if (_ssil_temporal->is_history_valid(1) && had_prev_camera)
            {
                const auto hist_h = tempest::unwrap(_ssil_temporal->get_history_texture(1));
                const auto hist_v = tempest::unwrap(_ssil_temporal->get_history_view(1));
                const auto hist_desc = tempest::unwrap(_ssil_temporal->get_history_sampled_descriptor(1));
                _prev_ssil_target = _graph.import_texture(hist_h, hist_v, rhi::image_layout::general,
                                                          hist_desc, ssil_desc);
            }
            else
            {
                _prev_ssil_target = {};
            }
        }
        else
        {
            _ssil_target = {};
            _prev_ssil_target = {};
        }

        _moments_target = _graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MBOITMomentsTarget",
        });

        _zeroth_moment_target = _graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "MBOITZerothMomentTarget",
        });

        _transparency_accum_target = _graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TransparencyAccumTarget",
        });

        if (!ui_callback && effective_sc_tex.has_value() && effective_sc_view.has_value())
        {
            _tonemapped_color_target =
                _graph.import_texture(*effective_sc_tex, *effective_sc_view, rhi::image_layout::undefined);
        }
        else
        {
            _tonemapped_color_target = _graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = _cfg.tonemapped_color_format,
                .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled |
                         rhi::texture_usage::transfer_src,
                .mip_levels = 1,
                .array_layers = 1,
                .name = "TonemappedColorTarget",
            });
        }

        _cluster_bounds_target = _graph.create_buffer(render_graph::rg_buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .usage =
                rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address | rhi::buffer_usage::transfer_src,
            .name = "ClusterBoundsBuffer",
        });

        const auto bitmask_buffer_size = tempest::max(1U, total_clusters * words_per_cluster) * sizeof(uint32_t);
        _light_bitmask_target = _graph.create_buffer(render_graph::rg_buffer_desc{
            .size = bitmask_buffer_size,
            .usage =
                rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address | rhi::buffer_usage::transfer_src,
            .name = "LightBitmaskBuffer",
        });

        // Build DAG Passes
        [[maybe_unused]] const auto& upload_pass_data = tempest::unwrap(add_frame_upload_pass(_graph, _pool));

        // Clustered Lighting Passes
        const auto active_cam = render_camera{
            .proj = scene.projection,
            .inv_proj = scene.inv_projection,
            .view = scene.view,
            .inv_view = scene.inv_view,
            .eye_position = scene.camera_position,
        };
        const auto gfx_stats = _pipeline_statistics & ~rhi::pipeline_statistic_flags::compute_shader_invocations;
        const auto cs_stats = _pipeline_statistics & rhi::pipeline_statistic_flags::compute_shader_invocations;

        const auto cluster_res =
            add_light_clustering_pass(_graph, _pool, _shaders, _cluster_bounds_target, active_cam, width, height,
                                      valid_near, far_plane, grid_dims.x, grid_dims.y, grid_dims.z, cs_stats);
        if (!cluster_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& cluster_data = *cluster_res;

        auto lights_buf = _graph.import_buffer(_pool.get_lights_buffer());
        const auto culling_res =
            add_light_culling_pass(_graph, _pool, _shaders, cluster_data.cluster_bounds_buffer, lights_buf,
                                   cluster_data.create_info, scene.light_count, _light_bitmask_target, cs_stats);
        if (!culling_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& culling_data = *culling_res;

        if (_inputs.entity_registry != nullptr)
        {
            auto shadow_pass_res = add_shadow_pass(shadow_pass_params{
                .graph = _graph,
                .pool = _pool,
                .shaders = _shaders,
                .shadow_atlas = _directional_shadow_atlas_target,
                .allocator = _directional_shadow_allocator,
                .registry = *_inputs.entity_registry,
                .camera_sys = _camera_system,
                .camera_override = camera_override,
                .opaque_draw_count = _opaque_draw_count,
                .opaque_draw_offset = _opaque_draw_offset,
                .alpha_masked_draw_count = _alpha_masked_draw_count,
                .alpha_masked_draw_offset = _alpha_masked_draw_offset,
                .pipeline_statistics = gfx_stats,
            });

            if (shadow_pass_res.has_value())
            {
                auto& shadow_res = *shadow_pass_res;
                shadow_res.shadow_data.debug_mode = static_cast<uint32_t>(_shadow_debug_mode);

                if (dir_shadow_plan.atlas_size.x > 0 && dir_shadow_plan.atlas_size.y > 0)
                {
                    shadow_res.shadow_data.atlas_texel_size = {
                        1.0F / static_cast<float>(dir_shadow_plan.atlas_size.x),
                        1.0F / static_cast<float>(dir_shadow_plan.atlas_size.y),
                    };
                }

                [[maybe_unused]] const auto shadow_write_res =
                    _pool.write_directional_shadow_data(shadow_res.shadow_data);
                _directional_shadow_atlas_target = shadow_res.shadow_atlas;
            }
        }

        const auto shadow_read_target = _directional_shadow_atlas_target;
        const auto shadow_data_address = _pool.get_directional_shadow_address(0);

        const auto depth_res =
            add_depth_prepass(_graph, _pool, _shaders, _depth_target, _opaque_draw_count, _opaque_draw_offset,
                              _alpha_masked_draw_count, _alpha_masked_draw_offset, _cfg.depth_format, gfx_stats);
        if (!depth_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& depth_data = *depth_res;

        if (gtao_enabled || active_ssil_settings.has_value())
        {
            const auto* temporal_ptr =
                (_linear_depth_temporal != nullptr && _linear_depth_temporal->is_allocated())
                    ? _linear_depth_temporal.get()
                    : nullptr;
            const auto linear_depth_res = add_linear_depth_pass(
                _graph, _pool, _shaders, depth_data.depth_texture, _linear_depth_target, temporal_ptr, cs_stats);
            if (!linear_depth_res.has_value()) [[unlikely]]
            {
                return unexpected(renderer_error::device_not_initialized);
            }
            _linear_depth_target = linear_depth_res->linear_depth;
        }

        // Handle Ambient Occlusion & Near-Field SSIL
        auto ssil_pass_params = gtao_ssil_params{};
        if (active_ssil_settings.has_value())
        {
            ssil_pass_params = gtao_ssil_params{
                .enabled = true,
                .resolution_scale = active_ssil_settings->resolution_scale,
                .indirect_intensity = active_ssil_settings->indirect_intensity,
                .max_luminance = active_ssil_settings->max_luminance,
                .edge_fade_margin = active_ssil_settings->edge_fade_margin,
                .disocclusion_depth_tolerance = active_ssil_settings->disocclusion_depth_tolerance,
                .frame_index = static_cast<uint32_t>(_frame_index),
                .prev_hdr_tex = _prev_hdr_color_target,
                .prev_linear_depth_tex = _prev_linear_depth_target,
            };
        }

        if (gtao_enabled || ssil_pass_params.enabled)
        {
            auto active_ao_settings = low_gtao_settings;
            visit(visitor_set{
                      [&](const gtao_settings& settings) -> void { active_ao_settings = settings; },
                      [](const auto&) -> void {},
                  },
                  _cfg.ao_settings);

            const auto effective_slices = ssil_pass_params.enabled
                                              ? tempest::max(active_ao_settings.slice_count, 3U)
                                              : active_ao_settings.slice_count;
            const auto effective_steps = ssil_pass_params.enabled
                                             ? tempest::max(active_ao_settings.steps_per_slice, 6U)
                                             : active_ao_settings.steps_per_slice;

            const auto gtao_raw_res = add_gtao_pass(
                _graph, _pool, _shaders, _linear_depth_target, effective_slices, effective_steps,
                active_ao_settings.radius, active_ao_settings.thickness, active_ao_settings.power, ssil_pass_params,
                gfx_stats);
            if (!gtao_raw_res.has_value()) [[unlikely]]
            {
                return unexpected(renderer_error::device_not_initialized);
            }
            const auto& gtao_raw = *gtao_raw_res;

            const auto blur_scale = ssil_pass_params.enabled ? ssil_pass_params.resolution_scale : 1.0F;
            const auto gtao_blurred_res = add_gtao_blur_pass(
                _graph, _pool, _shaders, gtao_raw.gtao_raw, _linear_depth_target,
                active_ao_settings.depth_discontinuity_threshold, ssil_pass_params.enabled, blur_scale, gfx_stats);
            if (!gtao_blurred_res.has_value()) [[unlikely]]
            {
                return unexpected(renderer_error::device_not_initialized);
            }
            const auto& gtao_blurred = *gtao_blurred_res;

            auto upsample_input_tex = gtao_blurred.gtao_blurred;
            if (ssil_pass_params.enabled && _ssil_target.is_valid())
            {
                const auto ssil_temporal_res = add_ssil_temporal_pass(
                    _graph, _pool, _shaders, gtao_blurred.gtao_blurred, _prev_ssil_target, _ssil_target,
                    _linear_depth_target, _prev_linear_depth_target, ssil_pass_params.resolution_scale,
                    default_ssil_temporal_blend_alpha, ssil_pass_params.disocclusion_depth_tolerance, gfx_stats);
                if (!ssil_temporal_res.has_value()) [[unlikely]]
                {
                    return unexpected(renderer_error::device_not_initialized);
                }
                upsample_input_tex = ssil_temporal_res->ssil_accumulated;
            }

            if (ssil_pass_params.enabled && blur_scale < 1.0F)
            {
                const auto gtao_upsampled_res = add_gtao_upsample_pass(
                    _graph, _pool, _shaders, upsample_input_tex, _linear_depth_target,
                    active_ao_settings.depth_discontinuity_threshold, gfx_stats);
                if (!gtao_upsampled_res.has_value()) [[unlikely]]
                {
                    return unexpected(renderer_error::device_not_initialized);
                }
                _ao_target = gtao_upsampled_res->gtao_upsampled;
            }
            else
            {
                _ao_target = upsample_input_tex;
            }
        }
        else
        {
            _ao_target = {}; // Force AO off if neither GTAO nor SSIL is enabled
        }

        const auto skybox_res =
            add_skybox_pass(_graph, _pool, _shaders, _hdr_color_target, -1, _cfg.hdr_color_format, gfx_stats);
        if (!skybox_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& skybox_data = *skybox_res;
        const auto pbr_opaque_res = add_pbr_opaque_pass(_graph, _pool, _shaders,
                                                        {
                                                            .hdr_color_tex = skybox_data.hdr_color,
                                                            .depth_tex = depth_data.depth_texture,
                                                            .shadow_atlas = shadow_read_target,
                                                            .ao_texture = _ao_target,
                                                            .light_bitmask_buf = culling_data.light_bitmask_buffer,
                                                            .draw_count = _opaque_draw_count,
                                                            .draw_offset = _opaque_draw_offset,
                                                            .directional_shadow_address = shadow_data_address,
                                                        },
                                                        _cfg.hdr_color_format, _cfg.depth_format, gfx_stats);
        if (!pbr_opaque_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& pbr_opaque_data = *pbr_opaque_res;
        const auto pbr_masked_res = add_pbr_masked_pass(_graph, _pool, _shaders,
                                                        {
                                                            .hdr_color_tex = pbr_opaque_data.hdr_color,
                                                            .depth_tex = depth_data.depth_texture,
                                                            .shadow_atlas = shadow_read_target,
                                                            .ao_texture = _ao_target,
                                                            .light_bitmask_buf = culling_data.light_bitmask_buffer,
                                                            .draw_count = _alpha_masked_draw_count,
                                                            .draw_offset = _alpha_masked_draw_offset,
                                                            .directional_shadow_address = shadow_data_address,
                                                        },
                                                        _cfg.hdr_color_format, _cfg.depth_format, gfx_stats);
        if (!pbr_masked_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& pbr_masked_data = *pbr_masked_res;

        const auto clear_res =
            add_transparency_clear_pass(_graph, _shaders, _moments_target, _zeroth_moment_target, width, height);
        if (!clear_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& clear_data = *clear_res;
        const auto gather_res =
            add_transparency_gather_pass(_graph, _pool, _shaders,
                                         {
                                             .moments_texture = clear_data.moments_texture,
                                             .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                             .depth_texture = depth_data.depth_texture,
                                             .shadow_atlas = shadow_read_target,
                                             .ao_texture = _ao_target,
                                             .light_bitmask_buf = culling_data.light_bitmask_buffer,
                                             .draw_count = _transparent_draw_count,
                                             .draw_offset = _transparent_draw_offset,
                                         },
                                         _cfg.depth_format, gfx_stats);
        if (!gather_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& gather_data = *gather_res;
        const auto resolve_res =
            add_transparency_resolve_pass(_graph, _pool, _shaders,
                                          {
                                              .accum_texture = _transparency_accum_target,
                                              .moments_texture = gather_data.moments_texture,
                                              .zeroth_moment_texture = gather_data.zeroth_moment_texture,
                                              .depth_texture = depth_data.depth_texture,
                                              .shadow_atlas = shadow_read_target,
                                              .ao_texture = _ao_target,
                                              .light_bitmask_buffer = culling_data.light_bitmask_buffer,
                                              .draw_count = _transparent_draw_count,
                                              .draw_offset = _transparent_draw_offset,
                                              .directional_shadow_address = shadow_data_address,
                                          },
                                          rhi::data_format::rgba16_float, _cfg.depth_format, gfx_stats);
        if (!resolve_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& resolve_data = *resolve_res;
        const auto blend_res =
            add_transparency_blend_pass(_graph, _pool, _shaders, pbr_masked_data.hdr_color, resolve_data.accum_texture,
                                        gather_data.zeroth_moment_texture, _cfg.hdr_color_format, gfx_stats);
        if (!blend_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        const auto& blend_data = *blend_res;

        auto tonemap_input_hdr = blend_data.hdr_color;
        if (active_ssil_settings.has_value() && _hdr_color_temporal != nullptr && _hdr_color_temporal->is_allocated())
        {
            const auto mip_res =
                add_hdr_mipmap_pass(_graph, _pool, _shaders, blend_data.hdr_color, depth_data.depth_texture,
                                    *_hdr_color_temporal, active_ssil_settings->max_luminance, cs_stats);
            if (!mip_res.has_value()) [[unlikely]]
            {
                return unexpected(renderer_error::device_not_initialized);
            }
            tonemap_input_hdr = mip_res->hdr_color;
        }

        const auto tonemap_res =
            add_tonemapping_pass(_graph, _pool, _shaders, tonemap_input_hdr, _tonemapped_color_target,
                                 _cfg.tonemapped_color_format, _cfg.tonemap, gfx_stats);
        if (!tonemap_res.has_value()) [[unlikely]]
        {
            return unexpected(renderer_error::device_not_initialized);
        }
        _tonemapped_color_target = tonemap_res->tonemapped_output;

        if (ui_callback && effective_sc_tex.has_value() && effective_sc_view.has_value())
        {
            struct ui_pass_data
            {
                render_graph::rg_texture_id tonemapped_tex;
                render_graph::rg_texture_id swapchain_target;
            };

            auto swapchain_target =
                _graph.import_texture(*effective_sc_tex, *effective_sc_view, rhi::image_layout::undefined);

            const auto* surf = _find_surface(_active_surface_window);
            auto ui_width = width;
            auto ui_height = height;
            if (!swapchain_tex.has_value() && (surf != nullptr) && surf->render_surface)
            {
                ui_width = surf->render_surface->get_width();
                ui_height = surf->render_surface->get_height();
            }

            _graph.add_graphics_pass<ui_pass_data>(
                "UIRenderPass",
                [this, swapchain_target](render_graph::pass_builder& builder, ui_pass_data& data) -> void {
                    data.tonemapped_tex = _tonemapped_color_target;
                    data.swapchain_target = swapchain_target;
                    builder.read(data.tonemapped_tex, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                 rhi::image_layout::general);
                    builder.write(data.swapchain_target, rhi::pipeline_stage::attachment_output,
                                  rhi::resource_access::write, rhi::image_layout::general);
                    builder.mark_sink();
                },
                [ui_cb = tempest::move(ui_callback), view = *effective_sc_view, ui_width, ui_height](
                    [[maybe_unused]] const ui_pass_data& data,
                    [[maybe_unused]] render_graph::pass_execution_context& ctx, rhi::command_list& cmd) -> void {
                    auto color_att = rhi::color_attachment{
                        .view = view,
                        .load_op = rhi::load_op::clear,
                        .store_op = rhi::store_op::store,
                        .clear_value = rhi::clear_color_value{.r = 0.0F, .g = 0.0F, .b = 0.0F, .a = 1.0F},
                    };
                    cmd.begin_render_pass(span<const rhi::color_attachment>{&color_att, 1}, nullopt, ui_width,
                                          ui_height);
                    ui_cb(cmd, ui_width, ui_height);
                    cmd.end_render_pass();
                });
        }
        return {};
    }

    auto renderer::render(const render_graph::frame_sync_options& sync) -> expected<void, render_graph::execution_error>
    {
        auto zone = profiler::scoped_zone{_inputs.profiler, "renderer::render"};
        if (_device == nullptr)
        {
            return unexpected(render_graph::execution_error::compile_failed);
        }

        const auto slot_idx = get_current_flight_slot();
        auto effective_sync = sync;
        effective_sync.flight_slot_index = slot_idx;
        effective_sync.frames_in_flight = _frames_in_flight;
        if (!effective_sync.frame_index.has_value())
        {
            effective_sync.frame_index = _frame_index;
        }
        if (effective_sync.profiler == nullptr)
        {
            effective_sync.profiler = _inputs.profiler;
        }

        if (_active_surface_window.is_valid())
        {
            auto* surf = _find_surface(_active_surface_window);
            if ((surf != nullptr) && surf->current_sc_image.has_value())
            {
                if (!effective_sync.wait_semaphore.has_value())
                {
                    effective_sync.wait_semaphore = surf->current_acquire_semaphore;
                    effective_sync.wait_stages = rhi::pipeline_stage::attachment_output;
                }
                if (!effective_sync.signal_semaphore.has_value())
                {
                    effective_sync.signal_semaphore = surf->current_render_semaphore;
                }
                if (!effective_sync.presented_texture.has_value())
                {
                    effective_sync.presented_texture = surf->current_sc_image->texture;
                }
            }
        }

        if (!_flight_slots.empty() && !effective_sync.timeline_semaphore.has_value())
        {
            auto& slot = _flight_slots[slot_idx];
            slot.timeline_value++;
            effective_sync.timeline_semaphore = slot.timeline_sem;
            effective_sync.timeline_value = slot.timeline_value;
        }

        const auto res = _graph.execute(*_device, effective_sync);
        if (res.has_value()) [[likely]]
        {
            _frame_index++;
            _frame_begun = false;
        }
        else if (!_flight_slots.empty())
        {
            _flight_slots[slot_idx].timeline_value--;
        }
        return res;
    }

    auto renderer::present(window_handle win) -> expected<void, rhi::swapchain_error>
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{_inputs.profiler, "renderer::present"};
        if (_device == nullptr)
        {
            return unexpected(rhi::swapchain_error::unspecified);
        }

        auto target_win = win.is_valid() ? win : _active_surface_window;
        if (!target_win.is_valid() && !_surfaces.empty())
        {
            target_win = _surfaces.front().window;
        }

        auto* surf = _find_surface(target_win);
        if ((surf == nullptr) || !surf->render_surface || !surf->current_sc_image.has_value())
        {
            return unexpected(rhi::swapchain_error::unspecified);
        }

        auto& graphics_port = _device->get_graphics_execution_port();
        auto present_res = surf->render_surface->present(graphics_port, rhi::device_sync_point{
                                                                            .semaphore = surf->current_render_semaphore,
                                                                            .value = 0,
                                                                        });

        surf->current_sc_image = nullopt;

        if (!present_res.has_value()) [[unlikely]]
        {
            if (present_res.error() == rhi::swapchain_error::out_of_date ||
                present_res.error() == rhi::swapchain_error::suboptimal)
            {
                surf->need_recreate = true;
            }
            return unexpected(present_res.error());
        }

        return {};
    }

    auto renderer::render_frame(window_handle win, optional<render_camera> camera_override,
                                ui_render_callback ui_callback, optional<uint64_t> frame_index,
                                optional<render_graph::pass_dispatcher_fn> pass_dispatcher)
        -> expected<void, render_graph::execution_error>
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{_inputs.profiler, "renderer::render_frame"};
        auto target_win = win.is_valid() ? win : _active_surface_window;
        if (!target_win.is_valid() && !_surfaces.empty())
        {
            target_win = _surfaces.front().window;
        }

        const auto begin_res = begin_frame(target_win);
        if (!begin_res.has_value()) [[unlikely]]
        {
            return unexpected(render_graph::execution_error::compile_failed);
        }

        auto* surf = _find_surface(target_win);
        if ((surf != nullptr) && surf->render_surface && !surf->current_sc_image.has_value())
        {
            // Image acquisition failed / recreate pending / minimized
            return {};
        }

        const auto use_surface_dimensions = !ui_callback && (surf != nullptr) && surf->render_surface;
        auto w = use_surface_dimensions ? surf->render_surface->get_width() : _cfg.render_width;
        auto h = use_surface_dimensions ? surf->render_surface->get_height() : _cfg.render_height;

        const auto prepare_res =
            prepare_frame(w, h, nullopt, nullopt, tempest::move(camera_override), tempest::move(ui_callback));
        if (!prepare_res.has_value()) [[unlikely]]
        {
            return unexpected(render_graph::execution_error::compile_failed);
        }

        auto sync_opts = render_graph::frame_sync_options{};
        if (frame_index.has_value())
        {
            sync_opts.frame_index = *frame_index;
        }
        if (pass_dispatcher.has_value())
        {
            sync_opts.pass_dispatcher = pass_dispatcher;
        }
        const auto render_res = render(sync_opts);
        if (!render_res.has_value()) [[unlikely]]
        {
            return render_res;
        }

        if ((surf != nullptr) && surf->render_surface)
        {
            const auto present_res = present(target_win);
            if (!present_res.has_value() && present_res.error() == rhi::swapchain_error::unspecified) [[unlikely]]
            {
                return unexpected(render_graph::execution_error::queue_submit_failed);
            }
        }

        return {};
    }

    void renderer::resize(uint32_t width, uint32_t height)
    {
        _cfg.render_width = width;
        _cfg.render_height = height;
        _graph.set_surface_size(width, height);
    }

    void renderer::_subscribe_events()
    {
        if (_events == nullptr)
        {
            return;
        }

        // Mesh Component Added
        _mesh_added_sub =
            _events->dispatcher<ecs::component_added_event<ecs::entity, core::mesh_component>>().subscribe(
                [this](const ecs::component_added_event<ecs::entity, core::mesh_component>& evt) -> void {
                    if (!_renderable_indices.contains(evt.entity))
                    {
                        const auto idx = _tracked_entities.size();
                        _renderable_indices[evt.entity] = idx;
                        _tracked_entities.push_back(evt.entity);
                        _renderables_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                });

        // Mesh Component Replaced
        _mesh_replaced_sub =
            _events->dispatcher<ecs::component_replaced_event<ecs::entity, core::mesh_component>>().subscribe(
                [this]([[maybe_unused]] const ecs::component_replaced_event<ecs::entity, core::mesh_component>& evt)
                    -> void { _renderables_dirty_count = _cfg.pool_config.frames_in_flight; });

        // Mesh Component Removed
        _mesh_removed_sub =
            _events->dispatcher<ecs::component_removed_event<ecs::entity, core::mesh_component>>().subscribe(
                [this](const ecs::component_removed_event<ecs::entity, core::mesh_component>& evt) -> void {
                    auto it = _renderable_indices.find(evt.entity);
                    if (it != _renderable_indices.end())
                    {
                        const auto remove_idx = it->second;
                        const auto last_idx = _tracked_entities.size() - 1;
                        if (remove_idx != last_idx)
                        {
                            const auto last_entity = _tracked_entities[last_idx];
                            _tracked_entities[remove_idx] = last_entity;
                            _renderable_indices[last_entity] = remove_idx;
                        }
                        _tracked_entities.pop_back();
                        _renderable_indices.erase(it);
                        _renderables_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                });

        // Material Component Added / Replaced / Removed
        _material_added_sub =
            _events->dispatcher<ecs::component_added_event<ecs::entity, core::material_component>>().subscribe(
                [this]([[maybe_unused]] const ecs::component_added_event<ecs::entity, core::material_component>& evt)
                    -> void { _renderables_dirty_count = _cfg.pool_config.frames_in_flight; });

        _material_replaced_sub =
            _events->dispatcher<ecs::component_replaced_event<ecs::entity, core::material_component>>().subscribe(
                [this]([[maybe_unused]] const ecs::component_replaced_event<ecs::entity, core::material_component>& evt)
                    -> void { _renderables_dirty_count = _cfg.pool_config.frames_in_flight; });

        _material_removed_sub =
            _events->dispatcher<ecs::component_removed_event<ecs::entity, core::material_component>>().subscribe(
                [this]([[maybe_unused]] const ecs::component_removed_event<ecs::entity, core::material_component>& evt)
                    -> void { _renderables_dirty_count = _cfg.pool_config.frames_in_flight; });

        // Point Light Added
        _point_light_added_sub =
            _events->dispatcher<ecs::component_added_event<ecs::entity, point_light_component>>().subscribe(
                [this](const ecs::component_added_event<ecs::entity, point_light_component>& evt) -> void {
                    _lights_reconciled = false;
                    if (!_point_light_indices.contains(evt.entity))
                    {
                        const auto idx = _point_light_entities.size();
                        _point_light_indices[evt.entity] = idx;
                        _point_light_entities.push_back(evt.entity);
                        _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                });

        // Point Light Replaced
        _point_light_replaced_sub =
            _events->dispatcher<ecs::component_replaced_event<ecs::entity, point_light_component>>().subscribe(
                [this](const ecs::component_replaced_event<ecs::entity, point_light_component>& evt) -> void {
                    if (_point_light_indices.contains(evt.entity))
                    {
                        _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                });

        // Point Light Removed
        _point_light_removed_sub =
            _events->dispatcher<ecs::component_removed_event<ecs::entity, point_light_component>>().subscribe(
                [this](const ecs::component_removed_event<ecs::entity, point_light_component>& evt) -> void {
                    auto it = _point_light_indices.find(evt.entity);
                    if (it != _point_light_indices.end())
                    {
                        const auto remove_idx = it->second;
                        const auto last_idx = _point_light_entities.size() - 1;
                        if (remove_idx != last_idx)
                        {
                            const auto last_entity = _point_light_entities[last_idx];
                            _point_light_entities[remove_idx] = last_entity;
                            _point_light_indices[last_entity] = remove_idx;
                        }
                        _point_light_entities.pop_back();
                        _point_light_indices.erase(it);
                        _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                });

        // Directional Light Added / Replaced / Removed
        _dir_light_added_sub =
            _events->dispatcher<ecs::component_added_event<ecs::entity, directional_light_component>>().subscribe(
                [this]([[maybe_unused]] const ecs::component_added_event<ecs::entity, directional_light_component>& evt)
                    -> void { _lights_dirty_count = _cfg.pool_config.frames_in_flight; });

        _dir_light_replaced_sub =
            _events->dispatcher<ecs::component_replaced_event<ecs::entity, directional_light_component>>().subscribe(
                [this](
                    [[maybe_unused]] const ecs::component_replaced_event<ecs::entity, directional_light_component>& evt)
                    -> void { _lights_dirty_count = _cfg.pool_config.frames_in_flight; });

        _dir_light_removed_sub =
            _events->dispatcher<ecs::component_removed_event<ecs::entity, directional_light_component>>().subscribe(
                [this](
                    [[maybe_unused]] const ecs::component_removed_event<ecs::entity, directional_light_component>& evt)
                    -> void { _lights_dirty_count = _cfg.pool_config.frames_in_flight; });

        // Transform Replaced (filter for tracked light entities or directional lights)
        _transform_replaced_sub =
            _events->dispatcher<ecs::component_replaced_event<ecs::entity, ecs::transform_component>>().subscribe(
                [this](const ecs::component_replaced_event<ecs::entity, ecs::transform_component>& evt) -> void {
                    if (_point_light_indices.contains(evt.entity))
                    {
                        _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                    else if (_inputs.entity_registry &&
                             _inputs.entity_registry->has<directional_light_component>(evt.entity))
                    {
                        _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                    }
                });

        // Entity Destroyed
        _entity_destroyed_sub = _events->dispatcher<ecs::entity_destroyed_event<ecs::entity>>().subscribe(
            [this](const ecs::entity_destroyed_event<ecs::entity>& evt) -> void {
                // Check renderables
                if (auto it = _renderable_indices.find(evt.entity); it != _renderable_indices.end())
                {
                    const auto remove_idx = it->second;
                    const auto last_idx = _tracked_entities.size() - 1;
                    if (remove_idx != last_idx)
                    {
                        const auto last_entity = _tracked_entities[last_idx];
                        _tracked_entities[remove_idx] = last_entity;
                        _renderable_indices[last_entity] = remove_idx;
                    }
                    _tracked_entities.pop_back();
                    _renderable_indices.erase(it);
                    _renderables_dirty_count = _cfg.pool_config.frames_in_flight;
                }

                // Check point lights
                if (auto it = _point_light_indices.find(evt.entity); it != _point_light_indices.end())
                {
                    const auto remove_idx = it->second;
                    const auto last_idx = _point_light_entities.size() - 1;
                    if (remove_idx != last_idx)
                    {
                        const auto last_entity = _point_light_entities[last_idx];
                        _point_light_entities[remove_idx] = last_entity;
                        _point_light_indices[last_entity] = remove_idx;
                    }
                    _point_light_entities.pop_back();
                    _point_light_indices.erase(it);
                    _lights_dirty_count = _cfg.pool_config.frames_in_flight;
                }
            });
    }

    void renderer::_unsubscribe_events()
    {
        if (_events == nullptr)
        {
            return;
        }

        if (_mesh_added_sub != event::null_subscription<ecs::component_added_event<ecs::entity, core::mesh_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_added_event<ecs::entity, core::mesh_component>>().unsubscribe(
                    _mesh_added_sub);
            _mesh_added_sub = {};
        }
        if (_mesh_replaced_sub !=
            event::null_subscription<ecs::component_replaced_event<ecs::entity, core::mesh_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_replaced_event<ecs::entity, core::mesh_component>>().unsubscribe(
                    _mesh_replaced_sub);
            _mesh_replaced_sub = {};
        }
        if (_mesh_removed_sub !=
            event::null_subscription<ecs::component_removed_event<ecs::entity, core::mesh_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_removed_event<ecs::entity, core::mesh_component>>().unsubscribe(
                    _mesh_removed_sub);
            _mesh_removed_sub = {};
        }
        if (_material_added_sub !=
            event::null_subscription<ecs::component_added_event<ecs::entity, core::material_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_added_event<ecs::entity, core::material_component>>().unsubscribe(
                    _material_added_sub);
            _material_added_sub = {};
        }
        if (_material_replaced_sub !=
            event::null_subscription<ecs::component_replaced_event<ecs::entity, core::material_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_replaced_event<ecs::entity, core::material_component>>().unsubscribe(
                    _material_replaced_sub);
            _material_replaced_sub = {};
        }
        if (_material_removed_sub !=
            event::null_subscription<ecs::component_removed_event<ecs::entity, core::material_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_removed_event<ecs::entity, core::material_component>>().unsubscribe(
                    _material_removed_sub);
            _material_removed_sub = {};
        }
        if (_point_light_added_sub !=
            event::null_subscription<ecs::component_added_event<ecs::entity, point_light_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_added_event<ecs::entity, point_light_component>>().unsubscribe(
                    _point_light_added_sub);
            _point_light_added_sub = {};
        }
        if (_point_light_replaced_sub !=
            event::null_subscription<ecs::component_replaced_event<ecs::entity, point_light_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_replaced_event<ecs::entity, point_light_component>>().unsubscribe(
                    _point_light_replaced_sub);
            _point_light_replaced_sub = {};
        }
        if (_point_light_removed_sub !=
            event::null_subscription<ecs::component_removed_event<ecs::entity, point_light_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_removed_event<ecs::entity, point_light_component>>().unsubscribe(
                    _point_light_removed_sub);
            _point_light_removed_sub = {};
        }
        if (_dir_light_added_sub !=
            event::null_subscription<ecs::component_added_event<ecs::entity, directional_light_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_added_event<ecs::entity, directional_light_component>>().unsubscribe(
                    _dir_light_added_sub);
            _dir_light_added_sub = {};
        }
        if (_dir_light_replaced_sub !=
            event::null_subscription<ecs::component_replaced_event<ecs::entity, directional_light_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_replaced_event<ecs::entity, directional_light_component>>()
                    .unsubscribe(_dir_light_replaced_sub);
            _dir_light_replaced_sub = {};
        }
        if (_dir_light_removed_sub !=
            event::null_subscription<ecs::component_removed_event<ecs::entity, directional_light_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_removed_event<ecs::entity, directional_light_component>>()
                    .unsubscribe(_dir_light_removed_sub);
            _dir_light_removed_sub = {};
        }
        if (_transform_replaced_sub !=
            event::null_subscription<ecs::component_replaced_event<ecs::entity, ecs::transform_component>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::component_replaced_event<ecs::entity, ecs::transform_component>>().unsubscribe(
                    _transform_replaced_sub);
            _transform_replaced_sub = {};
        }
        if (_entity_destroyed_sub != event::null_subscription<ecs::entity_destroyed_event<ecs::entity>>)
        {
            [[maybe_unused]] auto res =
                _events->dispatcher<ecs::entity_destroyed_event<ecs::entity>>().unsubscribe(_entity_destroyed_sub);
            _entity_destroyed_sub = {};
        }
    }

    void renderer::_init_renderables_from_registry()
    {
        _renderable_indices.clear();
        _tracked_entities.clear();

        if (_inputs.entity_registry != nullptr)
        {
            _inputs.entity_registry->each([this](const ecs::self_component& self, const core::mesh_component&) -> void {
                const auto idx = _tracked_entities.size();
                _renderable_indices[self.entity] = idx;
                _tracked_entities.push_back(self.entity);
            });
            _renderables_dirty_count = _cfg.pool_config.frames_in_flight;
        }
    }

    void renderer::_init_lights_from_registry()
    {
        _point_light_indices.clear();
        _point_light_entities.clear();

        if (_inputs.entity_registry != nullptr)
        {
            _inputs.entity_registry->each(
                [this](const ecs::self_component& self, const point_light_component&) -> void {
                    const auto idx = _point_light_entities.size();
                    _point_light_indices[self.entity] = idx;
                    _point_light_entities.push_back(self.entity);
                });
            _lights_dirty_count = _cfg.pool_config.frames_in_flight;
        }
    }
} // namespace tempest::render_system
