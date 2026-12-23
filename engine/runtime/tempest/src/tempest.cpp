#include <tempest/builtin_assets.hpp>
#include <tempest/default_importers.hpp>
#include <tempest/engine_types.hpp>
#include <tempest/input.hpp>
#include <tempest/job/job_system.hpp>
#include <tempest/job/topology.hpp>
#include <tempest/logger.hpp>
#include <tempest/relationship_component.hpp>
#include <tempest/render_system/renderer.hpp>
#include <tempest/tempest.hpp>
#include <tempest/transform_history_system.hpp>

#include <locale.h>
#include <tempest/chrono.hpp>

#ifdef _WIN32
#include <windows.h>
#endif

namespace tempest::rhi
{
#ifdef TEMPEST_RHI_VULKAN
    namespace vk
    {
        TEMPEST_RHI_VK_API auto create_context(const context_desc& desc, logger& log)
            -> expected<unique_ptr<context>, context_creation_error>;
    }
#endif

    auto create_context(const context_desc& desc, logger& log) -> expected<unique_ptr<context>, context_creation_error>
    {
        switch (desc.api)
        {
#ifdef TEMPEST_RHI_VULKAN
        case graphics_api::vulkan:
            return vk::create_context(desc, log);
#endif
        default:
            return unexpected{.value = context_creation_error::unsupported_api};
        }
    }
} // namespace tempest::rhi

namespace tempest
{
    namespace
    {
        auto make_default_log_sinks()
        {
            auto sinks = vector<unique_ptr<log_sink>>{};
            sinks.push_back(make_unique<mt_stdout_log_sink>(log_level::trace, log_level::fatal));
            return sinks;
        }

        auto make_default_logger(span<unique_ptr<log_sink>> sinks)
        {
            auto logger = tempest::logger();
            for (auto& sink : sinks)
            {
                if (sink != nullptr)
                {
                    logger.add_sink(*sink);
                }
            }
            return logger;
        }
    } // namespace

    standalone_engine_context::standalone_engine_context(const engine_config& config)
        : client_context(config.fixed_timestep, config.max_frame_delta),
          _log_sinks(make_default_log_sinks()), _logger(make_default_logger(_log_sinks)),
          _entity_registry(_event_registry, _component_types), _asset_database(&_asset_type_reg),
          _config{config}
    {
        if (::setlocale(LC_ALL, "en_US.UTF-8") == nullptr)
        {
            _logger.error("Failed to set locale to UTF-8. Logging may not work correctly.");
        }

#ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
#endif

        register_engine_types(_component_types);

        assets::register_default_importers(_asset_database, &_mesh_reg, &_texture_reg, &_material_reg);
        assets::builtin::register_builtin_assets(_asset_database, &_mesh_reg, &_texture_reg, &_material_reg);
        assets::mount_default_shader_roots(_asset_database);
        _asset_database.scan_and_index();

        if (!_config.headless)
        {
            auto ctx_desc = rhi::context_desc{
                .application_name = "Tempest Engine",
                .version_major = 1,
                .version_minor = 0,
                .version_patch = 0,
#if defined(TEMPEST_CONFIG_RELEASE) && !defined(TEMPEST_DEBUG_SHADERS)
                .enable_api_validation = false,
#else
                .enable_api_validation = true,
#endif
                .api = rhi::graphics_api::vulkan,
            };

            auto ctx_res = rhi::create_context(ctx_desc, _logger);
            if (ctx_res.has_value())
            {
                _rhi_context = tempest::move(ctx_res).value();
                auto devices = _rhi_context->enumerate_devices();
                if (!devices.empty())
                {
                    auto dev_res = _rhi_context->create_device(devices[0].device_uuid);
                    if (dev_res.has_value())
                    {
                        _device = tempest::move(dev_res).value();
                    }
                }
            }
        }

        _job_system = make_unique<job::job_system>(_logger, _profiler_session, job::job_system_config{
            .enable_core_pinning = true,
            .topology = job::discover_cpu_topology(),
        });

        _scene_manager =
            make_unique<scene::scene_manager>(_entity_registry, &_asset_database, _job_system.get());

        if (_device && !_config.headless)
        {
            constexpr uint32_t default_render_width = 1920;
            constexpr uint32_t default_render_height = 1080;
            auto builder = render_system::renderer::builder{};
            builder.set_config(render_system::renderer_config{
                .render_width = default_render_width,
                .render_height = default_render_height,
                .tonemapped_color_format = rhi::data_format::rgba8_srgb,
                .ao_settings = render_system::medium_gtao_settings,
                .ssil_settings = render_system::low_ssil_settings,
                .pipeline_statistics = render_system::full_pipeline_statistics,
            });
            builder.set_inputs(render_system::renderer_inputs{
                .entity_registry = &_entity_registry,
                .meshes = &_mesh_reg,
                .textures = &_texture_reg,
                .materials = &_material_reg,
                .asset_db = &_asset_database,
                .profiler = &_profiler_session,
            });
            auto renderer_res = builder.build(*_device, _logger);
            if (renderer_res.has_value())
            {
                _renderer = tempest::move(renderer_res).value();
            }
            else
            {
                _logger.error("Failed to build renderer.");
            }
        }
    }

    standalone_engine_context::~standalone_engine_context()
    {
        _scene_manager.reset();

        if (_device)
        {
            _device->wait_idle();
            _renderer.reset();

            for (auto& win : _windows)
            {
                if (win.raw_surface.handle != 0)
                {
                    _device->destroy_raw_surface(win.raw_surface);
                    win.raw_surface = {};
                }
            }
            _windows.clear();
        }
        else
        {
            _renderer.reset();
        }

        _job_system.reset();
    }

    auto standalone_engine_context::register_window(window_desc desc, [[maybe_unused]] bool install_swapchain_blit)
        -> window_registration_info
    {
        auto handle = _window_manager.create_window(desc);
        if (!handle.is_valid())
        {
            return {};
        }

        if (!_device)
        {
            return window_registration_info{
                .handle = handle,
                .inputs = _window_manager.get_input_group(handle),
            };
        }

        auto native_handle = _window_manager.get_native_wsi_handle(handle);
        auto raw_res = _device->create_raw_surface(native_handle);
        if (!raw_res.has_value())
        {
            _window_manager.destroy_window(handle);
            return {};
        }

        auto raw_surf = raw_res.value();
        auto caps = _device->get_surface_capabilities(raw_surf);
        auto selected_present_mode = rhi::present_mode::vsync;
        auto desired_found = false;
        for (const auto& mode : caps.supported_present_modes)
        {
            if (mode == desc.present_mode)
            {
                selected_present_mode = mode;
                desired_found = true;
                break;
            }
        }
        if (!desired_found)
        {
            for (const auto& mode : caps.supported_present_modes)
            {
                if (mode == rhi::present_mode::vsync)
                {
                    selected_present_mode = mode;
                    break;
                }
            }
        }

        const auto cur_fb_w = _window_manager.get_framebuffer_width(handle);
        const auto cur_fb_h = _window_manager.get_framebuffer_height(handle);
        const auto surface_width = (cur_fb_w > 0) ? cur_fb_w : desc.width;
        const auto surface_height = (cur_fb_h > 0) ? cur_fb_h : desc.height;

        if (_renderer)
        {
            const auto reg_res =
                _renderer->register_surface(handle, raw_surf, surface_width, surface_height, selected_present_mode);
            if (!reg_res.has_value())
            {
                _logger.error("Failed to register render surface for window.");
            }
        }

        _window_manager.register_resize_callback(handle,
                                                 [this, handle](uint32_t resize_width, uint32_t resize_height) -> void {
                                                     if (_renderer)
                                                     {
                                                         _renderer->resize_surface(handle, resize_width, resize_height);
                                                     }
                                                 });

        _windows.push_back(window_context{
            .handle = handle,
            .raw_surface = raw_surf,
        });

        return window_registration_info{
            .handle = handle,
            .inputs = _window_manager.get_input_group(handle),
        };
    }

    engine_context::engine_context() = default;

    engine_context::engine_context(float fixed_timestep, float max_frame_delta)
        : _accumulator{fixed_timestep, max_frame_delta}
    {
    }

    auto engine_context::register_on_initialize_callback(function<void(engine_context&)> callback) -> void
    {
        _on_initialize_callbacks.push_back(tempest::move(callback));
    }

    auto engine_context::register_on_close_callback(function<void(engine_context&)> callback) -> void
    {
        _on_close_callbacks.push_back(tempest::move(callback));
    }

    auto engine_context::register_on_fixed_update_callback(
        function<void(engine_context&, chrono::duration<double>)> callback) -> void
    {
        _on_fixed_update_callbacks.push_back(tempest::move(callback));
    }

    auto engine_context::register_on_variable_update_callback(
        function<void(engine_context&, chrono::duration<double>)> callback) -> void
    {
        _on_variable_update_callbacks.push_back(tempest::move(callback));
    }

    auto engine_context::request_close(bool close) -> void
    {
        _should_close = close;
    }

    auto engine_context::should_close() const -> bool
    {
        return _should_close;
    }

    auto engine_context::_update_fixed(chrono::duration<double> delta_time) -> void
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{get_profiler_session(), "engine::update_fixed"};
        for (auto&& callback : _on_fixed_update_callbacks)
        {
            callback(*this, delta_time);
        }
    }

    auto engine_context::_update_variable(chrono::duration<double> delta_time) -> void
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{get_profiler_session(), "engine::update_variable"};
        for (auto&& callback : _on_variable_update_callbacks)
        {
            callback(*this, delta_time);
        }
    }

    auto engine_context::step_simulation_once(chrono::duration<double> delta_time) -> void
    {
        ecs::step_transform_history(get_entities());
        _update_fixed(delta_time);
        _update_variable(delta_time);
    }

    auto engine_context::run() -> void
    {
        get_logger().trace("Starting engine context");

        get_logger().trace("Running initialization callbacks");
        for (auto&& init_cb : _on_initialize_callbacks)
        {
            init_cb(*this);
        }
        get_logger().trace("Finished initialization callbacks");

        _accumulator.reset();
        auto current_time = chrono::steady_clock::now();
        _last_frame_time = current_time;

        _is_running = true;

        get_logger().trace("Starting main loop");
        while (!_should_close)
        {
            const auto frame_start_time = chrono::steady_clock::now();
            const auto delta_ns = frame_start_time - current_time;
            const auto delta = chrono::duration_cast<chrono::duration<double>>(delta_ns);
            current_time = frame_start_time;

            _delta_frame_time = delta;
            _last_frame_time = frame_start_time;

            // External & Window / Network Event Polling
            on_poll_events();
            if (_should_close)
            {
                break;
            }

            get_main_thread_executor().dispatch_pending();
            get_scene_manager().tick();

            // Fixed Timestep Simulation
            _accumulator.accumulate(delta_ns);
            const auto step_sim = should_step_simulation();
            const auto single_step = _single_step_requested;

            if (step_sim || single_step)
            {
                if (single_step)
                {
                    ecs::step_transform_history(get_entities());
                    _update_fixed(_accumulator.fixed_delta());
                    _accumulator.consume_tick();
                    _single_step_requested = false;
                }
                else
                {
                    while (_accumulator.has_pending_ticks())
                    {
                        ecs::step_transform_history(get_entities());
                        _update_fixed(_accumulator.fixed_delta());
                        if (_should_close)
                        {
                            break;
                        }
                        _accumulator.consume_tick();
                    }
                }
            }
            else
            {
                // Discard accumulated ticks when paused
                while (_accumulator.has_pending_ticks())
                {
                    _accumulator.consume_tick();
                }
            }

            if (_should_close)
            {
                break;
            }

            // Variable Timestep Update
            _update_variable(_delta_frame_time);

            // Render / Presentation Phase
            const auto alpha = _accumulator.alpha();
            on_render_frame(alpha);

            // Frame Pacing / Sleep Budget
            const auto frame_elapsed =
                chrono::duration_cast<chrono::duration<double>>(chrono::steady_clock::now() - frame_start_time);
            on_pace_frame(frame_elapsed);

            // Frame End / Profiling & Telemetry
            on_frame_end();
        }

        _is_running = false;

        get_logger().trace("Exiting main loop");

        get_logger().trace("Running close callbacks");
        for (auto&& close_cb : _on_close_callbacks)
        {
            close_cb(*this);
        }
        get_logger().trace("Finished close callbacks");
    }

    auto standalone_engine_context::register_on_interpolate_callback(
        function<void(engine_context&, float)> callback) -> void
    {
        _on_interpolate_callbacks.push_back(tempest::move(callback));
    }

    auto standalone_engine_context::load_entity(ecs::entity src) -> ecs::entity
    {
        return _entity_registry.duplicate(src);
    }

    auto standalone_engine_context::on_poll_events() -> void
    {
        for (auto& win : _windows)
        {
            auto& mouse = _window_manager.get_mouse(win.handle);
            mouse.reset_mouse_deltas();
            mouse.set_disabled(_window_manager.is_cursor_disabled(win.handle));
        }

        _window_manager.poll_events();

        for (auto* it = _windows.begin(); it != _windows.end();)
        {
            if (_window_manager.should_close(it->handle))
            {
                if (_renderer)
                {
                    _renderer->unregister_surface(it->handle);
                }
                if (_device && it->raw_surface.handle != 0)
                {
                    _device->destroy_raw_surface(it->raw_surface);
                }
                _window_manager.destroy_window(it->handle);
                it = _windows.erase(it);
            }
            else
            {
                ++it;
            }
        }

        if (!_config.headless && _windows.empty())
        {
            _should_close = true;
        }
    }

    auto standalone_engine_context::should_step_simulation() -> bool
    {
        return true;
    }

    auto standalone_engine_context::on_render_frame(float alpha) -> void
    {
        if (!_config.headless)
        {
            ecs::interpolate_transform_history(_entity_registry, alpha);

            for (auto&& interpolate_cb : _on_interpolate_callbacks)
            {
                interpolate_cb(*this, alpha);
            }

            _render_frame();
        }
    }

    auto standalone_engine_context::on_pace_frame(chrono::duration<double> frame_elapsed) -> void
    {
        if (_config.headless)
        {
            const auto frame_elapsed_ns = chrono::duration_cast<chrono::nanoseconds>(frame_elapsed);
            const auto remaining = _accumulator.fixed_delta_ns() - _accumulator.accumulated_time() - frame_elapsed_ns;
            if (remaining > chrono::milliseconds{1})
            {
                this_thread::sleep_for(remaining);
            }
            else
            {
                this_thread::yield();
            }
        }
    }

    auto standalone_engine_context::on_frame_end() -> void
    {
    }

    auto standalone_engine_context::get_entities() -> ecs::archetype_registry&
    {
        return _entity_registry;
    }

    auto standalone_engine_context::get_entities() const -> const ecs::archetype_registry&
    {
        return _entity_registry;
    }

    auto standalone_engine_context::get_events() -> event::event_registry&
    {
        return _event_registry;
    }

    auto standalone_engine_context::get_events() const -> const event::event_registry&
    {
        return _event_registry;
    }

    auto standalone_engine_context::get_materials() -> core::material_registry&
    {
        return _material_reg;
    }

    auto standalone_engine_context::get_materials() const -> const core::material_registry&
    {
        return _material_reg;
    }

    auto standalone_engine_context::get_meshes() -> core::mesh_registry&
    {
        return _mesh_reg;
    }

    auto standalone_engine_context::get_meshes() const -> const core::mesh_registry&
    {
        return _mesh_reg;
    }

    auto standalone_engine_context::get_textures() -> core::texture_registry&
    {
        return _texture_reg;
    }

    auto standalone_engine_context::get_textures() const -> const core::texture_registry&
    {
        return _texture_reg;
    }

    auto standalone_engine_context::get_assets() -> assets::asset_database&
    {
        return _asset_database;
    }

    auto standalone_engine_context::get_assets() const -> const assets::asset_database&
    {
        return _asset_database;
    }

    auto standalone_engine_context::get_renderer() -> render_system::renderer&
    {
        return *_renderer;
    }

    auto standalone_engine_context::get_renderer() const -> const render_system::renderer&
    {
        return *_renderer;
    }

    auto standalone_engine_context::get_device() -> rhi::device&
    {
        return *_device;
    }

    auto standalone_engine_context::get_device() const -> const rhi::device&
    {
        return *_device;
    }

    auto standalone_engine_context::get_window_manager() -> window_manager&
    {
        return _window_manager;
    }

    auto standalone_engine_context::get_window_manager() const -> const window_manager&
    {
        return _window_manager;
    }

    auto standalone_engine_context::get_render_surface(window_handle win) -> rhi::render_surface*
    {
        for (auto& window : _windows)
        {
            if (window.handle == win)
            {
                if (!_renderer)
                {
                    return nullptr;
                }
                const auto surface_res = _renderer->get_render_surface(win);
                return surface_res.has_value() ? &(*surface_res) : nullptr;
            }
        }
        return nullptr;
    }

    auto standalone_engine_context::get_render_surface(window_handle win) const -> const rhi::render_surface*
    {
        for (const auto& window : _windows)
        {
            if (window.handle == win)
            {
                if (!_renderer)
                {
                    return nullptr;
                }
                const auto surface_res = _renderer->get_render_surface(win);
                return surface_res.has_value() ? &(*surface_res) : nullptr;
            }
        }
        return nullptr;
    }

    auto standalone_engine_context::get_raw_surface(window_handle win) const -> rhi::raw_surface_handle
    {
        for (const auto& window : _windows)
        {
            if (window.handle == win)
            {
                return window.raw_surface;
            }
        }
        return {};
    }

    auto standalone_engine_context::get_main_window() const -> window_handle
    {
        return _windows.empty() ? null_window_handle : _windows.front().handle;
    }

    auto standalone_engine_context::_render_frame() -> void
    {
        [[maybe_unused]] const auto zone = profiler::scoped_zone{_profiler_session, "engine::render_frame"};
        if (!_renderer || _windows.empty())
        {
            return;
        }

        _with_pass_dispatcher([this](render_graph::pass_dispatcher_fn pass_dispatcher) {
            for (auto& win : _windows)
            {
                [[maybe_unused]] auto result =
                    _renderer->render_frame(win.handle, nullopt, nullptr, nullopt, pass_dispatcher);
            }
        });
    }
} // namespace tempest