#include <gtest/gtest.h>

#include <tempest/job/job_system.hpp>
#include <tempest/logger.hpp>
#include <tempest/profiler/session.hpp>
#include <tempest/render_graph/barrier_solver.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_graph/temporal_texture.hpp>

namespace tempest::render_graph
{
    namespace
    {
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
        class mock_cmd_list final : public rhi::command_list
        {
          public:
            uint32_t begin_calls = 0;
            uint32_t end_calls = 0;
            uint32_t begin_render_pass_calls = 0;
            uint32_t end_render_pass_calls = 0;
            uint32_t pipeline_barrier_calls = 0;

            auto begin() const -> void override
            {
                const_cast<mock_cmd_list*>(this)->begin_calls++;
            }

            auto end() const -> void override
            {
                const_cast<mock_cmd_list*>(this)->end_calls++;
            }

            auto pipeline_barrier([[maybe_unused]] span<const rhi::texture_barrier> texture_barriers,
                                  [[maybe_unused]] span<const rhi::buffer_barrier> buffer_barriers) const
                -> void override
            {
                const_cast<mock_cmd_list*>(this)->pipeline_barrier_calls++;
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
            }

            auto end_render_pass() -> void override
            {
                end_render_pass_calls++;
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
        };

        class mock_execution_port final : public rhi::execution_port
        {
          public:
            mock_cmd_list cmd;
            uint32_t submit_calls = 0;
            vector<rhi::device_sync_point> last_wait_sync;
            vector<rhi::device_sync_point> last_signal_sync;

            auto wait_idle() -> void override
            {
            }

            [[nodiscard]] auto acquire_command_list(
                [[maybe_unused]] uint32_t thread_id = 0,
                [[maybe_unused]] rhi::command_list_lifetime lifetime = rhi::command_list_lifetime::transient)
                -> rhi::command_list& override
            {
                return cmd;
            }

            [[nodiscard]] auto submit([[maybe_unused]] span<const rhi::command_list*> commands,
                                      span<const rhi::device_sync_point> wait_semaphores,
                                      span<const rhi::device_sync_point> signal_semaphores)
                -> expected<void, rhi::submit_error> override
            {
                submit_calls++;
                last_wait_sync.clear();
                for (const auto& w : wait_semaphores)
                {
                    last_wait_sync.push_back(w);
                }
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

        class mock_temporal_device final : public rhi::device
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

            auto signal_semaphore([[maybe_unused]] rhi::semaphore_handle semaphore, [[maybe_unused]] uint64_t value)
                -> void override
            {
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

            [[nodiscard]] auto create_buffer([[maybe_unused]] const rhi::buffer_desc& desc)
                -> expected<rhi::buffer_handle, rhi::resource_creation_error> override
            {
                return rhi::buffer_handle{.handle = next_h++};
            }

            [[nodiscard]] auto create_texture([[maybe_unused]] const rhi::texture_desc& desc)
                -> expected<rhi::texture_handle, rhi::resource_creation_error> override
            {
                return rhi::texture_handle{.handle = next_h++};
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

            uint32_t destroyed_textures{0};
            uint32_t destroyed_views{0};

            auto destroy_buffer([[maybe_unused]] rhi::buffer_handle buffer) -> void override
            {
            }
            auto destroy_texture([[maybe_unused]] rhi::texture_handle texture) -> void override
            {
                ++destroyed_textures;
            }
            auto destroy_texture_view([[maybe_unused]] rhi::texture_view_handle view) -> void override
            {
                ++destroyed_views;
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
        };
    } // namespace

    TEST(temporal_texture_test, initialization_and_indexing)
    {
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(1920, 1080),
                    .format = rhi::data_format::rgba8_unorm,
                    .name = "TestTemporal",
                },
            .history_count = 2, // 3 physical slots
        };

        auto tex_res = temporal_texture::create(dev, desc, 1920, 1080);
        ASSERT_TRUE(tex_res.has_value());
        auto& tex = **tex_res;

        EXPECT_EQ(tex.get_all_textures().size(), 3U);
        EXPECT_EQ(tex.get_all_views().size(), 3U);
        EXPECT_EQ(tex.get_valid_history_count(), 0U);
        EXPECT_FALSE(tex.is_history_valid(1));
        EXPECT_FALSE(tex.is_history_valid(2));

        // Frame 0 write target
        const auto w0 = tex.get_write_texture();
        ASSERT_TRUE(w0.has_value());
        EXPECT_NE(w0->handle, 0ULL);

        // Advance to Frame 1
        tex.swap();
        EXPECT_EQ(tex.get_valid_history_count(), 1U);
        EXPECT_TRUE(tex.is_history_valid(1));
        EXPECT_FALSE(tex.is_history_valid(2));
        const auto hist_f1_1 = tex.get_history_texture(1);
        ASSERT_TRUE(hist_f1_1.has_value());
        EXPECT_EQ(hist_f1_1->handle, w0->handle);

        const auto w1 = tex.get_write_texture();
        ASSERT_TRUE(w1.has_value());
        EXPECT_NE(w1->handle, w0->handle);

        // Advance to Frame 2
        tex.swap();
        EXPECT_EQ(tex.get_valid_history_count(), 2U);
        EXPECT_TRUE(tex.is_history_valid(1));
        EXPECT_TRUE(tex.is_history_valid(2));
        const auto hist_f2_1 = tex.get_history_texture(1);
        const auto hist_f2_2 = tex.get_history_texture(2);
        ASSERT_TRUE(hist_f2_1.has_value());
        ASSERT_TRUE(hist_f2_2.has_value());
        EXPECT_EQ(hist_f2_1->handle, w1->handle);
        EXPECT_EQ(hist_f2_2->handle, w0->handle);

        // Advance to Frame 3: valid count clamps to history_count (2)
        tex.swap();
        EXPECT_EQ(tex.get_valid_history_count(), 2U);

        // Invalidate history
        tex.invalidate();
        EXPECT_EQ(tex.get_valid_history_count(), 0U);
        EXPECT_FALSE(tex.is_history_valid(1));

        tex.release(dev);
        EXPECT_FALSE(tex.is_allocated());
    }

    TEST(temporal_texture_test, pass_builder_temporal_binding)
    {
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(1920, 1080),
                    .format = rhi::data_format::rgba8_unorm,
                    .name = "TestTemporal",
                },
            .history_count = 2,
        };

        auto tex_res = temporal_texture::create(dev, desc, 1920, 1080);
        ASSERT_TRUE(tex_res.has_value());
        auto& tex = **tex_res;

        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};

        struct test_pass_data
        {
            temporal_binding binding;
        };

        // Frame 0: no history
        const auto& p0 = rg.add_compute_pass<test_pass_data>(
            "Pass0",
            [&tex](pass_builder& builder, test_pass_data& data) {
                data.binding = builder.use_temporal_texture(tex, 2);
                builder.mark_sink();
            },
            []([[maybe_unused]] const test_pass_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        EXPECT_FALSE(p0.binding.has_history(1));
        EXPECT_FALSE(p0.binding.has_history(2));
        EXPECT_TRUE(p0.binding.target_write.is_valid());

        // Execute Frame 0 -> triggers automatic tex.swap()
        auto exec_res = rg.execute_sync(dev);
        EXPECT_TRUE(exec_res.has_value());
        EXPECT_EQ(tex.get_valid_history_count(), 1U);

        // Frame 1: 1 frame of history (N-1)
        rg.reset();
        const auto& p1 = rg.add_compute_pass<test_pass_data>(
            "Pass1",
            [&tex](pass_builder& builder, test_pass_data& data) {
                data.binding = builder.use_temporal_texture(tex, 2);
                builder.mark_sink();
            },
            []([[maybe_unused]] const test_pass_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        EXPECT_TRUE(p1.binding.has_history(1));
        EXPECT_FALSE(p1.binding.has_history(2));
        const auto p1_hist1 = p1.binding.get_history(1);
        ASSERT_TRUE(p1_hist1.has_value());
        EXPECT_TRUE(p1_hist1->is_valid());
        EXPECT_TRUE(p1.binding.target_write.is_valid());

        exec_res = rg.execute_sync(dev);
        EXPECT_TRUE(exec_res.has_value());
        EXPECT_EQ(tex.get_valid_history_count(), 2U);

        // Frame 2: 2 frames of history (N-1 and N-2)
        rg.reset();
        const auto& p2 = rg.add_compute_pass<test_pass_data>(
            "Pass2",
            [&tex](pass_builder& builder, test_pass_data& data) {
                data.binding = builder.use_temporal_texture(tex, 2);
                builder.mark_sink();
            },
            []([[maybe_unused]] const test_pass_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        EXPECT_TRUE(p2.binding.has_history(1));
        EXPECT_TRUE(p2.binding.has_history(2));
        const auto p2_hist1 = p2.binding.get_history(1);
        const auto p2_hist2 = p2.binding.get_history(2);
        ASSERT_TRUE(p2_hist1.has_value());
        ASSERT_TRUE(p2_hist2.has_value());
        EXPECT_TRUE(p2_hist1->is_valid());
        EXPECT_TRUE(p2_hist2->is_valid());

        tex.release(dev);
    }

    TEST(temporal_texture_test, barrier_solver_cross_frame_persistence)
    {
        auto dev = mock_temporal_device{};
        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};
        const auto mock_tex_handle = rhi::texture_handle{.handle = 100};
        const auto mock_view_handle = rhi::texture_view_handle{.handle = 200};

        struct frame1_data
        {
            rg_texture_id out;
        };

        // Frame 1: Compute writes to imported texture
        rg.add_compute_pass<frame1_data>(
            "ComputeWritePass",
            [mock_tex_handle, mock_view_handle](pass_builder& builder, frame1_data& data) {
                const auto imported =
                    builder.import_texture(mock_tex_handle, mock_view_handle, rhi::image_layout::undefined);
                data.out = builder.write(imported, rhi::pipeline_stage::compute, rhi::resource_access::write,
                                         rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const frame1_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        auto solver = barrier_solver{};
        const auto compile_res1 = rg.compile();
        EXPECT_TRUE(compile_res1.has_value());
        rg.get_allocator().allocate(dev, compile_res1.value(), rg.get_compiler().get_registered_textures(),
                                    rg.get_compiler().get_registered_buffers(), 1920, 1080);
        [[maybe_unused]] const auto sync_plan1 =
            solver.solve(compile_res1.value(), rg.get_compiler().get_passes(), rg.get_allocator(),
                         rg.get_compiler().get_registered_textures());

        // Frame 2: Graphics vertex shader reads from same imported texture
        rg.reset();
        struct frame2_data
        {
            rg_texture_id in;
        };

        rg.add_graphics_pass<frame2_data>(
            "GraphicsReadPass",
            [mock_tex_handle, mock_view_handle](pass_builder& builder, frame2_data& data) {
                const auto imported =
                    builder.import_texture(mock_tex_handle, mock_view_handle, rhi::image_layout::general);
                data.in = builder.read(imported, rhi::pipeline_stage::vertex, rhi::resource_access::read,
                                       rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const frame2_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        const auto compile_res2 = rg.compile();
        EXPECT_TRUE(compile_res2.has_value());
        rg.get_allocator().allocate(dev, compile_res2.value(), rg.get_compiler().get_registered_textures(),
                                    rg.get_compiler().get_registered_buffers(), 1920, 1080);

        // Solve frame 2
        const auto sync_plan = solver.solve(compile_res2.value(), rg.get_compiler().get_passes(), rg.get_allocator(),
                                            rg.get_compiler().get_registered_textures());

        EXPECT_FALSE(sync_plan.pass_plans.empty());
        ASSERT_FALSE(sync_plan.pass_plans[0].texture_barriers.empty());
        EXPECT_TRUE(
            static_cast<bool>(sync_plan.pass_plans[0].texture_barriers[0].src.stages & rhi::pipeline_stage::compute));
    }

    TEST(temporal_texture_test, clear_temporal_pass)
    {
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(1920, 1080),
                    .format = rhi::data_format::rgba8_unorm,
                    .name = "ClearTest",
                },
            .history_count = 2,
        };
        auto tex_res = temporal_texture::create(dev, desc, 1920, 1080);
        ASSERT_TRUE(tex_res.has_value());
        auto& tex = **tex_res;
        tex.swap();
        tex.swap();
        EXPECT_EQ(tex.get_valid_history_count(), 2U);

        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1920, 1080};
        rg.add_clear_temporal_pass(tex, rhi::clear_color_value{0.0F, 0.0F, 0.0F, 0.0F});

        EXPECT_EQ(tex.get_valid_history_count(), 0U);
        EXPECT_FALSE(tex.is_history_valid(1));

        const auto compile_res = rg.compile();
        EXPECT_TRUE(compile_res.has_value());
        EXPECT_FALSE(compile_res.value().sorted_pass_indices.empty());

        tex.release(dev);
    }

    /// @brief Verifies that temporal_texture can be bound as a depth/stencil attachment in render graph passes.
    TEST(temporal_texture_test, temporal_depth_stencil_attachment_binding)
    {
        // Setup mock device, temporal depth texture, and render graph
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(2048, 2048),
                    .format = rhi::data_format::depth32_float,
                    .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                    .name = "TemporalShadowMap",
                },
            .history_count = 1, // 2 slots: write and 1 history frame
        };
        auto depth_tex_res = temporal_texture::create(dev, desc, 2048, 2048);
        ASSERT_TRUE(depth_tex_res.has_value());
        auto& depth_tex = **depth_tex_res;
        EXPECT_EQ(depth_tex.get_all_textures().size(), 2U);

        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 2048, 2048};

        struct depth_pass_data
        {
            rg_texture_id depth_target{};
        };

        // Act - Bind write slot of temporal depth texture as depth/stencil attachment
        rg.add_graphics_pass<depth_pass_data>(
            "ShadowDepthPass",
            [&depth_tex](pass_builder& builder, depth_pass_data& data) {
                data.depth_target = builder.set_temporal_depth_stencil_attachment(rg_temporal_depth_stencil_attachment{
                    .texture = depth_tex,
                    .depth_load_op = rhi::load_op::clear,
                    .depth_store_op = rhi::store_op::store,
                    .clear_value = {.depth = 0.0F, .stencil = 0},
                });
                builder.mark_sink();
            },
            []([[maybe_unused]] const depth_pass_data& data, [[maybe_unused]] pass_execution_context& pass_ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        // Assert - Compile and execute Frame 0
        const auto compile_res = rg.compile();
        EXPECT_TRUE(compile_res.has_value());

        const auto exec_res = rg.execute_sync(dev);
        EXPECT_TRUE(exec_res.has_value());
        EXPECT_EQ(depth_tex.get_valid_history_count(), 1U);
        EXPECT_TRUE(depth_tex.is_history_valid(1));

        depth_tex.release(dev);
    }

    /// @brief Verifies that sampled descriptors allocated on temporal textures are preserved and propagated
    ///        through import_texture to physical allocations and accessible via pass_execution_context.
    TEST(temporal_texture_test, imported_temporal_descriptor_propagation)
    {
        // Setup temporal texture with sampled usage
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(1024, 1024),
                    .format = rhi::data_format::depth32_float,
                    .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                    .name = "SampledTemporalDepth",
                },
            .history_count = 1,
        };
        auto tex_res = temporal_texture::create(dev, desc, 1024, 1024);
        ASSERT_TRUE(tex_res.has_value());
        auto& tex = **tex_res;

        const auto write_desc = tex.get_write_sampled_descriptor();
        ASSERT_TRUE(write_desc.has_value());
        EXPECT_NE(write_desc->index, ~0U);

        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 1024, 1024};

        struct sampled_pass_data
        {
            rg_texture_id sampled_tex{};
        };

        // Act - Import write texture with its sampled descriptor and query it in execute callback
        uint32_t recorded_descriptor_idx = invalid_descriptor_index;
        rg.add_graphics_pass<sampled_pass_data>(
            "SamplePass",
            [&tex](pass_builder& builder, sampled_pass_data& data) {
                const auto write_tex = tex.get_write_texture();
                const auto write_view = tex.get_write_view();
                const auto write_sampled_desc = tex.get_write_sampled_descriptor();
                ASSERT_TRUE(write_tex.has_value());
                ASSERT_TRUE(write_view.has_value());
                ASSERT_TRUE(write_sampled_desc.has_value());
                const auto imported =
                    builder.import_texture(*write_tex, *write_view, rhi::image_layout::general, *write_sampled_desc);
                data.sampled_tex = builder.read(imported, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                                rhi::image_layout::general);
                builder.mark_sink();
            },
            [&recorded_descriptor_idx](const sampled_pass_data& data, pass_execution_context& pass_ctx,
                                       [[maybe_unused]] rhi::command_list& cmd) {
                const auto desc_idx = pass_ctx.get_texture_descriptor(data.sampled_tex);
                ASSERT_TRUE(desc_idx.has_value());
                recorded_descriptor_idx = *desc_idx;
            });

        // Assert - Descriptor queried from pass_execution_context matches the allocated descriptor
        const auto exec_res = rg.execute_sync(dev);
        EXPECT_TRUE(exec_res.has_value());
        EXPECT_EQ(recorded_descriptor_idx, write_desc->index);

        tex.release(dev);
    }

    /// @brief Verifies that passes writing to temporal_texture attachments are automatically marked as sinks
    ///        and are not eliminated by DAG dead-code culling even when unconsumed within the current frame.
    TEST(temporal_texture_test, temporal_attachments_automatically_marked_as_sink)
    {
        // Setup mock device, temporal color and depth textures, and render graph
        auto dev = mock_temporal_device{};

        const auto color_desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(800, 600),
                    .format = rhi::data_format::rgba8_unorm,
                    .usage = rhi::texture_usage::color_attachment,
                    .name = "TemporalColor",
                },
            .history_count = 1,
        };

        auto color_tex_res = temporal_texture::create(dev, color_desc, 800, 600);
        ASSERT_TRUE(color_tex_res.has_value());
        auto& color_tex = **color_tex_res;

        const auto depth_desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(800, 600),
                    .format = rhi::data_format::depth32_float,
                    .usage = rhi::texture_usage::depth_stencil_attachment,
                    .name = "TemporalDepth",
                },
            .history_count = 1,
        };

        auto depth_tex_res = temporal_texture::create(dev, depth_desc, 800, 600);
        ASSERT_TRUE(depth_tex_res.has_value());
        auto& depth_tex = **depth_tex_res;

        auto ctx = test_context{};
        auto rg = render_graph{ctx.jobs, 800, 600};

        struct color_pass_data
        {
            rg_texture_id target{};
        };

        struct depth_pass_data
        {
            rg_texture_id target{};
        };

        // Act - Bind passes using set_temporal_color_attachment and set_temporal_depth_stencil_attachment
        //           WITHOUT explicitly calling mark_sink() or consuming their outputs downstream
        rg.add_graphics_pass<color_pass_data>(
            "TemporalColorProducer",
            [&color_tex](pass_builder& builder, color_pass_data& data) {
                data.target = builder.set_temporal_color_attachment(0, rg_temporal_color_attachment{
                                                                           .texture = color_tex,
                                                                           .load_op = rhi::load_op::clear,
                                                                           .store_op = rhi::store_op::store,
                                                                       });
            },
            []([[maybe_unused]] const color_pass_data& data, [[maybe_unused]] pass_execution_context& pass_ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        rg.add_graphics_pass<depth_pass_data>(
            "TemporalDepthProducer",
            [&depth_tex](pass_builder& builder, depth_pass_data& data) {
                data.target = builder.set_temporal_depth_stencil_attachment(rg_temporal_depth_stencil_attachment{
                    .texture = depth_tex,
                    .depth_load_op = rhi::load_op::clear,
                    .depth_store_op = rhi::store_op::store,
                });
            },
            []([[maybe_unused]] const depth_pass_data& data, [[maybe_unused]] pass_execution_context& pass_ctx,
               [[maybe_unused]] rhi::command_list& cmd) {});

        // Assert - DAG compiler must preserve both passes in sorted_pass_indices
        const auto compile_res = rg.compile();
        ASSERT_TRUE(compile_res.has_value());
        EXPECT_EQ(compile_res.value().sorted_pass_indices.size(), 2U);

        const auto pass0_res = rg.get_compiler().get_pass(compile_res.value().sorted_pass_indices[0]);
        const auto pass1_res = rg.get_compiler().get_pass(compile_res.value().sorted_pass_indices[1]);
        ASSERT_TRUE(pass0_res.has_value());
        ASSERT_TRUE(pass1_res.has_value());
        const auto pass0_name = pass0_res->name;
        const auto pass1_name = pass1_res->name;
        EXPECT_EQ(pass0_name, "TemporalColorProducer");
        EXPECT_EQ(pass1_name, "TemporalDepthProducer");

        color_tex.release(dev);
        depth_tex.release(dev);
    }

    /// @brief Verifies that extract_resources() extracts all physical textures, views, and descriptors
    ///        into a temporal_resources struct and leaves the temporal_texture unallocated, preventing
    ///        premature destruction upon subsequent init() or release() calls.
    TEST(temporal_texture_test, extract_resources_handover)
    {
        // Setup: Allocate temporal_texture with 2 history slots (3 physical slots)
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::absolute(1920, 1080),
                    .format = rhi::data_format::rgba8_unorm,
                    .usage = rhi::texture_usage::sampled | rhi::texture_usage::color_attachment,
                    .name = "HandoverTemporal",
                },
            .history_count = 2,
        };

        auto tex_res = temporal_texture::create(dev, desc, 1920, 1080);
        ASSERT_TRUE(tex_res.has_value());
        auto& tex = **tex_res;
        EXPECT_TRUE(tex.is_allocated());
        EXPECT_EQ(tex.get_all_textures().size(), 3U);
        EXPECT_EQ(tex.get_all_views().size(), 3U);
        EXPECT_EQ(tex.get_all_sampled_descriptors().size(), 3U);

        // Act: Extract resources from temporal_texture
        auto extracted = tex.extract_resources();

        // Assert: temporal_texture is now unallocated and extracted resources hold the handles
        EXPECT_FALSE(tex.is_allocated());
        EXPECT_EQ(tex.get_all_textures().size(), 0U);
        EXPECT_EQ(tex.get_all_views().size(), 0U);
        EXPECT_EQ(tex.get_all_sampled_descriptors().size(), 0U);
        EXPECT_EQ(tex.get_valid_history_count(), 0U);

        EXPECT_EQ(extracted.textures.size(), 3U);
        EXPECT_EQ(extracted.views.size(), 3U);
        EXPECT_EQ(extracted.sampled_descriptors.size(), 3U);

        // Subsequent release on tex should destroy 0 resources
        tex.release(dev);
        EXPECT_EQ(dev.destroyed_textures, 0U);
        EXPECT_EQ(dev.destroyed_views, 0U);

        // Cleaning up extracted resources manually
        for (const auto desc_handle : extracted.sampled_descriptors)
        {
            dev.free_descriptor(rhi::descriptor_type::sampled_image, desc_handle);
        }
        for (size_t i = 0; i < extracted.views.size(); ++i)
        {
            dev.destroy_texture_view(extracted.views[i]);
            dev.destroy_texture(extracted.textures[i]);
        }
        EXPECT_EQ(dev.destroyed_textures, 3U);
        EXPECT_EQ(dev.destroyed_views, 3U);
    }

    /// @brief Verifies that mipped temporal textures allocate distinct mip-0 attachment views, full-chain sampled
    ///        views, and per-mip sampled/storage descriptors, and that on_resize() returns old resources for deferred
    ///        retirement without synchronous destruction.
    TEST(temporal_texture_test, mipped_views_descriptors_and_deferred_resize)
    {
        // Setup: Allocate a 4-mip temporal_texture with min_slots = 3
        auto dev = mock_temporal_device{};

        const auto desc = temporal_texture_desc{
            .desc =
                rg_texture_desc{
                    .size = rg_texture_size::surface_relative(1.0F, 1.0F),
                    .format = rhi::data_format::rgba16_float,
                    .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage |
                             rhi::texture_usage::color_attachment,
                    .mip_levels = 4,
                    .name = "MippedTemporal",
                },
            .history_count = 1,
        };

        auto tex_res = temporal_texture::create(dev, desc, 1280, 720, 3);
        ASSERT_TRUE(tex_res.has_value());
        auto& tex = **tex_res;

        // Assert: 3 slots allocated, distinct full-chain vs mip-0 attachment view, and per-mip descriptors
        EXPECT_TRUE(tex.is_allocated());
        EXPECT_EQ(tex.get_all_textures().size(), 3U);
        EXPECT_EQ(tex.get_mip_count(), 4U);
        const auto write_view = tex.get_write_view();
        const auto write_attachment_view = tex.get_write_attachment_view();
        const auto write_mip0_view = tex.get_write_mip_view(0);
        ASSERT_TRUE(write_view.has_value());
        ASSERT_TRUE(write_attachment_view.has_value());
        ASSERT_TRUE(write_mip0_view.has_value());
        EXPECT_NE(write_view->handle, 0U);
        EXPECT_NE(write_attachment_view->handle, 0U);
        EXPECT_NE(write_view->handle, write_attachment_view->handle);
        EXPECT_EQ(write_attachment_view->handle, write_mip0_view->handle);

        for (uint32_t mip = 0; mip < 4; ++mip)
        {
            const auto mip_view = tex.get_write_mip_view(mip);
            const auto mip_sampled_desc = tex.get_write_mip_sampled_descriptor(mip);
            const auto mip_storage_desc = tex.get_write_mip_storage_descriptor(mip);
            ASSERT_TRUE(mip_view.has_value());
            ASSERT_TRUE(mip_sampled_desc.has_value());
            ASSERT_TRUE(mip_storage_desc.has_value());
            EXPECT_NE(mip_view->handle, 0U);
            EXPECT_NE(mip_sampled_desc->index, ~0U);
            EXPECT_NE(mip_storage_desc->index, ~0U);
        }
        EXPECT_FALSE(tex.get_write_mip_view(4).has_value());
        EXPECT_FALSE(tex.get_write_mip_sampled_descriptor(4).has_value());
        EXPECT_FALSE(tex.get_write_mip_storage_descriptor(4).has_value());

        // Act: Resize returns old resources without destroying them synchronously
        auto retired = tex.on_resize(dev, 1920, 1080);

        // Assert: Old resources returned for deferred retirement (3 textures, 3*(1+4) views, 3*(1+4) sampled, 3*4 storage)
        EXPECT_EQ(dev.destroyed_textures, 0U);
        EXPECT_EQ(dev.destroyed_views, 0U);
        EXPECT_EQ(retired.textures.size(), 3U);
        EXPECT_EQ(retired.views.size(), 15U);
        EXPECT_EQ(retired.sampled_descriptors.size(), 15U);
        EXPECT_EQ(retired.storage_descriptors.size(), 12U);
        EXPECT_TRUE(tex.is_allocated());
        EXPECT_EQ(tex.get_valid_history_count(), 0U);

        // Cleanup retired and active resources
        for (const auto desc_handle : retired.sampled_descriptors)
        {
            dev.free_descriptor(rhi::descriptor_type::sampled_image, desc_handle);
        }
        for (const auto desc_handle : retired.storage_descriptors)
        {
            dev.free_descriptor(rhi::descriptor_type::storage_image, desc_handle);
        }
        for (const auto view_handle : retired.views)
        {
            dev.destroy_texture_view(view_handle);
        }
        for (const auto tex_handle : retired.textures)
        {
            dev.destroy_texture(tex_handle);
        }
        tex.release(dev);

        EXPECT_EQ(dev.destroyed_textures, 6U);
        EXPECT_EQ(dev.destroyed_views, 30U);
    }
} // namespace tempest::render_graph
