#include <gtest/gtest.h>

#include <tempest/job/job_system.hpp>
#include <tempest/logger.hpp>
#include <tempest/mutex.hpp>
#include <tempest/profiler/session.hpp>
#include <tempest/render_graph/render_graph.hpp>

namespace tempest::render_graph
{
    namespace
    {
        class mock_cmd_list final : public rhi::command_list
        {
          public:
            mock_cmd_list* parent{nullptr};
            mutex* mtx{nullptr};

            uint32_t begin_calls = 0;
            uint32_t end_calls = 0;
            uint32_t begin_render_pass_calls = 0;
            uint32_t end_render_pass_calls = 0;
            uint32_t pipeline_barrier_calls = 0;

            auto begin() const -> void override
            {
                const_cast<mock_cmd_list*>(this)->begin_calls++;
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->begin_calls++;
                }
            }

            auto end() const -> void override
            {
                const_cast<mock_cmd_list*>(this)->end_calls++;
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->end_calls++;
                }
            }

            auto pipeline_barrier([[maybe_unused]] span<const rhi::texture_barrier> texture_barriers,
                                  [[maybe_unused]] span<const rhi::buffer_barrier> buffer_barriers) const
                -> void override
            {
                const_cast<mock_cmd_list*>(this)->pipeline_barrier_calls++;
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->pipeline_barrier_calls++;
                }
            }

            auto signal_event([[maybe_unused]] rhi::event_handle event,
                              [[maybe_unused]] span<const rhi::texture_barrier> texture_sources,
                              [[maybe_unused]] span<const rhi::buffer_barrier> buffer_sources) const -> void override
            {
            }

            auto wait_event([[maybe_unused]] rhi::event_handle event,
                            [[maybe_unused]] span<const rhi::texture_barrier> texture_destinations,
                            [[maybe_unused]] span<const rhi::buffer_barrier> buffer_destinations) const -> void override
            {
            }

            auto reset_event([[maybe_unused]] rhi::event_handle event,
                             [[maybe_unused]] enum_mask<rhi::pipeline_stage> stages) const -> void override
            {
            }

            auto push_constants([[maybe_unused]] enum_mask<rhi::shader_stage> stages, [[maybe_unused]] uint32_t offset,
                                [[maybe_unused]] span<const byte> data) -> void override
            {
            }

            auto begin_render_pass([[maybe_unused]] span<const rhi::color_attachment> color_attachments,
                                   [[maybe_unused]] optional<rhi::depth_stencil_attachment> depth_stencil_attachment,
                                   [[maybe_unused]] uint32_t width, [[maybe_unused]] uint32_t height) -> void override
            {
                begin_render_pass_calls++;
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->begin_render_pass_calls++;
                }
            }

            auto end_render_pass() -> void override
            {
                end_render_pass_calls++;
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->end_render_pass_calls++;
                }
            }

            auto bind_pipeline([[maybe_unused]] rhi::graphics_pipeline_handle pipeline) -> void override
            {
            }
            auto set_viewport([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width,
                              [[maybe_unused]] float height, [[maybe_unused]] float min_depth,
                              [[maybe_unused]] float max_depth) -> void override
            {
            }
            auto set_scissor([[maybe_unused]] int32_t x, [[maybe_unused]] int32_t y, [[maybe_unused]] uint32_t width,
                             [[maybe_unused]] uint32_t height) -> void override
            {
            }
            auto clear_depth_attachment([[maybe_unused]] int32_t x, [[maybe_unused]] int32_t y,
                                        [[maybe_unused]] uint32_t width, [[maybe_unused]] uint32_t height,
                                        [[maybe_unused]] float depth) -> void override
            {
            }
            auto clear_stencil_attachment([[maybe_unused]] int32_t x, [[maybe_unused]] int32_t y,
                                          [[maybe_unused]] uint32_t width, [[maybe_unused]] uint32_t height,
                                          [[maybe_unused]] uint32_t stencil) -> void override
            {
            }
            auto set_depth_bias([[maybe_unused]] float constant_factor, [[maybe_unused]] float clamp,
                                [[maybe_unused]] float slope_factor) -> void override
            {
            }
            auto set_stencil_reference([[maybe_unused]] uint32_t reference) -> void override
            {
            }
            auto set_stencil_compare_mask([[maybe_unused]] uint32_t compare_mask) -> void override
            {
            }
            auto set_stencil_write_mask([[maybe_unused]] uint32_t write_mask) -> void override
            {
            }
            auto bind_index_buffer([[maybe_unused]] rhi::buffer_handle buffer, [[maybe_unused]] rhi::index_type type,
                                   [[maybe_unused]] uint64_t offset) -> void override
            {
            }
            auto draw([[maybe_unused]] uint32_t vertex_count, [[maybe_unused]] uint32_t instance_count,
                      [[maybe_unused]] uint32_t first_vertex, [[maybe_unused]] uint32_t first_instance) -> void override
            {
            }
            auto draw_indexed([[maybe_unused]] uint32_t index_count, [[maybe_unused]] uint32_t instance_count,
                              [[maybe_unused]] uint32_t first_index, [[maybe_unused]] int32_t vertex_offset,
                              [[maybe_unused]] uint32_t first_instance) -> void override
            {
            }
            auto draw_indirect([[maybe_unused]] rhi::buffer_handle buffer, [[maybe_unused]] uint64_t offset,
                               [[maybe_unused]] uint32_t draw_count, [[maybe_unused]] uint32_t stride) -> void override
            {
            }
            auto draw_indexed_indirect([[maybe_unused]] rhi::buffer_handle buffer, [[maybe_unused]] uint64_t offset,
                                       [[maybe_unused]] uint32_t draw_count, [[maybe_unused]] uint32_t stride)
                -> void override
            {
            }
            auto draw_indirect_count([[maybe_unused]] rhi::buffer_handle buffer, [[maybe_unused]] uint64_t offset,
                                     [[maybe_unused]] rhi::buffer_handle count_buffer,
                                     [[maybe_unused]] uint64_t count_buffer_offset,
                                     [[maybe_unused]] uint32_t max_draw_count, [[maybe_unused]] uint32_t stride)
                -> void override
            {
            }
            auto draw_indexed_indirect_count([[maybe_unused]] rhi::buffer_handle buffer,
                                             [[maybe_unused]] uint64_t offset,
                                             [[maybe_unused]] rhi::buffer_handle count_buffer,
                                             [[maybe_unused]] uint64_t count_buffer_offset,
                                             [[maybe_unused]] uint32_t max_draw_count, [[maybe_unused]] uint32_t stride)
                -> void override
            {
            }

            auto bind_pipeline([[maybe_unused]] rhi::compute_pipeline_handle pipeline) -> void override
            {
            }
            auto dispatch([[maybe_unused]] uint32_t group_count_x, [[maybe_unused]] uint32_t group_count_y,
                          [[maybe_unused]] uint32_t group_count_z) -> void override
            {
            }
            auto dispatch_indirect([[maybe_unused]] rhi::buffer_handle buffer, [[maybe_unused]] uint64_t offset)
                -> void override
            {
            }

            auto copy_buffer([[maybe_unused]] rhi::buffer_handle src, [[maybe_unused]] rhi::buffer_handle dst,
                             [[maybe_unused]] span<const rhi::buffer_copy_region> regions) -> void override
            {
            }
            auto copy_buffer_to_texture([[maybe_unused]] rhi::buffer_handle src,
                                        [[maybe_unused]] rhi::texture_handle dst,
                                        [[maybe_unused]] span<const rhi::buffer_texture_copy_region> regions)
                -> void override
            {
            }
            auto copy_texture_to_buffer([[maybe_unused]] rhi::texture_handle src,
                                        [[maybe_unused]] rhi::buffer_handle dst,
                                        [[maybe_unused]] span<const rhi::buffer_texture_copy_region> regions)
                -> void override
            {
            }
            auto blit_texture([[maybe_unused]] rhi::texture_handle src, [[maybe_unused]] rhi::texture_handle dst,
                              [[maybe_unused]] span<const rhi::texture_blit_region> regions,
                              [[maybe_unused]] rhi::filter_mode filter) -> void override
            {
            }

            struct timestamp_write
            {
                rhi::query_pool_handle pool;
                uint32_t query_index;
                rhi::pipeline_stage stage;
            };

            struct query_op
            {
                rhi::query_pool_handle pool;
                uint32_t query_index;
            };

            struct query_reset
            {
                rhi::query_pool_handle pool;
                uint32_t first_query;
                uint32_t query_count;
            };

            vector<timestamp_write> written_timestamps;
            vector<query_op> begun_queries;
            vector<query_op> ended_queries;
            vector<query_reset> reset_queries;

            auto write_timestamp(rhi::query_pool_handle query_pool, uint32_t query_index, rhi::pipeline_stage stage)
                -> void override
            {
                written_timestamps.push_back({query_pool, query_index, stage});
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->written_timestamps.push_back({query_pool, query_index, stage});
                }
            }

            auto begin_query(rhi::query_pool_handle query_pool, uint32_t query_index) -> void override
            {
                begun_queries.push_back({query_pool, query_index});
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->begun_queries.push_back({query_pool, query_index});
                }
            }

            auto end_query(rhi::query_pool_handle query_pool, uint32_t query_index) -> void override
            {
                ended_queries.push_back({query_pool, query_index});
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->ended_queries.push_back({query_pool, query_index});
                }
            }

            auto reset_query_pool(rhi::query_pool_handle query_pool, uint32_t first_query, uint32_t query_count)
                -> void override
            {
                reset_queries.push_back({query_pool, first_query, query_count});
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->reset_queries.push_back({query_pool, first_query, query_count});
                }
            }

            vector<string> debug_regions;
            vector<string> debug_markers;
            uint32_t begin_debug_region_calls = 0;
            uint32_t end_debug_region_calls = 0;
            uint32_t insert_debug_marker_calls = 0;

            auto begin_debug_region(const rhi::debug_label& label) -> void override
            {
                begin_debug_region_calls++;
                debug_regions.push_back(string{label.name.data(), label.name.size()});
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->begin_debug_region_calls++;
                    parent->debug_regions.push_back(string{label.name.data(), label.name.size()});
                }
            }

            auto end_debug_region() -> void override
            {
                end_debug_region_calls++;
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->end_debug_region_calls++;
                }
            }

            auto insert_debug_marker(const rhi::debug_label& label) -> void override
            {
                insert_debug_marker_calls++;
                debug_markers.push_back(string{label.name.data(), label.name.size()});
                if (parent != nullptr && mtx != nullptr)
                {
                    auto lock = lock_guard{*mtx};
                    parent->insert_debug_marker_calls++;
                    parent->debug_markers.push_back(string{label.name.data(), label.name.size()});
                }
            }
        };

        class mock_execution_port final : public rhi::execution_port
        {
          public:
            mock_cmd_list cmd;
            mutex mtx;
            vector<unique_ptr<mock_cmd_list>> allocated_cmds;
            uint32_t submit_calls = 0;
            vector<const rhi::command_list*> submitted_commands;
            vector<rhi::device_sync_point> last_wait_sync;
            vector<vector<rhi::device_sync_point>> all_wait_syncs;
            vector<rhi::device_sync_point> last_signal_sync;
            vector<string> debug_regions;
            vector<string> debug_markers;
            uint32_t begin_debug_region_calls = 0;
            uint32_t end_debug_region_calls = 0;
            uint32_t insert_debug_marker_calls = 0;

            auto wait_idle() -> void override
            {
            }

            auto begin_debug_region(const rhi::debug_label& label) -> void override
            {
                begin_debug_region_calls++;
                debug_regions.push_back(string{label.name.data(), label.name.size()});
            }

            auto end_debug_region() -> void override
            {
                end_debug_region_calls++;
            }

            auto insert_debug_marker(const rhi::debug_label& label) -> void override
            {
                insert_debug_marker_calls++;
                debug_markers.push_back(string{label.name.data(), label.name.size()});
            }

            [[nodiscard]] auto acquire_command_list(
                [[maybe_unused]] uint32_t thread_id = 0,
                [[maybe_unused]] rhi::command_list_lifetime lifetime = rhi::command_list_lifetime::transient)
                -> rhi::command_list& override
            {
                auto lock = lock_guard{mtx};
                auto new_cmd = make_unique<mock_cmd_list>();
                new_cmd->parent = &cmd;
                new_cmd->mtx = &mtx;
                auto& ref = *new_cmd;
                allocated_cmds.push_back(tempest::move(new_cmd));
                return ref;
            }

            [[nodiscard]] auto submit([[maybe_unused]] span<const rhi::command_list*> commands,
                                      span<const rhi::device_sync_point> wait_semaphores,
                                      span<const rhi::device_sync_point> signal_semaphores)
                -> expected<void, rhi::submit_error> override
            {
                auto lock = lock_guard{mtx};
                submit_calls++;
                submitted_commands.clear();
                for (const auto* c : commands)
                {
                    submitted_commands.push_back(c);
                }
                last_wait_sync.clear();
                auto current_waits = vector<rhi::device_sync_point>{};
                for (const auto& w : wait_semaphores)
                {
                    last_wait_sync.push_back(w);
                    current_waits.push_back(w);
                }
                all_wait_syncs.push_back(tempest::move(current_waits));
                last_signal_sync.clear();
                for (const auto& s : signal_semaphores)
                {
                    last_signal_sync.push_back(s);
                }
                return {};
            }

            [[nodiscard]] auto get_timeline_sync_point() const noexcept -> rhi::host_sync_point override
            {
                return {};
            }
        };

        struct test_context
        {
            logger log{};
            profiler::profiler_session prof{false};
            job::job_system jobs{log, prof,
                                 job::job_system_config{
                                     .performance_worker_count = 0,
                                     .efficiency_worker_count = 0,
                                 }};
        };

        struct mock_query_pool
        {
            rhi::query_type type{rhi::query_type::timestamp};
            uint32_t query_count{0};
            enum_mask<rhi::pipeline_statistic_flags> pipeline_statistics{rhi::pipeline_statistic_flags::none};
            vector<uint64_t> results{};
        };

        class mock_device_with_ports final : public rhi::device
        {
          public:
            mock_execution_port graphics_port;
            mock_execution_port compute_port;
            mock_execution_port transfer_port;

            uint64_t next_h = 1;
            uint32_t next_desc = 1;
            rhi::device_desc desc{
                .limits =
                    {
                        .max_image_dimension_2d = 16384,
                    },
            };

            auto wait_idle() -> void override
            {
            }
            auto wait_for_sync([[maybe_unused]] rhi::host_sync_point sync_point) -> void override
            {
            }

            [[nodiscard]] auto get_device_desc() const noexcept -> const rhi::device_desc& override
            {
                return desc;
            }

            [[nodiscard]] auto is_ray_tracing_supported() const -> bool override
            {
                return false;
            }
            [[nodiscard]] auto is_mesh_shading_supported() const -> bool override
            {
                return false;
            }
            [[nodiscard]] auto is_ray_query_supported() const -> bool override
            {
                return false;
            }

            [[nodiscard]] auto create_raw_surface([[maybe_unused]] rhi::native_wsi_handle native_window_handle)
                -> expected<rhi::raw_surface_handle, rhi::raw_surface_creation_error> override
            {
                return rhi::raw_surface_handle{.handle = next_h++};
            }

            [[nodiscard]] auto get_surface_capabilities([[maybe_unused]] rhi::raw_surface_handle surface)
                -> rhi::surface_capabilities override
            {
                return {};
            }

            [[nodiscard]] auto create_render_surface([[maybe_unused]] const rhi::render_surface_desc& desc)
                -> expected<unique_ptr<rhi::render_surface>, rhi::swapchain_error> override
            {
                return tempest::unexpected(rhi::swapchain_error::unspecified);
            }

            auto destroy_render_surface([[maybe_unused]] unique_ptr<rhi::render_surface> surface) -> void override
            {
            }
            auto destroy_raw_surface([[maybe_unused]] rhi::raw_surface_handle surface) -> void override
            {
            }

            [[nodiscard]] auto get_semaphore_value([[maybe_unused]] rhi::semaphore_handle semaphore) const
                -> uint64_t override
            {
                return 0;
            }

            struct semaphore_signal_record
            {
                rhi::semaphore_handle semaphore;
                uint64_t value;
            };
            vector<semaphore_signal_record> signaled_semaphores;

            auto signal_semaphore(rhi::semaphore_handle semaphore, uint64_t value) -> void override
            {
                signaled_semaphores.push_back({semaphore, value});
            }

            auto wait_semaphores([[maybe_unused]] span<const rhi::host_sync_point> sync_points,
                                 [[maybe_unused]] uint64_t timeout_ns = ~uint64_t{0},
                                 [[maybe_unused]] bool wait_any = false) -> rhi::wait_status override
            {
                return rhi::wait_status::success;
            }

            [[nodiscard]] auto get_graphics_execution_port() -> rhi::execution_port& override
            {
                return graphics_port;
            }

            [[nodiscard]] auto get_async_compute_execution_port() -> rhi::execution_port& override
            {
                return compute_port;
            }

            [[nodiscard]] auto get_async_transfer_execution_port() -> rhi::execution_port& override
            {
                return transfer_port;
            }

            [[nodiscard]] auto create_buffer(const rhi::buffer_desc& desc)
                -> expected<rhi::buffer_handle, rhi::resource_creation_error> override
            {
                auto h = rhi::buffer_handle{.handle = next_h++};
                if (!desc.name.empty())
                {
                    set_debug_name(h, desc.name);
                }
                return h;
            }

            [[nodiscard]] auto create_texture(const rhi::texture_desc& desc)
                -> expected<rhi::texture_handle, rhi::resource_creation_error> override
            {
                auto h = rhi::texture_handle{.handle = next_h++};
                if (!desc.name.empty())
                {
                    set_debug_name(h, desc.name);
                }
                return h;
            }

            [[nodiscard]] auto create_texture_view([[maybe_unused]] rhi::texture_handle texture,
                                                   [[maybe_unused]] const rhi::texture_view_desc& desc)
                -> expected<rhi::texture_view_handle, rhi::resource_creation_error> override
            {
                return rhi::texture_view_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_sampler([[maybe_unused]] const rhi::sampler_desc& desc)
                -> expected<rhi::sampler_handle, rhi::resource_creation_error> override
            {
                return rhi::sampler_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_graphics_pipeline([[maybe_unused]] const rhi::graphics_pipeline_desc& desc)
                -> expected<rhi::graphics_pipeline_handle, rhi::pipeline_creation_error> override
            {
                return rhi::graphics_pipeline_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_compute_pipeline([[maybe_unused]] const rhi::compute_pipeline_desc& desc)
                -> expected<rhi::compute_pipeline_handle, rhi::pipeline_creation_error> override
            {
                return rhi::compute_pipeline_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_event() -> expected<rhi::event_handle, rhi::resource_creation_error> override
            {
                return rhi::event_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_timeline_semaphore()
                -> expected<rhi::semaphore_handle, rhi::resource_creation_error> override
            {
                return rhi::semaphore_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_binary_semaphore()
                -> expected<rhi::semaphore_handle, rhi::resource_creation_error> override
            {
                return rhi::semaphore_handle{.handle = next_h++};
            }

            auto destroy_buffer([[maybe_unused]] rhi::buffer_handle buffer) -> void override
            {
            }
            auto destroy_texture([[maybe_unused]] rhi::texture_handle texture) -> void override
            {
            }
            auto destroy_texture_view([[maybe_unused]] rhi::texture_view_handle view) -> void override
            {
            }
            auto destroy_sampler([[maybe_unused]] rhi::sampler_handle sampler) -> void override
            {
            }
            auto destroy_graphics_pipeline([[maybe_unused]] rhi::graphics_pipeline_handle pipeline) -> void override
            {
            }
            auto destroy_compute_pipeline([[maybe_unused]] rhi::compute_pipeline_handle pipeline) -> void override
            {
            }
            auto destroy_event([[maybe_unused]] rhi::event_handle event) -> void override
            {
            }
            auto destroy_semaphore([[maybe_unused]] rhi::semaphore_handle semaphore) -> void override
            {
            }

            [[nodiscard]] auto allocate_descriptor([[maybe_unused]] rhi::descriptor_type type)
                -> expected<rhi::descriptor_handle, rhi::descriptor_allocation_error> override
            {
                return rhi::descriptor_handle{.index = next_desc++, .generation = 1};
            }

            auto free_descriptor([[maybe_unused]] rhi::descriptor_type type,
                                 [[maybe_unused]] rhi::descriptor_handle descriptor) -> void override
            {
            }
            auto write_sampler_descriptor([[maybe_unused]] rhi::descriptor_handle slot,
                                          [[maybe_unused]] rhi::sampler_handle sampler) -> void override
            {
            }
            auto write_sampled_image_descriptor([[maybe_unused]] rhi::descriptor_handle slot,
                                                [[maybe_unused]] rhi::texture_view_handle view,
                                                [[maybe_unused]] rhi::image_layout layout) -> void override
            {
            }
            auto write_storage_image_descriptor([[maybe_unused]] rhi::descriptor_handle slot,
                                                [[maybe_unused]] rhi::texture_view_handle view,
                                                [[maybe_unused]] rhi::image_layout layout) -> void override
            {
            }

            flat_unordered_map<uint64_t, string> object_debug_names;
            mutable mutex debug_names_mutex{};

            auto set_debug_name(rhi::buffer_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::texture_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::texture_view_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::sampler_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::graphics_pipeline_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::compute_pipeline_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::event_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }
            auto set_debug_name(rhi::semaphore_handle handle, cstring_view name) -> void override
            {
                auto guard = lock_guard{debug_names_mutex};
                object_debug_names[handle.handle] = string{name.data(), name.size()};
            }

            flat_unordered_map<uint64_t, mock_query_pool> query_pools{};
            uint32_t query_pools_created{0};
            uint32_t query_pools_destroyed{0};

            [[nodiscard]] auto create_query_pool(const rhi::query_pool_desc& pool_desc)
                -> expected<rhi::query_pool_handle, rhi::query_error> override
            {
                query_pools_created++;
                const auto h = next_h++;
                auto pool = mock_query_pool{
                    .type = pool_desc.type,
                    .query_count = pool_desc.query_count,
                    .pipeline_statistics = pool_desc.pipeline_statistics,
                    .results = vector<uint64_t>(pool_desc.query_count * 16, 1000ULL),
                };
                query_pools[h] = tempest::move(pool);
                return rhi::query_pool_handle{.handle = h};
            }

            auto destroy_query_pool(rhi::query_pool_handle pool) -> void override
            {
                if (pool.handle != 0)
                {
                    query_pools_destroyed++;
                    query_pools.erase(pool.handle);
                }
            }

            [[nodiscard]] auto get_query_pool_results(rhi::query_pool_handle pool, uint32_t first_query,
                                                      [[maybe_unused]] uint32_t query_count, span<uint64_t> results,
                                                      [[maybe_unused]] bool wait)
                -> expected<void, rhi::query_error> override
            {
                auto it = query_pools.find(pool.handle);
                if (it == query_pools.end())
                {
                    return tempest::unexpected(rhi::query_error::invalid_pool);
                }
                for (size_t i = 0; i < results.size(); ++i)
                {
                    if (first_query + i < it->second.results.size())
                    {
                        results[i] = it->second.results[first_query + i];
                    }
                }
                return {};
            }

            [[nodiscard]] auto get_timestamp_period_ns() const noexcept -> float override
            {
                return 1.0F;
            }

            [[nodiscard]] auto convert_gpu_timestamp_to_cpu_ns(uint64_t gpu_timestamp_ticks) const noexcept
                -> uint64_t override
            {
                return gpu_timestamp_ticks;
            }
        };
    } // namespace

    TEST(executor_test, execute_raster_and_compute_pipeline)
    {
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct gbuffer_data
        {
            rg_texture_id albedo;
            rg_texture_id depth;
        };

        bool gbuffer_executed = false;
        rg.add_graphics_pass<gbuffer_data>(
            "GBufferPass",
            [](pass_builder& builder, gbuffer_data& data) {
                const auto alb = builder.create_texture(rg_texture_desc{
                    .size = rg_texture_size::surface_relative(1.0F, 1.0F),
                    .format = rhi::data_format::rgba8_unorm,
                    .name = "Albedo",
                });
                const auto dep = builder.create_texture(rg_texture_desc{
                    .size = rg_texture_size::surface_relative(1.0F, 1.0F),
                    .format = rhi::data_format::depth32_float,
                    .name = "Depth",
                });

                data.albedo = builder.set_color_attachment(0, rg_color_attachment{.texture = alb});
                data.depth = builder.set_depth_stencil_attachment(rg_depth_stencil_attachment{.texture = dep});
            },
            [&gbuffer_executed](const gbuffer_data& data, pass_execution_context& ctx,
                                [[maybe_unused]] rhi::command_list& cmd) {
                gbuffer_executed = true;
                const auto alb_h = ctx.get_texture(data.albedo);
                const auto dep_h = ctx.get_texture(data.depth);
                ASSERT_TRUE(alb_h.has_value());
                ASSERT_TRUE(dep_h.has_value());
                EXPECT_NE(alb_h->handle, 0ULL);
                EXPECT_NE(dep_h->handle, 0ULL);

                const auto alb_sz = ctx.get_resolved_size(data.albedo);
                ASSERT_TRUE(alb_sz.has_value());
                EXPECT_EQ(alb_sz->width, 1920U);
                EXPECT_EQ(alb_sz->height, 1080U);
            });

        struct lighting_data
        {
            rg_texture_id albedo_in;
            rg_texture_id depth_in;
            rg_texture_id lit_hdr;
        };

        bool lighting_executed = false;
        rg.add_compute_pass<lighting_data>(
            "LightingPass",
            [](pass_builder& builder, lighting_data& data) {
                data.albedo_in = builder.read(rg_texture_id{.id = 0, .version = 1}, rhi::pipeline_stage::compute,
                                              rhi::resource_access::read, rhi::image_layout::general);
                data.depth_in = builder.read(rg_texture_id{.id = 1, .version = 1}, rhi::pipeline_stage::compute,
                                             rhi::resource_access::read, rhi::image_layout::general);

                const auto lit = builder.create_texture(rg_texture_desc{
                    .size = rg_texture_size::surface_relative(1.0F, 1.0F),
                    .name = "LitHDR",
                });
                data.lit_hdr = builder.write(lit, rhi::pipeline_stage::compute, rhi::resource_access::write,
                                             rhi::image_layout::general);
                builder.mark_sink();
            },
            [&lighting_executed](const lighting_data& data, pass_execution_context& ctx,
                                 [[maybe_unused]] rhi::command_list& cmd) {
                lighting_executed = true;
                const auto desc_slot = ctx.get_texture_descriptor(data.albedo_in);
                ASSERT_TRUE(desc_slot.has_value());
                EXPECT_NE(*desc_slot, invalid_descriptor_index);
            });

        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        EXPECT_TRUE(gbuffer_executed);
        EXPECT_TRUE(lighting_executed);

        // Verify command recording: begin/end render pass for GBuffer, pipeline barrier for transitions
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.cmd.begin_render_pass_calls, 1U);
        EXPECT_EQ(dev.graphics_port.cmd.end_render_pass_calls, 1U);
        EXPECT_GT(dev.graphics_port.cmd.pipeline_barrier_calls, 0U);
    }

    TEST(executor_test, execute_multi_queue_cross_synchronization)
    {
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct transfer_data
        {
            rg_buffer_id buf;
        };

        rg.add_transfer_pass<transfer_data>(
            "UploadPass",
            [](pass_builder& builder, transfer_data& data) {
                const auto b = builder.create_buffer(rg_buffer_desc{.size = 1024, .name = "DataBuf"});
                data.buf = builder.write(b, rhi::pipeline_stage::copy, rhi::resource_access::write);
            },
            []([[maybe_unused]] const transfer_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        struct compute_data
        {
            rg_buffer_id buf_in;
        };

        rg.add_compute_pass<compute_data>(
            "ProcessPass",
            [](pass_builder& builder, compute_data& data) {
                data.buf_in = builder.read_write(rg_buffer_id{.id = 0, .version = 1}, rhi::pipeline_stage::compute,
                                                 rhi::resource_access::read_write);
            },
            []([[maybe_unused]] const compute_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        struct graphics_data
        {
            rg_buffer_id buf_read;
        };

        rg.add_graphics_pass<graphics_data>(
            "RenderPass",
            [](pass_builder& builder, graphics_data& data) {
                data.buf_read = builder.read(rg_buffer_id{.id = 0, .version = 2}, rhi::pipeline_stage::vertex,
                                             rhi::resource_access::read);
                builder.mark_sink();
            },
            []([[maybe_unused]] const graphics_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        // 3 separate queue submissions: Transfer -> Compute -> Graphics
        EXPECT_EQ(dev.transfer_port.submit_calls, 1U);
        EXPECT_EQ(dev.compute_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);

        // Transfer signaled semaphore
        EXPECT_EQ(dev.transfer_port.last_signal_sync.size(), 1U);

        // Compute waited on Transfer semaphore and signaled Graphics semaphore
        EXPECT_EQ(dev.compute_port.last_wait_sync.size(), 1U);
        EXPECT_EQ(dev.compute_port.last_signal_sync.size(), 1U);

        // Graphics waited on Compute semaphore
        EXPECT_EQ(dev.graphics_port.last_wait_sync.size(), 1U);
    }

    TEST(executor_test, execute_conditional_pass_skipped_at_runtime)
    {
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct src_data
        {
            rg_texture_id tex;
        };

        rg.add_graphics_pass<src_data>(
            "SourcePass",
            [](pass_builder& builder, src_data& data) {
                const auto t = builder.create_texture(rg_texture_desc{.name = "TexSrc"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
            },
            [](const src_data&, pass_execution_context&, rhi::command_list&) {});

        struct disabled_data
        {
            rg_texture_id output;
        };

        bool disabled_executed = false;
        rg.add_graphics_pass<disabled_data>(
            "DisabledPass",
            [](pass_builder& builder, disabled_data& data) {
                data.output = builder.passthrough(rg_texture_id{.id = 0, .version = 1});
                builder.set_enable_condition([] { return false; });
            },
            [&disabled_executed](const disabled_data&, pass_execution_context&, rhi::command_list&) {
                disabled_executed = true;
            });

        struct sink_data
        {
            rg_texture_id in_tex;
        };

        bool consumer_executed = false;
        rg.add_graphics_pass<sink_data>(
            "ConsumerPass",
            [](pass_builder& builder, sink_data& data) {
                data.in_tex = builder.read(rg_texture_id{.id = 0, .version = 2}, rhi::pipeline_stage::fragment,
                                           rhi::resource_access::read, rhi::image_layout::general);
                builder.mark_sink();
            },
            [&consumer_executed](const sink_data& data, pass_execution_context& ctx,
                                 [[maybe_unused]] rhi::command_list& cmd) {
                consumer_executed = true;
                const auto handle = ctx.get_texture(data.in_tex);
                ASSERT_TRUE(handle.has_value());
                EXPECT_NE(handle->handle, 0ULL);
            });

        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        EXPECT_FALSE(disabled_executed);
        EXPECT_TRUE(consumer_executed);
    }

    TEST(executor_test, automatic_pass_debug_regions_and_markers)
    {
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct pass_a_data
        {
            rg_texture_id tex;
        };

        rg.add_graphics_pass<pass_a_data>(
            "GeometryPass",
            [](pass_builder& builder, pass_a_data& data) {
                const auto t = builder.create_texture(rg_texture_desc{.name = "GBufferAlbedo"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
            },
            [](const pass_a_data&, pass_execution_context&, rhi::command_list& cmd) {
                cmd.insert_debug_marker(rhi::debug_label{.name = "DrawMeshes"});
            });

        struct pass_b_data
        {
            rg_texture_id in_tex;
            rg_texture_id out_tex;
        };

        rg.add_compute_pass<pass_b_data>(
            "LightingPass",
            [](pass_builder& builder, pass_b_data& data) {
                data.in_tex = builder.read(rg_texture_id{.id = 0, .version = 1}, rhi::pipeline_stage::compute,
                                           rhi::resource_access::read, rhi::image_layout::general);
                const auto out = builder.create_texture(rg_texture_desc{.name = "HDRColor"});
                data.out_tex = builder.write(out, rhi::pipeline_stage::compute, rhi::resource_access::write,
                                             rhi::image_layout::general);
                builder.mark_sink();
            },
            [](const pass_b_data&, pass_execution_context&, rhi::command_list& cmd) {
                cmd.insert_debug_marker(rhi::debug_label{.name = "DispatchCompute"});
            });

        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

#if defined(TEMPEST_ENABLE_DEBUG_MARKERS)
        // Check graphics pass regions and markers
        EXPECT_EQ(dev.graphics_port.cmd.begin_debug_region_calls, 1U);
        EXPECT_EQ(dev.graphics_port.cmd.end_debug_region_calls, 1U);
        ASSERT_GE(dev.graphics_port.cmd.debug_regions.size(), 1U);
        EXPECT_EQ(dev.graphics_port.cmd.debug_regions[0], "GeometryPass");
        ASSERT_GE(dev.graphics_port.cmd.debug_markers.size(), 1U);
        EXPECT_EQ(dev.graphics_port.cmd.debug_markers[0], "DrawMeshes");

        // Check compute pass regions and markers
        EXPECT_EQ(dev.compute_port.cmd.begin_debug_region_calls, 1U);
        EXPECT_EQ(dev.compute_port.cmd.end_debug_region_calls, 1U);
        ASSERT_GE(dev.compute_port.cmd.debug_regions.size(), 1U);
        EXPECT_EQ(dev.compute_port.cmd.debug_regions[0], "LightingPass");
        ASSERT_GE(dev.compute_port.cmd.debug_markers.size(), 1U);
        EXPECT_EQ(dev.compute_port.cmd.debug_markers[0], "DispatchCompute");

        // Check queue batch regions
        EXPECT_GE(dev.graphics_port.begin_debug_region_calls, 1U);
        EXPECT_GE(dev.graphics_port.end_debug_region_calls, 1U);
        EXPECT_GE(dev.compute_port.begin_debug_region_calls, 1U);
        EXPECT_GE(dev.compute_port.end_debug_region_calls, 1U);

        // Check dynamic resource naming
        EXPECT_FALSE(dev.object_debug_names.empty());
#endif
    }

    // =========================================================================
    // Automated Pass Profiling & Pipeline Statistics Tests
    // =========================================================================

    /// @brief Verify automated start/end timestamp insertion across all compiled DAG passes.
    TEST(executor_test, automated_start_end_timestamp_insertion_across_all_passes)
    {
        // Setup device and render graph with multiple passes
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct pass_data
        {
            rg_texture_id tex;
        };

        rg.add_graphics_pass<pass_data>(
            "PassA",
            [](pass_builder& builder, pass_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "TexA"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
            },
            [](const pass_data&, pass_execution_context&, rhi::command_list&) {});

        rg.add_graphics_pass<pass_data>(
            "PassB",
            [](pass_builder& builder, pass_data& data) {
                data.tex = builder.read_write(rg_texture_id{.id = 0, .version = 1}, rhi::pipeline_stage::fragment,
                                               rhi::resource_access::read_write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [](const pass_data&, pass_execution_context&, rhi::command_list&) {});

        // Act: Execute frame
        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        // Assert: Verify 6 timestamp writes (2 for submit zone + 4 for 2 passes) and query pool reset
        const auto& cmd = dev.graphics_port.cmd;
        EXPECT_EQ(cmd.written_timestamps.size(), 6U);
        EXPECT_EQ(cmd.written_timestamps[0].stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_EQ(cmd.written_timestamps[0].query_index, 0U);
        EXPECT_EQ(cmd.written_timestamps[1].stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_EQ(cmd.written_timestamps[1].query_index, 1U);

        EXPECT_EQ(cmd.written_timestamps[2].stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_EQ(cmd.written_timestamps[2].query_index, 2U);
        EXPECT_EQ(cmd.written_timestamps[3].stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_EQ(cmd.written_timestamps[3].query_index, 3U);
        EXPECT_EQ(cmd.written_timestamps[4].stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_EQ(cmd.written_timestamps[4].query_index, 4U);
        EXPECT_EQ(cmd.written_timestamps[5].stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_EQ(cmd.written_timestamps[5].query_index, 5U);

        EXPECT_GE(cmd.reset_queries.size(), 1U);
    }

    /// @brief Verify cross-queue pass attribution to Graphics and Async Compute execution port tracks with nested
    /// submit zones.
    TEST(executor_test, cross_queue_pass_attribution_to_execution_port_tracks)
    {
        // Setup profiler session and multi-queue render graph
        auto dev = mock_device_with_ports{};
        auto profiler = profiler::profiler_session{true};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct async_data
        {
            rg_buffer_id buf;
        };
        rg.add_compute_pass<async_data>(
            "AsyncComputePass",
            [](pass_builder& builder, async_data& data) {
                auto b = builder.create_buffer(rg_buffer_desc{.size = 256, .name = "BufCompute"});
                data.buf = builder.write(b, rhi::pipeline_stage::compute, rhi::resource_access::write);
                builder.set_execution_queue(queue_type::async_compute);
            },
            [](const async_data&, pass_execution_context&, rhi::command_list&) {});

        struct gfx_data
        {
            rg_buffer_id buf;
            rg_texture_id tex;
        };
        rg.add_graphics_pass<gfx_data>(
            "GraphicsPass",
            [](pass_builder& builder, gfx_data& data) {
                data.buf = builder.read(rg_buffer_id{.id = 0, .version = 1}, rhi::pipeline_stage::vertex,
                                        rhi::resource_access::read);
                auto t = builder.create_texture(rg_texture_desc{.name = "TexGfx"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            [](const gfx_data&, pass_execution_context&, rhi::command_list&) {});

        auto sync_opts = frame_sync_options{
            .flight_slot_index = 0,
            .frames_in_flight = 2,
            .profiler = &profiler,
        };

        // Act: Record frame 0
        const auto exec_res0 = rg.execute_sync(dev, sync_opts);
        ASSERT_TRUE(exec_res0.has_value());

        // Execute frame 1 on same slot to trigger readback of frame 0
        const auto exec_res1 = rg.execute_sync(dev, sync_opts);
        ASSERT_TRUE(exec_res1.has_value());

        // Assert: Drain profiler chunks and verify track IDs
        auto chunks = profiler.drain_completed_chunks();
        ASSERT_GE(chunks.size(), 2U);

        auto has_compute_track = false;
        auto has_graphics_track = false;
        const auto compute_track_id = get_queue_track_id(queue_type::async_compute);
        const auto graphics_track_id = get_queue_track_id(queue_type::graphics);

        // Verify JS safe integer range limit (within 53 bits: < 2^53 = 9007199254740992)
        EXPECT_LT(compute_track_id, 1ULL << 53);
        EXPECT_LT(graphics_track_id, 1ULL << 53);
        EXPECT_EQ(compute_track_id, 0x8000'0002ULL);
        EXPECT_EQ(graphics_track_id, 0x8000'0001ULL);

        for (const auto& chunk : chunks)
        {
            if (chunk->get_thread_id() == compute_track_id)
            {
                has_compute_track = true;
                ASSERT_GE(chunk->zones().size(), 2U);
                EXPECT_EQ(chunk->zones()[0].name, "Async Compute Submit");
                EXPECT_EQ(chunk->zones()[0].depth, 0U);
                EXPECT_EQ(chunk->zones()[1].name, "AsyncComputePass");
                EXPECT_EQ(chunk->zones()[1].depth, 1U);
            }
            else if (chunk->get_thread_id() == graphics_track_id)
            {
                has_graphics_track = true;
                ASSERT_GE(chunk->zones().size(), 2U);
                EXPECT_EQ(chunk->zones()[0].name, "Graphics Submit");
                EXPECT_EQ(chunk->zones()[0].depth, 0U);
                EXPECT_EQ(chunk->zones()[1].name, "GraphicsPass");
                EXPECT_EQ(chunk->zones()[1].depth, 1U);
            }
        }

        EXPECT_TRUE(has_compute_track);
        EXPECT_TRUE(has_graphics_track);
    }

    /// @brief Verify selective pipeline statistics query capture on opted-in passes.
    TEST(executor_test, selective_pipeline_statistics_query_capture_on_opted_in_passes)
    {
        // Setup device, profiler, and passes with and without pipeline stats
        auto dev = mock_device_with_ports{};
        auto profiler = profiler::profiler_session{true};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct pass_data
        {
            rg_texture_id tex;
        };

        rg.add_graphics_pass<pass_data>(
            "GeometryPass",
            [](pass_builder& builder, pass_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "TexGeo"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.enable_pipeline_statistics(rhi::pipeline_statistic_flags::input_assembly_vertices |
                                                   rhi::pipeline_statistic_flags::fragment_shader_invocations);
            },
            [](const pass_data&, pass_execution_context&, rhi::command_list&) {});

        rg.add_graphics_pass<pass_data>(
            "PostProcessPass",
            [](pass_builder& builder, pass_data& data) {
                data.tex = builder.read_write(rg_texture_id{.id = 0, .version = 1}, rhi::pipeline_stage::fragment,
                                              rhi::resource_access::read_write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [](const pass_data&, pass_execution_context&, rhi::command_list&) {});

        auto sync_opts = frame_sync_options{
            .flight_slot_index = 0,
            .frames_in_flight = 2,
            .profiler = &profiler,
        };

        // Act: Record frame 0
        const auto exec_res0 = rg.execute_sync(dev, sync_opts);
        ASSERT_TRUE(exec_res0.has_value());

        // Verify command list recorded begin_query/end_query for GeometryPass but not PostProcessPass
        const auto& cmd = dev.graphics_port.cmd;
        EXPECT_EQ(cmd.begun_queries.size(), 1U);
        EXPECT_EQ(cmd.ended_queries.size(), 1U);

        // Mock query results for stats pool
        for (auto& [h, pool] : dev.query_pools)
        {
            if (pool.type == rhi::query_type::pipeline_statistics)
            {
                pool.results[0] = 12345; // Input Assembly Vertices
                pool.results[1] = 67890; // Fragment Shader Invocations
            }
        }

        // Execute next frame to trigger readback
        const auto exec_res1 = rg.execute_sync(dev, sync_opts);
        ASSERT_TRUE(exec_res1.has_value());

        // Assert: Verify metrics attached to GeometryPass zone record
        auto chunks = profiler.drain_completed_chunks();
        ASSERT_FALSE(chunks.empty());

        auto found_metrics = false;
        for (const auto& chunk : chunks)
        {
            for (const auto& zone : chunk->zones())
            {
                if (zone.name == "GeometryPass")
                {
                    ASSERT_EQ(zone.metrics.size(), 2U);
                    EXPECT_EQ(zone.metrics[0].name, "Input Assembly Vertices");
                    EXPECT_DOUBLE_EQ(zone.metrics[0].value, 12345.0);
                    EXPECT_EQ(zone.metrics[1].name, "Fragment Shader Invocations");
                    EXPECT_DOUBLE_EQ(zone.metrics[1].value, 67890.0);
                    found_metrics = true;
                }
                else if (zone.name == "PostProcessPass")
                {
                    EXPECT_TRUE(zone.metrics.empty());
                }
            }
        }
        EXPECT_TRUE(found_metrics);
    }

    /// @brief Verify multi-frame flight slot query ring recycling across 10+ frames without leaks or stalls.
    TEST(executor_test, multi_frame_flight_slot_query_ring_recycling)
    {
        // Setup device and executor
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto executor = render_graph_executor{};
        constexpr auto frames_in_flight = 3U;
        constexpr auto num_frames = 15U;

        struct pass_data
        {
            rg_texture_id tex;
        };

        // Act: Loop over 15 frames cycling through 3 flight slots
        for (uint32_t frame = 0; frame < num_frames; ++frame)
        {
            auto rg = render_graph{ctx.jobs, 1920, 1080};
            rg.add_graphics_pass<pass_data>(
                "RenderPass",
                [](pass_builder& builder, pass_data& data) {
                    auto t = builder.create_texture(rg_texture_desc{.name = "Target"});
                    data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                             rhi::image_layout::general);
                    builder.enable_pipeline_statistics(rhi::pipeline_statistic_flags::input_assembly_vertices);
                    builder.mark_sink();
                },
                [](const pass_data&, pass_execution_context&, rhi::command_list&) {});

            const auto slot = frame % frames_in_flight;
            auto sync_opts = frame_sync_options{
                .flight_slot_index = slot,
                .frames_in_flight = frames_in_flight,
            };

            const auto exec_res = executor.execute_sync(dev, rg, sync_opts);
            ASSERT_TRUE(exec_res.has_value());
        }

        // Assert: Query pools are stable and reused across slots without unbounded allocations
        EXPECT_LE(dev.query_pools_created, frames_in_flight * 2);

        executor.release(dev);
        EXPECT_EQ(dev.query_pools.size(), 0U);
    }

    // =========================================================================
    // Concurrent Primary Command Buffer Recording Tests (Phase 5)
    // =========================================================================

    /// @brief Verify that multiple independent passes in a batch are recorded concurrently into
    /// separate primary command buffers by worker threads and submitted in a single port.submit call.
    TEST(executor_test, concurrent_primary_command_buffer_recording)
    {
        // Setup device, 4-worker job system, and render graph with 3 parallel passes
        auto dev = mock_device_with_ports{};
        auto log = logger{};
        auto prof = profiler::profiler_session{false};
        auto jobs = job::job_system{log, prof,
                                     job::job_system_config{
                                         .performance_worker_count = 4U,
                                         .efficiency_worker_count = 0U,
                                     }};
        auto rg = render_graph{jobs, 1920, 1080};

        struct pass_a_data
        {
            rg_texture_id tex;
        };
        struct pass_b_data
        {
            rg_texture_id tex;
        };
        struct pass_c_data
        {
            rg_texture_id tex;
        };

        auto pass_a_executed = false;
        auto pass_b_executed = false;
        auto pass_c_executed = false;

        rg.add_graphics_pass<pass_a_data>(
            "GBufferPass",
            [](pass_builder& builder, pass_a_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "Albedo"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_a_executed](const pass_a_data&, pass_execution_context&, rhi::command_list&) {
                pass_a_executed = true;
            });

        rg.add_graphics_pass<pass_b_data>(
            "ShadowPass",
            [](pass_builder& builder, pass_b_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "ShadowAtlas"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_b_executed](const pass_b_data&, pass_execution_context&, rhi::command_list&) {
                pass_b_executed = true;
            });

        rg.add_graphics_pass<pass_c_data>(
            "UIPass",
            [](pass_builder& builder, pass_c_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "UIAttachment"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_c_executed](const pass_c_data&, pass_execution_context&, rhi::command_list&) {
                pass_c_executed = true;
            });

        // Act: Synchronously execute the graph (which dispatches passes to workers and awaits when_all)
        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        // Assert: All passes executed, exactly one unified queue submission occurred,
        // and submitted commands include prologue + 3 passes + epilogue
        EXPECT_TRUE(pass_a_executed);
        EXPECT_TRUE(pass_b_executed);
        EXPECT_TRUE(pass_c_executed);

        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submitted_commands.size(), 5U);
        EXPECT_GE(dev.graphics_port.allocated_cmds.size(), 5U);

        // Verify prologue is first and epilogue is last in submitted commands
        EXPECT_EQ(dev.graphics_port.submitted_commands.front(), dev.graphics_port.allocated_cmds[0].get());
        EXPECT_EQ(dev.graphics_port.submitted_commands.back(), dev.graphics_port.allocated_cmds.back().get());
    }

    /// @brief Verify that prologue command buffer contains query resets and submit start timestamp,
    /// while epilogue command buffer contains submit end timestamp and presentation layout transition.
    TEST(executor_test, prologue_query_reset_and_epilogue_present)
    {
        // Setup device, 2-worker job system, profiler, and presentation swapchain texture
        auto dev = mock_device_with_ports{};
        auto log = logger{};
        auto prof = profiler::profiler_session{true};
        auto jobs = job::job_system{log, prof,
                                     job::job_system_config{
                                         .performance_worker_count = 2U,
                                         .efficiency_worker_count = 0U,
                                     }};
        auto rg = render_graph{jobs, 1920, 1080};

        struct pass_data
        {
            rg_texture_id tex;
        };

        rg.add_graphics_pass<pass_data>(
            "MainPass",
            [](pass_builder& builder, pass_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "MainColor"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            [](const pass_data&, pass_execution_context&, rhi::command_list&) {});

        const auto presented_tex = rhi::texture_handle{.handle = 999};
        auto sync_opts = frame_sync_options{
            .signal_semaphore = rhi::semaphore_handle{.handle = 101},
            .presented_texture = presented_tex,
            .flight_slot_index = 0,
            .frames_in_flight = 2,
            .profiler = &prof,
        };

        // Act: Execute frame
        const auto exec_res = rg.execute_sync(dev, sync_opts);
        ASSERT_TRUE(exec_res.has_value());

        // Assert: Verify prologue (cmds[0]) and epilogue (cmds.back()) buffers
        ASSERT_GE(dev.graphics_port.allocated_cmds.size(), 3U);
        const auto& prologue_cmd = *dev.graphics_port.allocated_cmds[0];
        const auto& epilogue_cmd = *dev.graphics_port.allocated_cmds.back();

        // Prologue contains query pool reset and submit start timestamp
        EXPECT_GE(prologue_cmd.reset_queries.size(), 1U);
        EXPECT_GE(prologue_cmd.written_timestamps.size(), 1U);
        EXPECT_EQ(prologue_cmd.written_timestamps[0].stage, rhi::pipeline_stage::bottom_of_pipe);

        // Epilogue contains submit end timestamp and pipeline barrier for image_layout::present
        EXPECT_GE(epilogue_cmd.written_timestamps.size(), 1U);
        EXPECT_EQ(epilogue_cmd.written_timestamps.back().stage, rhi::pipeline_stage::bottom_of_pipe);
        EXPECT_GE(epilogue_cmd.pipeline_barrier_calls, 1U);
    }

    /// @brief Verify multi-queue execution with concurrent primary buffer recording across
    /// independent graphics and compute queue execution ports.
    TEST(executor_test, multi_queue_concurrent_recording)
    {
        // Setup multi-worker job system and multi-queue DAG
        auto dev = mock_device_with_ports{};
        auto log = logger{};
        auto prof = profiler::profiler_session{false};
        auto jobs = job::job_system{log, prof,
                                     job::job_system_config{
                                         .performance_worker_count = 4U,
                                         .efficiency_worker_count = 0U,
                                     }};
        auto rg = render_graph{jobs, 1920, 1080};

        struct upload_data
        {
            rg_buffer_id buf;
        };
        rg.add_transfer_pass<upload_data>(
            "AsyncUpload",
            [](pass_builder& builder, upload_data& data) {
                auto b = builder.create_buffer(rg_buffer_desc{.size = 512, .name = "UploadBuf"});
                data.buf = builder.write(b, rhi::pipeline_stage::copy, rhi::resource_access::write);
            },
            []([[maybe_unused]] const upload_data&, pass_execution_context&, rhi::command_list&) {});

        struct compute_data
        {
            rg_buffer_id buf;
        };
        rg.add_compute_pass<compute_data>(
            "AsyncCompute",
            [](pass_builder& builder, compute_data& data) {
                data.buf = builder.read_write(rg_buffer_id{.id = 0, .version = 1}, rhi::pipeline_stage::compute,
                                              rhi::resource_access::read_write);
                builder.set_execution_queue(queue_type::async_compute);
            },
            []([[maybe_unused]] const compute_data&, pass_execution_context&, rhi::command_list&) {});

        struct gfx_data
        {
            rg_buffer_id buf;
            rg_texture_id tex;
        };
        rg.add_graphics_pass<gfx_data>(
            "GraphicsRender",
            [](pass_builder& builder, gfx_data& data) {
                data.buf = builder.read(rg_buffer_id{.id = 0, .version = 2}, rhi::pipeline_stage::vertex,
                                        rhi::resource_access::read);
                auto t = builder.create_texture(rg_texture_desc{.name = "FrameColor"});
                data.tex = builder.write(t, rhi::pipeline_stage::attachment_output, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const gfx_data&, pass_execution_context&, rhi::command_list&) {});

        // Act: Execute multi-queue graph
        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        // Assert: All three queues submitted exactly one batch
        EXPECT_EQ(dev.transfer_port.submit_calls, 1U);
        EXPECT_EQ(dev.compute_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);

        EXPECT_FALSE(dev.transfer_port.submitted_commands.empty());
        EXPECT_FALSE(dev.compute_port.submitted_commands.empty());
        EXPECT_FALSE(dev.graphics_port.submitted_commands.empty());
    }

    /// @brief Verify that when frame_sync.presented_texture is specified, the frame acquire
    /// wait semaphore is attached only to the batch that actually accesses the presented texture,
    /// rather than stalling earlier offscreen graphics batches (e.g. shadow map generation).
    TEST(executor_test, swapchain_wait_semaphore_deferred_to_presented_texture_batch)
    {
        // Setup: Multi-batch graph with offscreen graphics, compute, and presentation graphics
        auto dev = mock_device_with_ports{};
        auto log = logger{};
        auto prof = profiler::profiler_session{false};
        auto jobs = job::job_system{log, prof, job::job_system_config{.performance_worker_count = 0, .efficiency_worker_count = 0}};
        auto rg = render_graph{jobs, 1920, 1080};

        const auto presented_tex_handle = rhi::texture_handle{.handle = 888};
        const auto presented_view_handle = rhi::texture_view_handle{.handle = 889};
        const auto acquire_sem = rhi::semaphore_handle{.handle = 777};

        // Pass 1: Offscreen graphics pass (e.g., ShadowPass)
        struct shadow_data
        {
            rg_texture_id shadow_tex;
        };
        rg.add_graphics_pass<shadow_data>(
            "ShadowPass",
            [](pass_builder& builder, shadow_data& data) {
                auto t = builder.create_texture(rg_texture_desc{.name = "ShadowAtlas"});
                data.shadow_tex = builder.write(t, rhi::pipeline_stage::early_fragment_tests,
                                                rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const shadow_data&, pass_execution_context&, rhi::command_list&) {});

        // Pass 2: Compute pass to split the graphics queue into separate execution batches
        struct compute_data
        {
            rg_buffer_id buf;
        };
        rg.add_compute_pass<compute_data>(
            "IntermediateCompute",
            [](pass_builder& builder, compute_data& data) {
                auto b = builder.create_buffer(rg_buffer_desc{.size = 256, .name = "ComputeBuf"});
                data.buf = builder.write(b, rhi::pipeline_stage::compute, rhi::resource_access::write);
                builder.mark_sink();
            },
            []([[maybe_unused]] const compute_data&, pass_execution_context&, rhi::command_list&) {});

        // Pass 3: Presentation graphics pass writing to the imported presented texture
        struct present_data
        {
            rg_texture_id sc_tex;
        };
        const auto sc_imported = rg.import_texture(presented_tex_handle, presented_view_handle, rhi::image_layout::undefined);
        rg.add_graphics_pass<present_data>(
            "PresentPass",
            [sc_imported](pass_builder& builder, present_data& data) {
                data.sc_tex = builder.write(sc_imported, rhi::pipeline_stage::attachment_output,
                                            rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const present_data&, pass_execution_context&, rhi::command_list&) {});

        const auto sync_opts = frame_sync_options{
            .wait_semaphore = acquire_sem,
            .wait_stages = rhi::pipeline_stage::attachment_output,
            .presented_texture = presented_tex_handle,
            .flight_slot_index = 0,
            .frames_in_flight = 2,
        };

        // Act: Execute graph
        const auto exec_res = rg.execute_sync(dev, sync_opts);
        ASSERT_TRUE(exec_res.has_value());

        // Assert: Verify graphics port had two distinct submits and wait semaphore placement
        ASSERT_EQ(dev.graphics_port.submit_calls, 2U);
        ASSERT_EQ(dev.graphics_port.all_wait_syncs.size(), 2U);

        // Submit 0 (ShadowPass batch) must NOT wait on the swapchain acquire semaphore
        const auto& batch0_waits = dev.graphics_port.all_wait_syncs[0];
        for (const auto& w : batch0_waits)
        {
            EXPECT_NE(w.semaphore.handle, acquire_sem.handle);
        }

        // Submit 1 (PresentPass batch) MUST wait on the swapchain acquire semaphore
        const auto& batch1_waits = dev.graphics_port.all_wait_syncs[1];
        auto found_acquire = false;
        for (const auto& w : batch1_waits)
        {
            if (w.semaphore.handle == acquire_sem.handle)
            {
                found_acquire = true;
                EXPECT_EQ(w.stages, rhi::pipeline_stage::attachment_output);
            }
        }
        EXPECT_TRUE(found_acquire);
    }

    /// @brief Verifies that independent graphics passes (e.g. shadow map generation) execute without
    ///        waiting on concurrent async compute batches, while dependent graphics passes wait on the
    ///        exact async compute timeline semaphore value.
    TEST(executor_test, cross_queue_decoupled_timeline_synchronization_allows_independent_passes_to_run_without_wait)
    {
        // Setup: Multi-queue graph with async compute, independent graphics, and dependent graphics
        auto dev = mock_device_with_ports{};
        auto log = logger{};
        auto prof = profiler::profiler_session{false};
        auto jobs = job::job_system{log, prof, job::job_system_config{.performance_worker_count = 0, .efficiency_worker_count = 0}};
        auto rg = render_graph{jobs, 1920, 1080};

        struct compute_data
        {
            rg_buffer_id light_grid;
        };
        rg.add_compute_pass<compute_data>(
            "LightClustering",
            [](pass_builder& builder, compute_data& data) {
                auto b = builder.create_buffer(rg_buffer_desc{.size = 1024, .name = "LightGrid"});
                data.light_grid = builder.write(b, rhi::pipeline_stage::compute, rhi::resource_access::write);
                builder.set_execution_queue(queue_type::async_compute);
            },
            []([[maybe_unused]] const compute_data&, pass_execution_context&, rhi::command_list&) {});

        struct shadow_data
        {
            rg_texture_id shadow_map;
        };
        rg.add_graphics_pass<shadow_data>(
            "ShadowPass",
            [](pass_builder& builder, shadow_data& data) {
                auto t = builder.create_texture(rg_texture_desc{
                    .size = rg_texture_size::absolute(2048, 2048),
                    .format = rhi::data_format::depth32_float,
                    .name = "ShadowMap",
                });
                data.shadow_map = builder.write(t, rhi::pipeline_stage::attachment_output,
                                                rhi::resource_access::write,
                                                rhi::image_layout::general);
            },
            []([[maybe_unused]] const shadow_data&, pass_execution_context&, rhi::command_list&) {});

        struct pbr_data
        {
            rg_buffer_id light_grid;
            rg_texture_id shadow_map;
            rg_texture_id color_hdr;
        };
        rg.add_graphics_pass<pbr_data>(
            "PBROpaquePass",
            [](pass_builder& builder, pbr_data& data) {
                data.light_grid = builder.read(rg_buffer_id{.id = 0, .version = 1},
                                               rhi::pipeline_stage::fragment,
                                               rhi::resource_access::read);
                data.shadow_map = builder.read(rg_texture_id{.id = 0, .version = 1},
                                               rhi::pipeline_stage::fragment,
                                               rhi::resource_access::read,
                                               rhi::image_layout::general);
                auto c = builder.create_texture(rg_texture_desc{.name = "ColorHDR"});
                data.color_hdr = builder.write(c, rhi::pipeline_stage::attachment_output,
                                               rhi::resource_access::write,
                                               rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const pbr_data&, pass_execution_context&, rhi::command_list&) {});

        // Act: Execute graph
        const auto exec_res = rg.execute_sync(dev);
        ASSERT_TRUE(exec_res.has_value());

        // Assert: Verify submissions and decoupled synchronization
        EXPECT_EQ(dev.compute_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submit_calls, 2U);
        ASSERT_EQ(dev.graphics_port.all_wait_syncs.size(), 2U);

        // Batch 0 on Graphics (ShadowPass) must have NO wait sync points
        EXPECT_TRUE(dev.graphics_port.all_wait_syncs[0].empty());

        // Batch 1 on Graphics (PBROpaquePass) MUST wait on the async compute timeline semaphore
        ASSERT_EQ(dev.graphics_port.all_wait_syncs[1].size(), 1U);
        const auto& pbr_wait = dev.graphics_port.all_wait_syncs[1][0];

        // The semaphore waited on must match the semaphore signaled by the compute batch
        ASSERT_EQ(dev.compute_port.last_signal_sync.size(), 1U);
        const auto& compute_signal = dev.compute_port.last_signal_sync[0];

        EXPECT_EQ(pbr_wait.semaphore.handle, compute_signal.semaphore.handle);
        EXPECT_EQ(pbr_wait.value, compute_signal.value);
        EXPECT_EQ(pbr_wait.stages, rhi::pipeline_stage::all_graphics);
    }

    // =========================================================================
    // Pass Dispatcher & Synchronous Execution Tests (Milestone 1)
    // =========================================================================

    /// @brief Verifies that passes in a batch are recorded sequentially inline on the calling thread
    /// when pass_dispatcher is nullopt in frame_sync_options.
    TEST(executor_test, sequential_pass_recording_no_dispatcher)
    {
        // Setup device and render graph with multiple independent passes
        auto dev = mock_device_with_ports{};
        auto rg = render_graph{1920, 1080};

        struct pass_data
        {
            rg_texture_id tex;
        };

        auto pass_1_executed = false;
        auto pass_2_executed = false;

        rg.add_graphics_pass<pass_data>(
            "Pass1",
            [](pass_builder& builder, pass_data& data) {
                auto target_tex = builder.create_texture(rg_texture_desc{.name = "Tex1"});
                data.tex = builder.write(target_tex, rhi::pipeline_stage::attachment_output,
                                         rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_1_executed](const pass_data&, pass_execution_context&, rhi::command_list&) {
                pass_1_executed = true;
            });

        rg.add_graphics_pass<pass_data>(
            "Pass2",
            [](pass_builder& builder, pass_data& data) {
                auto target_tex = builder.create_texture(rg_texture_desc{.name = "Tex2"});
                data.tex = builder.write(target_tex, rhi::pipeline_stage::attachment_output,
                                         rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_2_executed](const pass_data&, pass_execution_context&, rhi::command_list&) {
                pass_2_executed = true;
            });

        // Act: Execute with pass_dispatcher = nullopt
        const auto sync_opts = frame_sync_options{
            .pass_dispatcher = nullopt,
        };
        const auto exec_res = rg.execute_sync(dev, sync_opts);

        // Assert: Execution succeeds and both passes are executed inline
        ASSERT_TRUE(exec_res.has_value());
        EXPECT_TRUE(pass_1_executed);
        EXPECT_TRUE(pass_2_executed);
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submitted_commands.size(), 4U);
    }

    /// @brief Verifies that pass_dispatcher is invoked with all pass recording items when multiple passes
    /// are present in a batch, and invoking the record_fn items completes execution successfully.
    TEST(executor_test, parallel_pass_dispatching_with_mock_dispatcher)
    {
        // Setup device and render graph with 3 independent passes
        auto dev = mock_device_with_ports{};
        auto rg = render_graph{1920, 1080};

        struct pass_data
        {
            rg_texture_id tex;
        };

        auto pass_1_executed = false;
        auto pass_2_executed = false;
        auto pass_3_executed = false;

        rg.add_graphics_pass<pass_data>(
            "ColorPass",
            [](pass_builder& builder, pass_data& data) {
                auto target_tex = builder.create_texture(rg_texture_desc{.name = "ColorTex"});
                data.tex = builder.write(target_tex, rhi::pipeline_stage::attachment_output,
                                         rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_1_executed](const pass_data&, pass_execution_context&, rhi::command_list&) {
                pass_1_executed = true;
            });

        rg.add_graphics_pass<pass_data>(
            "NormalPass",
            [](pass_builder& builder, pass_data& data) {
                auto target_tex = builder.create_texture(rg_texture_desc{.name = "NormalTex"});
                data.tex = builder.write(target_tex, rhi::pipeline_stage::attachment_output,
                                         rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_2_executed](const pass_data&, pass_execution_context&, rhi::command_list&) {
                pass_2_executed = true;
            });

        rg.add_graphics_pass<pass_data>(
            "DepthPass",
            [](pass_builder& builder, pass_data& data) {
                auto target_tex = builder.create_texture(rg_texture_desc{.name = "DepthTex"});
                data.tex = builder.write(target_tex, rhi::pipeline_stage::attachment_output,
                                         rhi::resource_access::write, rhi::image_layout::general);
                builder.mark_sink();
            },
            [&pass_3_executed](const pass_data&, pass_execution_context&, rhi::command_list&) {
                pass_3_executed = true;
            });

        auto dispatcher_called = false;
        auto dispatched_pass_count = size_t{0};
        auto dispatched_names = vector<string>{};

        auto mock_dispatcher = [&dispatcher_called, &dispatched_pass_count,
                                &dispatched_names](span<const pass_record_item> items) {
            dispatcher_called = true;
            dispatched_pass_count = items.size();
            for (const auto& item : items)
            {
                dispatched_names.push_back(string{item.pass_name.data(), item.pass_name.size()});
                item.record_fn();
            }
        };

        // Act: Execute with mock pass_dispatcher
        const auto sync_opts = frame_sync_options{
            .pass_dispatcher = pass_dispatcher_fn{mock_dispatcher},
        };
        const auto exec_res = rg.execute_sync(dev, sync_opts);

        // Assert: Dispatcher was called with 3 pass items, each pass was executed, and batch submitted
        ASSERT_TRUE(exec_res.has_value());
        EXPECT_TRUE(dispatcher_called);
        EXPECT_EQ(dispatched_pass_count, 3U);
        EXPECT_EQ(dispatched_names.size(), 3U);
        EXPECT_EQ(dispatched_names[0], "ColorPass");
        EXPECT_EQ(dispatched_names[1], "NormalPass");
        EXPECT_EQ(dispatched_names[2], "DepthPass");
        EXPECT_TRUE(pass_1_executed);
        EXPECT_TRUE(pass_2_executed);
        EXPECT_TRUE(pass_3_executed);
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submitted_commands.size(), 5U);
    }

    /// @brief Verifies that executing an empty render graph DAG with no passes immediately
    /// signals the flight timeline semaphore to prevent host wait synchronization deadlocks.
    TEST(executor_test, empty_dag_timeline_semaphore_signaled_stress)
    {
        // Setup: Empty render graph with no passes added
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        const auto timeline_sem_res = dev.create_timeline_semaphore();
        ASSERT_TRUE(timeline_sem_res.has_value());
        const auto timeline_sem = timeline_sem_res.value();
        constexpr auto target_timeline_val = uint64_t{42};

        // Act: Execute empty graph with timeline semaphore
        const auto sync_opts = frame_sync_options{
            .timeline_semaphore = timeline_sem,
            .timeline_value = target_timeline_val,
        };
        const auto exec_res = rg.execute_sync(dev, sync_opts);

        // Assert: Graph executes successfully and signals timeline semaphore to target value
        ASSERT_TRUE(exec_res.has_value());
        ASSERT_EQ(dev.signaled_semaphores.size(), 1U);
        EXPECT_EQ(dev.signaled_semaphores[0].semaphore.handle, timeline_sem.handle);
        EXPECT_EQ(dev.signaled_semaphores[0].value, target_timeline_val);
        EXPECT_EQ(dev.graphics_port.submit_calls, 0U);

        // Repeat for subsequent frame increments
        constexpr auto next_timeline_val = uint64_t{43};
        const auto next_sync_opts = frame_sync_options{
            .timeline_semaphore = timeline_sem,
            .timeline_value = next_timeline_val,
        };
        const auto next_exec_res = rg.execute_sync(dev, next_sync_opts);

        ASSERT_TRUE(next_exec_res.has_value());
        ASSERT_EQ(dev.signaled_semaphores.size(), 2U);
        EXPECT_EQ(dev.signaled_semaphores[1].value, next_timeline_val);

        // Verify that empty DAG with timeline_value == 0 does not issue spurious signal
        const auto zero_sync_opts = frame_sync_options{
            .timeline_semaphore = timeline_sem,
            .timeline_value = 0,
        };
        const auto zero_exec_res = rg.execute_sync(dev, zero_sync_opts);
        ASSERT_TRUE(zero_exec_res.has_value());
        EXPECT_EQ(dev.signaled_semaphores.size(), 2U);
    }

    /// @brief Verifies that executing an empty render graph DAG with presentation sync options
    /// submits a minimal command list that transitions the presented texture to image_layout::present
    /// and signals both the binary presentation semaphore and the flight timeline semaphore.
    TEST(executor_test, empty_dag_presentation_sync_submits_minimal_command_list)
    {
        // Setup mock device, empty render graph, and presentation synchronizations
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        const auto wait_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(wait_sem_res.has_value());
        const auto wait_sem = wait_sem_res.value();
        const auto signal_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(signal_sem_res.has_value());
        const auto signal_sem = signal_sem_res.value();
        const auto timeline_sem_res = dev.create_timeline_semaphore();
        ASSERT_TRUE(timeline_sem_res.has_value());
        const auto timeline_sem = timeline_sem_res.value();
        const auto presented_tex_res = dev.create_texture(rhi::texture_desc{
            .width = 1920,
            .height = 1080,
            .depth = 1,
            .mip_levels = 1,
            .array_layers = 1,
            .format = rhi::data_format::bgra8_srgb,
            .usage = rhi::texture_usage::color_attachment,
            .name = "SwapchainImage",
        });
        ASSERT_TRUE(presented_tex_res.has_value());
        const auto presented_tex = presented_tex_res.value();

        constexpr auto target_timeline_val = uint64_t{55};

        // Act: Execute empty DAG with presentation sync options
        const auto sync_opts = frame_sync_options{
            .wait_semaphore = wait_sem,
            .wait_stages = rhi::pipeline_stage::attachment_output,
            .signal_semaphore = signal_sem,
            .signal_stages = rhi::pipeline_stage::attachment_output,
            .timeline_semaphore = timeline_sem,
            .timeline_value = target_timeline_val,
            .presented_texture = presented_tex,
            .flight_slot_index = 0,
            .frames_in_flight = 2,
        };
        const auto exec_res = rg.execute_sync(dev, sync_opts);

        // Assert: Successful execution with exactly 1 graphics submission
        ASSERT_TRUE(exec_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        EXPECT_EQ(dev.graphics_port.submitted_commands.size(), 1U);

        // Verify wait sync includes acquire semaphore
        ASSERT_EQ(dev.graphics_port.last_wait_sync.size(), 1U);
        EXPECT_EQ(dev.graphics_port.last_wait_sync[0].semaphore.handle, wait_sem.handle);
        EXPECT_EQ(dev.graphics_port.last_wait_sync[0].stages, rhi::pipeline_stage::attachment_output);

        // Verify signal sync includes render binary semaphore and timeline semaphore
        ASSERT_EQ(dev.graphics_port.last_signal_sync.size(), 2U);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[0].semaphore.handle, signal_sem.handle);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[0].value, 0U);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[1].semaphore.handle, timeline_sem.handle);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[1].value, target_timeline_val);

        // Verify minimal command list recorded pipeline barrier for image_layout::present transition
        ASSERT_EQ(dev.graphics_port.allocated_cmds.size(), 1U);
        EXPECT_GE(dev.graphics_port.allocated_cmds[0]->pipeline_barrier_calls, 1U);

        // Verify host signal_semaphore was NOT called (handled entirely on device)
        EXPECT_TRUE(dev.signaled_semaphores.empty());
    }

    /// @brief Verifies all permutations of semaphore configurations during empty DAG execution:
    /// wait-only, signal-only, timeline-only, wait+signal+timeline, and no semaphores.
    TEST(executor_test, empty_dag_semaphore_permutations_stress)
    {
        // Setup mock device, context, and empty render graph
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        const auto wait_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(wait_sem_res.has_value());
        const auto wait_sem = wait_sem_res.value();
        const auto signal_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(signal_sem_res.has_value());
        const auto signal_sem = signal_sem_res.value();
        const auto timeline_sem_res = dev.create_timeline_semaphore();
        ASSERT_TRUE(timeline_sem_res.has_value());
        const auto timeline_sem = timeline_sem_res.value();

        // Permutation: Wait semaphore only (wait-only submission)
        // Act: Execute empty DAG with only wait_semaphore specified
        const auto wait_only_opts = frame_sync_options{
            .wait_semaphore = wait_sem,
            .wait_stages = rhi::pipeline_stage::attachment_output,
        };
        const auto wait_only_res = rg.execute_sync(dev, wait_only_opts);

        // Assert: Graphics port submitted with wait sync and empty signal sync
        ASSERT_TRUE(wait_only_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        ASSERT_EQ(dev.graphics_port.last_wait_sync.size(), 1U);
        EXPECT_EQ(dev.graphics_port.last_wait_sync[0].semaphore.handle, wait_sem.handle);
        EXPECT_TRUE(dev.graphics_port.last_signal_sync.empty());
        EXPECT_TRUE(dev.signaled_semaphores.empty());

        // Permutation: Signal semaphore only (signal-only submission)
        // Act: Execute empty DAG with only signal_semaphore specified
        const auto signal_only_opts = frame_sync_options{
            .signal_semaphore = signal_sem,
            .signal_stages = rhi::pipeline_stage::attachment_output,
        };
        const auto signal_only_res = rg.execute_sync(dev, signal_only_opts);

        // Assert: Graphics port submitted with empty wait sync and single signal sync
        ASSERT_TRUE(signal_only_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 2U);
        EXPECT_TRUE(dev.graphics_port.last_wait_sync.empty());
        ASSERT_EQ(dev.graphics_port.last_signal_sync.size(), 1U);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[0].semaphore.handle, signal_sem.handle);
        EXPECT_TRUE(dev.signaled_semaphores.empty());

        // Permutation: Timeline semaphore only (fast host signal path)
        // Act: Execute empty DAG with only timeline_semaphore specified
        constexpr auto timeline_only_val = uint64_t{101};
        const auto timeline_only_opts = frame_sync_options{
            .timeline_semaphore = timeline_sem,
            .timeline_value = timeline_only_val,
        };
        const auto timeline_only_res = rg.execute_sync(dev, timeline_only_opts);

        // Assert: No queue submission; host dev.signal_semaphore called directly
        ASSERT_TRUE(timeline_only_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 2U);
        ASSERT_EQ(dev.signaled_semaphores.size(), 1U);
        EXPECT_EQ(dev.signaled_semaphores[0].semaphore.handle, timeline_sem.handle);
        EXPECT_EQ(dev.signaled_semaphores[0].value, timeline_only_val);

        // Permutation: Wait + Signal + Timeline semaphores combined
        // Act: Execute empty DAG with all three semaphores configured
        constexpr auto combined_timeline_val = uint64_t{102};
        const auto combined_opts = frame_sync_options{
            .wait_semaphore = wait_sem,
            .wait_stages = rhi::pipeline_stage::attachment_output,
            .signal_semaphore = signal_sem,
            .signal_stages = rhi::pipeline_stage::attachment_output,
            .timeline_semaphore = timeline_sem,
            .timeline_value = combined_timeline_val,
        };
        const auto combined_res = rg.execute_sync(dev, combined_opts);

        // Assert: Graphics port submitted with wait sync and both signal syncs
        ASSERT_TRUE(combined_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 3U);
        ASSERT_EQ(dev.graphics_port.last_wait_sync.size(), 1U);
        EXPECT_EQ(dev.graphics_port.last_wait_sync[0].semaphore.handle, wait_sem.handle);
        ASSERT_EQ(dev.graphics_port.last_signal_sync.size(), 2U);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[0].semaphore.handle, signal_sem.handle);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[1].semaphore.handle, timeline_sem.handle);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[1].value, combined_timeline_val);
        EXPECT_EQ(dev.signaled_semaphores.size(), 1U);

        // Permutation: No semaphores configured at all
        // Act: Execute empty DAG with default options
        const auto none_opts = frame_sync_options{};
        const auto none_res = rg.execute_sync(dev, none_opts);

        // Assert: No queue submissions, no host signals, successful return
        ASSERT_TRUE(none_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 3U);
        EXPECT_EQ(dev.signaled_semaphores.size(), 1U);
    }

    /// @brief Verifies high-frequency consecutive empty DAG executions (1000+ iterations)
    /// to guarantee queue stability, submit counting, and timeline progression without leaks or lock contention.
    TEST(executor_test, empty_dag_high_frequency_consecutive_execution_stress)
    {
        // Setup mock device, context, and empty render graph
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        const auto wait_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(wait_sem_res.has_value());
        const auto wait_sem = wait_sem_res.value();
        const auto signal_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(signal_sem_res.has_value());
        const auto signal_sem = signal_sem_res.value();
        const auto timeline_sem_res = dev.create_timeline_semaphore();
        ASSERT_TRUE(timeline_sem_res.has_value());
        const auto timeline_sem = timeline_sem_res.value();
        const auto presented_tex_res = dev.create_texture(rhi::texture_desc{
            .width = 1920,
            .height = 1080,
            .depth = 1,
            .mip_levels = 1,
            .array_layers = 1,
            .format = rhi::data_format::bgra8_srgb,
            .usage = rhi::texture_usage::color_attachment,
            .name = "ContinuousSwapchainImage",
        });
        ASSERT_TRUE(presented_tex_res.has_value());
        const auto presented_tex = presented_tex_res.value();

        // Act: Execute 1000 consecutive empty DAG frames alternating flight slots
        constexpr auto iteration_count = uint32_t{1000};
        for (auto index = uint32_t{0}; index < iteration_count; ++index)
        {
            const auto target_timeline_val = static_cast<uint64_t>(index + 1);
            const auto flight_slot = index % 2U;

            const auto sync_opts = frame_sync_options{
                .wait_semaphore = wait_sem,
                .wait_stages = rhi::pipeline_stage::attachment_output,
                .signal_semaphore = signal_sem,
                .signal_stages = rhi::pipeline_stage::attachment_output,
                .timeline_semaphore = timeline_sem,
                .timeline_value = target_timeline_val,
                .presented_texture = presented_tex,
                .flight_slot_index = flight_slot,
                .frames_in_flight = 2,
            };

            const auto exec_res = rg.execute_sync(dev, sync_opts);
            ASSERT_TRUE(exec_res.has_value());
        }

        // Assert: Exactly 1000 queue submissions occurred without failure or deadlock
        EXPECT_EQ(dev.graphics_port.submit_calls, iteration_count);
        EXPECT_EQ(dev.graphics_port.allocated_cmds.size(), iteration_count);

        // Verify the final submission accurately tracked the final timeline value
        ASSERT_EQ(dev.graphics_port.last_signal_sync.size(), 2U);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[1].value, static_cast<uint64_t>(iteration_count));
    }

    /// @brief Verifies that alternating between empty DAG frames and non-empty DAG frames
    /// preserves barrier solver layout tracking and ensures correct transitions for presented textures.
    TEST(executor_test, empty_to_non_empty_graph_transition_state_consistency)
    {
        // Setup mock device, context, and render graph executor
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto exec = render_graph_executor{};

        const auto wait_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(wait_sem_res.has_value());
        const auto wait_sem = wait_sem_res.value();
        const auto signal_sem_res = dev.create_binary_semaphore();
        ASSERT_TRUE(signal_sem_res.has_value());
        const auto signal_sem = signal_sem_res.value();
        const auto timeline_sem_res = dev.create_timeline_semaphore();
        ASSERT_TRUE(timeline_sem_res.has_value());
        const auto timeline_sem = timeline_sem_res.value();
        const auto swapchain_tex_res = dev.create_texture(rhi::texture_desc{
            .width = 1920,
            .height = 1080,
            .depth = 1,
            .mip_levels = 1,
            .array_layers = 1,
            .format = rhi::data_format::bgra8_srgb,
            .usage = rhi::texture_usage::color_attachment,
            .name = "TransitionSwapchainTexture",
        });
        ASSERT_TRUE(swapchain_tex_res.has_value());
        const auto swapchain_tex = swapchain_tex_res.value();

        // Frame 1: Empty DAG execution with presentation sync
        // Act: Execute empty graph
        {
            auto empty_rg = render_graph{ctx.jobs, 1920, 1080};
            const auto empty_opts = frame_sync_options{
                .wait_semaphore = wait_sem,
                .wait_stages = rhi::pipeline_stage::attachment_output,
                .signal_semaphore = signal_sem,
                .signal_stages = rhi::pipeline_stage::attachment_output,
                .timeline_semaphore = timeline_sem,
                .timeline_value = 1,
                .presented_texture = swapchain_tex,
                .flight_slot_index = 0,
                .frames_in_flight = 2,
            };
            const auto empty_res = exec.execute(dev, empty_rg, empty_opts);
            ASSERT_TRUE(empty_res.has_value());
            EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        }

        // Frame 2: Non-empty DAG execution with a raster pass rendering to the same swapchain texture
        // Act: Register pass and execute
        {
            auto non_empty_rg = render_graph{ctx.jobs, 1920, 1080};
            auto imported_target = non_empty_rg.import_texture(swapchain_tex);

            struct pass_data
            {
                rg_texture_id target;
            };

            non_empty_rg.add_graphics_pass<pass_data>(
                "ColorRenderPass",
                [&](pass_builder& builder, pass_data& data) {
                    data.target = builder.set_color_attachment(
                        0,
                        rg_color_attachment{
                            .texture = imported_target,
                            .load_op = rhi::load_op::clear,
                            .store_op = rhi::store_op::store,
                            .clear_value = {0.1F, 0.2F, 0.3F, 1.0F},
                        });
                },
                []([[maybe_unused]] const pass_data& data, [[maybe_unused]] pass_execution_context& exec_ctx,
                   [[maybe_unused]] rhi::command_list& cmd) {});

            const auto non_empty_opts = frame_sync_options{
                .wait_semaphore = wait_sem,
                .wait_stages = rhi::pipeline_stage::attachment_output,
                .signal_semaphore = signal_sem,
                .signal_stages = rhi::pipeline_stage::attachment_output,
                .timeline_semaphore = timeline_sem,
                .timeline_value = 2,
                .presented_texture = swapchain_tex,
                .flight_slot_index = 1,
                .frames_in_flight = 2,
            };
            const auto non_empty_res = exec.execute(dev, non_empty_rg, non_empty_opts);
            ASSERT_TRUE(non_empty_res.has_value());
            EXPECT_EQ(dev.graphics_port.submit_calls, 2U);
        }

        // Frame 3: Empty DAG execution again on the next flight slot
        // Act: Execute empty graph
        {
            auto empty_rg = render_graph{ctx.jobs, 1920, 1080};
            const auto empty_opts = frame_sync_options{
                .wait_semaphore = wait_sem,
                .wait_stages = rhi::pipeline_stage::attachment_output,
                .signal_semaphore = signal_sem,
                .signal_stages = rhi::pipeline_stage::attachment_output,
                .timeline_semaphore = timeline_sem,
                .timeline_value = 3,
                .presented_texture = swapchain_tex,
                .flight_slot_index = 0,
                .frames_in_flight = 2,
            };
            const auto empty_res = exec.execute(dev, empty_rg, empty_opts);
            ASSERT_TRUE(empty_res.has_value());
            EXPECT_EQ(dev.graphics_port.submit_calls, 3U);
        }

        // Assert: 3 submissions across alternating empty and non-empty frames completed cleanly
        EXPECT_EQ(dev.graphics_port.submit_calls, 3U);
    }

    /// @brief Verifies that passing null or zero-handle semaphores during empty DAG execution
    /// does not cause unhandled crashes or undefined behavior.
    TEST(executor_test, empty_dag_null_zero_handle_semaphores_safety)
    {
        // Setup mock device, context, and empty render graph
        auto dev = mock_device_with_ports{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        // Zero-handle semaphore handles
        const auto zero_sem = rhi::semaphore_handle{0};

        // Act: Execute empty DAG with zero-handle wait and signal semaphores
        const auto zero_opts = frame_sync_options{
            .wait_semaphore = zero_sem,
            .wait_stages = rhi::pipeline_stage::attachment_output,
            .signal_semaphore = zero_sem,
            .signal_stages = rhi::pipeline_stage::attachment_output,
            .timeline_semaphore = zero_sem,
            .timeline_value = 0,
        };
        const auto exec_res = rg.execute_sync(dev, zero_opts);

        // Assert: Graph executes safely without crashing
        ASSERT_TRUE(exec_res.has_value());
        EXPECT_EQ(dev.graphics_port.submit_calls, 1U);
        ASSERT_EQ(dev.graphics_port.last_wait_sync.size(), 1U);
        EXPECT_EQ(dev.graphics_port.last_wait_sync[0].semaphore.handle, 0U);
        ASSERT_EQ(dev.graphics_port.last_signal_sync.size(), 1U);
        EXPECT_EQ(dev.graphics_port.last_signal_sync[0].semaphore.handle, 0U);
    }
} // namespace tempest::render_graph
