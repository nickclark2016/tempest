#include <gtest/gtest.h>

#include <tempest/render_graph/barrier_solver.hpp>

namespace tempest::render_graph
{
    namespace
    {
        class mock_test_device final : public rhi::device
        {
          public:
            uint64_t next_h = 1;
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

            auto signal_semaphore([[maybe_unused]] rhi::semaphore_handle semaphore, [[maybe_unused]] uint64_t value) -> void override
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
                return *reinterpret_cast<rhi::execution_port*>(this);
            }

            [[nodiscard]] auto get_async_compute_execution_port() -> rhi::execution_port& override
            {
                return *reinterpret_cast<rhi::execution_port*>(this);
            }

            [[nodiscard]] auto get_async_transfer_execution_port() -> rhi::execution_port& override
            {
                return *reinterpret_cast<rhi::execution_port*>(this);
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
                return rhi::descriptor_handle{.index = 1, .generation = 1};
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

    TEST(barrier_solver_test, texture_layout_transition_and_hazard_barriers)
    {
        auto dev = mock_test_device{};
        auto allocator = transient_allocator{};

        const auto textures = vector<registered_texture>{
            init_list,
            registered_texture{
                .id = 0,
                .desc =
                    rg_texture_desc{
                        .size = rg_texture_size::surface_relative(1.0F, 1.0F),
                        .format = rhi::data_format::rgba8_unorm,
                        .name = "ColorHDR",
                    },
            },
        };

        auto lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 3};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U, 2U, 3U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = tempest::move(lifetimes),
            .buffer_lifetimes = {},
        };

        allocator.allocate(dev, dag, textures, {}, 1920, 1080);

        // Define 4 sequential passes touching ColorHDR
        const auto passes = vector<pass_node>{
            init_list,
            // Pass 0: GBuffer write
            pass_node{
                .name = "GBufferPass",
                .pass_index = 0,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 0},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::attachment_output,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general,
                        },
                    },
            },
            // Pass 1: Lighting compute read
            pass_node{
                .name = "LightingPass",
                .pass_index = 1,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::compute,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general,
                        },
                    },
            },
            // Pass 2: PostProcess fragment read (Read-after-Read on same queue and layout: NO BARRIER)
            pass_node{
                .name = "PostProcessPass",
                .pass_index = 2,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::fragment,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general,
                        },
                    },
            },
            // Pass 3: Present blit read (Layout transition from general to present)
            pass_node{
                .name = "PresentPass",
                .pass_index = 3,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::blit,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::present,
                        },
                    },
            },
        };

        auto solver = barrier_solver{};
        const auto sync = solver.solve(dag, passes, allocator, textures);

        ASSERT_EQ(sync.pass_plans.size(), 4U);

        // Pass 0: initial undefined -> general transition
        EXPECT_EQ(sync.pass_plans[0].texture_barriers.size(), 1U);
        EXPECT_EQ(sync.pass_plans[0].texture_barriers[0].src.layout, rhi::image_layout::undefined);
        EXPECT_EQ(sync.pass_plans[0].texture_barriers[0].dst.layout, rhi::image_layout::general);
        EXPECT_EQ(sync.pass_plans[0].texture_barriers[0].dst.stages, rhi::pipeline_stage::attachment_output);

        // Pass 1: RaW hazard (attachment_output -> compute)
        EXPECT_EQ(sync.pass_plans[1].texture_barriers.size(), 1U);
        EXPECT_EQ(sync.pass_plans[1].texture_barriers[0].src.stages, rhi::pipeline_stage::attachment_output);
        EXPECT_EQ(sync.pass_plans[1].texture_barriers[0].dst.stages, rhi::pipeline_stage::compute);

        // Pass 2: Read-after-Read (redundant, elided!)
        EXPECT_EQ(sync.pass_plans[2].texture_barriers.size(), 0U);

        // Pass 3: general -> present layout transition
        EXPECT_EQ(sync.pass_plans[3].texture_barriers.size(), 1U);
        EXPECT_EQ(sync.pass_plans[3].texture_barriers[0].src.layout, rhi::image_layout::general);
        EXPECT_EQ(sync.pass_plans[3].texture_barriers[0].dst.layout, rhi::image_layout::present);
    }

    TEST(barrier_solver_test, buffer_waw_and_raw_barriers)
    {
        auto dev = mock_test_device{};
        auto allocator = transient_allocator{};

        const auto buffers = vector<registered_buffer>{
            init_list,
            registered_buffer{
                .id = 0,
                .desc = rg_buffer_desc{.size = 4096, .name = "SSBO"},
            },
        };

        auto lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 2};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U, 2U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = {},
            .buffer_lifetimes = tempest::move(lifetimes),
        };

        allocator.allocate(dev, dag, {}, buffers, 1920, 1080);

        const auto passes = vector<pass_node>{
            init_list,
            // Pass 0: Compute write
            pass_node{
                .name = "ComputePass",
                .pass_index = 0,
                .queue = queue_type::graphics,
                .buffer_accesses =
                    vector<buffer_access>{
                        init_list,
                        buffer_access{
                            .buffer = rg_buffer_id{.id = 0, .version = 0},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::compute,
                            .access = rhi::resource_access::write,
                        },
                    },
            },
            // Pass 1: Copy read (RaW hazard)
            pass_node{
                .name = "CopyPass",
                .pass_index = 1,
                .queue = queue_type::graphics,
                .buffer_accesses =
                    vector<buffer_access>{
                        init_list,
                        buffer_access{
                            .buffer = rg_buffer_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::copy,
                            .access = rhi::resource_access::read,
                        },
                    },
            },
            // Pass 2: Transfer read again (Read-after-Read: elided)
            pass_node{
                .name = "ReadPass2",
                .pass_index = 2,
                .queue = queue_type::graphics,
                .buffer_accesses =
                    vector<buffer_access>{
                        init_list,
                        buffer_access{
                            .buffer = rg_buffer_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::copy,
                            .access = rhi::resource_access::read,
                        },
                    },
            },
        };

        auto solver = barrier_solver{};
        const auto sync = solver.solve(dag, passes, allocator, {});

        ASSERT_EQ(sync.pass_plans.size(), 3U);
        // Pass 0: Initial write barrier
        EXPECT_EQ(sync.pass_plans[0].buffer_barriers.size(), 1U);
        EXPECT_EQ(sync.pass_plans[0].buffer_barriers[0].dst.stages, rhi::pipeline_stage::compute);

        // Pass 1: RaW hazard compute -> copy
        EXPECT_EQ(sync.pass_plans[1].buffer_barriers.size(), 1U);
        EXPECT_EQ(sync.pass_plans[1].buffer_barriers[0].src.stages, rhi::pipeline_stage::compute);
        EXPECT_EQ(sync.pass_plans[1].buffer_barriers[0].dst.stages, rhi::pipeline_stage::copy);

        // Pass 2: Read-after-Read (elided)
        EXPECT_EQ(sync.pass_plans[2].buffer_barriers.size(), 0U);
    }

    TEST(barrier_solver_test, queue_family_batching_and_transitions)
    {
        const auto passes = vector<pass_node>{
            init_list,
            pass_node{.name = "Pass0", .pass_index = 0, .queue = queue_type::graphics},
            pass_node{.name = "Pass1", .pass_index = 1, .queue = queue_type::graphics},
            pass_node{.name = "Pass2", .pass_index = 2, .queue = queue_type::async_compute},
            pass_node{.name = "Pass3", .pass_index = 3, .queue = queue_type::async_compute},
            pass_node{.name = "Pass4", .pass_index = 4, .queue = queue_type::graphics},
        };

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U, 2U, 3U, 4U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = {},
            .buffer_lifetimes = {},
        };

        const auto allocator = transient_allocator{};
        auto solver = barrier_solver{};
        const auto sync = solver.solve(dag, passes, allocator, {});

        ASSERT_EQ(sync.queue_batches.size(), 3U);

        // Batch 0: Graphics [0, 1]
        EXPECT_EQ(sync.queue_batches[0].queue, queue_type::graphics);
        ASSERT_EQ(sync.queue_batches[0].pass_indices.size(), 2U);
        EXPECT_EQ(sync.queue_batches[0].pass_indices[0], 0U);
        EXPECT_EQ(sync.queue_batches[0].pass_indices[1], 1U);

        // Batch 1: Async Compute [2, 3]
        EXPECT_EQ(sync.queue_batches[1].queue, queue_type::async_compute);
        ASSERT_EQ(sync.queue_batches[1].pass_indices.size(), 2U);
        EXPECT_EQ(sync.queue_batches[1].pass_indices[0], 2U);
        EXPECT_EQ(sync.queue_batches[1].pass_indices[1], 3U);

        // Batch 2: Graphics [4]
        EXPECT_EQ(sync.queue_batches[2].queue, queue_type::graphics);
        ASSERT_EQ(sync.queue_batches[2].pass_indices.size(), 1U);
        EXPECT_EQ(sync.queue_batches[2].pass_indices[0], 4U);
    }

    /// @brief Verifies that passes on the same queue family are split into separate batches when a subsequent
    ///        pass introduces cross-queue dependencies not required by preceding passes, ensuring independent
    ///        passes (e.g. shadow map generation) can run immediately without stalling on async compute.
    TEST(barrier_solver_test, cross_queue_dependency_batch_splitting_and_wait_indices)
    {
        // Setup: Mock device, allocator with 1 buffer and 1 texture
        auto dev = mock_test_device{};
        auto allocator = transient_allocator{};

        const auto textures = vector<registered_texture>{
            init_list,
            registered_texture{
                .id = 0,
                .desc =
                    rg_texture_desc{
                        .size = rg_texture_size::absolute(2048, 2048),
                        .format = rhi::data_format::depth32_float,
                        .name = "ShadowMap",
                    },
            },
        };

        const auto buffers = vector<registered_buffer>{
            init_list,
            registered_buffer{
                .id = 0,
                .desc =
                    rg_buffer_desc{
                        .size = 1024,
                        .name = "LightGrid",
                    },
            },
        };

        auto tex_lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        tex_lifetimes[0] = resource_lifetime{.first_pass = 1, .last_pass = 2};
        auto buf_lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        buf_lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 2};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U, 2U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = tempest::move(tex_lifetimes),
            .buffer_lifetimes = tempest::move(buf_lifetimes),
        };

        allocator.allocate(dev, dag, textures, buffers, 1920, 1080);

        // Define 3 passes:
        // Pass 0: LightClustering on async_compute (writes LightGrid buffer)
        // Pass 1: ShadowPass on graphics (writes ShadowMap texture, no cross-queue deps)
        // Pass 2: PBROpaquePass on graphics (reads LightGrid buffer and ShadowMap texture)
        const auto passes = vector<pass_node>{
            init_list,
            pass_node{
                .name = "LightClustering",
                .pass_index = 0,
                .queue = queue_type::async_compute,
                .buffer_accesses =
                    vector<buffer_access>{
                        init_list,
                        buffer_access{
                            .buffer = rg_buffer_id{.id = 0, .version = 1},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::compute,
                            .access = rhi::resource_access::write,
                        },
                    },
            },
            pass_node{
                .name = "ShadowPass",
                .pass_index = 1,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::attachment_output,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general,
                            .load_op = rhi::load_op::clear,
                        },
                    },
            },
            pass_node{
                .name = "PBROpaquePass",
                .pass_index = 2,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::fragment,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general,
                        },
                    },
                .buffer_accesses =
                    vector<buffer_access>{
                        init_list,
                        buffer_access{
                            .buffer = rg_buffer_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::fragment,
                            .access = rhi::resource_access::read,
                        },
                    },
            },
        };

        // Act: Solve synchronization
        auto solver = barrier_solver{};
        const auto sync = solver.solve(dag, passes, allocator, {});

        // Assert: 3 batches must be formed
        // Batch 0: Async Compute [Pass 0] (no wait)
        // Batch 1: Graphics [Pass 1] (no wait on Batch 0, allows immediate shadow recording!)
        // Batch 2: Graphics [Pass 2] (waits on Batch 0)
        ASSERT_EQ(sync.queue_batches.size(), 3U);

        EXPECT_EQ(sync.queue_batches[0].queue, queue_type::async_compute);
        ASSERT_EQ(sync.queue_batches[0].pass_indices.size(), 1U);
        EXPECT_EQ(sync.queue_batches[0].pass_indices[0], 0U);
        EXPECT_TRUE(sync.queue_batches[0].wait_batch_indices.empty());

        EXPECT_EQ(sync.queue_batches[1].queue, queue_type::graphics);
        ASSERT_EQ(sync.queue_batches[1].pass_indices.size(), 1U);
        EXPECT_EQ(sync.queue_batches[1].pass_indices[0], 1U);
        EXPECT_TRUE(sync.queue_batches[1].wait_batch_indices.empty());

        EXPECT_EQ(sync.queue_batches[2].queue, queue_type::graphics);
        ASSERT_EQ(sync.queue_batches[2].pass_indices.size(), 1U);
        EXPECT_EQ(sync.queue_batches[2].pass_indices[0], 2U);
        ASSERT_EQ(sync.queue_batches[2].wait_batch_indices.size(), 1U);
        EXPECT_EQ(sync.queue_batches[2].wait_batch_indices[0], 0U);
    }

    /// @brief Verifies that an attachment with load_op::clear emits an initial transition from undefined at
    ///        top_of_pipe, ignoring any persistent cross-frame state (such as fragment shader read) to prevent
    ///        false execution stalls at the start of the frame.
    TEST(barrier_solver_test, cleared_attachment_bypasses_persistent_state_to_top_of_pipe)
    {
        // Setup mock device, transient allocator, and registered depth texture
        auto dev = mock_test_device{};
        auto allocator = transient_allocator{};

        const auto textures = vector<registered_texture>{
            init_list,
            registered_texture{
                .id = 0,
                .desc =
                    rg_texture_desc{
                        .size = rg_texture_size::absolute(2048, 2048),
                        .format = rhi::data_format::depth32_float,
                        .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                        .name = "ShadowMap",
                    },
            },
        };

        auto lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 0};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = tempest::move(lifetimes),
            .buffer_lifetimes = {},
        };

        allocator.allocate(dev, dag, textures, {}, 2048, 2048);
        const auto alloc_res = allocator.get_texture(0);
        ASSERT_TRUE(alloc_res.has_value());
        [[maybe_unused]] const auto* alloc = &*alloc_res;

        auto solver = barrier_solver{};

        // Simulate Frame 0 persistent state: texture was read in fragment shader stage in a previous frame
        solver.set_texture_state(alloc->handle.handle, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                 rhi::image_layout::general, queue_type::graphics);

        // Act: Pass 0 clears the depth texture in early/late fragment tests
        const auto passes = vector<pass_node>{
            init_list,
            pass_node{
                .name = "ShadowPass",
                .pass_index = 0,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 0},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::early_fragment_tests | rhi::pipeline_stage::late_fragment_tests,
                            .access = rhi::resource_access::read_write,
                            .layout = rhi::image_layout::general,
                            .load_op = rhi::load_op::clear,
                            .store_op = rhi::store_op::store,
                            .attachment = attachment_type::depth_stencil,
                        },
                    },
            },
        };

        const auto sync = solver.solve(dag, passes, allocator, textures);

        // Assert: Initial transition keeps src.layout = undefined and src.access = none (discarding contents),
        // while preserving persistent src.stages = fragment to prevent a cross-frame W-A-R hazard
        ASSERT_EQ(sync.pass_plans.size(), 1U);
        ASSERT_EQ(sync.pass_plans[0].texture_barriers.size(), 1U);
        const auto& b = sync.pass_plans[0].texture_barriers[0];
        EXPECT_EQ(b.src.layout, rhi::image_layout::undefined);
        EXPECT_EQ(b.src.stages, rhi::pipeline_stage::fragment);
        EXPECT_EQ(b.src.access, rhi::resource_access::none);
        EXPECT_EQ(b.dst.layout, rhi::image_layout::general);
        EXPECT_TRUE(static_cast<bool>(b.dst.stages & rhi::pipeline_stage::early_fragment_tests));
    }

    /// @brief Verify that depth-stencil attachments transition to general layout
    ///        from undefined, and subsequently maintain general layout across reading passes.
    TEST(barrier_solver_test, depth_attachment_transitions_to_general_layout)
    {
        // Setup mock device, transient allocator, and registered depth texture
        auto dev = mock_test_device{};
        auto allocator = transient_allocator{};

        const auto textures = vector<registered_texture>{
            init_list,
            registered_texture{
                .id = 0,
                .desc =
                    rg_texture_desc{
                        .size = rg_texture_size::absolute(2048, 2048),
                        .format = rhi::data_format::depth32_float,
                        .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
                        .name = "OptimalDepthMap",
                    },
            },
        };

        auto lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 1};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = tempest::move(lifetimes),
            .buffer_lifetimes = {},
        };

        allocator.allocate(dev, dag, textures, {}, 2048, 2048);
        const auto alloc_res = allocator.get_texture(0);
        ASSERT_TRUE(alloc_res.has_value());
        [[maybe_unused]] const auto* alloc = &*alloc_res;

        auto solver = barrier_solver{};

        // Act: Pass 0 writes depth attachment in optimal layout, Pass 1 samples it
        const auto passes = vector<pass_node>{
            init_list,
            pass_node{
                .name = "DepthWritePass",
                .pass_index = 0,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 0},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::early_fragment_tests | rhi::pipeline_stage::late_fragment_tests,
                            .access = rhi::resource_access::read_write,
                            .layout = rhi::image_layout::general,
                            .load_op = rhi::load_op::clear,
                            .store_op = rhi::store_op::store,
                            .attachment = attachment_type::depth_stencil,
                        },
                    },
            },
            pass_node{
                .name = "DepthSamplePass",
                .pass_index = 1,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::fragment,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general,
                        },
                    },
            },
        };

        const auto sync = solver.solve(dag, passes, allocator, textures);

        // Assert: Pass 0 transitions from undefined to general
        ASSERT_EQ(sync.pass_plans.size(), 2U);
        ASSERT_EQ(sync.pass_plans[0].texture_barriers.size(), 1U);
        const auto& b0 = sync.pass_plans[0].texture_barriers[0];
        EXPECT_EQ(b0.src.layout, rhi::image_layout::undefined);
        EXPECT_EQ(b0.dst.layout, rhi::image_layout::general);

        // Pass 1 synchronizes write-to-read within general layout
        ASSERT_EQ(sync.pass_plans[1].texture_barriers.size(), 1U);
        const auto& b1 = sync.pass_plans[1].texture_barriers[0];
        EXPECT_EQ(b1.src.layout, rhi::image_layout::general);
        EXPECT_EQ(b1.dst.layout, rhi::image_layout::general);
        EXPECT_EQ(b1.src.stages, rhi::pipeline_stage::early_fragment_tests | rhi::pipeline_stage::late_fragment_tests);
        EXPECT_EQ(b1.dst.stages, rhi::pipeline_stage::fragment);
    }

    /// @brief Verifies that clearing a persistent/imported texture across frames preserves the prior frame's
    ///        pipeline stages in src.stages (preventing a W-A-R hazard) while keeping src.layout = undefined.
    TEST(barrier_solver_test, cross_frame_clear_preserves_war_execution_dependency)
    {
        // Setup: Persistent imported texture shared across two frames
        auto solver = barrier_solver{};
        auto dev = mock_test_device{};

        const auto persistent_tex = rhi::texture_handle{.handle = 0x1001};
        const auto textures = vector<registered_texture>{
            init_list,
            registered_texture{
                .id = 0,
                .desc =
                    rg_texture_desc{
                        .size = rg_texture_size::absolute(1280, 720),
                        .format = rhi::data_format::rgba16_float,
                        .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                        .name = "PersistentHdrTarget",
                    },
                .is_imported = true,
                .imported_handle = persistent_tex,
                .initial_layout = rhi::image_layout::undefined,
            },
        };

        auto lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 1};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = tempest::move(lifetimes),
            .buffer_lifetimes = {},
        };

        auto allocator = transient_allocator{};
        allocator.allocate(dev, dag, textures, {}, 1280, 720);

        const auto passes = vector<pass_node>{
            init_list,
            pass_node{
                .name = "WriteClearPass",
                .pass_index = 0,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 0},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::attachment_output,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general,
                            .load_op = rhi::load_op::clear,
                            .store_op = rhi::store_op::store,
                            .attachment = attachment_type::color,
                        },
                    },
            },
            pass_node{
                .name = "FragmentSamplePass",
                .pass_index = 1,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::fragment,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general,
                        },
                    },
            },
        };

        // Act: Frame 1 writes (clear) then samples in fragment shader
        const auto sync_frame1 = solver.solve(dag, passes, allocator, textures);
        ASSERT_EQ(sync_frame1.pass_plans.size(), 2U);
        ASSERT_EQ(sync_frame1.pass_plans[0].texture_barriers.size(), 1U);
        EXPECT_EQ(sync_frame1.pass_plans[0].texture_barriers[0].src.stages, rhi::pipeline_stage::top_of_pipe);
        EXPECT_EQ(sync_frame1.pass_plans[0].texture_barriers[0].src.layout, rhi::image_layout::undefined);

        // Act: Frame 2 clears the same persistent texture again
        const auto sync_frame2 = solver.solve(dag, passes, allocator, textures);

        // Assert: Frame 2's clear barrier preserves Frame 1's fragment stage as src.stages (W-A-R sync)
        // while keeping src.layout = undefined and src.access = none
        ASSERT_EQ(sync_frame2.pass_plans.size(), 2U);
        ASSERT_EQ(sync_frame2.pass_plans[0].texture_barriers.size(), 1U);
        const auto& clear_barrier = sync_frame2.pass_plans[0].texture_barriers[0];
        EXPECT_EQ(clear_barrier.src.layout, rhi::image_layout::undefined);
        EXPECT_EQ(clear_barrier.src.access, rhi::resource_access::none);
        EXPECT_EQ(clear_barrier.src.stages, rhi::pipeline_stage::fragment);
        EXPECT_EQ(clear_barrier.dst.stages, rhi::pipeline_stage::attachment_output);
        EXPECT_EQ(clear_barrier.dst.layout, rhi::image_layout::general);
    }

    /// @brief Verifies that clearing a persistent texture after a prior frame's compute read preserves
    ///        pipeline_stage::compute in src.stages on the graphics queue.
    TEST(barrier_solver_test, cross_frame_clear_after_compute_read_preserves_war_stages)
    {
        // Setup: Persistent texture written as color attachment then read in compute on graphics queue
        auto solver = barrier_solver{};
        auto dev = mock_test_device{};

        const auto persistent_tex = rhi::texture_handle{.handle = 0x2002};
        const auto textures = vector<registered_texture>{
            init_list,
            registered_texture{
                .id = 0,
                .desc =
                    rg_texture_desc{
                        .size = rg_texture_size::absolute(640, 480),
                        .format = rhi::data_format::rgba16_float,
                        .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                        .name = "PersistentComputeReadTarget",
                    },
                .is_imported = true,
                .imported_handle = persistent_tex,
                .initial_layout = rhi::image_layout::undefined,
            },
        };

        auto lifetimes = flat_unordered_map<uint32_t, resource_lifetime>{};
        lifetimes[0] = resource_lifetime{.first_pass = 0, .last_pass = 1};

        const auto dag = compiled_dag{
            .sorted_pass_indices = vector<uint32_t>{init_list, 0U, 1U},
            .resolved_texture_aliases = {},
            .resolved_buffer_aliases = {},
            .texture_lifetimes = tempest::move(lifetimes),
            .buffer_lifetimes = {},
        };

        auto allocator = transient_allocator{};
        allocator.allocate(dev, dag, textures, {}, 640, 480);

        const auto passes = vector<pass_node>{
            init_list,
            pass_node{
                .name = "WriteClearPass",
                .pass_index = 0,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 0},
                            .type = access_type::write,
                            .stages = rhi::pipeline_stage::attachment_output,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general,
                            .load_op = rhi::load_op::clear,
                            .store_op = rhi::store_op::store,
                            .attachment = attachment_type::color,
                        },
                    },
            },
            pass_node{
                .name = "ComputeReadPass",
                .pass_index = 1,
                .queue = queue_type::graphics,
                .texture_accesses =
                    vector<texture_access>{
                        init_list,
                        texture_access{
                            .texture = rg_texture_id{.id = 0, .version = 1},
                            .type = access_type::read,
                            .stages = rhi::pipeline_stage::compute,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general,
                        },
                    },
            },
        };

        // Act: Frame 1 then Frame 2
        [[maybe_unused]] const auto sync_frame1 = solver.solve(dag, passes, allocator, textures);
        const auto sync_frame2 = solver.solve(dag, passes, allocator, textures);

        // Assert: Frame 2's clear barrier waits on Frame 1's compute read
        ASSERT_EQ(sync_frame2.pass_plans.size(), 2U);
        ASSERT_EQ(sync_frame2.pass_plans[0].texture_barriers.size(), 1U);
        const auto& clear_barrier = sync_frame2.pass_plans[0].texture_barriers[0];
        EXPECT_EQ(clear_barrier.src.layout, rhi::image_layout::undefined);
        EXPECT_EQ(clear_barrier.src.access, rhi::resource_access::none);
        EXPECT_EQ(clear_barrier.src.stages, rhi::pipeline_stage::compute);
    }
} // namespace tempest::render_graph
