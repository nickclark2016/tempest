#ifndef tempest_tempest_engine_h
#define tempest_tempest_engine_h

#include <tempest/archetype.hpp>
#include <tempest/asset_database.hpp>
#include <tempest/asset_type_registry.hpp>
#include <tempest/atomic.hpp>
#include <tempest/event_registry.hpp>
#include <tempest/functional.hpp>
#include <tempest/input.hpp>
#include <tempest/job/job_system.hpp>
#include <tempest/job/main_thread_executor.hpp>
#include <tempest/logger.hpp>
#include <tempest/profiler/profiler.hpp>
#include <tempest/render_system/renderer.hpp>
#include <tempest/rhi.hpp>
#include <tempest/scene/scene_manager.hpp>
#include <tempest/span.hpp>
#include <tempest/thread.hpp>
#include <tempest/vector.hpp>
#include <tempest/window_manager.hpp>

#include <tempest/chrono.hpp>
#include <tempest/fixed_timestep_accumulator.hpp>

namespace tempest::rhi
{
    TEMPEST_TEMPEST_API auto create_context(const context_desc& desc, logger& log)
        -> expected<unique_ptr<context>, context_creation_error>;
} // namespace tempest::rhi

namespace tempest
{
    /// \brief Configuration options for initializing standalone_engine_context.
    struct TEMPEST_TEMPEST_API engine_config
    {
        bool headless{false};
        float fixed_timestep{1.0F / 60.0F};
        float max_frame_delta{0.1F};
    };

    /// \brief The engine context is the main interface for interacting with the engine.
    /// It provides access to the core systems of the engine and allows for registration of windows and execution
    /// callbacks.
    /// \brief The engine context is the main interface for interacting with the engine core and simulation systems.
    /// It provides access to entities, events, logging, jobs, profiler, and runs the master template method loop.
    class TEMPEST_TEMPEST_API engine_context
    {
      public:
        static constexpr bool default_single_step_requested = false;
        static constexpr bool default_is_running = false;

        engine_context();
        engine_context(float fixed_timestep, float max_frame_delta);
        engine_context(const engine_context&) = delete;
        engine_context(engine_context&&) noexcept = delete;
        virtual ~engine_context() = default;

        auto operator=(const engine_context&) -> engine_context& = delete;
        auto operator=(engine_context&&) noexcept -> engine_context& = delete;

        /// \brief Registers a callback to be executed when the engine is initialized.
        virtual auto register_on_initialize_callback(function<void(engine_context&)> callback) -> void;

        /// \brief Registers a callback to be executed when the engine is closed.
        virtual auto register_on_close_callback(function<void(engine_context&)> callback) -> void;

        /// \brief Registers a callback to be executed on fixed update.
        virtual auto register_on_fixed_update_callback(
            function<void(engine_context&, chrono::duration<double>)> callback) -> void;

        /// \brief Registers a callback to be executed on variable update.
        virtual auto register_on_variable_update_callback(
            function<void(engine_context&, chrono::duration<double>)> callback) -> void;

        /// \brief Runs the engine, executing the main loop and processing events.
        auto run() -> void;

        [[nodiscard]] virtual auto get_entities() -> ecs::archetype_registry& = 0;
        [[nodiscard]] virtual auto get_entities() const -> const ecs::archetype_registry& = 0;

        [[nodiscard]] virtual auto get_components() noexcept -> ecs::component_type_registry&
        {
            return get_entities().type_registry();
        }

        [[nodiscard]] virtual auto get_components() const noexcept -> const ecs::component_type_registry&
        {
            return get_entities().type_registry();
        }

        [[nodiscard]] virtual auto get_scene_manager() -> scene::scene_manager& = 0;
        [[nodiscard]] virtual auto get_scene_manager() const -> const scene::scene_manager& = 0;

        [[nodiscard]] virtual auto get_events() -> event::event_registry& = 0;
        [[nodiscard]] virtual auto get_events() const -> const event::event_registry& = 0;

        [[nodiscard]] virtual auto get_job_system() -> job::job_system& = 0;
        [[nodiscard]] virtual auto get_job_system() const -> const job::job_system& = 0;

        [[nodiscard]] virtual auto get_main_thread_executor() -> job::main_thread_executor& = 0;
        [[nodiscard]] virtual auto get_main_thread_executor() const -> const job::main_thread_executor& = 0;

        virtual auto request_close(bool close = true) -> void;
        [[nodiscard]] virtual auto should_close() const -> bool;

        [[nodiscard]] virtual auto load_entity(ecs::entity src) -> ecs::entity = 0;

        [[nodiscard]] virtual auto get_logger() -> logger& = 0;
        [[nodiscard]] virtual auto get_logger() const -> const logger& = 0;

        [[nodiscard]] virtual auto get_profiler_session() -> profiler::profiler_session& = 0;
        [[nodiscard]] virtual auto get_profiler_session() const -> const profiler::profiler_session& = 0;

        [[nodiscard]] auto get_accumulator() const noexcept -> const fixed_timestep_accumulator&
        {
            return _accumulator;
        }

        [[nodiscard]] auto get_accumulator() noexcept -> fixed_timestep_accumulator&
        {
            return _accumulator;
        }

        [[nodiscard]] virtual auto is_play_mode() const noexcept -> bool
        {
            return true;
        }

        virtual auto request_single_step() -> void
        {
            _single_step_requested = true;
        }

        [[nodiscard]] virtual auto is_single_step_requested() const noexcept -> bool
        {
            return _single_step_requested;
        }

        [[nodiscard]] virtual auto is_running() const noexcept -> bool
        {
            return _is_running;
        }

        virtual auto step_simulation_once(chrono::duration<double> delta_time = chrono::duration<double>{1.0 / 60.0}) -> void;

      protected:
        virtual auto on_poll_events() -> void {}
        [[nodiscard]] virtual auto should_step_simulation() -> bool { return true; }
        virtual auto on_render_frame([[maybe_unused]] float alpha) -> void {}
        virtual auto on_pace_frame([[maybe_unused]] chrono::duration<double> frame_elapsed) -> void {}
        virtual auto on_frame_end() -> void {}

        virtual auto _update_fixed(chrono::duration<double> delta_time) -> void;
        virtual auto _update_variable(chrono::duration<double> delta_time) -> void;

        // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes)
        vector<function<void(engine_context&)>> _on_initialize_callbacks;
        vector<function<void(engine_context&)>> _on_close_callbacks;
        vector<function<void(engine_context&, chrono::duration<double>)>> _on_fixed_update_callbacks;
        vector<function<void(engine_context&, chrono::duration<double>)>> _on_variable_update_callbacks;

        fixed_timestep_accumulator _accumulator{};
        chrono::steady_clock::time_point _last_frame_time{};
        chrono::duration<double> _delta_frame_time = chrono::duration<double>::zero();
        bool _should_close{false};
        bool _single_step_requested = default_single_step_requested;
        bool _is_running = default_is_running;
        // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)
    };

    /// \brief Context interface providing access to presentation, rendering, and asset registries.
    class TEMPEST_TEMPEST_API client_context : public engine_context
    {
      public:
        /// \brief Information about a registered window, containing its handle and input group.
        struct TEMPEST_TEMPEST_API window_registration_info
        {
            window_handle handle{null_window_handle};
            core::input_group inputs{};
        };

        client_context() = default;
        client_context(float fixed_timestep, float max_frame_delta)
            : engine_context(fixed_timestep, max_frame_delta)
        {
        }
        client_context(const client_context&) = delete;
        client_context(client_context&&) noexcept = delete;
        ~client_context() override = default;

        auto operator=(const client_context&) -> client_context& = delete;
        auto operator=(client_context&&) noexcept -> client_context& = delete;

        /// \brief Registers a window with the engine, creating the necessary render surface and input routing.
        virtual auto register_window(window_desc desc, bool install_swapchain_blit = true)
            -> window_registration_info = 0;

        /// \brief Registers a callback to be executed before rendering to interpolate state.
        virtual auto register_on_interpolate_callback(
            function<void(engine_context&, float)> callback) -> void = 0;

        [[nodiscard]] virtual auto get_materials() -> core::material_registry& = 0;
        [[nodiscard]] virtual auto get_materials() const -> const core::material_registry& = 0;
        [[nodiscard]] virtual auto get_meshes() -> core::mesh_registry& = 0;
        [[nodiscard]] virtual auto get_meshes() const -> const core::mesh_registry& = 0;
        [[nodiscard]] virtual auto get_textures() -> core::texture_registry& = 0;
        [[nodiscard]] virtual auto get_textures() const -> const core::texture_registry& = 0;

        [[nodiscard]] virtual auto get_assets() -> assets::asset_database& = 0;
        [[nodiscard]] virtual auto get_assets() const -> const assets::asset_database& = 0;

        [[nodiscard]] virtual auto get_renderer() -> render_system::renderer& = 0;
        [[nodiscard]] virtual auto get_renderer() const -> const render_system::renderer& = 0;

        [[nodiscard]] virtual auto get_device() -> rhi::device& = 0;
        [[nodiscard]] virtual auto get_device() const -> const rhi::device& = 0;

        [[nodiscard]] virtual auto get_window_manager() -> window_manager& = 0;
        [[nodiscard]] virtual auto get_window_manager() const -> const window_manager& = 0;

        [[nodiscard]] virtual auto get_render_surface(window_handle win) -> rhi::render_surface* = 0;
        [[nodiscard]] virtual auto get_render_surface(window_handle win) const -> const rhi::render_surface* = 0;
        [[nodiscard]] virtual auto get_raw_surface(window_handle win) const -> rhi::raw_surface_handle = 0;
        [[nodiscard]] virtual auto get_main_window() const -> window_handle = 0;
        [[nodiscard]] virtual auto has_renderer() const noexcept -> bool = 0;
    };

    class TEMPEST_TEMPEST_API standalone_engine_context : public client_context
    {
      public:
        struct TEMPEST_TEMPEST_API window_context
        {
            window_handle handle{null_window_handle};
            rhi::raw_surface_handle raw_surface{};
        };

        explicit standalone_engine_context(const engine_config& config = {});
        standalone_engine_context(const standalone_engine_context&) = delete;
        standalone_engine_context(standalone_engine_context&&) noexcept = delete;
        ~standalone_engine_context() override;

        auto operator=(const standalone_engine_context&) -> standalone_engine_context& = delete;
        auto operator=(standalone_engine_context&&) noexcept -> standalone_engine_context& = delete;

        auto register_window(window_desc desc, bool install_swapchain_blit = true) -> window_registration_info override;
        auto register_on_interpolate_callback(function<void(engine_context&, float)> callback)
            -> void override;

        [[nodiscard]] auto get_config() const noexcept -> const engine_config&
        {
            return _config;
        }

        [[nodiscard]] auto component_types() noexcept -> ecs::component_type_registry&
        {
            return _component_types;
        }

        [[nodiscard]] auto component_types() const noexcept -> const ecs::component_type_registry&
        {
            return _component_types;
        }

        [[nodiscard]] auto get_components() noexcept -> ecs::component_type_registry& override
        {
            return _component_types;
        }

        [[nodiscard]] auto get_components() const noexcept -> const ecs::component_type_registry& override
        {
            return _component_types;
        }

        [[nodiscard]] auto get_entities() -> ecs::archetype_registry& override;
        [[nodiscard]] auto get_entities() const -> const ecs::archetype_registry& override;

        [[nodiscard]] auto get_scene_manager() -> scene::scene_manager& override
        {
            return *_scene_manager;
        }

        [[nodiscard]] auto get_scene_manager() const -> const scene::scene_manager& override
        {
            return *_scene_manager;
        }

        [[nodiscard]] auto get_events() -> event::event_registry& override;
        [[nodiscard]] auto get_events() const -> const event::event_registry& override;

        [[nodiscard]] auto get_materials() -> core::material_registry& override;
        [[nodiscard]] auto get_materials() const -> const core::material_registry& override;
        [[nodiscard]] auto get_meshes() -> core::mesh_registry& override;
        [[nodiscard]] auto get_meshes() const -> const core::mesh_registry& override;
        [[nodiscard]] auto get_textures() -> core::texture_registry& override;
        [[nodiscard]] auto get_textures() const -> const core::texture_registry& override;
        [[nodiscard]] auto get_assets() -> assets::asset_database& override;
        [[nodiscard]] auto get_assets() const -> const assets::asset_database& override;

        [[nodiscard]] auto get_job_system() -> job::job_system& override
        {
            return *_job_system;
        }

        [[nodiscard]] auto get_job_system() const -> const job::job_system& override
        {
            return *_job_system;
        }

        [[nodiscard]] auto get_main_thread_executor() -> job::main_thread_executor& override
        {
            return _main_thread_executor;
        }

        [[nodiscard]] auto get_main_thread_executor() const -> const job::main_thread_executor& override
        {
            return _main_thread_executor;
        }

        [[nodiscard]] auto get_renderer() -> render_system::renderer& override;
        [[nodiscard]] auto get_renderer() const -> const render_system::renderer& override;

        [[nodiscard]] auto get_device() -> rhi::device& override;
        [[nodiscard]] auto get_device() const -> const rhi::device& override;

        [[nodiscard]] auto get_window_manager() -> window_manager& override;
        [[nodiscard]] auto get_window_manager() const -> const window_manager& override;

        [[nodiscard]] auto get_render_surface(window_handle win) -> rhi::render_surface* override;
        [[nodiscard]] auto get_render_surface(window_handle win) const -> const rhi::render_surface* override;
        [[nodiscard]] auto get_raw_surface(window_handle win) const -> rhi::raw_surface_handle override;
        [[nodiscard]] auto get_main_window() const -> window_handle override;
        [[nodiscard]] auto has_renderer() const noexcept -> bool override
        {
            return _renderer != nullptr;
        }

        auto load_entity(ecs::entity src) -> ecs::entity override;

        [[nodiscard]] auto get_logger() -> logger& override
        {
            return _logger;
        }

        [[nodiscard]] auto get_logger() const -> const logger& override
        {
            return _logger;
        }

        [[nodiscard]] auto get_profiler_session() -> profiler::profiler_session& override
        {
            return _profiler_session;
        }

        [[nodiscard]] auto get_profiler_session() const -> const profiler::profiler_session& override
        {
            return _profiler_session;
        }

      protected:
        auto on_poll_events() -> void override;
        [[nodiscard]] auto should_step_simulation() -> bool override;
        auto on_render_frame(float alpha) -> void override;
        auto on_pace_frame(chrono::duration<double> frame_elapsed) -> void override;
        auto on_frame_end() -> void override;

        virtual auto _render_frame() -> void;

        // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes)
        vector<unique_ptr<log_sink>> _log_sinks;
        logger _logger;
        profiler::profiler_session _profiler_session{};

        event::event_registry _event_registry;
        ecs::component_type_registry _component_types;
        ecs::archetype_registry _entity_registry;
        core::material_registry _material_reg;
        core::mesh_registry _mesh_reg;
        core::texture_registry _texture_reg;
        assets::asset_type_registry _asset_type_reg;
        assets::asset_database _asset_database;
        unique_ptr<scene::scene_manager> _scene_manager;

        window_manager _window_manager;
        unique_ptr<rhi::context> _rhi_context;
        unique_ptr<rhi::device> _device;
        unique_ptr<job::job_system> _job_system;
        job::main_thread_executor _main_thread_executor;
        unique_ptr<render_system::renderer> _renderer;

        vector<window_context> _windows;
        vector<function<void(engine_context&, float)>> _on_interpolate_callbacks;

        engine_config _config{};
        // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

        template <typename F>
        auto _with_pass_dispatcher(F&& func) -> decltype(auto);
    };

    template <typename F>
    auto standalone_engine_context::_with_pass_dispatcher(F&& func) -> decltype(auto)
    {
        auto dispatch_passes = [this](span<const render_graph::pass_record_item> passes) {
            if (passes.empty())
            {
                return;
            }

            if (_job_system == nullptr || passes.size() <= 1)
            {
                for (const auto& pass : passes)
                {
                    pass.record_fn();
                }
                return;
            }

            auto remaining = atomic<size_t>{passes.size()};
            const auto caller_tid = this_thread::get_id().to_uint64();
            const auto caller_cid = _profiler_session.get_or_register_thread().get_current_coroutine_id();

            auto launch_pass = [](job::job_allocator&, // NOLINT(cppcoreguidelines-avoid-reference-coroutine-parameters)
                                  job::job_system&,    // NOLINT(cppcoreguidelines-avoid-reference-coroutine-parameters)
                                  function_ref<void()> record_fn,
                                  atomic<size_t>* rem) -> job::detail::detached_task {
                record_fn();
                rem->fetch_sub(1, memory_order::acq_rel);
                co_return;
            };

            for (const auto& pass : passes)
            {
                auto task = launch_pass(_job_system->get_dispatch_allocator(), *_job_system,
                                        pass.record_fn, &remaining);
                task.set_name(pass.pass_name);
                task.set_provenance(caller_tid, caller_cid, caller_tid, caller_cid);
                _job_system->schedule(task.handle, job::task_priority::high, job::core_class::performance);
            }

            while (remaining.load(memory_order::acquire) > 0)
            {
                if (!_job_system->step())
                {
                    this_thread::yield();
                }
            }
        };

        return func(render_graph::pass_dispatcher_fn{dispatch_passes});
    }
} // namespace tempest

#endif // tempest_tempest_engine_h