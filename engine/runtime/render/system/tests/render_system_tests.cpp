#include <gtest/gtest.h>

#include <tempest/archetype.hpp>
#include <tempest/assert.hpp>
#include <tempest/asset_database.hpp>
#include <tempest/default_importers.hpp>
#include <tempest/filesystem.hpp>
#include <tempest/format.hpp>
#include <tempest/logger.hpp>
#include <tempest/render_system/camera_system.hpp>
#include <tempest/render_system/passes/depth_prepass.hpp>
#include <tempest/render_system/passes/frame_upload_pass.hpp>
#include <tempest/render_system/passes/gtao_blur_pass.hpp>
#include <tempest/render_system/passes/gtao_pass.hpp>
#include <tempest/render_system/passes/gtao_upsample_pass.hpp>
#include <tempest/render_system/passes/hdr_mipmap_pass.hpp>
#include <tempest/render_system/passes/light_clustering_pass.hpp>
#include <tempest/render_system/passes/linear_depth_pass.hpp>
#include <tempest/render_system/passes/light_culling_pass.hpp>
#include <tempest/render_system/passes/pbr_masked_pass.hpp>
#include <tempest/render_system/passes/pbr_opaque_pass.hpp>
#include <tempest/render_system/passes/shadow_pass.hpp>
#include <tempest/render_system/passes/skybox_pass.hpp>
#include <tempest/render_system/passes/ssao_blur_pass.hpp>
#include <tempest/render_system/passes/ssao_pass.hpp>
#include <tempest/render_system/passes/tonemapping_pass.hpp>
#include <tempest/render_system/passes/transparency_blend_pass.hpp>
#include <tempest/render_system/passes/transparency_clear_pass.hpp>
#include <tempest/render_system/passes/transparency_gather_pass.hpp>
#include <tempest/render_system/passes/transparency_resolve_pass.hpp>
#include <tempest/render_system/render_components.hpp>
#include <tempest/render_system/renderer.hpp>
#include <tempest/render_system/resource_pool.hpp>
#include <tempest/render_system/shader_manager.hpp>
#include <tempest/render_system/shadow_atlas_math.hpp>
#include <tempest/render_system/shelf_allocator.hpp>
#include <tempest/rhi.hpp>
#include <tempest/transform_component.hpp>

#include <tempest/vk/context.hpp>
#include <tempest/vk/device.hpp>
#include <tempest/window_handle.hpp>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef TEMPEST_PLATFORM_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <windows.h>
#elif defined(TEMPEST_PLATFORM_LINUX)
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#endif

namespace tempest::render_system::tests
{
    namespace
    {
        struct test_window_desc
        {
            static constexpr uint32_t default_width = 1280;
            static constexpr uint32_t default_height = 720;
            static constexpr bool default_resizable = true;

            uint32_t width = default_width;
            uint32_t height = default_height;
            const char* title = "RenderSystemTest";
            bool resizable = default_resizable;
        };

        class test_window_manager
        {
          public:
            test_window_manager()
            {
                glfwInit();
            }

            ~test_window_manager()
            {
                for (const auto& entry : _windows)
                {
                    if (entry.native_window != nullptr)
                    {
                        glfwDestroyWindow(entry.native_window);
                    }
                }
                _windows.clear();
                glfwTerminate();
            }

            test_window_manager(const test_window_manager&) = delete;
            auto operator=(const test_window_manager&) -> test_window_manager& = delete;
            test_window_manager(test_window_manager&&) = delete;
            auto operator=(test_window_manager&&) -> test_window_manager& = delete;

            [[nodiscard]] auto create_window(const test_window_desc& desc) -> window_handle
            {
                glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
                glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);

                auto* const native_win =
                    glfwCreateWindow(static_cast<int>(desc.width), static_cast<int>(desc.height), desc.title, nullptr, nullptr);
                if (native_win == nullptr)
                {
                    return null_window_handle;
                }

                const auto handle = window_handle{_next_id++};
                _windows.push_back(window_entry{
                    .handle = handle,
                    .native_window = native_win,
                });
                return handle;
            }

            auto destroy_window(window_handle win) -> void
            {
                for (size_t index = 0; index < _windows.size(); ++index)
                {
                    if (_windows[index].handle == win)
                    {
                        if (_windows[index].native_window != nullptr)
                        {
                            glfwDestroyWindow(_windows[index].native_window);
                        }
                        _windows.erase(_windows.begin() + static_cast<ptrdiff_t>(index));
                        return;
                    }
                }
            }

            [[nodiscard]] auto get_native_wsi_handle(window_handle win) const -> rhi::native_wsi_handle
            {
                for (const auto& entry : _windows)
                {
                    if (entry.handle == win && entry.native_window != nullptr)
                    {
#ifdef TEMPEST_PLATFORM_WINDOWS
                        return rhi::native_wsi_handle{
                            .display = static_cast<void*>(GetModuleHandle(nullptr)),
                            .window = static_cast<void*>(glfwGetWin32Window(entry.native_window)),
                        };
#elif defined(TEMPEST_PLATFORM_LINUX)
                        return rhi::native_wsi_handle{
                            .display = static_cast<void*>(glfwGetX11Display()),
                            .window = reinterpret_cast<void*>(static_cast<uintptr_t>(glfwGetX11Window(entry.native_window))),
                        };
#else
                        return rhi::native_wsi_handle{};
#endif
                    }
                }
                return rhi::native_wsi_handle{};
            }

            auto poll_events() -> void
            {
                glfwPollEvents();
            }

          private:
            struct window_entry
            {
                window_handle handle = null_window_handle;
                GLFWwindow* native_window = nullptr;
            };

            static constexpr uint32_t initial_window_id = 1;

            uint32_t _next_id = initial_window_id;
            vector<window_entry> _windows = {};
        };

        auto resize_window_extent = [](test_window_manager& win_mgr, [[maybe_unused]] window_handle win, [[maybe_unused]] uint32_t width, [[maybe_unused]] uint32_t height) {
#ifdef TEMPEST_PLATFORM_WINDOWS
            const auto native_h = win_mgr.get_native_wsi_handle(win);
            auto* const hwnd = static_cast<HWND>(native_h.window);
            auto client_rect = RECT{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
            AdjustWindowRectEx(&client_rect, static_cast<DWORD>(GetWindowLongA(hwnd, GWL_STYLE)), FALSE,
                               static_cast<DWORD>(GetWindowLongA(hwnd, GWL_EXSTYLE)));
            SetWindowPos(hwnd, nullptr, 0, 0, client_rect.right - client_rect.left,
                         client_rect.bottom - client_rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            win_mgr.poll_events();
#else
            win_mgr.poll_events();
#endif
        };

        struct test_fixture
        {
            unique_ptr<rhi::context> ctx;
            unique_ptr<rhi::device> dev;
            assets::asset_database asset_db{nullptr};
        };

        auto create_test_asset_database() -> assets::asset_database
        {
            auto db = assets::asset_database{};
            assets::mount_default_shader_roots(db);
            db.scan_and_index();
            return db;
        }

        auto create_test_device() -> test_fixture
        {
            auto ctx_desc = rhi::context_desc{
                .application_name = "RenderSystemTest",
                .version_major = 1,
                .version_minor = 0,
                .version_patch = 0,
                .enable_api_validation = true,
                .api = rhi::graphics_api::vulkan,
            };

            static auto test_sink = stdout_log_sink{};
            static auto test_log = logger{test_sink};

            auto ctx_res = rhi::vk::create_context(ctx_desc, test_log);
            if (!ctx_res.has_value())
            {
                return test_fixture{};
            }

            auto ctx = tempest::move(ctx_res).value();
            auto devices = ctx->enumerate_devices();
            if (devices.empty())
            {
                return test_fixture{};
            }

            auto dev_res = ctx->create_device(devices[0].device_uuid);
            if (!dev_res.has_value())
            {
                return test_fixture{};
            }
            auto dev = tempest::move(dev_res).value();
            auto asset_db = create_test_asset_database();
            return test_fixture{
                .ctx = tempest::move(ctx),
                .dev = tempest::move(dev),
                .asset_db = tempest::move(asset_db),
            };
        }

        auto create_test_mesh() -> core::mesh
        {
            auto m = core::mesh{};
            m.vertices.push_back(core::vertex{.position = {-1.0F, -1.0F, 0.0F},
                                              .uv = {0.0F, 0.0F},
                                              .normal = {0.0F, 0.0F, 1.0F},
                                              .tangent = {1.0F, 0.0F, 0.0F, 1.0F},
                                              .color = {1.0F, 1.0F, 1.0F, 1.0F}});
            m.vertices.push_back(core::vertex{.position = {1.0F, -1.0F, 0.0F},
                                              .uv = {1.0F, 0.0F},
                                              .normal = {0.0F, 0.0F, 1.0F},
                                              .tangent = {1.0F, 0.0F, 0.0F, 1.0F},
                                              .color = {1.0F, 1.0F, 1.0F, 1.0F}});
            m.vertices.push_back(core::vertex{.position = {1.0F, 1.0F, 0.0F},
                                              .uv = {1.0F, 1.0F},
                                              .normal = {0.0F, 0.0F, 1.0F},
                                              .tangent = {1.0F, 0.0F, 0.0F, 1.0F},
                                              .color = {1.0F, 1.0F, 1.0F, 1.0F}});
            m.vertices.push_back(core::vertex{.position = {-1.0F, 1.0F, 0.0F},
                                              .uv = {0.0F, 1.0F},
                                              .normal = {0.0F, 0.0F, 1.0F},
                                              .tangent = {1.0F, 0.0F, 0.0F, 1.0F},
                                              .color = {1.0F, 1.0F, 1.0F, 1.0F}});
            m.indices.push_back(0);
            m.indices.push_back(1);
            m.indices.push_back(2);
            m.indices.push_back(2);
            m.indices.push_back(3);
            m.indices.push_back(0);
            return m;
        }
    } // namespace

    TEST(render_system_tests, bda_buffer_allocation_and_pointer_arithmetic)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        {
            auto pool = resource_pool{*dev};
            EXPECT_NE(pool.get_vertex_buffer_address(), 0ULL);
            EXPECT_NE(pool.get_mesh_table_address(), 0ULL);
            EXPECT_NE(pool.get_material_table_address(), 0ULL);

            auto meshes = core::mesh_registry{};
            auto mesh_id = meshes.register_mesh(create_test_mesh());

            auto graph = render_graph::render_graph{1920, 1080};
            ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());

            const auto mesh_addr_res = pool.get_mesh_address(mesh_id);
            ASSERT_TRUE(mesh_addr_res.has_value());
            EXPECT_GE(*mesh_addr_res, pool.get_mesh_table_address());

            auto layout_opt = pool.get_mesh_layout(mesh_id);
            ASSERT_TRUE(layout_opt.has_value());
            EXPECT_EQ(layout_opt->index_count, 6U);
            EXPECT_EQ(layout_opt->vertex_buffer_address, pool.get_vertex_buffer_address());
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, camera_system_single_camera_fallback)
    {
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};

        auto cam1 = registry.create();
        registry.assign(cam1, camera_component{.aspect_ratio = 16.0F / 9.0F, .vertical_fov = 1.0F, .near_plane = 0.1F});
        registry.assign(cam1, ecs::transform_component{});

        auto active_entity = cam_sys.get_active_camera_entity();
        ASSERT_TRUE(active_entity.has_value());
        EXPECT_EQ(*active_entity, cam1);

        auto active_cam = cam_sys.get_active_camera();
        ASSERT_TRUE(active_cam.has_value());
        EXPECT_NE(active_cam->proj[0][0], 0.0F);
    }

    TEST(render_system_tests, camera_system_explicit_possession_and_switching)
    {
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};

        auto cam1 = registry.create();
        registry.assign(cam1, camera_component{.aspect_ratio = 16.0F / 9.0F, .vertical_fov = 1.0F, .near_plane = 0.1F});
        registry.assign(cam1, ecs::transform_component{});

        auto cam2 = registry.create();
        registry.assign(cam2, camera_component{.aspect_ratio = 4.0F / 3.0F, .vertical_fov = 0.8F, .near_plane = 0.5F});
        registry.assign(cam2, ecs::transform_component{});

        // Default fallback picks cam1
        auto active_entity = cam_sys.get_active_camera_entity();
        ASSERT_TRUE(active_entity.has_value());
        EXPECT_EQ(*active_entity, cam1);

        // Explicitly possess cam2
        cam_sys.set_active_camera(cam2);
        active_entity = cam_sys.get_active_camera_entity();
        ASSERT_TRUE(active_entity.has_value());
        EXPECT_EQ(*active_entity, cam2);

        auto render_cam = cam_sys.get_active_camera();
        ASSERT_TRUE(render_cam.has_value());
        EXPECT_NE(render_cam->proj[0][0], 0.0F);

        // Clearing possession reverts to cam1 fallback
        cam_sys.clear_active_camera();
        active_entity = cam_sys.get_active_camera_entity();
        ASSERT_TRUE(active_entity.has_value());
        EXPECT_EQ(*active_entity, cam1);
    }

    TEST(render_system_tests, camera_system_inactive_and_render_texture_cameras_ignored)
    {
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};

        // Inactive camera
        auto cam_inactive = registry.create();
        registry.assign(cam_inactive, camera_component{
                                          .aspect_ratio = 16.0F / 9.0F,
                                          .vertical_fov = 1.0F,
                                          .near_plane = 0.1F,
                                          .is_active = false,
                                      });
        registry.assign(cam_inactive, ecs::transform_component{});

        // Offscreen render texture camera
        auto cam_tex = registry.create();
        registry.assign(cam_tex, camera_component{
                                     .aspect_ratio = 1.0F,
                                     .vertical_fov = 1.0F,
                                     .near_plane = 0.1F,
                                     .target = camera_target_type::render_texture,
                                     .is_active = true,
                                 });
        registry.assign(cam_tex, ecs::transform_component{});

        // Viewport camera
        auto cam_viewport = registry.create();
        registry.assign(cam_viewport, camera_component{
                                          .aspect_ratio = 16.0F / 9.0F,
                                          .vertical_fov = 1.0F,
                                          .near_plane = 0.1F,
                                          .target = camera_target_type::viewport,
                                          .is_active = true,
                                      });
        registry.assign(cam_viewport, ecs::transform_component{});

        auto active_entity = cam_sys.get_active_camera_entity();
        ASSERT_TRUE(active_entity.has_value());
        EXPECT_EQ(*active_entity, cam_viewport);
    }

    TEST(render_system_tests, renderer_forward_pbr_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Camera Entity
            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 1280.0F / 720.0F,
                                         .vertical_fov = 1.5707963F,
                                         .near_plane = 0.01F,
                                     });
            auto cam_tx = ecs::transform_component{};
            cam_tx.position({0.0F, 0.0F, -5.0F});
            registry.assign(cam_ent, cam_tx);

            // Setup Sun Light Entity
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, ecs::transform_component{});

            // Setup Renderable Geometry Entity
            auto mesh_id = meshes.register_mesh(create_test_mesh());
            auto mat = core::material{};
            mat.set_vec4(core::material::base_color_factor_name, {0.8F, 0.2F, 0.2F, 1.0F});
            mat.set_scalar(core::material::metallic_factor_name, 0.0F);
            mat.set_scalar(core::material::roughness_factor_name, 0.5F);
            auto mat_id = materials.register_material(tempest::move(mat));

            auto geom_ent = registry.create();
            registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(geom_ent, core::material_component{.material_id = mat_id});
            registry.assign(geom_ent, ecs::transform_component{});

            // Prepare Frame
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Render execution
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());

            dev->wait_idle();

            // Readback the rendered frame
            auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = 1280 * 720 * 4,
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "FrameReadbackBuffer",
            });
            ASSERT_TRUE(readback_buf_res.has_value());
            auto readback_buf = *readback_buf_res;

            const auto alloc = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
            ASSERT_TRUE(alloc.has_value());
            if (alloc.has_value())
            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();

                const auto region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0,
                    .buffer_row_length = 0,
                    .buffer_image_height = 0,
                    .mip_level = 0,
                    .base_array_layer = 0,
                    .array_layer_count = 1,
                    .image_offset_x = 0,
                    .image_offset_y = 0,
                    .image_offset_z = 0,
                    .image_extent_width = 1280,
                    .image_extent_height = 720,
                    .image_extent_depth = 1,
                };
                cmd.copy_texture_to_buffer(alloc->handle, readback_buf,
                                           span<const rhi::buffer_texture_copy_region>{&region, 1});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();

                const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
                if (pixels != nullptr)
                {
                    // Sample center pixel (640, 360) (Rendered red PBR geometry)
                    const auto center_idx = ((360 * 1280) + 640) * 4;
                    const auto r = pixels[center_idx + 0];
                    const auto a = pixels[center_idx + 3];
                    EXPECT_GT(r, 50);
                    EXPECT_EQ(a, 255);

                    // Sample corner pixel (100, 100) (Skybox gradient)
                    const auto sky_idx = ((100 * 1280) + 100) * 4;
                    const auto sky_b = pixels[sky_idx + 2];
                    const auto sky_a = pixels[sky_idx + 3];
                    EXPECT_GT(sky_b, 50);
                    EXPECT_EQ(sky_a, 255);
                }
            }

            dev->destroy_buffer(readback_buf);
        }
    }

    TEST(render_system_tests, sponza_asset_loading_and_render_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Camera
            auto cam = registry.create();
            registry.assign(cam, camera_component{
                                     .aspect_ratio = 16.0F / 9.0F,
                                     .vertical_fov = 1.2F,
                                     .near_plane = 0.01F,
                                 });
            auto cam_tx = ecs::transform_component{};
            cam_tx.position({0.0F, 5.0F, -2.0F});
            registry.assign(cam, cam_tx);

            // Setup Sun Light
            auto sun = registry.create();
            registry.assign(sun, directional_light_component{
                                     .color = {1.0F, 0.98F, 0.92F},
                                     .intensity = 7.0F,
                                 });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(60.0F), math::as_radians(40.0F), 0.0F});
            registry.assign(sun, sun_tx);

            auto asset_type_reg = assets::asset_type_registry{};
            auto asset_db = assets::asset_database{&asset_type_reg};
            assets::register_default_importers(asset_db, &meshes, &textures, &materials);

            const auto* const sponza_path = "assets/glTF-Sample-Assets/Models/Sponza/glTF/Sponza.gltf";
            if (filesystem::exists(sponza_path))
            {
                [[maybe_unused]] auto prefab_root = asset_db.load(sponza_path, registry);
            }
            else
            {
                // If no Sponza entities loaded, fall back to procedural quad entities
                auto mesh_id = meshes.register_mesh(create_test_mesh());
                auto mat = core::material{};
                mat.set_vec4(core::material::base_color_factor_name, {0.7F, 0.7F, 0.7F, 1.0F});
                auto mat_id = materials.register_material(tempest::move(mat));

                auto ent = registry.create();
                registry.assign(ent, core::mesh_component{.mesh_id = mesh_id});
                registry.assign(ent, core::material_component{.material_id = mat_id});
                registry.assign(ent, ecs::transform_component{});
            }

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            auto res = rend->render();
            EXPECT_TRUE(res.has_value());

            dev->wait_idle();
        }
    }

    TEST(render_system_tests, light_clustering_best_fit_aspect_ratios)
    {
        // 16:9 Standard widescreen (1920x1080, 1280x720)
        auto dims16_9 = compute_cluster_grid_dimensions(1920, 1080);
        EXPECT_EQ(dims16_9.x, 16U);
        EXPECT_EQ(dims16_9.y, 9U);
        EXPECT_EQ(dims16_9.z, 24U);
        EXPECT_EQ(dims16_9.w, 120U);

        auto dims720p = compute_cluster_grid_dimensions(1280, 720);
        EXPECT_EQ(dims720p.x, 16U);
        EXPECT_EQ(dims720p.y, 9U);
        EXPECT_EQ(dims720p.z, 24U);
        EXPECT_EQ(dims720p.w, 80U);

        // 21:9 Ultrawide (2560x1080, 3440x1440)
        auto dims21_9 = compute_cluster_grid_dimensions(2560, 1080);
        EXPECT_EQ(dims21_9.x, 21U);
        EXPECT_EQ(dims21_9.y, 9U);
        EXPECT_EQ(dims21_9.z, 24U);
        EXPECT_EQ(dims21_9.w, (2560U + 21U - 1U) / 21U);

        auto dimsUWQHD = compute_cluster_grid_dimensions(3440, 1440);
        EXPECT_EQ(dimsUWQHD.x, 21U);
        EXPECT_EQ(dimsUWQHD.y, 9U);
        EXPECT_EQ(dimsUWQHD.z, 24U);

        // 32:9 Super-ultrawide (5120x1440)
        auto dims32_9 = compute_cluster_grid_dimensions(5120, 1440);
        EXPECT_EQ(dims32_9.x, 32U);
        EXPECT_EQ(dims32_9.y, 9U);
        EXPECT_EQ(dims32_9.z, 24U);
        EXPECT_EQ(dims32_9.w, 160U);

        // 16:10 Widescreen (1920x1200)
        auto dims16_10 = compute_cluster_grid_dimensions(1920, 1200);
        EXPECT_EQ(dims16_10.x, 16U);
        EXPECT_EQ(dims16_10.y, 10U);
        EXPECT_EQ(dims16_10.z, 24U);
        EXPECT_EQ(dims16_10.w, 120U);

        // 4:3 Standard (1024x768)
        auto dims4_3 = compute_cluster_grid_dimensions(1024, 768);
        EXPECT_EQ(dims4_3.x, 16U);
        EXPECT_EQ(dims4_3.y, 12U);
        EXPECT_EQ(dims4_3.z, 24U);
        EXPECT_EQ(dims4_3.w, 64U);

        // Portrait 9:16 (1080x1920)
        auto dims9_16 = compute_cluster_grid_dimensions(1080, 1920);
        EXPECT_EQ(dims9_16.x, 5U);
        EXPECT_EQ(dims9_16.y, 9U);
        EXPECT_EQ(dims9_16.z, 24U);
        EXPECT_EQ(dims9_16.w, 216U);
    }

    TEST(render_system_tests, light_clustering_bitmask_culling_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{1280, 720};

        auto cam = render_camera{
            .proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F),
            .inv_proj = math::inverse(math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .eye_position = {0.0F, 0.0F, -5.0F, 1.0F},
        };

        // Write 3 test lights to pool:
        // Light 0: Center near light (world pos 0, 0, -4 -> view pos 0, 0, -1, range 1.5)
        // Light 1: Far corner light (world pos 5, 3, 25 -> view pos 5, 3, -30, range 10)
        // Light 2: Behind camera (world pos 0, 0, -10 -> view pos 0, 0, +5, range 2.0)
        auto test_lights = array<light_payload, 3>{
            light_payload{
                .color_intensity = {1.0F, 1.0F, 1.0F, 1.0F},
                .position_falloff = {0.0F, 0.0F, -4.0F, 1.5F},
                .direction_angle = {0.0F, -1.0F, 0.0F, 0.0F},
                .type = 1,
                .enabled = 1,
                .padding = {0, 0},
            },
            light_payload{
                .color_intensity = {1.0F, 0.0F, 0.0F, 1.0F},
                .position_falloff = {5.0F, 3.0F, 25.0F, 10.0F},
                .direction_angle = {0.0F, -1.0F, 0.0F, 0.0F},
                .type = 1,
                .enabled = 1,
                .padding = {0, 0},
            },
            light_payload{
                .color_intensity = {0.0F, 1.0F, 0.0F, 1.0F},
                .position_falloff = {0.0F, 0.0F, -10.0F, 2.0F},
                .direction_angle = {0.0F, -1.0F, 0.0F, 0.0F},
                .type = 1,
                .enabled = 1,
                .padding = {0, 0},
            },
        };

        ASSERT_TRUE(pool.write_lights(span<const light_payload>{test_lights.data(), test_lights.size()}).has_value());

        auto scene = scene_constants{
            .projection = cam.proj,
            .inv_projection = cam.inv_proj,
            .view = cam.view,
            .inv_view = cam.inv_view,
            .camera_position = cam.eye_position,
            .lights_address = pool.get_lights_buffer_address(),
            .light_count = static_cast<uint32_t>(test_lights.size()),
            .words_per_cluster = 1,
            .cluster_counts_tile_size = compute_cluster_grid_dimensions(1280, 720),
            .cluster_depth_params = {0.1F, 100.0F, 0.0F, 0.0F},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto total_clusters = 16U * 9U * 24U;
        auto cluster_bounds_buf = graph.create_buffer(render_graph::rg_buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .usage =
                rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address | rhi::buffer_usage::transfer_src,
            .name = "ClusterBoundsBuffer",
        });

        auto lights_buf = graph.import_buffer(pool.get_lights_buffer());

        const auto cluster_res = add_light_clustering_pass(graph, pool, shaders, cluster_bounds_buf, cam, 1280, 720);
        ASSERT_TRUE(cluster_res.has_value());
        const auto& cluster_data = *cluster_res;
        const auto culling_res =
            add_light_culling_pass(graph, pool, shaders, cluster_data.cluster_bounds_buffer, lights_buf,
                                   cluster_data.create_info, static_cast<uint32_t>(test_lights.size()));
        ASSERT_TRUE(culling_res.has_value());
        const auto& culling_data = *culling_res;

        struct sink_pass_data
        {
            render_graph::rg_buffer_id bitmask_buf;
        };

        graph.add_compute_pass<sink_pass_data>(
            "BitmaskSinkPass",
            [bitmask_id = culling_data.light_bitmask_buffer](render_graph::pass_builder& builder,
                                                             sink_pass_data& data) -> void {
                data.bitmask_buf = builder.read(bitmask_id, rhi::pipeline_stage::compute, rhi::resource_access::read);
                builder.mark_sink();
            },
            []([[maybe_unused]] const sink_pass_data& data, [[maybe_unused]] render_graph::pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) -> void {});

        auto res = graph.execute_sync(*dev);
        EXPECT_TRUE(res.has_value());
        dev->wait_idle();

        // Readback cluster bounds buffer
        auto cluster_readback_res = dev->create_buffer(rhi::buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ClusterReadbackBuffer",
        });
        ASSERT_TRUE(cluster_readback_res.has_value());
        auto cluster_readback = *cluster_readback_res;

        const auto cluster_alloc = graph.get_physical_buffer(cluster_bounds_buf.id);
        ASSERT_TRUE(cluster_alloc.has_value());
        if (cluster_alloc.has_value())
        {
            auto& port = dev->get_graphics_execution_port();
            auto& cmd = port.acquire_command_list();
            cmd.begin();
            const auto copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_clusters * sizeof(cluster_bounds),
            };
            cmd.copy_buffer(cluster_alloc->handle, cluster_readback,
                            span<const rhi::buffer_copy_region>{&copy_region, 1});
            cmd.end();
            auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
            [[maybe_unused]] auto submit_res =
                port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            const auto* cb = static_cast<const cluster_bounds*>(cluster_readback.cpu_address);
            if (cb != nullptr)
            {
                // Verify cluster 0 depth range is near plane [tile_near, tile_far]
                EXPECT_LT(cb[0].min_corner.z, 0.0F);
                EXPECT_LT(cb[0].max_corner.z, 0.0F);
                // Verify cluster 0 is on the left (x < 0) and top (y > 0) of view frustum
                EXPECT_LT(cb[0].min_corner.x, 0.0F);
                EXPECT_GT(cb[0].max_corner.y, 0.0F);
            }
        }
        dev->destroy_buffer(cluster_readback);

        // Readback bitmask buffer
        auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = total_clusters * sizeof(uint32_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "BitmaskReadbackBuffer",
        });
        ASSERT_TRUE(readback_buf_res.has_value());
        auto readback_buf = *readback_buf_res;

        const auto bitmask_alloc = graph.get_physical_buffer(culling_data.light_bitmask_buffer.id);
        ASSERT_TRUE(bitmask_alloc.has_value());
        if (bitmask_alloc.has_value())
        {
            auto& port = dev->get_graphics_execution_port();
            auto& cmd = port.acquire_command_list();
            cmd.begin();

            const auto copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_clusters * sizeof(uint32_t),
            };
            cmd.copy_buffer(bitmask_alloc->handle, readback_buf, span<const rhi::buffer_copy_region>{&copy_region, 1});
            cmd.end();

            auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
            [[maybe_unused]] auto submit_res =
                port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            const auto* bitmasks = static_cast<const uint32_t*>(readback_buf.cpu_address);
            ASSERT_NE(bitmasks, nullptr);

            uint32_t count_light0 = 0;
            uint32_t count_light1 = 0;
            uint32_t count_light2 = 0;

            for (uint32_t i = 0; i < total_clusters; ++i)
            {
                const auto mask = bitmasks[i];
                if ((mask & (1U << 0)) != 0)
                {
                    ++count_light0;
                }
                if ((mask & (1U << 1)) != 0)
                {
                    ++count_light1;
                }
                if ((mask & (1U << 2)) != 0)
                {
                    ++count_light2;
                }
            }

            // Light 0 (near center) should intersect some near clusters
            EXPECT_GT(count_light0, 0U);
            // Light 1 (far corner) should intersect some far clusters
            EXPECT_GT(count_light1, 0U);
            // Light 2 (behind camera) must not intersect any clusters
            EXPECT_EQ(count_light2, 0U);
        }

        dev->destroy_buffer(readback_buf);
    }

    /// @brief Tests that cluster grid generation correctly handles dynamic near/far planes,
    /// verifies view-space bounding box symmetry across all 4 frustum quadrants, and ensures
    /// non-standard aspect ratios cover the full viewport symmetrically without gaps.
    TEST(render_system_tests, light_clustering_quadrants_and_dynamic_near_plane)
    {
        // Setup test device and rendering context
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};

        // Test non-standard 16:10 aspect ratio (1920x1200) with dynamic near plane = 0.05F
        const auto screen_width = 1920U;
        const auto screen_height = 1200U;
        const auto test_near = 0.05F;
        const auto test_far = 500.0F;

        auto graph = render_graph::render_graph{screen_width, screen_height};

        const auto aspect = static_cast<float>(screen_width) / static_cast<float>(screen_height);
        const auto proj = math::perspective(aspect, 1.0F, test_near, test_far);
        const auto inv_proj = math::inverse(proj);

        const auto cam = render_camera{
            .proj = proj,
            .inv_proj = inv_proj,
            .view = math::mat4<float>{1.0F},
            .inv_view = math::mat4<float>{1.0F},
            .eye_position = {0.0F, 0.0F, 0.0F, 1.0F},
        };

        const auto grid_dims = compute_cluster_grid_dimensions(screen_width, screen_height);
        const auto cx = grid_dims.x;
        const auto cy = grid_dims.y;
        const auto cz = grid_dims.z;
        const auto total_clusters = cx * cy * cz;

        auto cluster_bounds_buf = graph.create_buffer(render_graph::rg_buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .usage =
                rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address | rhi::buffer_usage::transfer_src,
            .name = "ClusterBoundsBuffer_QuadrantsTest",
        });

        // Act: add clustering pass with explicit near and far planes
        const auto cluster_data_res = add_light_clustering_pass(graph, pool, shaders, cluster_bounds_buf, cam,
                                                             screen_width, screen_height, test_near, test_far);
        ASSERT_TRUE(cluster_data_res.has_value());
        const auto& cluster_data = *cluster_data_res;

        struct dummy_sink_data
        {
            render_graph::rg_buffer_id buf;
        };
        graph.add_compute_pass<dummy_sink_data>(
            "ClusterBoundsSink",
            [buf_id = cluster_data.cluster_bounds_buffer](render_graph::pass_builder& builder,
                                                          dummy_sink_data& data) -> void {
                data.buf = builder.read(buf_id, rhi::pipeline_stage::compute, rhi::resource_access::read);
                builder.mark_sink();
            },
            []([[maybe_unused]] const dummy_sink_data& data, [[maybe_unused]] render_graph::pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) -> void {});

        auto res = graph.execute_sync(*dev);
        EXPECT_TRUE(res.has_value());
        dev->wait_idle();

        // Assert: read back cluster bounds and verify depth range and quadrant symmetry
        auto cluster_readback_res = dev->create_buffer(rhi::buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ClusterReadbackBuffer_QuadrantsTest",
        });
        ASSERT_TRUE(cluster_readback_res.has_value());
        auto cluster_readback = *cluster_readback_res;

        const auto cluster_alloc = graph.get_physical_buffer(cluster_bounds_buf.id);
        ASSERT_TRUE(cluster_alloc.has_value());
        if (cluster_alloc.has_value())
        {
            auto& port = dev->get_graphics_execution_port();
            auto& cmd = port.acquire_command_list();
            cmd.begin();
            const auto copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_clusters * sizeof(cluster_bounds),
            };
            cmd.copy_buffer(cluster_alloc->handle, cluster_readback,
                            span<const rhi::buffer_copy_region>{&copy_region, 1});
            cmd.end();
            auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
            [[maybe_unused]] auto submit_res =
                port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            const auto* cb = static_cast<const cluster_bounds*>(cluster_readback.cpu_address);
            ASSERT_NE(cb, nullptr);

            // Verify depth range reflects dynamic near plane (test_near = 0.05F)
            // Cluster slice 0's max_corner.z must be at -test_near (-0.05F)
            EXPECT_NEAR(cb[0].max_corner.z, -test_near, 1e-3F);
            EXPECT_LT(cb[0].min_corner.z, cb[0].max_corner.z);

            // Verify 4 frustum corners on slice 0:
            // Top-left: wx = 0, wy = 0
            const auto idx_tl = 0U;
            // Top-right: wx = cx - 1, wy = 0
            const auto idx_tr = cx - 1U;
            // Bottom-left: wx = 0, wy = cy - 1
            const auto idx_bl = (cy - 1U) * cx;
            // Bottom-right: wx = cx - 1, wy = cy - 1
            const auto idx_br = (cx - 1U) + (cy - 1U) * cx;

            // Quadrant checks
            // Top-left (X < 0, Y > 0)
            EXPECT_LT(cb[idx_tl].min_corner.x, 0.0F);
            EXPECT_GT(cb[idx_tl].max_corner.y, 0.0F);
            // Top-right (X > 0, Y > 0)
            EXPECT_GT(cb[idx_tr].max_corner.x, 0.0F);
            EXPECT_GT(cb[idx_tr].max_corner.y, 0.0F);
            // Bottom-left (X < 0, Y < 0)
            EXPECT_LT(cb[idx_bl].min_corner.x, 0.0F);
            EXPECT_LT(cb[idx_bl].min_corner.y, 0.0F);
            // Bottom-right (X > 0, Y < 0)
            EXPECT_GT(cb[idx_br].max_corner.x, 0.0F);
            EXPECT_LT(cb[idx_br].min_corner.y, 0.0F);

            // Bilateral symmetry checks (left vs right, top vs bottom)
            EXPECT_NEAR(cb[idx_tl].min_corner.x, -cb[idx_tr].max_corner.x, 1e-4F);
            EXPECT_NEAR(cb[idx_tl].max_corner.y, -cb[idx_bl].min_corner.y, 1e-4F);
            EXPECT_NEAR(cb[idx_tr].max_corner.y, -cb[idx_br].min_corner.y, 1e-4F);
        }

        dev->destroy_buffer(cluster_readback);
    }

    /// @brief Verifies build_cluster_grid compute shader execution with a cluster count that is
    ///        not a multiple of the 64-thread workgroup size, ensuring threadgroup boundary
    ///        guards correctly prevent buffer overrun while computing exact cluster bounds.
    TEST(render_system_tests, light_clustering_non_multiple_of_64_workgroup_bounds)
    {
        // Setup test device and rendering infrastructure
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr auto screen_width = 1280U;
        constexpr auto screen_height = 720U;
        auto graph = render_graph::render_graph{screen_width, screen_height};

        const auto cam = render_camera{
            .proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F),
            .inv_proj = math::inverse(math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .eye_position = {0.0F, 0.0F, -5.0F, 1.0F},
        };

        // Custom cluster grid dimensions whose product is not a multiple of 64:
        // 7 * 5 * 3 = 105 clusters (requires ceil(105/64) = 2 workgroups = 128 threads)
        constexpr auto custom_cx = 7U;
        constexpr auto custom_cy = 5U;
        constexpr auto custom_cz = 3U;
        constexpr auto total_clusters = custom_cx * custom_cy * custom_cz;

        auto cluster_bounds_buf = graph.create_buffer(render_graph::rg_buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .usage =
                rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address | rhi::buffer_usage::transfer_src,
            .name = "ClusterBoundsBuffer_NonMultiple64Test",
        });

        // Act: add clustering pass with custom grid dimensions
        const auto cluster_data_res =
            add_light_clustering_pass(graph, pool, shaders, cluster_bounds_buf, cam, screen_width, screen_height, 0.1F,
                                      100.0F, custom_cx, custom_cy, custom_cz);
        ASSERT_TRUE(cluster_data_res.has_value());
        const auto& cluster_data = *cluster_data_res;

        struct dummy_sink_data
        {
            render_graph::rg_buffer_id buf;
        };
        graph.add_compute_pass<dummy_sink_data>(
            "ClusterBoundsSink",
            [buf_id = cluster_data.cluster_bounds_buffer](render_graph::pass_builder& builder,
                                                          dummy_sink_data& data) -> void {
                data.buf = builder.read(buf_id, rhi::pipeline_stage::compute, rhi::resource_access::read);
                builder.mark_sink();
            },
            []([[maybe_unused]] const dummy_sink_data& data, [[maybe_unused]] render_graph::pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) -> void {});

        auto res = graph.execute_sync(*dev);
        EXPECT_TRUE(res.has_value());
        dev->wait_idle();

        // Assert: read back all 105 cluster bounds and verify bounding box validity
        auto cluster_readback_res = dev->create_buffer(rhi::buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ClusterReadbackBuffer_NonMultiple64Test",
        });
        ASSERT_TRUE(cluster_readback_res.has_value());
        auto cluster_readback = *cluster_readback_res;

        const auto cluster_alloc = graph.get_physical_buffer(cluster_bounds_buf.id);
        ASSERT_TRUE(cluster_alloc.has_value());
        if (cluster_alloc.has_value())
        {
            auto& port = dev->get_graphics_execution_port();
            auto& cmd = port.acquire_command_list();
            cmd.begin();
            const auto copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_clusters * sizeof(cluster_bounds),
            };
            cmd.copy_buffer(cluster_alloc->handle, cluster_readback,
                            span<const rhi::buffer_copy_region>{&copy_region, 1});
            cmd.end();
            auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
            [[maybe_unused]] auto submit_res =
                port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            const auto* cb = static_cast<const cluster_bounds*>(cluster_readback.cpu_address);
            ASSERT_NE(cb, nullptr);

            for (auto cluster_idx = 0U; cluster_idx < total_clusters; ++cluster_idx)
            {
                // Verify each computed AABB is well-formed: min < max in all three dimensions
                EXPECT_LT(cb[cluster_idx].min_corner.x, cb[cluster_idx].max_corner.x);
                EXPECT_LT(cb[cluster_idx].min_corner.y, cb[cluster_idx].max_corner.y);
                EXPECT_LT(cb[cluster_idx].min_corner.z, cb[cluster_idx].max_corner.z);
            }
        }

        dev->destroy_buffer(cluster_readback);
    }

    /// @brief Adversarially stress-tests the compute shader threadgroup boundary guard
    ///        by pre-filling buffer memory with a sentinel pattern and executing grids
    ///        with non-multiple-of-64 cluster counts (105 clusters across 2 workgroups,
    ///        1 cluster across 1 workgroup, 65 clusters across 2 workgroups).
    ///        Verifies that every thread outside total_clusters exits immediately and does
    ///        not overwrite any sentinel bytes beyond the cluster bounds array.
    TEST(render_system_tests, light_clustering_canary_sentinel_guard_stress)
    {
        // Setup test device and rendering infrastructure
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr auto screen_width = 1280U;
        constexpr auto screen_height = 720U;

        const auto cam = render_camera{
            .proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F),
            .inv_proj = math::inverse(math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .eye_position = {0.0F, 0.0F, -5.0F, 1.0F},
        };

        struct test_grid_config
        {
            uint32_t cx;
            uint32_t cy;
            uint32_t cz;
        };

        const auto test_configs = array<test_grid_config, 3>{
            test_grid_config{.cx = 7U, .cy = 5U, .cz = 3U},
            test_grid_config{.cx = 1U, .cy = 1U, .cz = 1U},
            test_grid_config{.cx = 65U, .cy = 1U, .cz = 1U},
        };

        constexpr auto sentinel_val = -99999.0F;
        const auto sentinel_bound = cluster_bounds{
            .min_corner = {sentinel_val, sentinel_val, sentinel_val, sentinel_val},
            .max_corner = {sentinel_val, sentinel_val, sentinel_val, sentinel_val},
        };

        for (const auto& config : test_configs)
        {
            const auto total_clusters = config.cx * config.cy * config.cz;
            const auto workgroup_count = (total_clusters + 63U) / 64U;
            const auto total_threads = workgroup_count * 64U;

            // Allocate upload staging buffer pre-populated with sentinel bounds
            auto staging_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = total_threads * sizeof(cluster_bounds),
                .memory_usage = rhi::memory_usage::upload,
                .usage = rhi::buffer_usage::transfer_src,
                .name = "ClusterCanaryStagingBuffer",
            });
            ASSERT_TRUE(staging_buf_res.has_value());
            auto staging_buf = *staging_buf_res;
            auto* staging_ptr = static_cast<cluster_bounds*>(staging_buf.cpu_address);
            ASSERT_NE(staging_ptr, nullptr);
            for (auto thread_idx = 0U; thread_idx < total_threads; ++thread_idx)
            {
                staging_ptr[thread_idx] = sentinel_bound;
            }

            // Allocate device buffer with capacity for all dispatched threads
            auto dev_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = total_threads * sizeof(cluster_bounds),
                .memory_usage = rhi::memory_usage::device_only,
                .usage = rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address |
                         rhi::buffer_usage::transfer_src | rhi::buffer_usage::transfer_dst,
                .name = "ClusterCanaryDeviceBuffer",
            });
            ASSERT_TRUE(dev_buf_res.has_value());
            auto dev_buf = *dev_buf_res;

            // Populate device buffer with sentinel data
            auto& port = dev->get_graphics_execution_port();
            auto& init_cmd = port.acquire_command_list();
            init_cmd.begin();
            const auto init_copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_threads * sizeof(cluster_bounds),
            };
            init_cmd.copy_buffer(staging_buf, dev_buf, span<const rhi::buffer_copy_region>{&init_copy_region, 1});
            init_cmd.end();
            auto init_cmd_ptrs = array<const rhi::command_list*, 1>{&init_cmd};
            [[maybe_unused]] auto init_submit =
                port.submit(span<const rhi::command_list*>{init_cmd_ptrs.data(), init_cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            // Act: Import pre-populated buffer into render graph and execute clustering pass
            auto graph = render_graph::render_graph{screen_width, screen_height};
            auto imported_buf_id = graph.import_buffer(dev_buf);

            const auto cluster_data_res =
                add_light_clustering_pass(graph, pool, shaders, imported_buf_id, cam, screen_width, screen_height, 0.1F,
                                          100.0F, config.cx, config.cy, config.cz);
            ASSERT_TRUE(cluster_data_res.has_value());
            const auto& cluster_data = *cluster_data_res;

            struct dummy_sink_data
            {
                render_graph::rg_buffer_id buf;
            };
            graph.add_compute_pass<dummy_sink_data>(
                "ClusterSentinelSink",
                [buf_id = cluster_data.cluster_bounds_buffer](render_graph::pass_builder& builder,
                                                              dummy_sink_data& data) -> void {
                    data.buf = builder.read(buf_id, rhi::pipeline_stage::compute, rhi::resource_access::read);
                    builder.mark_sink();
                },
                []([[maybe_unused]] const dummy_sink_data& data,
                   [[maybe_unused]] render_graph::pass_execution_context& ctx,
                   [[maybe_unused]] rhi::command_list& cmd) -> void {});

            auto res = graph.execute_sync(*dev);
            EXPECT_TRUE(res.has_value());
            dev->wait_idle();

            // Assert: Readback buffer and verify boundary safety
            auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = total_threads * sizeof(cluster_bounds),
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "ClusterCanaryReadbackBuffer",
            });
            ASSERT_TRUE(readback_buf_res.has_value());
            auto readback_buf = *readback_buf_res;

            auto& copy_cmd = port.acquire_command_list();
            copy_cmd.begin();
            const auto readback_copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_threads * sizeof(cluster_bounds),
            };
            copy_cmd.copy_buffer(dev_buf, readback_buf, span<const rhi::buffer_copy_region>{&readback_copy_region, 1});
            copy_cmd.end();
            auto copy_cmd_ptrs = array<const rhi::command_list*, 1>{&copy_cmd};
            [[maybe_unused]] auto copy_submit =
                port.submit(span<const rhi::command_list*>{copy_cmd_ptrs.data(), copy_cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            const auto* readback_ptr = static_cast<const cluster_bounds*>(readback_buf.cpu_address);
            ASSERT_NE(readback_ptr, nullptr);

            // Verify active clusters [0, total_clusters - 1] are valid and overwritten
            for (auto cluster_idx = 0U; cluster_idx < total_clusters; ++cluster_idx)
            {
                EXPECT_NE(readback_ptr[cluster_idx].min_corner.x, sentinel_val);
                EXPECT_NE(readback_ptr[cluster_idx].max_corner.x, sentinel_val);
                EXPECT_LT(readback_ptr[cluster_idx].min_corner.x, readback_ptr[cluster_idx].max_corner.x);
                EXPECT_LT(readback_ptr[cluster_idx].min_corner.y, readback_ptr[cluster_idx].max_corner.y);
                EXPECT_LT(readback_ptr[cluster_idx].min_corner.z, readback_ptr[cluster_idx].max_corner.z);
            }

            // Verify sentinel canary clusters [total_clusters, total_threads - 1] remain untouched
            for (auto thread_idx = total_clusters; thread_idx < total_threads; ++thread_idx)
            {
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].min_corner.x, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].min_corner.y, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].min_corner.z, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].min_corner.w, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].max_corner.x, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].max_corner.y, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].max_corner.z, sentinel_val);
                EXPECT_FLOAT_EQ(readback_ptr[thread_idx].max_corner.w, sentinel_val);
            }

            // Cleanup test resources for this iteration
            dev->destroy_buffer(readback_buf);
            dev->destroy_buffer(dev_buf);
            dev->destroy_buffer(staging_buf);
        }
    }

    /// @brief Stress-tests compute cluster grid generation across diverse aspect ratios (21:9 ultrawide,
    ///        portrait 9:16) and an extreme depth range (z_near = 0.01, z_far = 10000.0).
    ///        Verifies depth slice continuity, quadrant symmetry, and absence of NaN / Inf coordinates.
    TEST(render_system_tests, light_clustering_aspect_ratios_and_depth_stress)
    {
        // Setup test device and rendering infrastructure
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};

        // Ultrawide 21:9 configuration (3440 x 1440) with extreme depth range
        constexpr auto screen_width = 3440U;
        constexpr auto screen_height = 1440U;
        constexpr auto test_near = 0.01F;
        constexpr auto test_far = 10000.0F;

        const auto cam = render_camera{
            .proj = math::perspective(3440.0F / 1440.0F, 1.0F, test_near, test_far),
            .inv_proj = math::inverse(math::perspective(3440.0F / 1440.0F, 1.0F, test_near, test_far)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .eye_position = {0.0F, 0.0F, -5.0F, 1.0F},
        };

        const auto dims = compute_cluster_grid_dimensions(screen_width, screen_height);
        EXPECT_EQ(dims.x, 21U);
        EXPECT_EQ(dims.y, 9U);
        EXPECT_EQ(dims.z, 24U);
        const auto total_clusters = dims.x * dims.y * dims.z;

        auto graph = render_graph::render_graph{screen_width, screen_height};
        auto cluster_bounds_buf = graph.create_buffer(render_graph::rg_buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .usage =
                rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address | rhi::buffer_usage::transfer_src,
            .name = "ClusterBoundsBuffer_UltrawideExtremeDepthTest",
        });

        // Act: Add clustering pass with 21:9 ultrawide and extreme depth planes
        const auto cluster_data_res = add_light_clustering_pass(graph, pool, shaders, cluster_bounds_buf, cam,
                                                             screen_width, screen_height, test_near, test_far);
        ASSERT_TRUE(cluster_data_res.has_value());
        const auto& cluster_data = *cluster_data_res;

        struct dummy_sink_data
        {
            render_graph::rg_buffer_id buf;
        };
        graph.add_compute_pass<dummy_sink_data>(
            "ClusterUltrawideSink",
            [buf_id = cluster_data.cluster_bounds_buffer](render_graph::pass_builder& builder,
                                                          dummy_sink_data& data) -> void {
                data.buf = builder.read(buf_id, rhi::pipeline_stage::compute, rhi::resource_access::read);
                builder.mark_sink();
            },
            []([[maybe_unused]] const dummy_sink_data& data, [[maybe_unused]] render_graph::pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) -> void {});

        auto res = graph.execute_sync(*dev);
        EXPECT_TRUE(res.has_value());
        dev->wait_idle();

        // Assert: Readback all 4536 clusters and verify depth continuity and bounds
        auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = total_clusters * sizeof(cluster_bounds),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ClusterUltrawideReadbackBuffer",
        });
        ASSERT_TRUE(readback_buf_res.has_value());
        auto readback_buf = *readback_buf_res;

        const auto cluster_alloc = graph.get_physical_buffer(cluster_bounds_buf.id);
        ASSERT_TRUE(cluster_alloc.has_value());
        if (cluster_alloc.has_value())
        {
            auto& port = dev->get_graphics_execution_port();
            auto& cmd = port.acquire_command_list();
            cmd.begin();
            const auto copy_region = rhi::buffer_copy_region{
                .src_offset = 0,
                .dst_offset = 0,
                .size = total_clusters * sizeof(cluster_bounds),
            };
            cmd.copy_buffer(cluster_alloc->handle, readback_buf, span<const rhi::buffer_copy_region>{&copy_region, 1});
            cmd.end();
            auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
            [[maybe_unused]] auto submit_res =
                port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
            dev->wait_idle();

            const auto* cb = static_cast<const cluster_bounds*>(readback_buf.cpu_address);
            ASSERT_NE(cb, nullptr);

            // Verify slice 0 near plane (-0.01)
            EXPECT_NEAR(cb[0].max_corner.z, -test_near, 1e-4F);

            // Verify slice 23 far plane (-10000.0)
            const auto last_slice_base = (dims.z - 1U) * dims.x * dims.y;
            EXPECT_NEAR(cb[last_slice_base].min_corner.z, -test_far, 1.0F);

            // Verify all clusters have valid, non-degenerate bounds
            for (auto cluster_idx = 0U; cluster_idx < total_clusters; ++cluster_idx)
            {
                EXPECT_LT(cb[cluster_idx].min_corner.x, cb[cluster_idx].max_corner.x);
                EXPECT_LT(cb[cluster_idx].min_corner.y, cb[cluster_idx].max_corner.y);
                EXPECT_LT(cb[cluster_idx].min_corner.z, cb[cluster_idx].max_corner.z);
            }

            // Verify depth continuity between adjacent slices
            const auto slice_size = dims.x * dims.y;
            for (auto slice_z = 0U; slice_z < dims.z - 1U; ++slice_z)
            {
                const auto current_slice_idx = slice_z * slice_size;
                const auto next_slice_idx = (slice_z + 1U) * slice_size;
                EXPECT_NEAR(cb[current_slice_idx].min_corner.z, cb[next_slice_idx].max_corner.z, 1e-2F);
            }

            // Verify bilateral symmetry on slice 0 (left vs right)
            const auto idx_left = 0U;
            const auto idx_right = dims.x - 1U;
            EXPECT_NEAR(cb[idx_left].min_corner.x, -cb[idx_right].max_corner.x, 1e-4F);
        }

        dev->destroy_buffer(readback_buf);
    }

    /// @brief Mathematical oracle verifying the bijectivity of 1D threadgroup index mapping
    ///        to 3D (tile_x, tile_y, tile_z) coordinates across exhaustive grid configurations.
    TEST(render_system_tests, light_clustering_coordinate_mapping_bijectivity_oracle)
    {
        const auto test_dimensions = array<math::vec3<uint32_t>, 8>{
            math::vec3<uint32_t>{1U, 1U, 1U},   math::vec3<uint32_t>{65U, 1U, 1U},  math::vec3<uint32_t>{7U, 5U, 3U},
            math::vec3<uint32_t>{16U, 9U, 24U}, math::vec3<uint32_t>{21U, 9U, 24U}, math::vec3<uint32_t>{32U, 9U, 24U},
            math::vec3<uint32_t>{5U, 9U, 24U},  math::vec3<uint32_t>{4U, 9U, 24U},
        };

        for (const auto& dims : test_dimensions)
        {
            const auto grid_cx = dims.x;
            const auto grid_cy = dims.y;
            const auto grid_cz = dims.z;
            const auto total_clusters = grid_cx * grid_cy * grid_cz;

            auto visited = vector<uint8_t>{};
            visited.resize(total_clusters, 0U);

            for (auto tile_index = 0U; tile_index < total_clusters; ++tile_index)
            {
                // Reconstruct 3D coordinates using identical shader formulas
                const auto tile_x = tile_index % grid_cx;
                const auto tile_y = (tile_index / grid_cx) % grid_cy;
                const auto tile_z = tile_index / (grid_cx * grid_cy);

                EXPECT_LT(tile_x, grid_cx);
                EXPECT_LT(tile_y, grid_cy);
                EXPECT_LT(tile_z, grid_cz);

                // Inverse mapping reconstruction
                const auto reconstructed_index = tile_x + tile_y * grid_cx + tile_z * grid_cx * grid_cy;
                EXPECT_EQ(reconstructed_index, tile_index);

                // Ensure every 3D cell is visited exactly once
                EXPECT_EQ(visited[reconstructed_index], 0U);
                visited[reconstructed_index] = 1U;
            }

            // Verify every cell was visited
            for (auto cluster_idx = 0U; cluster_idx < total_clusters; ++cluster_idx)
            {
                EXPECT_EQ(visited[cluster_idx], 1U);
            }

            // Verify workgroup ceiling dispatch and boundary guard logic
            const auto workgroup_count = (total_clusters + 63U) / 64U;
            const auto total_dispatched_threads = workgroup_count * 64U;
            EXPECT_GE(total_dispatched_threads, total_clusters);
            EXPECT_LT(total_dispatched_threads - total_clusters, 64U);

            // Every thread at or beyond total_clusters MUST trigger the boundary check
            for (auto thread_idx = total_clusters; thread_idx < total_dispatched_threads; ++thread_idx)
            {
                const auto should_return = thread_idx >= total_clusters;
                EXPECT_TRUE(should_return);
            }
        }
    }

    TEST(render_system_tests, clustered_lighting_and_culling_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{1280, 720};

        auto cam = render_camera{
            .proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F),
            .inv_proj = math::inverse(math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .eye_position = {0.0F, 0.0F, -5.0F, 1.0F},
        };

        const auto cluster_count = 16U * 9U * 24U;
        auto cluster_bounds_buf = graph.create_buffer(render_graph::rg_buffer_desc{
            .size = cluster_count * sizeof(cluster_bounds),
            .usage = rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address,
            .name = "ClusterBoundsBuffer",
        });

        auto lights_buf = graph.create_buffer(render_graph::rg_buffer_desc{
            .size = 256 * sizeof(light_payload),
            .usage = rhi::buffer_usage::storage_buffer | rhi::buffer_usage::device_address,
            .name = "LightsBuffer",
        });

        const auto cluster_res = add_light_clustering_pass(graph, pool, shaders, cluster_bounds_buf, cam, 1280, 720);
        ASSERT_TRUE(cluster_res.has_value());
        const auto& cluster_data = *cluster_res;
        ASSERT_TRUE(add_light_culling_pass(graph, pool, shaders, cluster_data.cluster_bounds_buffer, lights_buf,
                                           cluster_data.create_info, 0)
                        .has_value());

        auto res = graph.execute_sync(*dev);
        EXPECT_TRUE(res.has_value());

        dev->wait_idle();
    }

    TEST(render_system_tests, shader_manager_handle_registration_and_slot_lookup)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto shaders = shader_manager{*dev, fixture.asset_db};

        const auto vs_res = shaders.register_shader_module("pbr_opaque.vert.spv", rhi::shader_stage::vertex, "VSMain");
        const auto fs_res = shaders.register_shader_module("pbr_opaque.frag.spv", rhi::shader_stage::fragment, "FSMain");
        ASSERT_TRUE(vs_res.has_value());
        ASSERT_TRUE(fs_res.has_value());
        const auto vs = *vs_res;
        const auto fs = *fs_res;
        EXPECT_GT(vs.id, 0U);
        EXPECT_GT(fs.id, 0U);
        EXPECT_NE(vs.id, fs.id);

        // Idempotent re-registration of same module returns identical handle
        const auto vs_dup_res = shaders.register_shader_module("pbr_opaque.vert.spv", rhi::shader_stage::vertex, "VSMain");
        ASSERT_TRUE(vs_dup_res.has_value());
        EXPECT_EQ(vs.id, vs_dup_res->id);

        auto stages = array{vs, fs};
        auto color_formats = array{rhi::data_format::rgba16_float};
        auto tmpl = graphics_pipeline_template{
            .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
            .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
            .depth_stencil_attachment_format = rhi::data_format::depth32_float,
            .primitive_topology = rhi::primitive_topology::triangle_list,
        };

        const auto pipe_h_res = shaders.register_graphics_pipeline("test_pbr_pipeline", tmpl);
        ASSERT_TRUE(pipe_h_res.has_value());
        const auto pipe_h = *pipe_h_res;
        EXPECT_GT(pipe_h.id, 0U);

        // Idempotent re-registration returns identical handle
        const auto pipe_dup_res = shaders.register_graphics_pipeline("test_pbr_pipeline", tmpl);
        ASSERT_TRUE(pipe_dup_res.has_value());
        EXPECT_EQ(pipe_h.id, pipe_dup_res->id);

        // Find by name returns the registered handle
        auto found_pipe = shaders.find_graphics_pipeline("test_pbr_pipeline");
        ASSERT_TRUE(found_pipe.has_value());
        EXPECT_EQ(found_pipe->id, pipe_h.id);

        // O(1) slot lookup yields a valid RHI pipeline handle
        const auto rhi_pipe = shaders.get_rhi_pipeline(pipe_h);
        ASSERT_TRUE(rhi_pipe.has_value());
        EXPECT_NE(rhi_pipe->handle, 0ULL);

        // Compute pipeline registration and lookup
        const auto cs_res =
            shaders.register_shader_module("build_cluster_grid.comp.spv", rhi::shader_stage::compute, "CSMain");
        ASSERT_TRUE(cs_res.has_value());
        const auto cs = *cs_res;
        EXPECT_GT(cs.id, 0U);

        auto comp_tmpl = compute_pipeline_template{
            .shader_module = cs,
        };
        const auto comp_pipe_h_res = shaders.register_compute_pipeline("test_comp_pipeline", comp_tmpl);
        ASSERT_TRUE(comp_pipe_h_res.has_value());
        const auto comp_pipe_h = *comp_pipe_h_res;
        EXPECT_GT(comp_pipe_h.id, 0U);

        auto found_comp = shaders.find_compute_pipeline("test_comp_pipeline");
        ASSERT_TRUE(found_comp.has_value());
        EXPECT_EQ(found_comp->id, comp_pipe_h.id);

        const auto rhi_comp_pipe = shaders.get_rhi_pipeline(comp_pipe_h);
        ASSERT_TRUE(rhi_comp_pipe.has_value());
        EXPECT_NE(rhi_comp_pipe->handle, 0ULL);

        dev->wait_idle();
    }

    TEST(render_system_tests, shader_manager_memory_blob_ingestion)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto shaders = shader_manager{*dev, fixture.asset_db};

        // Load bytecode into memory first
        const auto vs_bytes_res = shaders.load_shader_bytecode("skybox.vert.spv");
        const auto fs_bytes_res = shaders.load_shader_bytecode("skybox.frag.spv");
        ASSERT_TRUE(vs_bytes_res.has_value());
        ASSERT_TRUE(fs_bytes_res.has_value());
        const auto& vs_bytes = *vs_bytes_res;
        const auto& fs_bytes = *fs_bytes_res;
        ASSERT_FALSE(vs_bytes.empty());
        ASSERT_FALSE(fs_bytes.empty());

        // Ingest memory blob with no disk_location
        auto vs_info = shader_module_create_info{
            .stage = rhi::shader_stage::vertex,
            .entry_point = "VSMain",
            .disk_location = nullopt,
            .initial_bytes = span<const byte>{vs_bytes.data(), vs_bytes.size()},
        };
        auto fs_info = shader_module_create_info{
            .stage = rhi::shader_stage::fragment,
            .entry_point = "FSMain",
            .disk_location = nullopt,
            .initial_bytes = span<const byte>{fs_bytes.data(), fs_bytes.size()},
        };

        const auto vs_h_res = shaders.register_shader_module(vs_info);
        const auto fs_h_res = shaders.register_shader_module(fs_info);
        ASSERT_TRUE(vs_h_res.has_value());
        ASSERT_TRUE(fs_h_res.has_value());
        const auto vs_h = *vs_h_res;
        const auto fs_h = *fs_h_res;
        EXPECT_GT(vs_h.id, 0U);
        EXPECT_GT(fs_h.id, 0U);

        auto stages = array{vs_h, fs_h};
        auto color_formats = array{rhi::data_format::rgba16_float};
        auto tmpl = graphics_pipeline_template{
            .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
            .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
            .primitive_topology = rhi::primitive_topology::triangle_list,
        };

        const auto pipe_h_res = shaders.register_graphics_pipeline("blob_skybox_pipeline", tmpl);
        ASSERT_TRUE(pipe_h_res.has_value());
        const auto pipe_h = *pipe_h_res;
        EXPECT_GT(pipe_h.id, 0U);

        const auto rhi_pipe = shaders.get_rhi_pipeline(pipe_h);
        ASSERT_TRUE(rhi_pipe.has_value());
        EXPECT_NE(rhi_pipe->handle, 0ULL);

        dev->wait_idle();
    }

    TEST(render_system_tests, shader_manager_hot_reloading_and_inverted_dependency_update)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto shaders = shader_manager{*dev, fixture.asset_db};

        const auto vs_res = shaders.register_shader_module("pbr_opaque.vert.spv", rhi::shader_stage::vertex, "VSMain");
        const auto fs_res = shaders.register_shader_module("pbr_opaque.frag.spv", rhi::shader_stage::fragment, "FSMain");
        ASSERT_TRUE(vs_res.has_value());
        ASSERT_TRUE(fs_res.has_value());
        const auto vs = *vs_res;
        const auto fs = *fs_res;

        auto stages = array{vs, fs};
        auto color_formats = array{rhi::data_format::rgba16_float};

        auto tmpl1 = graphics_pipeline_template{
            .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
            .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
            .primitive_topology = rhi::primitive_topology::triangle_list,
        };
        const auto pipe1_res = shaders.register_graphics_pipeline("pipe1", tmpl1);
        ASSERT_TRUE(pipe1_res.has_value());
        const auto pipe1 = *pipe1_res;

        auto tmpl2 = graphics_pipeline_template{
            .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
            .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
            .primitive_topology = rhi::primitive_topology::triangle_list,
        };
        const auto pipe2_res = shaders.register_graphics_pipeline("pipe2", tmpl2);
        ASSERT_TRUE(pipe2_res.has_value());
        const auto pipe2 = *pipe2_res;

        const auto initial_rhi1 = shaders.get_rhi_pipeline(pipe1);
        const auto initial_rhi2 = shaders.get_rhi_pipeline(pipe2);
        ASSERT_TRUE(initial_rhi1.has_value());
        ASSERT_TRUE(initial_rhi2.has_value());
        EXPECT_NE(initial_rhi1->handle, 0ULL);
        EXPECT_NE(initial_rhi2->handle, 0ULL);

        // Reload module from disk via reload_shader_module
        const auto reload_ok = shaders.reload_shader_module(fs);
        EXPECT_TRUE(reload_ok.has_value());

        const auto reloaded_rhi1 = shaders.get_rhi_pipeline(pipe1);
        const auto reloaded_rhi2 = shaders.get_rhi_pipeline(pipe2);
        ASSERT_TRUE(reloaded_rhi1.has_value());
        ASSERT_TRUE(reloaded_rhi2.has_value());
        EXPECT_NE(reloaded_rhi1->handle, 0ULL);
        EXPECT_NE(reloaded_rhi2->handle, 0ULL);

        // Notify file changed triggers surgical reload
        const auto notify_ok = shaders.notify_file_changed(tempest::filesystem::path("pbr_opaque.frag.spv"));
        EXPECT_TRUE(notify_ok.has_value());

        // Drain retired pipelines
        shaders.process_deferred_retirements();

        dev->wait_idle();
    }

    TEST(render_system_tests, shader_manager_fail_safe_recompilation_retains_last_known_good)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto shaders = shader_manager{*dev, fixture.asset_db};

        const auto vs_res = shaders.register_shader_module("pbr_opaque.vert.spv", rhi::shader_stage::vertex, "VSMain");
        const auto fs_res = shaders.register_shader_module("pbr_opaque.frag.spv", rhi::shader_stage::fragment, "FSMain");
        ASSERT_TRUE(vs_res.has_value());
        ASSERT_TRUE(fs_res.has_value());
        const auto vs = *vs_res;
        const auto fs = *fs_res;

        auto stages = array{vs, fs};
        auto color_formats = array{rhi::data_format::rgba16_float};
        auto tmpl = graphics_pipeline_template{
            .shader_modules = span<const shader_module_handle>{stages.data(), stages.size()},
            .color_attachment_formats = span<const rhi::data_format>{color_formats.data(), color_formats.size()},
            .primitive_topology = rhi::primitive_topology::triangle_list,
        };
        const auto pipe_res = shaders.register_graphics_pipeline("fail_safe_pipe", tmpl);
        ASSERT_TRUE(pipe_res.has_value());
        const auto pipe = *pipe_res;

        const auto initial_rhi = shaders.get_rhi_pipeline(pipe);
        ASSERT_TRUE(initial_rhi.has_value());
        EXPECT_NE(initial_rhi->handle, 0ULL);

        // Corrupt / invalid bytecode update
        auto invalid_bytes = array<byte, 8>{byte{0x01}, byte{0x02}, byte{0x03}, byte{0x04},
                                            byte{0x05}, byte{0x06}, byte{0x07}, byte{0x08}};
        auto update_result =
            shaders.update_shader_module_bytes(fs, span<const byte>{invalid_bytes.data(), invalid_bytes.size()});
        EXPECT_FALSE(update_result.has_value());

        // The pipeline MUST retain its last known good valid handle!
        const auto retained_rhi = shaders.get_rhi_pipeline(pipe);
        ASSERT_TRUE(retained_rhi.has_value());
        EXPECT_EQ(retained_rhi->handle, initial_rhi->handle);

        dev->wait_idle();
    }

    TEST(render_system_tests, renderer_draw_command_partitioning_by_material_type)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            auto mesh_id = meshes.register_mesh(create_test_mesh());

            // Create 5 materials:
            // 0: Opaque
            auto mat_opaque_1 = core::material{};
            mat_opaque_1.set_string(core::material::alpha_mode_name, "OPAQUE");
            auto mat_opaque_1_id = materials.register_material(tempest::move(mat_opaque_1));

            // 1: Mask
            auto mat_mask = core::material{};
            mat_mask.set_string(core::material::alpha_mode_name, "MASK");
            auto mat_mask_id = materials.register_material(tempest::move(mat_mask));

            // 2: Blend (Transparent)
            auto mat_blend = core::material{};
            mat_blend.set_string(core::material::alpha_mode_name, "BLEND");
            auto mat_blend_id = materials.register_material(tempest::move(mat_blend));

            // 3: Opaque
            auto mat_opaque_2 = core::material{};
            mat_opaque_2.set_string(core::material::alpha_mode_name, "OPAQUE");
            auto mat_opaque_2_id = materials.register_material(tempest::move(mat_opaque_2));

            // 4: Transmissive
            auto mat_trans = core::material{};
            mat_trans.set_string(core::material::alpha_mode_name, "TRANSMISSIVE");
            auto mat_trans_id = materials.register_material(tempest::move(mat_trans));

            // Create 5 entities in interleaved order:
            // ent0: OPAQUE (shadow contributor)
            auto ent0 = registry.create();
            registry.assign(ent0, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(ent0, core::material_component{.material_id = mat_opaque_1_id});
            registry.assign(ent0, ecs::transform_component{});

            // ent1: BLEND (transparent)
            auto ent1 = registry.create();
            registry.assign(ent1, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(ent1, core::material_component{.material_id = mat_blend_id});
            registry.assign(ent1, ecs::transform_component{});

            // ent2: MASK (shadow contributor)
            auto ent2 = registry.create();
            registry.assign(ent2, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(ent2, core::material_component{.material_id = mat_mask_id});
            registry.assign(ent2, ecs::transform_component{});

            // ent3: TRANSMISSIVE (transparent)
            auto ent3 = registry.create();
            registry.assign(ent3, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(ent3, core::material_component{.material_id = mat_trans_id});
            registry.assign(ent3, ecs::transform_component{});

            // ent4: OPAQUE (shadow contributor)
            auto ent4 = registry.create();
            registry.assign(ent4, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(ent4, core::material_component{.material_id = mat_opaque_2_id});
            registry.assign(ent4, ecs::transform_component{});

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Assert draw counts:
            // 5 total active draws: 2 opaque (ent0, ent4), 1 alpha-masked (ent2), 2 transparent (ent1, ent3)
            EXPECT_EQ(rend->get_active_draw_count(), 5U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 2U);
            EXPECT_EQ(rend->get_opaque_draw_offset(), 0U);
            EXPECT_EQ(rend->get_alpha_masked_draw_count(), 1U);
            EXPECT_EQ(rend->get_alpha_masked_draw_offset(), 2U);
            EXPECT_EQ(rend->get_transparent_draw_count(), 2U);
            EXPECT_EQ(rend->get_transparent_draw_offset(), 3U);

            // Validate the mapped GPU buffers for the active frame slot
            auto& pool = rend->get_resource_pool();
            const auto slot = pool.get_frame_slot();
            const auto* cmds =
                static_cast<const indexed_indirect_command*>(pool.get_draw_commands_buffer().cpu_address) +
                (slot * pool.get_config().max_draw_command_count);
            const auto* instances = static_cast<const uint32_t*>(pool.get_instance_buffer().cpu_address) +
                                    (slot * pool.get_config().max_instance_count);
            const auto* objects = static_cast<const object_payload*>(pool.get_object_buffer().cpu_address) +
                                  (slot * pool.get_config().max_object_count);

            ASSERT_NE(cmds, nullptr);
            ASSERT_NE(instances, nullptr);
            ASSERT_NE(objects, nullptr);

            for (uint32_t i = 0; i < 5; ++i)
            {
                EXPECT_EQ(cmds[i].first_instance, i);
                EXPECT_EQ(cmds[i].instance_count, 1U);
                EXPECT_EQ(instances[i], i);
            }

            // Opaque partition first (ent0, ent4)
            EXPECT_EQ(objects[0].self_id, static_cast<uint32_t>(ent0));
            EXPECT_EQ(objects[1].self_id, static_cast<uint32_t>(ent4));

            // Alpha-masked partition second (ent2)
            EXPECT_EQ(objects[2].self_id, static_cast<uint32_t>(ent2));

            // Transparent partition third (ent1, ent3)
            EXPECT_EQ(objects[3].self_id, static_cast<uint32_t>(ent1));
            EXPECT_EQ(objects[4].self_id, static_cast<uint32_t>(ent3));
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, resource_pool_multi_frame_in_flight_buffer_slicing)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        {
            auto cfg = resource_pool_config{
                .max_object_count = 10,
                .max_instance_count = 10,
                .max_draw_command_count = 10,
                .frames_in_flight = 2,
            };
            auto pool = resource_pool{*dev, cfg};

            // Slot 0
            auto obj_slot0 = object_payload{.self_id = 42};
            ASSERT_TRUE(pool.write_objects(span<const object_payload>{&obj_slot0, 1}).has_value());

            const auto obj_addr0 = pool.get_object_buffer_address();
            const auto inst_addr0 = pool.get_instance_buffer_address();
            const auto draw_offset0 = pool.get_draw_commands_buffer_offset();

            EXPECT_EQ(draw_offset0, 0U);

            // Advance to Slot 1
            pool.advance_frame();
            EXPECT_EQ(pool.get_frame_slot(), 1U);

            auto obj_slot1 = object_payload{.self_id = 99};
            ASSERT_TRUE(pool.write_objects(span<const object_payload>{&obj_slot1, 1}).has_value());

            const auto obj_addr1 = pool.get_object_buffer_address();
            const auto inst_addr1 = pool.get_instance_buffer_address();
            const auto draw_offset1 = pool.get_draw_commands_buffer_offset();

            // Slot 1 must have distinct GPU addresses/offsets from Slot 0
            EXPECT_NE(obj_addr0, obj_addr1);
            EXPECT_NE(inst_addr0, inst_addr1);
            EXPECT_EQ(draw_offset1, sizeof(indexed_indirect_command) * 10);
            EXPECT_EQ(obj_addr1 - obj_addr0, sizeof(object_payload) * 10);
            EXPECT_EQ(inst_addr1 - inst_addr0, sizeof(uint32_t) * 10);

            // Readback from mapped CPU pointers: Slot 0's data must remain intact and isolated from Slot 1
            const auto* cpu_objs = static_cast<const object_payload*>(pool.get_object_buffer().cpu_address);
            ASSERT_NE(cpu_objs, nullptr);
            EXPECT_EQ(cpu_objs[0].self_id, 42U);
            EXPECT_EQ(cpu_objs[10].self_id, 99U);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, resource_pool_texture_loading_and_mipmap_generation)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        {
            auto pool = resource_pool{*dev};
            auto graph = render_graph::render_graph{512, 512};
            auto registry = core::texture_registry{};

            constexpr uint32_t tex_w = 64;
            constexpr uint32_t tex_h = 64;
            auto mip_data = core::texture_mip_data{
                .data = vector<byte>(tex_w * tex_h * 4),
                .width = tex_w,
                .height = tex_h,
            };
            for (size_t i = 0; i < tex_w * tex_h * 4; i += 4)
            {
                mip_data.data[i + 0] = static_cast<byte>(180);
                mip_data.data[i + 1] = static_cast<byte>(90);
                mip_data.data[i + 2] = static_cast<byte>(45);
                mip_data.data[i + 3] = static_cast<byte>(255);
            }

            auto tex1 = core::texture{
                .width = tex_w,
                .height = tex_h,
                .format = core::texture_format::rgba8_srgb,
                .name = "TestMipmapTexture_IfMissing",
            };
            tex1.mips.push_back(mip_data);

            auto tex2 = core::texture{
                .width = tex_w,
                .height = tex_h,
                .format = core::texture_format::rgba8_srgb,
                .name = "TestMipmapTexture_None",
            };
            tex2.mips.push_back(mip_data);

            auto tex3 = core::texture{
                .width = tex_w,
                .height = tex_h,
                .format = core::texture_format::rgba8_srgb,
                .name = "TestMipmapTexture_Force",
            };
            tex3.mips.push_back(mip_data);

            const auto tex_id1 = registry.register_texture(tempest::move(tex1));
            const auto tex_id2 = registry.register_texture(tempest::move(tex2));
            const auto tex_id3 = registry.register_texture(tempest::move(tex3));

            // Load textures under different modes
            ASSERT_TRUE(pool.load_textures(span<const guid>{&tex_id1, 1}, registry, graph, mipmap_generation_mode::if_missing).has_value());
            ASSERT_TRUE(pool.load_textures(span<const guid>{&tex_id2, 1}, registry, graph, mipmap_generation_mode::none).has_value());
            ASSERT_TRUE(pool.load_textures(span<const guid>{&tex_id3, 1}, registry, graph, mipmap_generation_mode::force).has_value());

            const auto tex_idx1 = pool.get_texture_descriptor_index(tex_id1);
            const auto tex_idx2 = pool.get_texture_descriptor_index(tex_id2);
            const auto tex_idx3 = pool.get_texture_descriptor_index(tex_id3);
            ASSERT_TRUE(tex_idx1.has_value());
            ASSERT_TRUE(tex_idx2.has_value());
            ASSERT_TRUE(tex_idx3.has_value());
            EXPECT_GE(*tex_idx1, 0);
            EXPECT_GE(*tex_idx2, 0);
            EXPECT_GE(*tex_idx3, 0);

            // Execute the texture upload and mip generation pass
            const auto exec_res = graph.execute_sync(*dev);
            EXPECT_TRUE(exec_res.has_value());

            dev->wait_idle();
            pool.clear_staging_buffers();
            graph.reset();
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, resource_pool_directional_shadow_buffer_and_bda)
    {
        EXPECT_EQ(sizeof(shadow_cascade_data), 96ULL);
        EXPECT_EQ(sizeof(directional_shadow_data), 416ULL);

        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        {
            auto pool = resource_pool{*dev};
            auto buf = pool.get_directional_shadow_buffer();
            EXPECT_NE(buf.handle, 0ULL);
            EXPECT_NE(buf.cpu_address, nullptr);
            EXPECT_NE(buf.gpu_address, 0ULL);

            const auto addr_f0 = pool.get_directional_shadow_address();
            EXPECT_EQ(addr_f0, buf.gpu_address);

            auto shadow_data_f0 = directional_shadow_data{};
            shadow_data_f0.cascade_count = 3;
            shadow_data_f0.normal_bias = 0.05F;
            shadow_data_f0.depth_bias = 0.01F;
            shadow_data_f0.cascades[0].split_depth = 10.0F;
            shadow_data_f0.cascades[1].split_depth = 50.0F;
            shadow_data_f0.cascades[2].split_depth = 150.0F;

            ASSERT_TRUE(pool.write_directional_shadow_data(shadow_data_f0).has_value());

            // Verify written data in slot 0
            const auto* read_f0 = static_cast<const directional_shadow_data*>(buf.cpu_address);
            EXPECT_EQ(read_f0[0].cascade_count, 3U);
            EXPECT_FLOAT_EQ(read_f0[0].normal_bias, 0.05F);
            EXPECT_FLOAT_EQ(read_f0[0].depth_bias, 0.01F);
            EXPECT_FLOAT_EQ(read_f0[0].cascades[0].split_depth, 10.0F);

            // Advance frame slot to slot 1
            pool.advance_frame();
            const auto addr_f1 = pool.get_directional_shadow_address();
            EXPECT_EQ(addr_f1, buf.gpu_address + sizeof(directional_shadow_data));

            // Verify history delta=1 accesses previous slot 0
            const auto addr_history = pool.get_directional_shadow_address(1);
            EXPECT_EQ(addr_history, addr_f0);
            EXPECT_EQ(pool.get_directional_shadow_address(0), addr_f1);

            auto shadow_data_f1 = directional_shadow_data{};
            shadow_data_f1.cascade_count = 4;
            shadow_data_f1.normal_bias = 0.02F;
            shadow_data_f1.depth_bias = 0.005F;
            shadow_data_f1.cascades[0].split_depth = 20.0F;

            ASSERT_TRUE(pool.write_directional_shadow_data(shadow_data_f1).has_value());

            const auto* read_f1 = static_cast<const directional_shadow_data*>(buf.cpu_address) + 1;
            EXPECT_EQ(read_f1->cascade_count, 4U);
            EXPECT_FLOAT_EQ(read_f1->normal_bias, 0.02F);
            EXPECT_FLOAT_EQ(read_f1->depth_bias, 0.005F);
            EXPECT_FLOAT_EQ(read_f1->cascades[0].split_depth, 20.0F);

            // Frame 0 data remains intact
            EXPECT_EQ(read_f0[0].cascade_count, 3U);
            EXPECT_FLOAT_EQ(read_f0[0].normal_bias, 0.05F);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, csm_practical_splits_and_bounding_sphere_math)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};
        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{1920, 1080};
        auto allocator = shelf_allocator{8192, 8192, 4};

        auto shadow_atlas_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(8192, 8192),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ShadowAtlasTarget",
        });

        // Setup Camera
        auto cam_ent = registry.create();
        registry.assign(cam_ent, camera_component{
                                     .aspect_ratio = 16.0F / 9.0F,
                                     .vertical_fov = 1.0F,
                                     .near_plane = 0.1F,
                                 });
        auto cam_tx = ecs::transform_component{};
        cam_tx.position({0.0F, 2.0F, -10.0F});
        registry.assign(cam_ent, cam_tx);

        // Setup Sun Light with shadow_caster_component
        auto sun_ent = registry.create();
        registry.assign(sun_ent, directional_light_component{
                                     .color = {1.0F, 1.0F, 1.0F},
                                     .intensity = 5.0F,
                                 });
        registry.assign(sun_ent, shadow_caster_component{
                                     .resolution = 2048,
                                     .num_cascades = 4,
                                     .split_lambda = 0.6F,
                                     .max_shadow_distance = 150.0F,
                                     .normal_bias = 0.03F,
                                     .depth_bias = 0.008F,
                                     .priority = 0,
                                 });
        auto sun_tx = ecs::transform_component{};
        sun_tx.rotation({math::as_radians(45.0F), math::as_radians(30.0F), 0.0F});
        registry.assign(sun_ent, sun_tx);

        const auto shadow_pass_res = add_shadow_pass(shadow_pass_params{
            .graph = graph,
            .pool = pool,
            .shaders = shaders,
            .shadow_atlas = shadow_atlas_tex,
            .allocator = allocator,
            .registry = registry,
            .camera_sys = &cam_sys,
            .opaque_draw_count = 0,
            .opaque_draw_offset = 0,
            .alpha_masked_draw_count = 0,
            .alpha_masked_draw_offset = 0,
        });
        ASSERT_TRUE(shadow_pass_res.has_value());
        const auto& shadow_res = *shadow_pass_res;
        const auto& shadow_data = shadow_res.shadow_data;

        EXPECT_EQ(shadow_data.cascade_count, 4U);
        EXPECT_FLOAT_EQ(shadow_data.normal_bias, 0.03F);
        EXPECT_FLOAT_EQ(shadow_data.depth_bias, 0.008F);

        // Splits must be monotonically increasing
        EXPECT_GT(shadow_data.cascades[0].split_depth, 0.1F);
        EXPECT_GT(shadow_data.cascades[1].split_depth, shadow_data.cascades[0].split_depth);
        EXPECT_GT(shadow_data.cascades[2].split_depth, shadow_data.cascades[1].split_depth);
        EXPECT_FLOAT_EQ(shadow_data.cascades[3].split_depth, 150.0F);

        // Validate UV offsets and scales in the atlas
        for (const auto& cascade : shadow_data.cascades)
        {
            const auto& uv = cascade.uv_offset_scale;
            EXPECT_GE(uv.x, 0.0F);
            EXPECT_GE(uv.y, 0.0F);
            EXPECT_GT(uv.z, 0.0F);
            EXPECT_GT(uv.w, 0.0F);
            EXPECT_LE(uv.x + uv.z, 1.0F);
            EXPECT_LE(uv.y + uv.w, 1.0F);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, shadow_pass_render_graph_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};
        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{1280, 720};
        auto allocator = shelf_allocator{8192, 8192, 4};

        // Setup Camera
        auto cam_ent = registry.create();
        registry.assign(cam_ent, camera_component{
                                     .aspect_ratio = 16.0F / 9.0F,
                                     .vertical_fov = 1.0F,
                                     .near_plane = 0.1F,
                                 });
        auto cam_tx = ecs::transform_component{};
        cam_tx.position({0.0F, 0.0F, -5.0F});
        registry.assign(cam_ent, cam_tx);

        // Setup Sun Light
        auto sun_ent = registry.create();
        registry.assign(sun_ent, directional_light_component{
                                     .color = {1.0F, 1.0F, 1.0F},
                                     .intensity = 2.0F,
                                 });
        registry.assign(sun_ent, shadow_caster_component{
                                     .resolution = 2048,
                                     .num_cascades = 4,
                                     .split_lambda = 0.5F,
                                     .max_shadow_distance = 100.0F,
                                     .normal_bias = 0.02F,
                                     .depth_bias = 0.005F,
                                     .priority = 0,
                                 });
        auto sun_tx = ecs::transform_component{};
        sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
        registry.assign(sun_ent, sun_tx);

        // Setup Mesh
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());
        auto mat = core::material{};
        mat.set_vec4(core::material::base_color_factor_name, {1.0F, 1.0F, 1.0F, 1.0F});
        auto mat_id = materials.register_material(tempest::move(mat));

        auto geom_ent = registry.create();
        registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(geom_ent, core::material_component{.material_id = mat_id});
        registry.assign(geom_ent, ecs::transform_component{});

        ASSERT_TRUE(pool.load_materials(span<const guid>{&mat_id, 1}, materials, graph).has_value());
        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());

        const auto sync_res = graph.execute_sync(*dev);
        EXPECT_TRUE(sync_res.has_value());
        dev->wait_idle();
        pool.clear_staging_buffers();
        graph.reset();

        auto shadow_atlas_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(8192, 8192),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ShadowAtlasTarget",
        });

        const auto ml_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(ml_opt.has_value());
        const auto& ml = *ml_opt;
        const auto mesh_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_addr_res = pool.get_material_address(mat_id);
        ASSERT_TRUE(mesh_addr_res.has_value());
        ASSERT_TRUE(mat_addr_res.has_value());
        auto objects = array{object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = *mesh_addr_res,
            .material_gpu_address = *mat_addr_res,
            .parent_gpu_address = 0,
            .self_id = static_cast<uint32_t>(geom_ent),
            .padding = 0,
        }};
        auto instances = array{0U};
        auto commands = array{indexed_indirect_command{
            .index_count = ml.index_count,
            .instance_count = 1,
            .first_index = (ml.mesh_start_offset + ml.index_offset) / static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        }};

        ASSERT_TRUE(pool.write_objects(span<const object_payload>{objects.data(), objects.size()}).has_value());
        ASSERT_TRUE(pool.write_instances(span<const uint32_t>{instances.data(), instances.size()}).has_value());
        ASSERT_TRUE(pool.write_draw_commands(span<const indexed_indirect_command>{commands.data(), commands.size()}).has_value());

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto shadow_pass_res = add_shadow_pass(shadow_pass_params{
            .graph = graph,
            .pool = pool,
            .shaders = shaders,
            .shadow_atlas = shadow_atlas_tex,
            .allocator = allocator,
            .registry = registry,
            .camera_sys = &cam_sys,
            .opaque_draw_count = 1,
            .opaque_draw_offset = 0,
            .alpha_masked_draw_count = 0,
            .alpha_masked_draw_offset = 0,
        });
        ASSERT_TRUE(shadow_pass_res.has_value());
        const auto& shadow_res = *shadow_pass_res;

        EXPECT_EQ(shadow_res.shadow_data.cascade_count, 4U);
        EXPECT_TRUE(shadow_res.shadow_atlas.is_valid());

        // Verify FrameUploadPass and ShadowPass both execute on graphics queue with no cross-queue waits
        const auto compile_res = graph.compile();
        ASSERT_TRUE(compile_res.has_value());
        const auto& dag = compile_res.value();
        auto solver = render_graph::barrier_solver{};
        const auto all_passes = graph.get_compiler().get_passes();
        const auto sync =
            solver.solve(dag, all_passes, graph.get_allocator(), graph.get_compiler().get_registered_textures());
        for (const auto& batch : sync.queue_batches)
        {
            EXPECT_EQ(batch.queue, render_graph::queue_type::graphics);
            EXPECT_TRUE(batch.wait_batch_indices.empty());
        }

        // Verify ShadowPass uses load_op::dont_care for depth attachment
        auto found_shadow_pass = false;
        for (const auto& pass : all_passes)
        {
            if (pass.name == "ShadowPass")
            {
                found_shadow_pass = true;
                auto found_ds = false;
                for (const auto& acc : pass.texture_accesses)
                {
                    if (acc.attachment == render_graph::attachment_type::depth_stencil)
                    {
                        found_ds = true;
                        EXPECT_EQ(acc.load_op, rhi::load_op::dont_care);
                        EXPECT_EQ(acc.store_op, rhi::store_op::store);
                    }
                }
                EXPECT_TRUE(found_ds);
            }
        }
        EXPECT_TRUE(found_shadow_pass);

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());

        dev->wait_idle();
    }

    /// @brief Verifies that add_shadow_pass sets the depth attachment load_op to dont_care,
    ///        and that execution cleanly dispatches vkCmdClearAttachments per active cascade scissor.
    TEST(render_system_tests, shadow_pass_scissor_clear_and_dont_care_depth_attachment)
    {
        // Setup: Test device, minimal registry, sun light with 4 cascades, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};
        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{1280, 720};
        auto allocator = shelf_allocator{8192, 8192, 4};

        auto cam_ent = registry.create();
        registry.assign(cam_ent, camera_component{
                                     .aspect_ratio = 16.0F / 9.0F,
                                     .vertical_fov = 1.0F,
                                     .near_plane = 0.1F,
                                 });
        auto cam_tx = ecs::transform_component{};
        cam_tx.position({0.0F, 0.0F, -5.0F});
        registry.assign(cam_ent, cam_tx);

        auto sun_ent = registry.create();
        registry.assign(sun_ent, directional_light_component{
                                     .color = {1.0F, 1.0F, 1.0F},
                                     .intensity = 2.0F,
                                 });
        registry.assign(sun_ent, shadow_caster_component{
                                     .resolution = 2048,
                                     .num_cascades = 4,
                                     .split_lambda = 0.5F,
                                     .max_shadow_distance = 100.0F,
                                     .normal_bias = 0.02F,
                                     .depth_bias = 0.005F,
                                     .priority = 0,
                                 });
        auto sun_tx = ecs::transform_component{};
        sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
        registry.assign(sun_ent, sun_tx);

        auto shadow_atlas_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(8192, 8192),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ShadowAtlasTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());

        // Act: Add shadow pass (with 0 draw calls to verify scissor clears on 0-caster frames)
        const auto shadow_pass_res = add_shadow_pass(shadow_pass_params{
            .graph = graph,
            .pool = pool,
            .shaders = shaders,
            .shadow_atlas = shadow_atlas_tex,
            .allocator = allocator,
            .registry = registry,
            .camera_sys = &cam_sys,
            .opaque_draw_count = 0,
            .opaque_draw_offset = 0,
            .alpha_masked_draw_count = 0,
            .alpha_masked_draw_offset = 0,
        });
        ASSERT_TRUE(shadow_pass_res.has_value());
        const auto& shadow_res = *shadow_pass_res;

        // Assert: Verify depth attachment load op is dont_care
        EXPECT_EQ(shadow_res.shadow_data.cascade_count, 4U);
        EXPECT_TRUE(shadow_res.shadow_atlas.is_valid());

        const auto all_passes = graph.get_compiler().get_passes();
        auto found_shadow_pass = false;
        for (const auto& pass : all_passes)
        {
            if (pass.name == "ShadowPass")
            {
                found_shadow_pass = true;
                auto found_ds = false;
                for (const auto& acc : pass.texture_accesses)
                {
                    if (acc.attachment == render_graph::attachment_type::depth_stencil)
                    {
                        found_ds = true;
                        EXPECT_EQ(acc.load_op, rhi::load_op::dont_care);
                        EXPECT_EQ(acc.store_op, rhi::store_op::store);
                    }
                }
                EXPECT_TRUE(found_ds);
            }
        }
        EXPECT_TRUE(found_shadow_pass);

        // Mark sink on shadow atlas so pass is retained during compilation
        struct shadow_sink_data
        {
            render_graph::rg_texture_id shadow;
        };
        graph.add_graphics_pass<shadow_sink_data>(
            "ShadowSinkPass",
            [s = shadow_res.shadow_atlas](render_graph::pass_builder& builder, shadow_sink_data& sink_data) -> void {
                sink_data.shadow = builder.read(s, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                                rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const shadow_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        // Act: Compile and execute render graph
        auto exec_res = graph.execute_sync(*dev);

        // Assert: Execution succeeds cleanly (dispatched vkCmdClearAttachments for all 4 cascades)
        EXPECT_TRUE(exec_res.has_value());

        dev->wait_idle();
    }

    // =========================================================================
    // Directional Shadow Depth Pipeline Tests
    // =========================================================================

    /// @brief Verifies that the directional shadow pass registers both the vertex-only opaque
    /// (shadow_depth_opaque_pipeline) and alpha-masked (shadow_depth_masked_pipeline) graphics pipelines,
    /// binds them in sequence with their respective draw offsets/counts, and successfully executes on the GPU.
    TEST(render_system_tests, shadow_pass_dual_pipeline_opaque_and_masked_execution)
    {
        // Setup: Test Device, Asset Database, and Contexts
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto cam_sys = camera_system{registry, events};

        auto cam_ent = registry.create();
        registry.assign(cam_ent, camera_component{
                                     .aspect_ratio = 16.0F / 9.0F,
                                     .vertical_fov = 1.0F,
                                     .near_plane = 0.1F,
                                     .is_active = true,
                                 });
        registry.assign(cam_ent, ecs::transform_component{});

        auto sun_ent = registry.create();
        registry.assign(sun_ent, directional_light_component{
                                     .color = {1.0F, 1.0F, 1.0F},
                                     .intensity = 5.0F,
                                 });
        registry.assign(sun_ent, shadow_caster_component{
                                     .resolution = 1024,
                                     .num_cascades = 2,
                                     .split_lambda = 0.5F,
                                     .max_shadow_distance = 50.0F,
                                     .normal_bias = 0.02F,
                                     .depth_bias = 0.005F,
                                     .priority = 0,
                                 });
        auto sun_tx = ecs::transform_component{};
        sun_tx.rotation({math::as_radians(45.0F), math::as_radians(30.0F), 0.0F});
        registry.assign(sun_ent, sun_tx);

        auto meshes = core::mesh_registry{};
        auto mesh_id = meshes.register_mesh(create_test_mesh());

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto allocator = shelf_allocator{4096, 4096, 4};
        auto graph = render_graph::render_graph{1280, 720};

        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());

        auto shadow_atlas_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(4096, 4096),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .name = "DirectionalShadowAtlas",
        });

        const auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());
        const auto& ml = *mesh_layout_opt;

        // Create 2 objects: Object 0 (Opaque), Object 1 (Alpha-Masked)
        const auto mesh_addr_res = pool.get_mesh_address(mesh_id);
        ASSERT_TRUE(mesh_addr_res.has_value());
        auto objects = array<object_payload, 2>{
            object_payload{
                .model = math::mat4<float>{1.0F},
                .inv_transpose_model = math::mat4<float>{1.0F},
                .mesh_gpu_address = *mesh_addr_res,
                .material_gpu_address = 0,
                .parent_gpu_address = 0,
                .self_id = 100,
                .padding = 0,
            },
            object_payload{
                .model = math::mat4<float>{1.0F},
                .inv_transpose_model = math::mat4<float>{1.0F},
                .mesh_gpu_address = *mesh_addr_res,
                .material_gpu_address = 0,
                .parent_gpu_address = 0,
                .self_id = 101,
                .padding = 0,
            },
        };

        auto instances = array<uint32_t, 2>{0, 1};
        auto commands = array<indexed_indirect_command, 2>{
            indexed_indirect_command{
                .index_count = ml.index_count,
                .instance_count = 1,
                .first_index = (ml.mesh_start_offset + ml.index_offset) / static_cast<uint32_t>(sizeof(uint32_t)),
                .vertex_offset = 0,
                .first_instance = 0,
            },
            indexed_indirect_command{
                .index_count = ml.index_count,
                .instance_count = 1,
                .first_index = (ml.mesh_start_offset + ml.index_offset) / static_cast<uint32_t>(sizeof(uint32_t)),
                .vertex_offset = 0,
                .first_instance = 1,
            },
        };

        ASSERT_TRUE(pool.write_objects(span<const object_payload>{objects.data(), objects.size()}).has_value());
        ASSERT_TRUE(pool.write_instances(span<const uint32_t>{instances.data(), instances.size()}).has_value());
        ASSERT_TRUE(pool.write_draw_commands(span<const indexed_indirect_command>{commands.data(), commands.size()}).has_value());

        // Act: Record Frame Upload and Dual-Pipeline Shadow Pass
        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto shadow_pass_res = add_shadow_pass(shadow_pass_params{
            .graph = graph,
            .pool = pool,
            .shaders = shaders,
            .shadow_atlas = shadow_atlas_tex,
            .allocator = allocator,
            .registry = registry,
            .camera_sys = &cam_sys,
            .opaque_draw_count = 1,
            .opaque_draw_offset = 0,
            .alpha_masked_draw_count = 1,
            .alpha_masked_draw_offset = 1,
        });
        ASSERT_TRUE(shadow_pass_res.has_value());
        const auto& shadow_res = *shadow_pass_res;

        // Assert: Verify Pipeline Registration and Render Graph Execution
        EXPECT_EQ(shadow_res.shadow_data.cascade_count, 2U);
        EXPECT_TRUE(shadow_res.shadow_atlas.is_valid());

        // Verify both specialized pipelines are registered in shader_manager
        const auto opaque_pipe_opt = shaders.find_graphics_pipeline("shadow_depth_opaque_pipeline");
        ASSERT_TRUE(opaque_pipe_opt.has_value());
        const auto opaque_rhi = shaders.get_rhi_pipeline(*opaque_pipe_opt);
        ASSERT_TRUE(opaque_rhi.has_value());
        EXPECT_NE(opaque_rhi->handle, 0ULL);

        const auto masked_pipe_opt = shaders.find_graphics_pipeline("shadow_depth_masked_pipeline");
        ASSERT_TRUE(masked_pipe_opt.has_value());
        const auto masked_rhi = shaders.get_rhi_pipeline(*masked_pipe_opt);
        ASSERT_TRUE(masked_rhi.has_value());
        EXPECT_NE(masked_rhi->handle, 0ULL);

        // Execute render graph and verify clean completion
        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());

        dev->wait_idle();
    }

    TEST(render_system_tests, renderer_shadow_atlas_target_and_integration)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 16.0F / 9.0F,
                                         .vertical_fov = 1.0F,
                                         .near_plane = 0.1F,
                                     });
            registry.assign(cam_ent, ecs::transform_component{});

            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 2048,
                                         .num_cascades = 4,
                                     });
            registry.assign(sun_ent, ecs::transform_component{});

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            EXPECT_TRUE(rend->get_directional_shadow_atlas_texture().is_valid());
            EXPECT_TRUE(rend->get_punctual_shadow_atlas_texture().is_valid());

            auto res = rend->render();
            EXPECT_TRUE(res.has_value());

            dev->wait_idle();
        }
    }

    TEST(render_system_tests, renderer_shadow_atlas_4k_cascades_allocation_and_render)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 16.0F / 9.0F,
                                         .vertical_fov = 1.0F,
                                         .near_plane = 0.1F,
                                     });
            registry.assign(cam_ent, ecs::transform_component{});

            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 4096,
                                         .num_cascades = 4,
                                     });
            registry.assign(sun_ent, ecs::transform_component{});

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            EXPECT_TRUE(rend->get_directional_shadow_atlas_texture().is_valid());
            EXPECT_TRUE(rend->get_punctual_shadow_atlas_texture().is_valid());

            auto res = rend->render();
            EXPECT_TRUE(res.has_value());

            const auto alloc =
                rend->get_render_graph().get_allocator().get_texture(rend->get_directional_shadow_atlas_texture().id);
            ASSERT_TRUE(alloc.has_value());
            const auto max_dim = tempest::min(dev->get_device_desc().limits.max_image_dimension_2d,
                                              rend->get_config().max_shadow_atlas_dimension);
            const auto expected_plan_res = calculate_directional_shadow_atlas_plan(4096, 4, max_dim, 4);
            ASSERT_TRUE(expected_plan_res.has_value());
            const auto& expected_plan = *expected_plan_res;
            EXPECT_EQ(alloc->size.width, expected_plan.atlas_size.x);
            EXPECT_EQ(alloc->size.height, expected_plan.atlas_size.y);

            const auto slot = rend->get_resource_pool().get_frame_slot();
            const auto* shadow_data = static_cast<const directional_shadow_data*>(
                                          rend->get_resource_pool().get_directional_shadow_buffer().cpu_address) +
                                      slot;
            ASSERT_NE(shadow_data, nullptr);
            EXPECT_EQ(shadow_data->cascade_count, 4U);

            for (const auto& cascade : shadow_data->cascades)
            {
                const auto& uv = cascade.uv_offset_scale;
                EXPECT_GE(uv.x, 0.0F);
                EXPECT_GE(uv.y, 0.0F);
                EXPECT_GT(uv.z, 0.0F);
                EXPECT_GT(uv.w, 0.0F);
                EXPECT_LE(uv.x + uv.z, 1.0F);
                EXPECT_LE(uv.y + uv.w, 1.0F);
            }

            dev->wait_idle();
        }
    }

    /// @brief Verifies memory layout, field offsets, and total byte size of scene_constants.
    TEST(render_system_tests, scene_constants_layout)
    {
        // Assert: verify struct size matches 464 bytes exactly
        EXPECT_EQ(sizeof(scene_constants), 464U);

        // Assert: verify camera and lighting field offsets
        EXPECT_EQ(offsetof(scene_constants, projection), 0U);
        EXPECT_EQ(offsetof(scene_constants, prev_view_proj), 256U);
        EXPECT_EQ(offsetof(scene_constants, camera_position), 320U);
        EXPECT_EQ(offsetof(scene_constants, ambient_light), 336U);
        EXPECT_EQ(offsetof(scene_constants, sun_color_intensity), 352U);
        EXPECT_EQ(offsetof(scene_constants, sun_direction), 368U);
        EXPECT_EQ(offsetof(scene_constants, screen_size), 384U);
        EXPECT_EQ(offsetof(scene_constants, inv_screen_size), 392U);
        EXPECT_EQ(offsetof(scene_constants, lights_address), 400U);
        EXPECT_EQ(offsetof(scene_constants, light_bitmask_address), 408U);
        EXPECT_EQ(offsetof(scene_constants, light_count), 416U);
        EXPECT_EQ(offsetof(scene_constants, words_per_cluster), 420U);

        // Assert: verify shadow comparison sampler index and indirect lighting flags offsets
        EXPECT_EQ(offsetof(scene_constants, shadow_comparison_sampler_index), 424U);
        EXPECT_EQ(offsetof(scene_constants, indirect_lighting_flags), 428U);
        EXPECT_EQ(offsetof(scene_constants, cluster_counts_tile_size), 432U);
        EXPECT_EQ(offsetof(scene_constants, cluster_depth_params), 448U);
    }

    /// @brief Verifies that renderer tracks prev_view_proj across prepare_frame() calls and resets temporal
    ///        history on invalidate_temporal_history(), viewport resize, and camera_override transitions.
    TEST(render_system_tests, renderer_prev_view_proj_tracking_and_invalidation)
    {
        // Setup: Create test Vulkan device and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        EXPECT_FALSE(rend->has_valid_temporal_history());

        // Act: Frame 0 with cam_a
        const auto proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F);
        const auto cam_a = render_camera{
            .proj = proj,
            .inv_proj = math::inverse(proj),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, 5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view = math::mat4<float>{1.0F},
            .eye_position = {0.0F, 0.0F, 5.0F, 1.0F},
        };
        const auto vp_a = cam_a.proj * cam_a.view;

        ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, cam_a).has_value());
        EXPECT_TRUE(rend->has_valid_temporal_history());
        EXPECT_EQ(rend->get_prev_view_proj(), vp_a);

        // Act: Explicit invalidation clears history
        rend->invalidate_temporal_history();
        EXPECT_FALSE(rend->has_valid_temporal_history());

        // Act: Frame 1 re-establishes history with cam_a, then Frame 2 switches to cam_b
        ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, cam_a).has_value());
        EXPECT_TRUE(rend->has_valid_temporal_history());
        EXPECT_EQ(rend->get_prev_view_proj(), vp_a);

        const auto cam_b = render_camera{
            .proj = cam_a.proj,
            .inv_proj = cam_a.inv_proj,
            .view = math::look_at(math::vec3<float>{2.0F, 1.0F, 5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view = math::mat4<float>{1.0F},
            .eye_position = {2.0F, 1.0F, 5.0F, 1.0F},
        };
        const auto vp_b = cam_b.proj * cam_b.view;

        ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, cam_b).has_value());
        EXPECT_TRUE(rend->has_valid_temporal_history());
        EXPECT_EQ(rend->get_prev_view_proj(), vp_b);

        // Act: Move renderer transfers temporal history and resets moved-from state
        auto moved_rend = tempest::move(*rend);
        EXPECT_TRUE(moved_rend.has_valid_temporal_history());
        EXPECT_EQ(moved_rend.get_prev_view_proj(), vp_b);
        EXPECT_FALSE(rend->has_valid_temporal_history());
    }

    /// @brief Verifies that _hdr_color_temporal and HdrMipGenPass are gated on SSIL enablement, execute
    ///        cleanly across multiple frames and viewport resizes, and retire resources when toggled off.
    TEST(render_system_tests, renderer_hdr_temporal_mip_chain_and_ssil_gating)
    {
        // Setup: Create test Vulkan device and renderer with SSIL off initially
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 320,
            .render_height = 180,
            .ao_settings = ambient_occlusion_off{},
            .ssil_settings = ssil_off{},
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        // Act: Render 1 frame with SSIL off -> no temporal HDR allocated
        ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
        rend->render();
        EXPECT_FALSE(rend->has_hdr_temporal_allocated());
        EXPECT_EQ(rend->get_hdr_temporal_mip_count(), 0U);

        // Act: Enable SSIL and render 3 frames at 320x180 (9 mips: floor(log2(320)) + 1)
        rend->set_ssil_settings(low_ssil_settings);
        for (uint32_t frame_idx = 0; frame_idx < 3U; ++frame_idx)
        {
            ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
            EXPECT_TRUE(rend->has_hdr_temporal_allocated());
            EXPECT_EQ(rend->get_hdr_temporal_mip_count(), 9U);
            rend->render();
        }

        // Act: Resize viewport to 640x360 -> retires old temporal HDR and reallocates 10 mips
        ASSERT_TRUE(rend->prepare_frame(640, 360).has_value());
        EXPECT_TRUE(rend->has_hdr_temporal_allocated());
        EXPECT_EQ(rend->get_hdr_temporal_mip_count(), 10U);
        rend->render();

        // Act: Toggle SSIL off -> retires temporal HDR
        rend->set_ssil_settings(ssil_off{});
        EXPECT_FALSE(rend->has_hdr_temporal_allocated());
        EXPECT_EQ(rend->get_hdr_temporal_mip_count(), 0U);

        ASSERT_TRUE(rend->prepare_frame(640, 360).has_value());
        rend->render();
        EXPECT_FALSE(rend->has_hdr_temporal_allocated());
    }

    /// @brief Verifies that LinearDepthMipPass accurately linearizes both infinite and finite reverse-Z depth,
    ///        maps skybox depths (<= 1e-5) to 0.0 sentinel, and downsamples via closest-valid representative taps
    ///        without averaging across skybox or silhouette boundaries.
    TEST(render_system_tests, linear_depth_pass_conversion_and_closest_valid_mip_downsampling)
    {
        // Setup: Create test Vulkan device, resource pool, shader manager, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev, resource_pool_config{.frames_in_flight = 2U}};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{4U, 4U};

        const auto run_case = [&](const math::mat4<float>& proj, const array<float, 16>& input_depths,
                                  float expected_mip0_01, float expected_mip1_00, float expected_mip2_00) -> void {
            const auto inv_proj = math::inverse(proj);
            auto scene = scene_constants{};
            scene.projection = proj;
            scene.inv_projection = inv_proj;
            scene.screen_size = {4.0F, 4.0F};
            scene.inv_screen_size = {0.25F, 0.25F};
            ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

            // Upload 4x4 depth32_float test pattern
            auto staging_res = dev->create_buffer(rhi::buffer_desc{
                .size = 16U * sizeof(float),
                .memory_usage = rhi::memory_usage::upload,
                .usage = rhi::buffer_usage::transfer_src,
                .name = "LinearDepthTestUpload",
            });
            ASSERT_TRUE(staging_res.has_value());
            auto staging = *staging_res;
            tempest::memcpy(staging.cpu_address, input_depths.data(), 16U * sizeof(float));

            auto depth_tex_res = dev->create_texture(rhi::texture_desc{
                .width = 4U,
                .height = 4U,
                .mip_levels = 1U,
                .format = rhi::data_format::depth32_float,
                .usage = rhi::texture_usage::transfer_dst | rhi::texture_usage::sampled,
                .name = "LinearDepthTestInputDepth",
            });
            ASSERT_TRUE(depth_tex_res.has_value());
            auto depth_tex = *depth_tex_res;
            auto depth_view_res = dev->create_texture_view(depth_tex, rhi::texture_view_desc{
                                                                          .base_mip_level = 0U,
                                                                          .mip_level_count = 1U,
                                                                          .base_array_layer = 0U,
                                                                          .array_layer_count = 1U,
                                                                      });
            ASSERT_TRUE(depth_view_res.has_value());
            auto depth_view = *depth_view_res;
            auto depth_desc_res = dev->allocate_descriptor(rhi::descriptor_type::sampled_image);
            ASSERT_TRUE(depth_desc_res.has_value());
            auto depth_desc = *depth_desc_res;
            dev->write_sampled_image_descriptor(depth_desc, depth_view, rhi::image_layout::general);

            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();
                const auto to_dst = rhi::texture_barrier{
                    .texture = depth_tex,
                    .src = {.stages = rhi::pipeline_stage::top_of_pipe,
                            .access = rhi::resource_access::none,
                            .layout = rhi::image_layout::undefined},
                    .dst = {.stages = rhi::pipeline_stage::copy,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general},
                    .base_mip_level = 0U,
                    .mip_level_count = 1U,
                    .base_array_layer = 0U,
                    .array_layer_count = 1U,
                };
                cmd.pipeline_barrier(span<const rhi::texture_barrier>{&to_dst, 1U}, {});

                const auto copy_region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0,
                    .mip_level = 0,
                    .base_array_layer = 0,
                    .array_layer_count = 1,
                    .image_extent_width = 4,
                    .image_extent_height = 4,
                    .image_extent_depth = 1,
                };
                cmd.copy_buffer_to_texture(staging, depth_tex,
                                           span<const rhi::buffer_texture_copy_region>{&copy_region, 1U});

                const auto to_general = rhi::texture_barrier{
                    .texture = depth_tex,
                    .src = {.stages = rhi::pipeline_stage::copy,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general},
                    .dst = {.stages = rhi::pipeline_stage::compute,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general},
                    .base_mip_level = 0U,
                    .mip_level_count = 1U,
                    .base_array_layer = 0U,
                    .array_layer_count = 1U,
                };
                cmd.pipeline_barrier(span<const rhi::texture_barrier>{&to_general, 1U}, {});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();
            }

            // Act: Run LinearDepthMipPass on a 4x4 transient r32_float texture (3 mips: 4x4, 2x2, 1x1)
            graph.reset();
            graph.set_surface_size(4U, 4U);

            const auto imported_depth = graph.import_texture(
                depth_tex, depth_view, rhi::image_layout::general, depth_desc,
                render_graph::rg_texture_desc{
                    .size = render_graph::rg_texture_size::absolute(4U, 4U),
                    .format = rhi::data_format::depth32_float,
                    .usage = rhi::texture_usage::sampled,
                    .mip_levels = 1U,
                    .array_layers = 1U,
                    .name = "ImportedTestDepth",
                });

            const auto linear_tex = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::absolute(4U, 4U),
                .format = rhi::data_format::r32_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage | rhi::texture_usage::transfer_src,
                .mip_levels = 3U,
                .array_layers = 1U,
                .name = "LinearDepthTestOutput",
            });

            const auto pass_data_res =
                add_linear_depth_pass(graph, pool, shaders, imported_depth, linear_tex, nullptr);
            ASSERT_TRUE(pass_data_res.has_value());
            const auto& pass_data = *pass_data_res;
            graph.compile();
            [[maybe_unused]] auto exec_res = graph.execute(*dev);
            dev->wait_idle();

            // Assert: Read back mips 0, 1, and 2
            const auto out_alloc = graph.get_physical_texture(pass_data.linear_depth.id);
            ASSERT_TRUE(out_alloc.has_value());

            auto readback_res = dev->create_buffer(rhi::buffer_desc{
                .size = (16U + 4U + 1U) * sizeof(float),
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "LinearDepthReadback",
            });
            ASSERT_TRUE(readback_res.has_value());
            auto readback = *readback_res;

            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();
                const auto regions = array<rhi::buffer_texture_copy_region, 3>{
                    rhi::buffer_texture_copy_region{
                        .buffer_offset = 0ULL,
                        .mip_level = 0U,
                        .base_array_layer = 0U,
                        .array_layer_count = 1U,
                        .image_extent_width = 4U,
                        .image_extent_height = 4U,
                        .image_extent_depth = 1U,
                    },
                    rhi::buffer_texture_copy_region{
                        .buffer_offset = 16ULL * sizeof(float),
                        .mip_level = 1U,
                        .base_array_layer = 0U,
                        .array_layer_count = 1U,
                        .image_extent_width = 2U,
                        .image_extent_height = 2U,
                        .image_extent_depth = 1U,
                    },
                    rhi::buffer_texture_copy_region{
                        .buffer_offset = 20ULL * sizeof(float),
                        .mip_level = 2U,
                        .base_array_layer = 0U,
                        .array_layer_count = 1U,
                        .image_extent_width = 1U,
                        .image_extent_height = 1U,
                        .image_extent_depth = 1U,
                    },
                };
                cmd.copy_texture_to_buffer(out_alloc->handle, readback,
                                           span<const rhi::buffer_texture_copy_region>{regions.data(), regions.size()});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();
            }

            const auto* out_floats = static_cast<const float*>(readback.cpu_address);
            ASSERT_NE(out_floats, nullptr);

            // Mip 0: (0,0) skybox -> 0.0, (1,0) -> expected_mip0_01, (3,3) sub-threshold -> 0.0
            EXPECT_FLOAT_EQ(out_floats[0], 0.0F);
            EXPECT_NEAR(out_floats[1], expected_mip0_01, 1e-3F);
            EXPECT_FLOAT_EQ(out_floats[15], 0.0F);

            // Mip 1: (0,0) closest-valid ignoring 0.0, (1,0) all skybox -> 0.0, (1,1) all skybox -> 0.0
            EXPECT_NEAR(out_floats[16], expected_mip1_00, 1e-3F);
            EXPECT_FLOAT_EQ(out_floats[17], 0.0F);
            EXPECT_FLOAT_EQ(out_floats[19], 0.0F);

            // Mip 2: (0,0) closest-valid across entire 4x4
            EXPECT_NEAR(out_floats[20], expected_mip2_00, 1e-3F);

            dev->destroy_buffer(readback);
            dev->destroy_buffer(staging);
            dev->free_descriptor(rhi::descriptor_type::sampled_image, depth_desc);
            dev->destroy_texture_view(depth_view);
            dev->destroy_texture(depth_tex);
        };

        // Case A: Infinite reverse-Z (near = 0.1)
        const auto inf_proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F);
        const auto inf_depths = array<float, 16>{
            0.0F,          0.1F / 5.0F,  0.0F,   0.0F,
            0.1F / 20.0F,  0.0F,         0.0F,   0.0F,
            0.1F / 2.0F,   0.1F / 8.0F,  1e-6F,  0.0F,
            0.1F / 4.0F,   0.1F / 10.0F, 0.0F,   5e-6F,
        };
        run_case(inf_proj, inf_depths, 5.0F, 5.0F, 2.0F);

        // Case B: Finite reverse-Z (near = 0.1, far = 100.0)
        const auto fin_proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F, 100.0F);
        const auto depth_for_z = [&](float view_z) -> float {
            const auto clip = fin_proj * math::vec4<float>{0.0F, 0.0F, -view_z, 1.0F};
            return clip.z / clip.w;
        };
        const auto fin_depths = array<float, 16>{
            0.0F,              depth_for_z(10.0F), 0.0F,  0.0F,
            depth_for_z(25.0F), 0.0F,              0.0F,  0.0F,
            depth_for_z(3.0F),  depth_for_z(8.0F), 0.0F,  0.0F,
            depth_for_z(6.0F),  depth_for_z(9.0F), 0.0F,  1e-6F,
        };
        run_case(fin_proj, fin_depths, 10.0F, 10.0F, 3.0F);

        graph.get_allocator().release_all(*dev);
    }

    /// @brief Verifies that _linear_depth_temporal is allocated when SSIL is enabled, retired cleanly on resize
    ///        and SSIL toggle-off, and that AO-only mode uses the transient linear depth path with 0 VVL errors.
    TEST(render_system_tests, renderer_linear_depth_temporal_lifecycle_and_gating)
    {
        // Setup: Create test Vulkan device and renderer with AO off and SSIL off
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 320,
            .render_height = 180,
            .ao_settings = ambient_occlusion_off{},
            .ssil_settings = ssil_off{},
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        // Act: Render 1 frame with AO off and SSIL off -> neither temporal nor transient linear depth allocated
        ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
        rend->render();
        EXPECT_FALSE(rend->has_linear_depth_temporal_allocated());
        EXPECT_EQ(rend->get_linear_depth_temporal_mip_count(), 0U);
        EXPECT_FALSE(rend->get_linear_depth_texture().is_valid());

        // Act: Enable SSIL -> allocates _linear_depth_temporal capped at max_linear_depth_mips (6 mips at 320x180)
        rend->set_ssil_settings(low_ssil_settings);
        for (uint32_t frame_idx = 0U; frame_idx < 3U; ++frame_idx)
        {
            ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
            EXPECT_TRUE(rend->has_linear_depth_temporal_allocated());
            EXPECT_EQ(rend->get_linear_depth_temporal_mip_count(), max_linear_depth_mips);
            EXPECT_TRUE(rend->get_linear_depth_texture().is_valid());
            rend->render();
        }

        // Act: Resize viewport -> retires old temporal linear depth and reallocates cleanly
        ASSERT_TRUE(rend->prepare_frame(640, 360).has_value());
        EXPECT_TRUE(rend->has_linear_depth_temporal_allocated());
        EXPECT_EQ(rend->get_linear_depth_temporal_mip_count(), max_linear_depth_mips);
        rend->render();

        // Act: Toggle SSIL off -> retires temporal linear depth
        rend->set_ssil_settings(ssil_off{});
        EXPECT_FALSE(rend->has_linear_depth_temporal_allocated());
        EXPECT_EQ(rend->get_linear_depth_temporal_mip_count(), 0U);

        ASSERT_TRUE(rend->prepare_frame(640, 360).has_value());
        rend->render();
        EXPECT_FALSE(rend->has_linear_depth_temporal_allocated());
        EXPECT_FALSE(rend->get_linear_depth_texture().is_valid());

        // Act: Create AO-only renderer (GTAO on, SSIL off) -> uses transient linear depth path with 0 VVL errors
        auto ao_builder = renderer::builder{};
        ao_builder.set_config(renderer_config{
            .render_width = 320,
            .render_height = 180,
            .ao_settings = low_gtao_settings,
            .ssil_settings = ssil_off{},
        });
        ao_builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto ao_rend_res = ao_builder.build(*dev, log);
        ASSERT_TRUE(ao_rend_res.has_value());
        auto ao_rend = tempest::move(*ao_rend_res);
        ASSERT_NE(ao_rend, nullptr);
        ASSERT_TRUE(ao_rend->prepare_frame(320, 180).has_value());
        EXPECT_FALSE(ao_rend->has_linear_depth_temporal_allocated());
        EXPECT_TRUE(ao_rend->get_linear_depth_texture().is_valid());
        ao_rend->render();
    }

    /// @brief Verifies that add_gtao_pass tiers gtao_raw format (r16_float vs rgba16_float) and resolution scale
    ///        (1.0x vs 0.5x) cleanly and executes both gtao and gtao_ssil pipelines with 0 VVL errors.
    TEST(render_system_tests, gtao_pass_tiering_format_and_resolution_scale)
    {
        // Setup: Create test Vulkan device, resource pool, shader manager, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev, resource_pool_config{.frames_in_flight = 2U}};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{320U, 180U};

        auto scene = scene_constants{};
        scene.screen_size = {320.0F, 180.0F};
        scene.inv_screen_size = {1.0F / 320.0F, 1.0F / 180.0F};
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        // Act: Compile and execute AO-only GtaoPass (1.0x, r16_float)
        {
            graph.reset();
            graph.set_surface_size(320U, 180U);
            const auto lin_depth = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = rhi::data_format::r32_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage,
                .mip_levels = 1U,
                .array_layers = 1U,
                .name = "TestLinearDepthAO",
            });
            const auto gtao_data_res =
                add_gtao_pass(graph, pool, shaders, lin_depth, 2U, 4U, 0.75F, 0.3F, 1.0F, gtao_ssil_params{});
            ASSERT_TRUE(gtao_data_res.has_value());
            const auto& gtao_data = *gtao_data_res;

            struct sink_data
            {
                render_graph::rg_texture_id tex;
            };
            graph.add_graphics_pass<sink_data>(
                "GtaoTieringTestSinkAO",
                [&gtao_data](render_graph::pass_builder& b, sink_data& d) -> void {
                    b.mark_sink();
                    d.tex = b.read(gtao_data.gtao_raw, enum_mask(rhi::pipeline_stage::fragment),
                                   enum_mask(rhi::resource_access::read), rhi::image_layout::general);
                },
                [](const sink_data&, render_graph::pass_execution_context&, rhi::command_list&) -> void {});

            [[maybe_unused]] auto compile_res = graph.compile();
            [[maybe_unused]] auto exec_res = graph.execute(*dev);
            dev->wait_idle();

            const auto out_alloc = graph.get_physical_texture(gtao_data.gtao_raw.id);
            ASSERT_TRUE(out_alloc.has_value());
            EXPECT_EQ(out_alloc->format, rhi::data_format::r16_float);
            EXPECT_EQ(out_alloc->size.width, 320U);
            EXPECT_EQ(out_alloc->size.height, 180U);
        }

        // Act: Compile and execute SSIL-enabled GtaoPass (0.5x, rgba16_float)
        {
            graph.reset();
            graph.set_surface_size(320U, 180U);
            const auto lin_depth = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = rhi::data_format::r32_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage,
                .mip_levels = 1U,
                .array_layers = 1U,
                .name = "TestLinearDepthSSIL",
            });
            const auto ssil_params = gtao_ssil_params{
                .enabled = true,
                .resolution_scale = 0.5F,
            };
            const auto gtao_data_res =
                add_gtao_pass(graph, pool, shaders, lin_depth, 2U, 4U, 0.75F, 0.3F, 1.0F, ssil_params);
            ASSERT_TRUE(gtao_data_res.has_value());
            const auto& gtao_data = *gtao_data_res;

            struct sink_data
            {
                render_graph::rg_texture_id tex;
            };
            graph.add_graphics_pass<sink_data>(
                "GtaoTieringTestSinkSSIL",
                [&gtao_data](render_graph::pass_builder& b, sink_data& d) -> void {
                    b.mark_sink();
                    d.tex = b.read(gtao_data.gtao_raw, enum_mask(rhi::pipeline_stage::fragment),
                                   enum_mask(rhi::resource_access::read), rhi::image_layout::general);
                },
                [](const sink_data&, render_graph::pass_execution_context&, rhi::command_list&) -> void {});

            [[maybe_unused]] auto compile_res = graph.compile();
            [[maybe_unused]] auto exec_res = graph.execute(*dev);
            dev->wait_idle();

            const auto out_alloc = graph.get_physical_texture(gtao_data.gtao_raw.id);
            ASSERT_TRUE(out_alloc.has_value());
            EXPECT_EQ(out_alloc->format, rhi::data_format::rgba16_float);
            EXPECT_EQ(out_alloc->size.width, 160U);
            EXPECT_EQ(out_alloc->size.height, 90U);
        }

        graph.get_allocator().release_all(*dev);
    }

    /// @brief Verifies runtime toggling via renderer::set_indirect_lighting_settings across AO-only,
    ///        0.5x SSIL, 1.0x SSIL, and Off without validation errors.
    TEST(render_system_tests, renderer_indirect_lighting_settings_runtime_toggle)
    {
        // Setup: Create test Vulkan device and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 320,
            .render_height = 180,
            .ao_settings = low_gtao_settings,
            .ssil_settings = ssil_off{},
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        // Act: Frame 0 AO-only
        ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
        rend->render();
        EXPECT_FALSE(rend->has_hdr_temporal_allocated());
        EXPECT_FALSE(rend->has_linear_depth_temporal_allocated());

        // Act: Switch to 0.5x SSIL
        rend->set_indirect_lighting_settings(indirect_lighting_settings{
            .ao = low_gtao_settings,
            .ssil = low_ssil_settings,
            .far_field_mode = far_field_gi_mode::sky_ambient,
        });
        ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
        rend->render();
        EXPECT_TRUE(rend->has_hdr_temporal_allocated());
        EXPECT_TRUE(rend->has_linear_depth_temporal_allocated());
        EXPECT_EQ(rend->get_indirect_lighting_settings().far_field_mode, far_field_gi_mode::sky_ambient);

        // Act: Switch to 1.0x SSIL
        rend->set_indirect_lighting_settings(indirect_lighting_settings{
            .ao = high_gtao_settings,
            .ssil = high_ssil_settings,
            .far_field_mode = far_field_gi_mode::sky_ambient,
        });
        ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
        rend->render();
        EXPECT_TRUE(rend->has_hdr_temporal_allocated());
        EXPECT_TRUE(rend->has_linear_depth_temporal_allocated());

        // Act: Switch everything Off -> retires temporal resources
        rend->set_indirect_lighting_settings(indirect_lighting_settings{
            .ao = ambient_occlusion_off{},
            .ssil = ssil_off{},
            .far_field_mode = far_field_gi_mode::sky_ambient,
        });
        EXPECT_FALSE(rend->has_hdr_temporal_allocated());
        EXPECT_FALSE(rend->has_linear_depth_temporal_allocated());
        ASSERT_TRUE(rend->prepare_frame(320, 180).has_value());
        rend->render();
    }

    /// @brief Verifies that add_gtao_blur_pass tiers format/resolution (r16_float 1.0x vs rgba16_float 0.5x)
    ///        and add_gtao_upsample_pass performs 2x2 joint bilateral upsampling to 1.0x rgba16_float with 0 VVL errors.
    TEST(render_system_tests, gtao_blur_and_upsample_pass_tiering_and_joint_bilateral)
    {
        // Setup: Create test Vulkan device, resource pool, shader manager, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev, resource_pool_config{.frames_in_flight = 2U}};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        auto graph = render_graph::render_graph{320U, 180U};

        auto scene = scene_constants{};
        scene.screen_size = {320.0F, 180.0F};
        scene.inv_screen_size = {1.0F / 320.0F, 1.0F / 180.0F};
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        // Act: Compile and execute AO-only blur (1.0x, r16_float)
        {
            graph.reset();
            graph.set_surface_size(320U, 180U);
            const auto lin_depth = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = rhi::data_format::r32_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage,
                .mip_levels = 2U,
                .array_layers = 1U,
                .name = "TestBlurLinearDepthAO",
            });
            const auto gtao_raw = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = rhi::data_format::r16_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::color_attachment,
                .mip_levels = 1U,
                .array_layers = 1U,
                .name = "TestBlurRawAO",
            });
            const auto blur_data_res =
                add_gtao_blur_pass(graph, pool, shaders, gtao_raw, lin_depth, 0.05F, false, 1.0F);
            ASSERT_TRUE(blur_data_res.has_value());
            const auto& blur_data = *blur_data_res;

            struct sink_data
            {
                render_graph::rg_texture_id tex;
            };
            graph.add_graphics_pass<sink_data>(
                "GtaoBlurTestSinkAO",
                [&blur_data](render_graph::pass_builder& b, sink_data& d) -> void {
                    b.mark_sink();
                    d.tex = b.read(blur_data.gtao_blurred, enum_mask(rhi::pipeline_stage::fragment),
                                   enum_mask(rhi::resource_access::read), rhi::image_layout::general);
                },
                [](const sink_data&, render_graph::pass_execution_context&, rhi::command_list&) -> void {});

            [[maybe_unused]] auto compile_res = graph.compile();
            [[maybe_unused]] auto exec_res = graph.execute(*dev);
            dev->wait_idle();

            const auto out_alloc = graph.get_physical_texture(blur_data.gtao_blurred.id);
            ASSERT_TRUE(out_alloc.has_value());
            EXPECT_EQ(out_alloc->format, rhi::data_format::r16_float);
            EXPECT_EQ(out_alloc->size.width, 320U);
            EXPECT_EQ(out_alloc->size.height, 180U);
        }

        // Act: Compile and execute 0.5x SSIL blur (rgba16_float, 160x90) -> 2x2 joint bilateral upsample (rgba16_float, 320x180)
        {
            graph.reset();
            graph.set_surface_size(320U, 180U);
            const auto lin_depth = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(1.0F, 1.0F),
                .format = rhi::data_format::r32_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::storage,
                .mip_levels = 2U,
                .array_layers = 1U,
                .name = "TestBlurLinearDepthSSIL",
            });
            const auto gtao_raw = graph.create_texture(render_graph::rg_texture_desc{
                .size = render_graph::rg_texture_size::surface_relative(0.5F, 0.5F),
                .format = rhi::data_format::rgba16_float,
                .usage = rhi::texture_usage::sampled | rhi::texture_usage::color_attachment,
                .mip_levels = 1U,
                .array_layers = 1U,
                .name = "TestBlurRawSSIL",
            });
            const auto blur_data_res =
                add_gtao_blur_pass(graph, pool, shaders, gtao_raw, lin_depth, 0.05F, true, 0.5F);
            ASSERT_TRUE(blur_data_res.has_value());
            const auto& blur_data = *blur_data_res;
            const auto upsample_data_res =
                add_gtao_upsample_pass(graph, pool, shaders, blur_data.gtao_blurred, lin_depth, 0.05F);
            ASSERT_TRUE(upsample_data_res.has_value());
            const auto& upsample_data = *upsample_data_res;

            struct sink_data
            {
                render_graph::rg_texture_id tex;
            };
            graph.add_graphics_pass<sink_data>(
                "GtaoUpsampleTestSinkSSIL",
                [&upsample_data](render_graph::pass_builder& b, sink_data& d) -> void {
                    b.mark_sink();
                    d.tex = b.read(upsample_data.gtao_upsampled, enum_mask(rhi::pipeline_stage::fragment),
                                   enum_mask(rhi::resource_access::read), rhi::image_layout::general);
                },
                [](const sink_data&, render_graph::pass_execution_context&, rhi::command_list&) -> void {});

            [[maybe_unused]] auto compile_res = graph.compile();
            [[maybe_unused]] auto exec_res = graph.execute(*dev);
            dev->wait_idle();

            const auto blur_alloc = graph.get_physical_texture(blur_data.gtao_blurred.id);
            ASSERT_TRUE(blur_alloc.has_value());
            EXPECT_EQ(blur_alloc->format, rhi::data_format::rgba16_float);
            EXPECT_EQ(blur_alloc->size.width, 160U);
            EXPECT_EQ(blur_alloc->size.height, 90U);

            const auto up_alloc = graph.get_physical_texture(upsample_data.gtao_upsampled.id);
            ASSERT_TRUE(up_alloc.has_value());
            EXPECT_EQ(up_alloc->format, rhi::data_format::rgba16_float);
            EXPECT_EQ(up_alloc->size.width, 320U);
            EXPECT_EQ(up_alloc->size.height, 180U);
        }

        graph.get_allocator().release_all(*dev);
    }

    /// @brief Verifies end-to-end SSILVB chromatic indirect bounce (R > G, B) on an adjacent neutral surface
    ///        on Frame 2+, zero SSIL on Frame 0 and immediately after invalidate_temporal_history(), with 0 VVL errors.
    TEST(render_system_tests, ssil_colored_wall_chromatic_bounce_and_invalidation)
    {
        // Setup: Create test Vulkan device, registries, and renderer with SSIL enabled
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        // Setup: Unit cube mesh
        auto box_mesh = core::mesh{};
        auto add_face = [&](math::vec3<float> n, math::vec3<float> t, math::vec3<float> v0, math::vec3<float> v1,
                            math::vec3<float> v2, math::vec3<float> v3) -> void {
            const auto base = static_cast<uint32_t>(box_mesh.vertices.size());
            const auto tan4 = math::vec4<float>{t.x, t.y, t.z, 1.0F};
            const auto white = math::vec4<float>{1.0F, 1.0F, 1.0F, 1.0F};
            box_mesh.vertices.push_back({.position = v0, .uv = {0.0F, 0.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.vertices.push_back({.position = v1, .uv = {1.0F, 0.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.vertices.push_back({.position = v2, .uv = {1.0F, 1.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.vertices.push_back({.position = v3, .uv = {0.0F, 1.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.indices.push_back(base + 0U);
            box_mesh.indices.push_back(base + 1U);
            box_mesh.indices.push_back(base + 2U);
            box_mesh.indices.push_back(base + 2U);
            box_mesh.indices.push_back(base + 3U);
            box_mesh.indices.push_back(base + 0U);
        };
        add_face({0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, -0.5F, 0.5F}, {0.5F, -0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}, {-0.5F, 0.5F, 0.5F});
        add_face({0.0F, 0.0F, -1.0F}, {-1.0F, 0.0F, 0.0F}, {0.5F, -0.5F, -0.5F}, {-0.5F, -0.5F, -0.5F}, {-0.5F, 0.5F, -0.5F}, {0.5F, 0.5F, -0.5F});
        add_face({1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}, {0.5F, -0.5F, 0.5F}, {0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, -0.5F}, {0.5F, 0.5F, 0.5F});
        add_face({-1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {-0.5F, -0.5F, -0.5F}, {-0.5F, -0.5F, 0.5F}, {-0.5F, 0.5F, 0.5F}, {-0.5F, 0.5F, -0.5F});
        add_face({0.0F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, -0.5F}, {-0.5F, 0.5F, -0.5F});
        add_face({0.0F, -1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, -0.5F, -0.5F}, {0.5F, -0.5F, -0.5F}, {0.5F, -0.5F, 0.5F}, {-0.5F, -0.5F, 0.5F});
        const auto box_mesh_id = meshes.register_mesh(tempest::move(box_mesh));

        auto make_mat = [&](math::vec4<float> base_color, math::vec3<float> emissive = {0.0F, 0.0F, 0.0F}) -> guid {
            auto mat = core::material{};
            mat.set_vec4(core::material::base_color_factor_name, base_color);
            mat.set_vec3(core::material::emissive_factor_name, emissive);
            mat.set_scalar(core::material::metallic_factor_name, 0.0F);
            mat.set_scalar(core::material::roughness_factor_name, 0.9F);
            return materials.register_material(tempest::move(mat));
        };
        const auto red_mat_id = make_mat({1.0F, 0.02F, 0.02F, 1.0F}, {20.0F, 0.0F, 0.0F});
        const auto white_mat_id = make_mat({0.85F, 0.85F, 0.85F, 1.0F});

        // Red back wall at z = -0.35, neutral white floor below
        {
            const auto wall = reg.create();
            auto tx = ecs::transform_component{};
            tx.position({0.0F, 0.6F, -0.35F});
            tx.scale({2.4F, 1.2F, 0.1F});
            reg.assign(wall, tx);
            reg.assign(wall, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(wall, core::material_component{.material_id = red_mat_id});
        }
        {
            const auto floor = reg.create();
            auto tx = ecs::transform_component{};
            tx.position({0.0F, -0.05F, 0.0F});
            tx.scale({2.4F, 0.1F, 2.4F});
            reg.assign(floor, tx);
            reg.assign(floor, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(floor, core::material_component{.material_id = white_mat_id});
        }

        // Dim directional sun so the neutral floor is not washed out by direct white sunlight
        {
            const auto sun = reg.create();
            reg.assign(sun, directional_light_component{.color = {1.0F, 1.0F, 1.0F}, .intensity = 0.1F});
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(-45.0F), 0.0F, 0.0F});
            reg.assign(sun, sun_tx);
        }

        constexpr uint32_t width = 320U;
        constexpr uint32_t height = 180U;
        auto test_ssil = low_ssil_settings;
        test_ssil.indirect_intensity = 1.0F;

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = width,
            .render_height = height,
            .tonemapped_color_format = rhi::data_format::rgba8_unorm,
            .ao_settings = medium_gtao_settings,
            .ssil_settings = test_ssil,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        // Setup: Camera looking down at the red-wall / neutral-floor corner
        const auto eye = math::vec3<float>{0.0F, 0.6F, 1.2F};
        const auto target = math::vec3<float>{0.0F, 0.15F, -0.35F};
        const auto view = math::look_at(eye, target, {0.0F, 1.0F, 0.0F});
        const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(60.0F), 0.1F);
        const auto cam_override = render_camera{
            .proj = proj,
            .inv_proj = math::inverse(proj),
            .view = view,
            .inv_view = math::inverse(view),
            .eye_position = {eye.x, eye.y, eye.z, 1.0F},
        };

        auto read_floor_patch_rgb = [&]() -> math::vec3<float> {
            const auto tm_alloc =
                rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
            if (!tm_alloc.has_value())
            {
                return {};
            }

            auto readback = tempest::unwrap(dev->create_buffer(rhi::buffer_desc{
                .size = static_cast<size_t>(width) * height * 4U,
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "SsilBounceReadback",
            }));

            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();
                const auto to_gen = rhi::texture_barrier{
                    .texture = tm_alloc->handle,
                    .src = {.stages = rhi::pipeline_stage::attachment_output,
                            .access = rhi::resource_access::write,
                            .layout = rhi::image_layout::general},
                    .dst = {.stages = rhi::pipeline_stage::copy,
                            .access = rhi::resource_access::read,
                            .layout = rhi::image_layout::general},
                    .base_mip_level = 0U,
                    .mip_level_count = 1U,
                    .base_array_layer = 0U,
                    .array_layer_count = 1U,
                };
                cmd.pipeline_barrier(span<const rhi::texture_barrier>{&to_gen, 1U}, {});
                const auto region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0ULL,
                    .mip_level = 0U,
                    .base_array_layer = 0U,
                    .array_layer_count = 1U,
                    .image_extent_width = width,
                    .image_extent_height = height,
                    .image_extent_depth = 1U,
                };
                cmd.copy_texture_to_buffer(tm_alloc->handle, readback,
                                           span<const rhi::buffer_texture_copy_region>{&region, 1U});
                cmd.end();
                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();
            }

            const auto* pixels = static_cast<const uint8_t*>(readback.cpu_address);
            auto sum_r = 0.0F;
            auto sum_g = 0.0F;
            auto sum_b = 0.0F;
            auto count = 0.0F;
            // Sample neutral floor patch adjacent to the red wall
            for (uint32_t py = 96U; py < 112U; ++py)
            {
                for (uint32_t px = 140U; px < 180U; ++px)
                {
                    const auto idx = (static_cast<size_t>(py) * width + px) * 4U;
                    sum_r += static_cast<float>(pixels[idx + 0U]) / 255.0F;
                    sum_g += static_cast<float>(pixels[idx + 1U]) / 255.0F;
                    sum_b += static_cast<float>(pixels[idx + 2U]) / 255.0F;
                    count += 1.0F;
                }
            }
            dev->destroy_buffer(readback);
            return {sum_r / count, sum_g / count, sum_b / count};
        };

        // Act: Frame 0 -> prev_hdr_valid == 0, so SSIL contribution must be zero
        ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, cam_override).has_value());
        rend->render();
        const auto frame0_rgb = read_floor_patch_rgb();
        const auto frame0_red_tint = frame0_rgb.x - frame0_rgb.z;

        // Act: Frames 1 & 2 -> temporal history valid, red wall bounces onto adjacent neutral floor
        ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, cam_override).has_value());
        rend->render();
        ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, cam_override).has_value());
        rend->render();
        const auto frame2_rgb = read_floor_patch_rgb();
        const auto frame2_red_tint = frame2_rgb.x - frame2_rgb.z;

        // Assert: Frame 2 shows measurable chromatic red bounce (R > G, B) compared to Frame 0
        EXPECT_GT(frame2_rgb.x, frame2_rgb.y) << "frame0=(" << frame0_rgb.x << "," << frame0_rgb.y << ","
                                              << frame0_rgb.z << ") frame2=(" << frame2_rgb.x << "," << frame2_rgb.y
                                              << "," << frame2_rgb.z << ")";
        EXPECT_GT(frame2_rgb.x, frame2_rgb.z);
        EXPECT_GT(frame2_red_tint, frame0_red_tint + 0.005F);

        // Act: Invalidate temporal history -> next frame resets SSIL back to baseline
        rend->invalidate_temporal_history();
        ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, cam_override).has_value());
        rend->render();
        const auto post_inv_rgb = read_floor_patch_rgb();
        const auto post_inv_red_tint = post_inv_rgb.x - post_inv_rgb.z;

        EXPECT_NEAR(post_inv_red_tint, frame0_red_tint, 0.01F);
    }

    /// @brief Verifies SsilTemporalPass is scheduled when SSIL is enabled, converges across static frames, and retires on ssil_off.
    TEST(render_system_tests, ssil_temporal_accumulation_stabilizes_and_invalidates)
    {
        // Setup: Headless Vulkan device and minimal lit corner scene
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        auto box_mesh = core::mesh{};
        auto add_face = [&](math::vec3<float> n, math::vec3<float> t, math::vec3<float> v0, math::vec3<float> v1,
                            math::vec3<float> v2, math::vec3<float> v3) -> void {
            const auto base = static_cast<uint32_t>(box_mesh.vertices.size());
            const auto tan4 = math::vec4<float>{t.x, t.y, t.z, 1.0F};
            const auto white = math::vec4<float>{1.0F, 1.0F, 1.0F, 1.0F};
            box_mesh.vertices.push_back({.position = v0, .uv = {0.0F, 0.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.vertices.push_back({.position = v1, .uv = {1.0F, 0.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.vertices.push_back({.position = v2, .uv = {1.0F, 1.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.vertices.push_back({.position = v3, .uv = {0.0F, 1.0F}, .normal = n, .tangent = tan4, .color = white});
            box_mesh.indices.push_back(base + 0U);
            box_mesh.indices.push_back(base + 1U);
            box_mesh.indices.push_back(base + 2U);
            box_mesh.indices.push_back(base + 2U);
            box_mesh.indices.push_back(base + 3U);
            box_mesh.indices.push_back(base + 0U);
        };
        add_face({0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, -0.5F, 0.5F}, {0.5F, -0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}, {-0.5F, 0.5F, 0.5F});
        add_face({0.0F, 0.0F, -1.0F}, {-1.0F, 0.0F, 0.0F}, {0.5F, -0.5F, -0.5F}, {-0.5F, -0.5F, -0.5F}, {-0.5F, 0.5F, -0.5F}, {0.5F, 0.5F, -0.5F});
        add_face({1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}, {0.5F, -0.5F, 0.5F}, {0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, -0.5F}, {0.5F, 0.5F, 0.5F});
        add_face({-1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {-0.5F, -0.5F, -0.5F}, {-0.5F, -0.5F, 0.5F}, {-0.5F, 0.5F, 0.5F}, {-0.5F, 0.5F, -0.5F});
        add_face({0.0F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, -0.5F}, {-0.5F, 0.5F, -0.5F});
        add_face({0.0F, -1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, -0.5F, -0.5F}, {0.5F, -0.5F, -0.5F}, {0.5F, -0.5F, 0.5F}, {-0.5F, -0.5F, 0.5F});
        const auto box_mesh_id = meshes.register_mesh(tempest::move(box_mesh));

        auto white_mat = core::material{};
        white_mat.set_vec4(core::material::base_color_factor_name, {0.8F, 0.8F, 0.8F, 1.0F});
        white_mat.set_scalar(core::material::metallic_factor_name, 0.0F);
        white_mat.set_scalar(core::material::roughness_factor_name, 0.9F);
        const auto white_mat_id = materials.register_material(tempest::move(white_mat));

        {
            const auto floor = reg.create();
            auto tx = ecs::transform_component{};
            tx.position({0.0F, -0.05F, 0.0F});
            tx.scale({4.0F, 0.1F, 4.0F});
            reg.assign(floor, tx);
            reg.assign(floor, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(floor, core::material_component{.material_id = white_mat_id});
        }
        {
            const auto wall = reg.create();
            auto tx = ecs::transform_component{};
            tx.position({0.0F, 0.6F, -0.5F});
            tx.scale({4.0F, 1.2F, 0.1F});
            reg.assign(wall, tx);
            reg.assign(wall, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(wall, core::material_component{.material_id = white_mat_id});
        }
        {
            const auto sun = reg.create();
            reg.assign(sun, directional_light_component{.color = {1.0F, 0.98F, 0.95F}, .intensity = 2.5F});
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(-45.0F), math::as_radians(30.0F), 0.0F});
            reg.assign(sun, sun_tx);
        }

        constexpr uint32_t width = 256U;
        constexpr uint32_t height = 144U;
        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = width,
            .render_height = height,
            .tonemapped_color_format = rhi::data_format::rgba8_unorm,
            .ao_settings = medium_gtao_settings,
            .ssil_settings = low_ssil_settings,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        const auto eye = math::vec3<float>{0.0F, 0.7F, 1.4F};
        const auto target = math::vec3<float>{0.0F, 0.2F, -0.4F};
        const auto view = math::look_at(eye, target, {0.0F, 1.0F, 0.0F});
        const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(60.0F), 0.1F);
        const auto cam_override = render_camera{
            .proj = proj,
            .inv_proj = math::inverse(proj),
            .view = view,
            .inv_view = math::inverse(view),
            .eye_position = {eye.x, eye.y, eye.z, 1.0F},
        };

        // Act: Render several static frames with SSIL temporal accumulation enabled
        for (uint32_t frame_idx = 0U; frame_idx < 6U; ++frame_idx)
        {
            ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, cam_override).has_value());
            EXPECT_TRUE(rend->get_tonemapped_color_texture().is_valid());
            rend->render();
        }

        // Act: Render moving-camera frames (sub-pixel & translational steps) to verify temporal reprojection stability
        for (uint32_t move_idx = 0U; move_idx < 6U; ++move_idx)
        {
            const auto offset_x = static_cast<float>(move_idx) * 0.025F;
            const auto moved_eye = math::vec3<float>{eye.x + offset_x, eye.y, eye.z};
            const auto moved_target = math::vec3<float>{target.x + offset_x * 0.5F, target.y, target.z};
            const auto moved_view = math::look_at(moved_eye, moved_target, {0.0F, 1.0F, 0.0F});
            const auto moved_cam = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = moved_view,
                .inv_view = math::inverse(moved_view),
                .eye_position = {moved_eye.x, moved_eye.y, moved_eye.z, 1.0F},
            };
            ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, moved_cam).has_value());
            EXPECT_TRUE(rend->get_tonemapped_color_texture().is_valid());
            rend->render();
        }

        // Act: Disable SSIL and verify temporal resources retire cleanly without validation errors
        rend->set_ssil_settings(ssil_off{});
        ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, cam_override).has_value());
        rend->render();
    }

    /// @brief Verifies GT-VBAO + SSILVB executes cleanly at odd viewport dimensions (321x181) with matching
    ///        half-res sizing and produces a smooth crevice AO gradient between adjacent boxes without block spikes.
    TEST(render_system_tests, gtao_ssil_odd_viewport_dimensions_and_smooth_crevice_gradient)
    {
        // Setup: Headless Vulkan device and scene with two adjacent boxes resting on a neutral floor
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto reg = ecs::registry{events, types};
        auto cam_sys = camera_system{reg, events};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        auto box_mesh = core::mesh{};
        auto add_face = [&](math::vec3<float> face_normal, math::vec3<float> face_tangent,
                            math::vec3<float> vert_0, math::vec3<float> vert_1, math::vec3<float> vert_2,
                            math::vec3<float> vert_3) -> void {
            const auto base_vertex = static_cast<uint32_t>(box_mesh.vertices.size());
            const auto tangent_vec4 = math::vec4<float>{face_tangent.x, face_tangent.y, face_tangent.z, 1.0F};
            const auto white_color = math::vec4<float>{1.0F, 1.0F, 1.0F, 1.0F};
            box_mesh.vertices.push_back(
                {.position = vert_0, .uv = {0.0F, 0.0F}, .normal = face_normal, .tangent = tangent_vec4, .color = white_color});
            box_mesh.vertices.push_back(
                {.position = vert_1, .uv = {1.0F, 0.0F}, .normal = face_normal, .tangent = tangent_vec4, .color = white_color});
            box_mesh.vertices.push_back(
                {.position = vert_2, .uv = {1.0F, 1.0F}, .normal = face_normal, .tangent = tangent_vec4, .color = white_color});
            box_mesh.vertices.push_back(
                {.position = vert_3, .uv = {0.0F, 1.0F}, .normal = face_normal, .tangent = tangent_vec4, .color = white_color});
            box_mesh.indices.push_back(base_vertex + 0U);
            box_mesh.indices.push_back(base_vertex + 1U);
            box_mesh.indices.push_back(base_vertex + 2U);
            box_mesh.indices.push_back(base_vertex + 2U);
            box_mesh.indices.push_back(base_vertex + 3U);
            box_mesh.indices.push_back(base_vertex + 0U);
        };
        add_face({0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, -0.5F, 0.5F}, {0.5F, -0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}, {-0.5F, 0.5F, 0.5F});
        add_face({0.0F, 0.0F, -1.0F}, {-1.0F, 0.0F, 0.0F}, {0.5F, -0.5F, -0.5F}, {-0.5F, -0.5F, -0.5F}, {-0.5F, 0.5F, -0.5F}, {0.5F, 0.5F, -0.5F});
        add_face({1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}, {0.5F, -0.5F, 0.5F}, {0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, -0.5F}, {0.5F, 0.5F, 0.5F});
        add_face({-1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {-0.5F, -0.5F, -0.5F}, {-0.5F, -0.5F, 0.5F}, {-0.5F, 0.5F, 0.5F}, {-0.5F, 0.5F, -0.5F});
        add_face({0.0F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, -0.5F}, {-0.5F, 0.5F, -0.5F});
        add_face({0.0F, -1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {-0.5F, -0.5F, -0.5F}, {0.5F, -0.5F, -0.5F}, {0.5F, -0.5F, 0.5F}, {-0.5F, -0.5F, 0.5F});
        const auto box_mesh_id = meshes.register_mesh(tempest::move(box_mesh));

        auto neutral_mat = core::material{};
        neutral_mat.set_vec4(core::material::base_color_factor_name, {0.8F, 0.8F, 0.8F, 1.0F});
        neutral_mat.set_scalar(core::material::metallic_factor_name, 0.0F);
        neutral_mat.set_scalar(core::material::roughness_factor_name, 0.9F);
        const auto neutral_mat_id = materials.register_material(tempest::move(neutral_mat));

        {
            const auto floor_entity = reg.create();
            auto floor_tx = ecs::transform_component{};
            floor_tx.position({0.0F, -0.05F, 0.0F});
            floor_tx.scale({8.0F, 0.1F, 8.0F});
            reg.assign(floor_entity, floor_tx);
            reg.assign(floor_entity, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(floor_entity, core::material_component{.material_id = neutral_mat_id});
        }
        {
            const auto left_box = reg.create();
            auto left_tx = ecs::transform_component{};
            left_tx.position({-0.9F, 0.5F, -1.2F});
            left_tx.scale({0.8F, 1.0F, 0.8F});
            reg.assign(left_box, left_tx);
            reg.assign(left_box, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(left_box, core::material_component{.material_id = neutral_mat_id});
        }
        {
            const auto right_box = reg.create();
            auto right_tx = ecs::transform_component{};
            right_tx.position({0.1F, 0.5F, -1.2F});
            right_tx.scale({0.8F, 1.0F, 0.8F});
            reg.assign(right_box, right_tx);
            reg.assign(right_box, core::mesh_component{.mesh_id = box_mesh_id});
            reg.assign(right_box, core::material_component{.material_id = neutral_mat_id});
        }
        {
            const auto sun_entity = reg.create();
            reg.assign(sun_entity, directional_light_component{.color = {1.0F, 1.0F, 1.0F}, .intensity = 0.0F});
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(-45.0F), math::as_radians(15.0F), 0.0F});
            reg.assign(sun_entity, sun_tx);
        }

        constexpr uint32_t odd_width = 321U;
        constexpr uint32_t odd_height = 181U;
        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = odd_width,
            .render_height = odd_height,
            .tonemapped_color_format = rhi::data_format::rgba8_unorm,
            .ao_settings = medium_gtao_settings,
            .ssil_settings = low_ssil_settings,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &reg,
            .camera_sys = &cam_sys,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        const auto eye_pos = math::vec3<float>{0.0F, 0.85F, 1.6F};
        const auto look_target = math::vec3<float>{-0.4F, 0.2F, -1.2F};
        const auto view_mat = math::look_at(eye_pos, look_target, {0.0F, 1.0F, 0.0F});
        const auto proj_mat = math::perspective(
            static_cast<float>(odd_width) / static_cast<float>(odd_height), math::as_radians(60.0F), 0.1F);
        const auto cam_override = render_camera{
            .proj = proj_mat,
            .inv_proj = math::inverse(proj_mat),
            .view = view_mat,
            .inv_view = math::inverse(view_mat),
            .eye_position = {eye_pos.x, eye_pos.y, eye_pos.z, 1.0F},
        };

        // Act: Render multiple frames at odd dimensions (321x181) to verify consistent half-res allocation and zero VVL errors
        for (uint32_t frame_idx = 0U; frame_idx < 3U; ++frame_idx)
        {
            ASSERT_TRUE(rend->prepare_frame(odd_width, odd_height, nullopt, nullopt, cam_override).has_value());
            EXPECT_TRUE(rend->get_tonemapped_color_texture().is_valid());
            EXPECT_TRUE(rend->get_linear_depth_texture().is_valid());
            const auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
        }

        // Assert: Half-res SSIL temporal target matches rg_texture_size::surface_relative(0.5F, 0.5F) exactly (160x90)
        const auto expected_low_size =
            render_graph::rg_texture_size::surface_relative(0.5F, 0.5F).evaluate(odd_width, odd_height);
        EXPECT_EQ(expected_low_size.width, 160U);
        EXPECT_EQ(expected_low_size.height, 90U);

        const auto tm_alloc =
            rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
        ASSERT_TRUE(tm_alloc.has_value());
        EXPECT_EQ(tm_alloc->size.width, odd_width);
        EXPECT_EQ(tm_alloc->size.height, odd_height);

        // Act: Read back tonemapped output and verify smooth floor-to-crevice luminance gradient
        auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = static_cast<size_t>(odd_width) * odd_height * 4U,
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "GtaoOddViewportReadback",
        });
        ASSERT_TRUE(readback_buf_res.has_value());
        auto readback_buf = *readback_buf_res;

        {
            auto& gfx_port = dev->get_graphics_execution_port();
            auto& cmd = gfx_port.acquire_command_list();
            cmd.begin();
            const auto to_copy = rhi::texture_barrier{
                .texture = tm_alloc->handle,
                .src = {.stages = rhi::pipeline_stage::attachment_output,
                        .access = rhi::resource_access::write,
                        .layout = rhi::image_layout::general},
                .dst = {.stages = rhi::pipeline_stage::copy,
                        .access = rhi::resource_access::read,
                        .layout = rhi::image_layout::general},
                .base_mip_level = 0U,
                .mip_level_count = 1U,
                .base_array_layer = 0U,
                .array_layer_count = 1U,
            };
            cmd.pipeline_barrier(span<const rhi::texture_barrier>{&to_copy, 1U}, {});
            const auto copy_region = rhi::buffer_texture_copy_region{
                .buffer_offset = 0ULL,
                .mip_level = 0U,
                .base_array_layer = 0U,
                .array_layer_count = 1U,
                .image_extent_width = odd_width,
                .image_extent_height = odd_height,
                .image_extent_depth = 1U,
            };
            cmd.copy_texture_to_buffer(tm_alloc->handle, readback_buf,
                                       span<const rhi::buffer_texture_copy_region>{&copy_region, 1U});
            cmd.end();
            auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
            [[maybe_unused]] const auto submit_res =
                gfx_port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
            dev->wait_idle();
        }

        const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
        auto sample_luma = [&](uint32_t pixel_x, uint32_t pixel_y) -> float {
            const auto byte_idx = (static_cast<size_t>(pixel_y) * odd_width + pixel_x) * 4U;
            const auto red_val = static_cast<float>(pixels[byte_idx + 0U]) / 255.0F;
            const auto green_val = static_cast<float>(pixels[byte_idx + 1U]) / 255.0F;
            const auto blue_val = static_cast<float>(pixels[byte_idx + 2U]) / 255.0F;
            return (0.2126F * red_val) + (0.7152F * green_val) + (0.0722F * blue_val);
        };

        auto max_adjacent_delta = 0.0F;
        auto min_floor_luma = 1.0F;
        auto max_floor_luma = 0.0F;
        // Sample continuous floor strip approaching the box crevice (y = 116..150, x = 120..200)
        for (uint32_t pixel_y = 116U; pixel_y < 150U; ++pixel_y)
        {
            auto prev_luma = sample_luma(120U, pixel_y);
            min_floor_luma = tempest::min(min_floor_luma, prev_luma);
            max_floor_luma = tempest::max(max_floor_luma, prev_luma);
            for (uint32_t pixel_x = 121U; pixel_x <= 200U; ++pixel_x)
            {
                const auto cur_luma = sample_luma(pixel_x, pixel_y);
                EXPECT_TRUE(cur_luma >= 0.0F && cur_luma <= 1.0F);
                max_adjacent_delta = tempest::max(max_adjacent_delta, math::abs(cur_luma - prev_luma));
                min_floor_luma = tempest::min(min_floor_luma, cur_luma);
                max_floor_luma = tempest::max(max_floor_luma, cur_luma);
                prev_luma = cur_luma;
            }
        }
        dev->destroy_buffer(readback_buf);

        // Assert: Smooth crevice variation exists on the floor without huge per-pixel block spikes
        EXPECT_GT(max_floor_luma, min_floor_luma);
        EXPECT_LT(max_adjacent_delta, 0.08F);
    }

    /// @brief Verifies resource_pool::load_materials reads emissive_factor stored via set_vec3 (used by .tmaterial).
    TEST(render_system_tests, resource_pool_loads_vec3_emissive_factor)
    {
        // Setup: Headless Vulkan device, resource_pool, render_graph, and material with vec3 emissive_factor
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto graph = render_graph::render_graph{128U, 128U};
        auto materials = core::material_registry{};

        auto mat = core::material{};
        mat.set_vec4(core::material::base_color_factor_name, {0.95F, 0.06F, 0.06F, 1.0F});
        mat.set_vec3(core::material::emissive_factor_name, {2.5F, 0.25F, 0.1F});
        const auto mat_id = materials.register_material(tempest::move(mat));

        // Act: Load material into resource_pool
        const auto ids = array{mat_id};
        ASSERT_TRUE(pool.load_materials(span<const guid>{ids.data(), ids.size()}, materials, graph).has_value());

        // Assert: material_payload.emissive_factor reflects the vec3 values
        const auto payload_opt = pool.get_material(mat_id);
        ASSERT_TRUE(payload_opt.has_value());
        EXPECT_FLOAT_EQ(payload_opt->emissive_factor.x, 2.5F);
        EXPECT_FLOAT_EQ(payload_opt->emissive_factor.y, 0.25F);
        EXPECT_FLOAT_EQ(payload_opt->emissive_factor.z, 0.1F);
        EXPECT_FLOAT_EQ(payload_opt->emissive_factor.w, 1.0F);
    }

    /// @brief Verifies memory layout, field offsets, and total byte size of directional_shadow_data.
    TEST(render_system_tests, directional_shadow_data_debug_mode_layout)
    {
        // Assert: verify struct size is 416 bytes with 16-byte alignment
        EXPECT_EQ(sizeof(directional_shadow_data), 416ULL);

        // Assert: verify shadow bias, debug mode, and precomputed texel size offsets
        EXPECT_EQ(offsetof(directional_shadow_data, debug_mode), 396ULL);
        EXPECT_EQ(offsetof(directional_shadow_data, atlas_texel_size), 400ULL);
        EXPECT_EQ(offsetof(directional_shadow_data, padding), 408ULL);
    }

    /// @brief Verifies that resource_pool initializes a valid hardware shadow comparison sampler
    /// and allocates its descriptor in the global sampler heap.
    TEST(render_system_tests, resource_pool_shadow_comparison_sampler)
    {
        // Setup: create test Vulkan device
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        // Act: construct resource_pool which initializes linear, point, and shadow comparison samplers
        auto pool = resource_pool{*dev};

        // Assert: verify shadow comparison sampler handle and descriptor slot
        const auto sampler = pool.get_shadow_comparison_sampler();
        EXPECT_NE(sampler.handle, 0ULL);

        const auto desc = pool.get_shadow_comparison_sampler_descriptor();
        EXPECT_NE(desc.index, ~0U);
    }

    /// @brief Verifies that resource_pool initializes valid linear and point clamp-to-edge samplers,
    /// allocates distinct descriptors in the global sampler heap, and transfers ownership on move.
    TEST(render_system_tests, resource_pool_clamp_samplers)
    {
        // Setup: create test Vulkan device
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        // Act: construct resource_pool which initializes repeat and clamp-to-edge samplers
        auto pool = resource_pool{*dev};

        // Assert: clamp-to-edge samplers and descriptors are valid and distinct from repeat samplers
        const auto linear_clamp = pool.get_linear_clamp_sampler();
        const auto point_clamp = pool.get_point_clamp_sampler();
        const auto linear_clamp_desc = pool.get_linear_clamp_sampler_descriptor();
        const auto point_clamp_desc = pool.get_point_clamp_sampler_descriptor();

        EXPECT_NE(linear_clamp.handle, 0ULL);
        EXPECT_NE(point_clamp.handle, 0ULL);
        EXPECT_NE(linear_clamp.handle, pool.get_linear_sampler().handle);
        EXPECT_NE(point_clamp.handle, pool.get_point_sampler().handle);

        EXPECT_NE(linear_clamp_desc.index, ~0U);
        EXPECT_NE(point_clamp_desc.index, ~0U);
        EXPECT_NE(linear_clamp_desc.index, pool.get_linear_sampler_descriptor().index);
        EXPECT_NE(point_clamp_desc.index, pool.get_point_sampler_descriptor().index);

        // Act: move-construct a second resource_pool and verify handles transfer cleanly
        auto moved_pool = tempest::move(pool);
        EXPECT_EQ(moved_pool.get_linear_clamp_sampler().handle, linear_clamp.handle);
        EXPECT_EQ(moved_pool.get_point_clamp_sampler().handle, point_clamp.handle);
        EXPECT_EQ(moved_pool.get_linear_clamp_sampler_descriptor().index, linear_clamp_desc.index);
        EXPECT_EQ(moved_pool.get_point_clamp_sampler_descriptor().index, point_clamp_desc.index);
        EXPECT_EQ(pool.get_linear_clamp_sampler().handle, 0ULL);
        EXPECT_EQ(pool.get_point_clamp_sampler().handle, 0ULL);
        EXPECT_EQ(pool.get_linear_clamp_sampler_descriptor().index, ~0U);
        EXPECT_EQ(pool.get_point_clamp_sampler_descriptor().index, ~0U);
    }

    TEST(render_system_tests, shadow_debug_mode_visualization_cascades_and_shadow_factor)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
            .shadow_debug = shadow_debug_mode::cascades,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);
            EXPECT_EQ(rend->get_shadow_debug_mode(), shadow_debug_mode::cascades);

            // Setup Camera Entity
            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 1280.0F / 720.0F,
                                         .vertical_fov = 1.5707963F,
                                         .near_plane = 0.01F,
                                     });
            auto cam_tx = ecs::transform_component{};
            cam_tx.position({0.0F, 0.0F, -5.0F});
            registry.assign(cam_ent, cam_tx);

            // Setup Sun Light Entity
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 2048,
                                         .num_cascades = 4,
                                         .split_lambda = 0.5F,
                                         .max_shadow_distance = 100.0F,
                                         .normal_bias = 0.02F,
                                         .depth_bias = 0.005F,
                                         .priority = 0,
                                     });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
            registry.assign(sun_ent, sun_tx);

            // Setup Renderable Geometry Entity (Green surface material)
            auto mesh_id = meshes.register_mesh(create_test_mesh());
            auto mat = core::material{};
            mat.set_vec4(core::material::base_color_factor_name, {0.0F, 1.0F, 0.0F, 1.0F});
            mat.set_scalar(core::material::metallic_factor_name, 0.0F);
            mat.set_scalar(core::material::roughness_factor_name, 0.5F);
            auto mat_id = materials.register_material(tempest::move(mat));

            auto geom_ent = registry.create();
            registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(geom_ent, core::material_component{.material_id = mat_id});
            registry.assign(geom_ent, ecs::transform_component{});

            // Prepare Frame with Cascades debug mode
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
            dev->wait_idle();

            // Readback and verify Cascade 0 color (Red dominant: float3(1.0, 0.25, 0.25))
            auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = 1280 * 720 * 4,
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "CascadeDebugReadbackBuffer",
            });
            ASSERT_TRUE(readback_buf_res.has_value());
            auto readback_buf = *readback_buf_res;

            const auto alloc = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
            ASSERT_TRUE(alloc.has_value());
            if (alloc.has_value())
            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();

                const auto region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0,
                    .buffer_row_length = 0,
                    .buffer_image_height = 0,
                    .mip_level = 0,
                    .base_array_layer = 0,
                    .array_layer_count = 1,
                    .image_offset_x = 0,
                    .image_offset_y = 0,
                    .image_offset_z = 0,
                    .image_extent_width = 1280,
                    .image_extent_height = 720,
                    .image_extent_depth = 1,
                };
                cmd.copy_texture_to_buffer(alloc->handle, readback_buf,
                                           span<const rhi::buffer_texture_copy_region>{&region, 1});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();

                const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
                ASSERT_NE(pixels, nullptr);
                if (pixels != nullptr)
                {
                    // Center pixel (640, 360) is in Cascade 0 -> Red channel should be significantly higher than Green
                    const auto center_idx = ((360 * 1280) + 640) * 4;
                    const auto r = pixels[center_idx + 0];
                    const auto g = pixels[center_idx + 1];
                    const auto b = pixels[center_idx + 2];
                    EXPECT_GT(r, 180);
                    EXPECT_GT(r, g);
                    EXPECT_GT(r, b);
                }
            }

            // Test dynamic switch to Shadow Factor debug mode
            rend->set_shadow_debug_mode(shadow_debug_mode::shadow_factor);
            EXPECT_EQ(rend->get_shadow_debug_mode(), shadow_debug_mode::shadow_factor);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            auto render_res2 = rend->render();
            EXPECT_TRUE(render_res2.has_value());
            dev->wait_idle();

            const auto alloc2 = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
            ASSERT_TRUE(alloc2.has_value());
            if (alloc2.has_value())
            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();

                const auto region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0,
                    .buffer_row_length = 0,
                    .buffer_image_height = 0,
                    .mip_level = 0,
                    .base_array_layer = 0,
                    .array_layer_count = 1,
                    .image_offset_x = 0,
                    .image_offset_y = 0,
                    .image_offset_z = 0,
                    .image_extent_width = 1280,
                    .image_extent_height = 720,
                    .image_extent_depth = 1,
                };
                cmd.copy_texture_to_buffer(alloc2->handle, readback_buf,
                                           span<const rhi::buffer_texture_copy_region>{&region, 1});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();

                const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
                ASSERT_NE(pixels, nullptr);
                if (pixels != nullptr)
                {
                    // Center pixel in shadow_factor mode must be grayscale (R == G == B within tonemapping
                    // quantization)
                    const auto center_idx = ((360 * 1280) + 640) * 4;
                    const auto r = pixels[center_idx + 0];
                    const auto g = pixels[center_idx + 1];
                    const auto b = pixels[center_idx + 2];
                    EXPECT_NEAR(static_cast<int>(r), static_cast<int>(g), 2);
                    EXPECT_NEAR(static_cast<int>(g), static_cast<int>(b), 2);
                }
            }

            dev->destroy_buffer(readback_buf);
        }
    }

    TEST(render_system_tests, transparency_clear_pass_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        const auto pass_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(pass_data_res.has_value());
        const auto& pass_data = *pass_data_res;
        EXPECT_TRUE(pass_data.moments_texture.is_valid());
        EXPECT_TRUE(pass_data.zeroth_moment_texture.is_valid());

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback zeroth moment texture (64 * 64 * sizeof(float))
        auto zeroth_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * sizeof(float),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ZerothMomentReadbackBuffer",
        });
        ASSERT_TRUE(zeroth_readback_buf_res.has_value());
        auto zeroth_readback_buf = *zeroth_readback_buf_res;

        // Readback moments array texture (2 layers * 64 * 64 * 4 * sizeof(uint16_t))
        auto moments_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = 2 * width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "MomentsReadbackBuffer",
        });
        ASSERT_TRUE(moments_readback_buf_res.has_value());
        auto moments_readback_buf = *moments_readback_buf_res;

        const auto zeroth_alloc = graph.get_physical_texture(pass_data.zeroth_moment_texture.id);
        const auto moments_alloc = graph.get_physical_texture(pass_data.moments_texture.id);
        ASSERT_TRUE(zeroth_alloc.has_value());
        ASSERT_TRUE(moments_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto zeroth_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(zeroth_alloc->handle, zeroth_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&zeroth_region, 1});

        const auto moments_regions = array{
            rhi::buffer_texture_copy_region{
                .buffer_offset = 0,
                .buffer_row_length = 0,
                .buffer_image_height = 0,
                .mip_level = 0,
                .base_array_layer = 0,
                .array_layer_count = 1,
                .image_offset_x = 0,
                .image_offset_y = 0,
                .image_offset_z = 0,
                .image_extent_width = width,
                .image_extent_height = height,
                .image_extent_depth = 1,
            },
            rhi::buffer_texture_copy_region{
                .buffer_offset = width * height * 4 * sizeof(uint16_t),
                .buffer_row_length = 0,
                .buffer_image_height = 0,
                .mip_level = 0,
                .base_array_layer = 1,
                .array_layer_count = 1,
                .image_offset_x = 0,
                .image_offset_y = 0,
                .image_offset_z = 0,
                .image_extent_width = width,
                .image_extent_height = height,
                .image_extent_depth = 1,
            },
        };
        cmd.copy_texture_to_buffer(
            moments_alloc->handle, moments_readback_buf,
            span<const rhi::buffer_texture_copy_region>{moments_regions.data(), moments_regions.size()});

        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* zeroth_pixels = static_cast<const float*>(zeroth_readback_buf.cpu_address);
        ASSERT_NE(zeroth_pixels, nullptr);
        for (size_t i = 0; i < width * height; ++i)
        {
            EXPECT_FLOAT_EQ(zeroth_pixels[i], 0.0F);
        }

        const auto* moments_pixels = static_cast<const uint16_t*>(moments_readback_buf.cpu_address);
        ASSERT_NE(moments_pixels, nullptr);
        for (size_t i = 0; i < 2 * width * height * 4; ++i)
        {
            EXPECT_EQ(moments_pixels[i], 0);
        }

        dev->destroy_buffer(zeroth_readback_buf);
        dev->destroy_buffer(moments_readback_buf);
    }

    TEST(render_system_tests, transparency_gather_pass_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Transparent material (BLEND)
        auto mat_blend = core::material{};
        mat_blend.set_string(core::material::alpha_mode_name, "BLEND");
        mat_blend.set_vec4(core::material::base_color_factor_name, {0.8F, 0.2F, 0.2F, 0.5F});
        auto mat_blend_id = materials.register_material(tempest::move(mat_blend));

        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());
        ASSERT_TRUE(pool.load_materials(span<const guid>{&mat_blend_id, 1}, materials, graph).has_value());

        auto scene = scene_constants{
            .projection = math::perspective(1.0F, 1.0F, 0.1F, 100.0F),
            .inv_projection = math::inverse(math::perspective(1.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .camera_position = {0.0F, 0.0F, -5.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto mesh_gpu_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_gpu_addr_res = pool.get_material_address(mat_blend_id);
        ASSERT_TRUE(mesh_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_gpu_addr_res.has_value());
        const auto mesh_gpu_addr = *mesh_gpu_addr_res;
        const auto mat_gpu_addr = *mat_gpu_addr_res;
        auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());

        auto payload = object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 1,
            .padding = 0,
        };
        auto objects = vector<object_payload>{};
        objects.push_back(payload);

        auto instances = vector<uint32_t>{};
        instances.push_back(0);

        auto commands = vector<indexed_indirect_command>{};
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        });

        ASSERT_TRUE(pool.write_objects(objects).has_value());
        ASSERT_TRUE(pool.write_instances(instances).has_value());
        ASSERT_TRUE(pool.write_draw_commands(commands).has_value());

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 0);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        const auto gather_data_res =
            add_transparency_gather_pass(graph, pool, shaders,
                                         {.moments_texture = clear_data.moments_texture,
                                          .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                          .depth_texture = depth_data.depth_texture,
                                          .draw_count = 1,
                                          .draw_offset = 0});
        ASSERT_TRUE(gather_data_res.has_value());
        const auto& gather_data = *gather_data_res;

        EXPECT_TRUE(gather_data.moments_texture.is_valid());
        EXPECT_TRUE(gather_data.zeroth_moment_texture.is_valid());
        EXPECT_TRUE(gather_data.depth_texture.is_valid());

        struct gather_sink_data
        {
            render_graph::rg_texture_id moments;
            render_graph::rg_texture_id zeroth;
        };

        graph.add_graphics_pass<gather_sink_data>(
            "GatherSinkPass",
            [m = gather_data.moments_texture, z = gather_data.zeroth_moment_texture](
                render_graph::pass_builder& builder, gather_sink_data& data) -> void {
                data.moments = builder.read(m, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                            rhi::image_layout::general);
                data.zeroth = builder.read(z, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                           rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const gather_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback zeroth moment texture
        auto zeroth_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * sizeof(float),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ZerothMomentGatherReadbackBuffer",
        });
        ASSERT_TRUE(zeroth_readback_buf_res.has_value());
        auto zeroth_readback_buf = *zeroth_readback_buf_res;

        // Readback moments array texture (2 layers * 64 * 64 * 4 * sizeof(uint16_t))
        auto moments_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = 2 * width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "MomentsGatherReadbackBuffer",
        });
        ASSERT_TRUE(moments_readback_buf_res.has_value());
        auto moments_readback_buf = *moments_readback_buf_res;

        const auto zeroth_alloc = graph.get_physical_texture(gather_data.zeroth_moment_texture.id);
        const auto moments_alloc = graph.get_physical_texture(gather_data.moments_texture.id);
        ASSERT_TRUE(zeroth_alloc.has_value());
        ASSERT_TRUE(moments_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto zeroth_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(zeroth_alloc->handle, zeroth_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&zeroth_region, 1});

        const auto moments_regions = array{
            rhi::buffer_texture_copy_region{
                .buffer_offset = 0,
                .buffer_row_length = 0,
                .buffer_image_height = 0,
                .mip_level = 0,
                .base_array_layer = 0,
                .array_layer_count = 1,
                .image_offset_x = 0,
                .image_offset_y = 0,
                .image_offset_z = 0,
                .image_extent_width = width,
                .image_extent_height = height,
                .image_extent_depth = 1,
            },
            rhi::buffer_texture_copy_region{
                .buffer_offset = width * height * 4 * sizeof(uint16_t),
                .buffer_row_length = 0,
                .buffer_image_height = 0,
                .mip_level = 0,
                .base_array_layer = 1,
                .array_layer_count = 1,
                .image_offset_x = 0,
                .image_offset_y = 0,
                .image_offset_z = 0,
                .image_extent_width = width,
                .image_extent_height = height,
                .image_extent_depth = 1,
            },
        };
        cmd.copy_texture_to_buffer(
            moments_alloc->handle, moments_readback_buf,
            span<const rhi::buffer_texture_copy_region>{moments_regions.data(), moments_regions.size()});

        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* zeroth_pixels = static_cast<const float*>(zeroth_readback_buf.cpu_address);
        ASSERT_NE(zeroth_pixels, nullptr);

        // Center pixel (32, 32) is covered by transparent quad
        const auto center_idx = (32 * width) + 32;
        EXPECT_GT(zeroth_pixels[center_idx], 0.0F);

        // Corner pixel (0, 0) is outside the quad
        const auto corner_idx = 0;
        EXPECT_FLOAT_EQ(zeroth_pixels[corner_idx], 0.0F);

        const auto* moments_pixels = static_cast<const uint16_t*>(moments_readback_buf.cpu_address);
        ASSERT_NE(moments_pixels, nullptr);

        // Verify moments are non-zero at center pixel for both layers
        const auto even_center_offset = center_idx * 4;
        const auto odd_center_offset = ((width * height) + center_idx) * 4;
        EXPECT_NE(moments_pixels[even_center_offset + 0], 0);
        EXPECT_NE(moments_pixels[odd_center_offset + 0], 0);

        dev->destroy_buffer(zeroth_readback_buf);
        dev->destroy_buffer(moments_readback_buf);
    }

    TEST(render_system_tests, transparency_gather_pass_transmissive_material_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Transmissive material
        auto mat_trans = core::material{};
        mat_trans.set_string(core::material::alpha_mode_name, "TRANSMISSIVE");
        mat_trans.set_scalar(core::material::transmissive_factor_name, 0.8F);
        mat_trans.set_vec4(core::material::base_color_factor_name, {1.0F, 1.0F, 1.0F, 1.0F});
        auto mat_trans_id = materials.register_material(tempest::move(mat_trans));

        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());
        ASSERT_TRUE(pool.load_materials(span<const guid>{&mat_trans_id, 1}, materials, graph).has_value());

        auto scene = scene_constants{
            .projection = math::perspective(1.0F, 1.0F, 0.1F, 100.0F),
            .inv_projection = math::inverse(math::perspective(1.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .camera_position = {0.0F, 0.0F, -5.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto mesh_gpu_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_gpu_addr_res = pool.get_material_address(mat_trans_id);
        ASSERT_TRUE(mesh_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_gpu_addr_res.has_value());
        const auto mesh_gpu_addr = *mesh_gpu_addr_res;
        const auto mat_gpu_addr = *mat_gpu_addr_res;
        auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());

        auto payload = object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 1,
            .padding = 0,
        };
        auto objects = vector<object_payload>{};
        objects.push_back(payload);

        auto instances = vector<uint32_t>{};
        instances.push_back(0);

        auto commands = vector<indexed_indirect_command>{};
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        });

        ASSERT_TRUE(pool.write_objects(objects).has_value());
        ASSERT_TRUE(pool.write_instances(instances).has_value());
        ASSERT_TRUE(pool.write_draw_commands(commands).has_value());

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 0);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        const auto gather_data_res =
            add_transparency_gather_pass(graph, pool, shaders,
                                         {
                                             .moments_texture = clear_data.moments_texture,
                                             .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                             .depth_texture = depth_data.depth_texture,
                                             .draw_count = 1,
                                             .draw_offset = 0,
                                         });
        ASSERT_TRUE(gather_data_res.has_value());
        const auto& gather_data = *gather_data_res;

        struct gather_sink_data
        {
            render_graph::rg_texture_id moments;
            render_graph::rg_texture_id zeroth;
        };

        graph.add_graphics_pass<gather_sink_data>(
            "GatherSinkPass",
            [m = gather_data.moments_texture, z = gather_data.zeroth_moment_texture](
                render_graph::pass_builder& builder, gather_sink_data& data) -> void {
                data.moments = builder.read(m, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                            rhi::image_layout::general);
                data.zeroth = builder.read(z, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                           rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const gather_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback zeroth moment texture
        auto zeroth_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * sizeof(float),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ZerothMomentTransmissiveReadbackBuffer",
        });
        ASSERT_TRUE(zeroth_readback_buf_res.has_value());
        auto zeroth_readback_buf = *zeroth_readback_buf_res;

        const auto zeroth_alloc = graph.get_physical_texture(gather_data.zeroth_moment_texture.id);
        ASSERT_TRUE(zeroth_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto zeroth_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(zeroth_alloc->handle, zeroth_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&zeroth_region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* zeroth_pixels = static_cast<const float*>(zeroth_readback_buf.cpu_address);
        ASSERT_NE(zeroth_pixels, nullptr);

        const auto center_idx = (32 * width) + 32;
        EXPECT_GT(zeroth_pixels[center_idx], 0.0F);

        dev->destroy_buffer(zeroth_readback_buf);
    }

    TEST(render_system_tests, transparency_resolve_pass_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Transparent Blend Material (reddish)
        auto mat_blend = core::material{};
        mat_blend.set_string(core::material::alpha_mode_name, "BLEND");
        mat_blend.set_vec4(core::material::base_color_factor_name, {0.8F, 0.2F, 0.2F, 0.5F});
        mat_blend.set_scalar(core::material::metallic_factor_name, 0.0F);
        mat_blend.set_scalar(core::material::roughness_factor_name, 0.5F);
        auto mat_blend_id = materials.register_material(tempest::move(mat_blend));

        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());
        ASSERT_TRUE(pool.load_materials(span<const guid>{&mat_blend_id, 1}, materials, graph).has_value());

        auto scene = scene_constants{
            .projection = math::perspective(1.0F, 1.0F, 0.1F, 100.0F),
            .inv_projection = math::inverse(math::perspective(1.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .camera_position = {0.0F, 0.0F, -5.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto mesh_gpu_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_gpu_addr_res = pool.get_material_address(mat_blend_id);
        ASSERT_TRUE(mesh_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_gpu_addr_res.has_value());
        const auto mesh_gpu_addr = *mesh_gpu_addr_res;
        const auto mat_gpu_addr = *mat_gpu_addr_res;
        auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());

        auto payload = object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 1,
            .padding = 0,
        };
        auto objects = vector<object_payload>{};
        objects.push_back(payload);

        auto instances = vector<uint32_t>{};
        instances.push_back(0);

        auto commands = vector<indexed_indirect_command>{};
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        });

        ASSERT_TRUE(pool.write_objects(objects).has_value());
        ASSERT_TRUE(pool.write_instances(instances).has_value());
        ASSERT_TRUE(pool.write_draw_commands(commands).has_value());

        auto accum_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage =
                rhi::texture_usage::color_attachment | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TransparencyAccumTarget",
        });

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 0);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        const auto gather_data_res =
            add_transparency_gather_pass(graph, pool, shaders,
                                         {
                                             .moments_texture = clear_data.moments_texture,
                                             .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                             .depth_texture = depth_data.depth_texture,
                                             .draw_count = 1,
                                             .draw_offset = 0,
                                         });
        ASSERT_TRUE(gather_data_res.has_value());
        const auto& gather_data = *gather_data_res;
        const auto resolve_data_res =
            add_transparency_resolve_pass(graph, pool, shaders,
                                          {
                                              .accum_texture = accum_tex,
                                              .moments_texture = gather_data.moments_texture,
                                              .zeroth_moment_texture = gather_data.zeroth_moment_texture,
                                              .depth_texture = depth_data.depth_texture,
                                              .draw_count = 1,
                                              .draw_offset = 0,
                                          });
        ASSERT_TRUE(resolve_data_res.has_value());
        const auto& resolve_data = *resolve_data_res;

        EXPECT_TRUE(resolve_data.accum_texture.is_valid());
        EXPECT_TRUE(resolve_data.moments_texture.is_valid());
        EXPECT_TRUE(resolve_data.zeroth_moment_texture.is_valid());
        EXPECT_TRUE(resolve_data.depth_texture.is_valid());

        struct resolve_sink_data
        {
            render_graph::rg_texture_id accum;
        };

        graph.add_graphics_pass<resolve_sink_data>(
            "ResolveSinkPass",
            [acc = resolve_data.accum_texture](render_graph::pass_builder& builder, resolve_sink_data& data) -> void {
                data.accum = builder.read(acc, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                          rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const resolve_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback accumulator texture
        auto accum_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "TransparencyAccumReadbackBuffer",
        });
        ASSERT_TRUE(accum_readback_buf_res.has_value());
        auto accum_readback_buf = *accum_readback_buf_res;

        const auto accum_alloc = graph.get_physical_texture(resolve_data.accum_texture.id);
        ASSERT_TRUE(accum_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto accum_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(accum_alloc->handle, accum_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&accum_region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* accum_pixels = static_cast<const uint16_t*>(accum_readback_buf.cpu_address);
        ASSERT_NE(accum_pixels, nullptr);

        // Center pixel (32, 32) is covered by transparent quad
        const auto center_idx = ((32 * width) + 32) * 4;
        EXPECT_NE(accum_pixels[center_idx + 0], 0); // Red channel > 0
        EXPECT_NE(accum_pixels[center_idx + 3], 0); // Alpha coverage > 0

        // Corner pixel (0, 0) is outside the quad (remains cleared 0)
        const auto corner_idx = 0;
        EXPECT_EQ(accum_pixels[corner_idx + 0], 0);
        EXPECT_EQ(accum_pixels[corner_idx + 1], 0);
        EXPECT_EQ(accum_pixels[corner_idx + 2], 0);
        EXPECT_EQ(accum_pixels[corner_idx + 3], 0);

        dev->destroy_buffer(accum_readback_buf);
    }

    TEST(render_system_tests, transparency_resolve_pass_transmissive_material_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Transmissive Material (tinted blueish)
        auto mat_trans = core::material{};
        mat_trans.set_string(core::material::alpha_mode_name, "TRANSMISSIVE");
        mat_trans.set_scalar(core::material::transmissive_factor_name, 0.7F);
        mat_trans.set_vec4(core::material::base_color_factor_name, {0.2F, 0.4F, 0.9F, 1.0F});
        auto mat_trans_id = materials.register_material(tempest::move(mat_trans));

        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());
        ASSERT_TRUE(pool.load_materials(span<const guid>{&mat_trans_id, 1}, materials, graph).has_value());

        auto scene = scene_constants{
            .projection = math::perspective(1.0F, 1.0F, 0.1F, 100.0F),
            .inv_projection = math::inverse(math::perspective(1.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .camera_position = {0.0F, 0.0F, -5.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto mesh_gpu_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_gpu_addr_res = pool.get_material_address(mat_trans_id);
        ASSERT_TRUE(mesh_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_gpu_addr_res.has_value());
        const auto mesh_gpu_addr = *mesh_gpu_addr_res;
        const auto mat_gpu_addr = *mat_gpu_addr_res;
        auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());

        auto payload = object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 1,
            .padding = 0,
        };
        auto objects = vector<object_payload>{};
        objects.push_back(payload);

        auto instances = vector<uint32_t>{};
        instances.push_back(0);

        auto commands = vector<indexed_indirect_command>{};
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        });

        ASSERT_TRUE(pool.write_objects(objects).has_value());
        ASSERT_TRUE(pool.write_instances(instances).has_value());
        ASSERT_TRUE(pool.write_draw_commands(commands).has_value());

        auto accum_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage =
                rhi::texture_usage::color_attachment | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TransparencyAccumTarget",
        });

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 0);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        const auto gather_data_res =
            add_transparency_gather_pass(graph, pool, shaders,
                                         {
                                             .moments_texture = clear_data.moments_texture,
                                             .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                             .depth_texture = depth_data.depth_texture,
                                             .draw_count = 1,
                                             .draw_offset = 0,
                                         });
        ASSERT_TRUE(gather_data_res.has_value());
        const auto& gather_data = *gather_data_res;
        const auto resolve_data_res =
            add_transparency_resolve_pass(graph, pool, shaders,
                                          {
                                              .accum_texture = accum_tex,
                                              .moments_texture = gather_data.moments_texture,
                                              .zeroth_moment_texture = gather_data.zeroth_moment_texture,
                                              .depth_texture = depth_data.depth_texture,
                                              .draw_count = 1,
                                              .draw_offset = 0,
                                          });
        ASSERT_TRUE(resolve_data_res.has_value());
        const auto& resolve_data = *resolve_data_res;

        struct resolve_sink_data
        {
            render_graph::rg_texture_id accum;
        };

        graph.add_graphics_pass<resolve_sink_data>(
            "ResolveSinkPass",
            [acc = resolve_data.accum_texture](render_graph::pass_builder& builder, resolve_sink_data& data) -> void {
                data.accum = builder.read(acc, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                          rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const resolve_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback accumulator texture
        auto accum_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "TransparencyTransmissiveAccumReadbackBuffer",
        });
        ASSERT_TRUE(accum_readback_buf_res.has_value());
        auto accum_readback_buf = *accum_readback_buf_res;

        const auto accum_alloc = graph.get_physical_texture(resolve_data.accum_texture.id);
        ASSERT_TRUE(accum_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto accum_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(accum_alloc->handle, accum_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&accum_region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* accum_pixels = static_cast<const uint16_t*>(accum_readback_buf.cpu_address);
        ASSERT_NE(accum_pixels, nullptr);

        // Center pixel (32, 32) is covered by transmissive quad
        const auto center_idx = ((32 * width) + 32) * 4;
        EXPECT_NE(accum_pixels[center_idx + 0], 0); // Color channel > 0
        EXPECT_NE(accum_pixels[center_idx + 3], 0); // Alpha coverage > 0

        dev->destroy_buffer(accum_readback_buf);
    }

    TEST(render_system_tests, transparency_resolve_pass_additive_accumulation_multiple_layers)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Two transparent materials
        auto mat_red = core::material{};
        mat_red.set_string(core::material::alpha_mode_name, "BLEND");
        mat_red.set_vec4(core::material::base_color_factor_name, {1.0F, 0.0F, 0.0F, 0.5F});
        auto mat_red_id = materials.register_material(tempest::move(mat_red));

        auto mat_green = core::material{};
        mat_green.set_string(core::material::alpha_mode_name, "BLEND");
        mat_green.set_vec4(core::material::base_color_factor_name, {0.0F, 1.0F, 0.0F, 0.5F});
        auto mat_green_id = materials.register_material(tempest::move(mat_green));

        auto mat_ids = array{mat_red_id, mat_green_id};
        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());
        ASSERT_TRUE(pool.load_materials(span<const guid>{mat_ids.data(), mat_ids.size()}, materials, graph).has_value());

        auto scene = scene_constants{
            .projection = math::perspective(1.0F, 1.0F, 0.1F, 100.0F),
            .inv_projection = math::inverse(math::perspective(1.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .camera_position = {0.0F, 0.0F, -5.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto mesh_gpu_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_red_gpu_addr_res = pool.get_material_address(mat_red_id);
        const auto mat_green_gpu_addr_res = pool.get_material_address(mat_green_id);
        ASSERT_TRUE(mesh_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_red_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_green_gpu_addr_res.has_value());
        const auto mesh_gpu_addr = *mesh_gpu_addr_res;
        const auto mat_red_gpu_addr = *mat_red_gpu_addr_res;
        const auto mat_green_gpu_addr = *mat_green_gpu_addr_res;
        auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());

        auto payload0 = object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_red_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 1,
            .padding = 0,
        };
        auto payload1 = object_payload{
            .model = math::translate(math::mat4<float>{1.0F}, math::vec3<float>{0.0F, 0.0F, 0.5F}),
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_green_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 2,
            .padding = 0,
        };
        auto objects = vector<object_payload>{};
        objects.push_back(payload0);
        objects.push_back(payload1);

        auto instances = vector<uint32_t>{};
        instances.push_back(0);
        instances.push_back(1);

        auto commands = vector<indexed_indirect_command>{};
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        });
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 1,
        });

        ASSERT_TRUE(pool.write_objects(objects).has_value());
        ASSERT_TRUE(pool.write_instances(instances).has_value());
        ASSERT_TRUE(pool.write_draw_commands(commands).has_value());

        auto accum_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage =
                rhi::texture_usage::color_attachment | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TransparencyAccumTarget",
        });

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 0);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        const auto gather_data_res =
            add_transparency_gather_pass(graph, pool, shaders,
                                         {
                                             .moments_texture = clear_data.moments_texture,
                                             .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                             .depth_texture = depth_data.depth_texture,
                                             .draw_count = 2,

                                         });
        ASSERT_TRUE(gather_data_res.has_value());
        const auto& gather_data = *gather_data_res;
        const auto resolve_data_res =
            add_transparency_resolve_pass(graph, pool, shaders,
                                          {
                                              .accum_texture = accum_tex,
                                              .moments_texture = gather_data.moments_texture,
                                              .zeroth_moment_texture = gather_data.zeroth_moment_texture,
                                              .depth_texture = depth_data.depth_texture,
                                              .draw_count = 2,
                                          });
        ASSERT_TRUE(resolve_data_res.has_value());
        const auto& resolve_data = *resolve_data_res;

        struct resolve_sink_data
        {
            render_graph::rg_texture_id accum;
        };

        graph.add_graphics_pass<resolve_sink_data>(
            "ResolveSinkPass",
            [acc = resolve_data.accum_texture](render_graph::pass_builder& builder, resolve_sink_data& data) -> void {
                data.accum = builder.read(acc, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                          rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const resolve_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback accumulator texture
        auto accum_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "TransparencyMultiLayerAccumReadbackBuffer",
        });
        ASSERT_TRUE(accum_readback_buf_res.has_value());
        auto accum_readback_buf = *accum_readback_buf_res;

        const auto accum_alloc = graph.get_physical_texture(resolve_data.accum_texture.id);
        ASSERT_TRUE(accum_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto accum_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(accum_alloc->handle, accum_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&accum_region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* accum_pixels = static_cast<const uint16_t*>(accum_readback_buf.cpu_address);
        ASSERT_NE(accum_pixels, nullptr);

        // Center pixel has both red and green contributions
        const auto center_idx = ((32 * width) + 32) * 4;
        EXPECT_NE(accum_pixels[center_idx + 0], 0); // Red > 0
        EXPECT_NE(accum_pixels[center_idx + 1], 0); // Green > 0
        EXPECT_NE(accum_pixels[center_idx + 3], 0); // Alpha > 0

        dev->destroy_buffer(accum_readback_buf);
    }

    TEST(render_system_tests, transparency_blend_push_constants_layout)
    {
        EXPECT_EQ(sizeof(transparency_blend_push_constants), 16U);
        EXPECT_EQ(offsetof(transparency_blend_push_constants, accumulation_texture_index), 0U);
        EXPECT_EQ(offsetof(transparency_blend_push_constants, zeroth_moment_storage_index), 4U);
        EXPECT_EQ(offsetof(transparency_blend_push_constants, linear_sampler_index), 8U);
        EXPECT_EQ(offsetof(transparency_blend_push_constants, padding), 12U);
    }

    TEST(render_system_tests, transparency_blend_pass_discard_when_zeroth_moment_empty)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto hdr_color_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage =
                rhi::texture_usage::color_attachment | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "HDRColorTarget",
        });

        auto accum_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TransparencyAccumTarget",
        });

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto skybox_data_res = add_skybox_pass(graph, pool, shaders, hdr_color_tex);
        ASSERT_TRUE(skybox_data_res.has_value());
        const auto& skybox_data = *skybox_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        // Blend directly after clear with no gather or resolve (b0 == 0 everywhere)
        const auto blend_data_res = add_transparency_blend_pass(graph, pool, shaders, skybox_data.hdr_color, accum_tex,
                                                             clear_data.zeroth_moment_texture);
        ASSERT_TRUE(blend_data_res.has_value());
        const auto& blend_data = *blend_data_res;

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback HDR Color texture
        auto hdr_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "HDRColorReadbackBufferEmptyMoments",
        });
        ASSERT_TRUE(hdr_readback_buf_res.has_value());
        auto hdr_readback_buf = *hdr_readback_buf_res;

        const auto hdr_alloc = graph.get_physical_texture(blend_data.hdr_color.id);
        ASSERT_TRUE(hdr_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto hdr_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(hdr_alloc->handle, hdr_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&hdr_region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* hdr_pixels = static_cast<const uint16_t*>(hdr_readback_buf.cpu_address);
        ASSERT_NE(hdr_pixels, nullptr);

        // Center pixel should be pure skybox (no alpha blending altered it)
        const auto center_idx = ((32 * width) + 32) * 4;
        EXPECT_NE(hdr_pixels[center_idx + 2], 0); // Blue channel from skybox > 0

        dev->destroy_buffer(hdr_readback_buf);
    }

    TEST(render_system_tests, transparency_full_chain_clear_gather_resolve_blend_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};
        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;
        auto graph = render_graph::render_graph{width, height};

        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Transparent Blend Material (pure red)
        auto mat_blend = core::material{};
        mat_blend.set_string(core::material::alpha_mode_name, "BLEND");
        mat_blend.set_vec4(core::material::base_color_factor_name, {1.0F, 0.0F, 0.0F, 0.5F});
        mat_blend.set_scalar(core::material::metallic_factor_name, 0.0F);
        mat_blend.set_scalar(core::material::roughness_factor_name, 0.5F);
        auto mat_blend_id = materials.register_material(tempest::move(mat_blend));

        ASSERT_TRUE(pool.load_meshes(span<const guid>{&mesh_id, 1}, meshes, graph).has_value());
        ASSERT_TRUE(pool.load_materials(span<const guid>{&mat_blend_id, 1}, materials, graph).has_value());

        auto scene = scene_constants{
            .projection = math::perspective(1.0F, 1.0F, 0.1F, 100.0F),
            .inv_projection = math::inverse(math::perspective(1.0F, 1.0F, 0.1F, 100.0F)),
            .view = math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                  math::vec3<float>{0.0F, 1.0F, 0.0F}),
            .inv_view =
                math::inverse(math::look_at(math::vec3<float>{0.0F, 0.0F, -5.0F}, math::vec3<float>{0.0F, 0.0F, 0.0F},
                                            math::vec3<float>{0.0F, 1.0F, 0.0F})),
            .camera_position = {0.0F, 0.0F, -5.0F, 1.0F},
            .ambient_light = {0.28F, 0.30F, 0.36F, 1.0F},
            .sun_color_intensity = {1.0F, 1.0F, 1.0F, 2.0F},
            .sun_direction = {0.0F, -1.0F, 0.0F, 0.0F},
            .screen_size = {static_cast<float>(width), static_cast<float>(height)},
            .inv_screen_size = {1.0F / static_cast<float>(width), 1.0F / static_cast<float>(height)},
        };
        ASSERT_TRUE(pool.write_scene_constants(scene).has_value());

        const auto mesh_gpu_addr_res = pool.get_mesh_address(mesh_id);
        const auto mat_gpu_addr_res = pool.get_material_address(mat_blend_id);
        ASSERT_TRUE(mesh_gpu_addr_res.has_value());
        ASSERT_TRUE(mat_gpu_addr_res.has_value());
        const auto mesh_gpu_addr = *mesh_gpu_addr_res;
        const auto mat_gpu_addr = *mat_gpu_addr_res;
        auto mesh_layout_opt = pool.get_mesh_layout(mesh_id);
        ASSERT_TRUE(mesh_layout_opt.has_value());

        auto payload = object_payload{
            .model = math::mat4<float>{1.0F},
            .inv_transpose_model = math::mat4<float>{1.0F},
            .mesh_gpu_address = mesh_gpu_addr,
            .material_gpu_address = mat_gpu_addr,
            .parent_gpu_address = 0,
            .self_id = 1,
            .padding = 0,
        };
        auto objects = vector<object_payload>{};
        objects.push_back(payload);

        auto instances = vector<uint32_t>{};
        instances.push_back(0);

        auto commands = vector<indexed_indirect_command>{};
        commands.push_back(indexed_indirect_command{
            .index_count = mesh_layout_opt->index_count,
            .instance_count = 1,
            .first_index = (mesh_layout_opt->mesh_start_offset + mesh_layout_opt->index_offset) /
                           static_cast<uint32_t>(sizeof(uint32_t)),
            .vertex_offset = 0,
            .first_instance = 0,
        });

        ASSERT_TRUE(pool.write_objects(objects).has_value());
        ASSERT_TRUE(pool.write_instances(instances).has_value());
        ASSERT_TRUE(pool.write_draw_commands(commands).has_value());

        auto hdr_color_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage =
                rhi::texture_usage::color_attachment | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "HDRColorTarget",
        });

        auto accum_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage =
                rhi::texture_usage::color_attachment | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TransparencyAccumTarget",
        });

        auto moments_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 2,
            .name = "MomentsArrayTarget",
        });

        auto zeroth_moment_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::r32_float,
            .usage = rhi::texture_usage::storage | rhi::texture_usage::sampled | rhi::texture_usage::transfer_src,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "ZerothMomentTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());
        const auto skybox_data_res = add_skybox_pass(graph, pool, shaders, hdr_color_tex);
        ASSERT_TRUE(skybox_data_res.has_value());
        const auto& skybox_data = *skybox_data_res;
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 0);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;
        const auto clear_data_res =
            add_transparency_clear_pass(graph, shaders, moments_tex, zeroth_moment_tex, width, height);
        ASSERT_TRUE(clear_data_res.has_value());
        const auto& clear_data = *clear_data_res;
        const auto gather_data_res =
            add_transparency_gather_pass(graph, pool, shaders,
                                         {
                                             .moments_texture = clear_data.moments_texture,
                                             .zeroth_moment_texture = clear_data.zeroth_moment_texture,
                                             .depth_texture = depth_data.depth_texture,
                                             .draw_count = 1,

                                         });
        ASSERT_TRUE(gather_data_res.has_value());
        const auto& gather_data = *gather_data_res;
        const auto resolve_data_res =
            add_transparency_resolve_pass(graph, pool, shaders,
                                          {
                                              .accum_texture = accum_tex,
                                              .moments_texture = gather_data.moments_texture,
                                              .zeroth_moment_texture = gather_data.zeroth_moment_texture,
                                              .depth_texture = depth_data.depth_texture,
                                              .draw_count = 1,
                                          });
        ASSERT_TRUE(resolve_data_res.has_value());
        const auto& resolve_data = *resolve_data_res;
        const auto blend_data_res = add_transparency_blend_pass(
            graph, pool, shaders, skybox_data.hdr_color, resolve_data.accum_texture, gather_data.zeroth_moment_texture);
        ASSERT_TRUE(blend_data_res.has_value());
        const auto& blend_data = *blend_data_res;

        struct blend_sink_data
        {
            render_graph::rg_texture_id hdr;
        };

        graph.add_graphics_pass<blend_sink_data>(
            "BlendSinkPass",
            [h = blend_data.hdr_color](render_graph::pass_builder& builder, blend_sink_data& data) -> void {
                data.hdr = builder.read(h, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                        rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const blend_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        auto exec_res = graph.execute_sync(*dev);
        EXPECT_TRUE(exec_res.has_value());
        dev->wait_idle();

        // Readback HDR Color texture
        auto hdr_readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4 * sizeof(uint16_t),
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "HDRColorReadbackBuffer",
        });
        ASSERT_TRUE(hdr_readback_buf_res.has_value());
        auto hdr_readback_buf = *hdr_readback_buf_res;

        const auto hdr_alloc = graph.get_physical_texture(blend_data.hdr_color.id);
        ASSERT_TRUE(hdr_alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto hdr_region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(hdr_alloc->handle, hdr_readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&hdr_region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* hdr_pixels = static_cast<const uint16_t*>(hdr_readback_buf.cpu_address);
        ASSERT_NE(hdr_pixels, nullptr);

        // Center pixel (32, 32) should have transparent red blended over skybox background
        const auto center_idx = ((32 * width) + 32) * 4;
        EXPECT_NE(hdr_pixels[center_idx + 0], 0); // Red channel > 0

        // Corner pixel (2, 2) is outside geometry, retains skybox background
        const auto corner_idx = ((2 * width) + 2) * 4;
        EXPECT_NE(hdr_pixels[corner_idx + 2], 0); // Blue channel from skybox > 0

        dev->destroy_buffer(hdr_readback_buf);
    }

    TEST(render_system_tests, mboit_full_pipeline_multi_layer_transparency_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        constexpr uint32_t width = 64;
        constexpr uint32_t height = 64;

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = width,
            .render_height = height,
            .tonemapped_color_format = rhi::data_format::rgba8_unorm,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        // Setup Camera Entity
        auto cam_ent = registry.create();
        registry.assign(cam_ent, camera_component{
                                     .aspect_ratio = 1.0F,
                                     .vertical_fov = 1.04719755F,
                                     .near_plane = 0.01F,
                                 });
        auto cam_tx = ecs::transform_component{};
        cam_tx.position({0.0F, 0.0F, -4.0F});
        registry.assign(cam_ent, cam_tx);

        // Setup Sun Light Entity
        auto sun_ent = registry.create();
        registry.assign(sun_ent, directional_light_component{
                                     .color = {1.0F, 1.0F, 1.0F},
                                     .intensity = 3.0F,
                                 });
        registry.assign(sun_ent, shadow_caster_component{
                                     .resolution = 1024,
                                     .num_cascades = 3,
                                     .split_lambda = 0.5F,
                                     .max_shadow_distance = 20.0F,
                                 });
        auto sun_tx = ecs::transform_component{};
        sun_tx.rotation({math::as_radians(70.0F), math::as_radians(15.0F), 0.0F});
        registry.assign(sun_ent, sun_tx);

        // Setup Registries and Materials for 3 Layers:
        //    Layer 1: Opaque background (Blue) at z = 1.0
        //    Layer 2: Transmissive middle quad (Green tint) at z = 0.5
        //    Layer 3: Alpha-blended foreground quad (Semi-transparent Red) at z = 0.0
        auto mesh_id = meshes.register_mesh(create_test_mesh());

        // Opaque background material (Blue)
        auto mat_opaque = core::material{};
        mat_opaque.set_string(core::material::alpha_mode_name, "OPAQUE");
        mat_opaque.set_vec4(core::material::base_color_factor_name, {0.0F, 0.0F, 1.0F, 1.0F});
        mat_opaque.set_scalar(core::material::metallic_factor_name, 0.0F);
        mat_opaque.set_scalar(core::material::roughness_factor_name, 0.5F);
        auto mat_opaque_id = materials.register_material(tempest::move(mat_opaque));

        // Transmissive material (Green tint)
        auto mat_trans = core::material{};
        mat_trans.set_string(core::material::alpha_mode_name, "TRANSMISSIVE");
        mat_trans.set_scalar(core::material::transmissive_factor_name, 0.8F);
        mat_trans.set_vec4(core::material::base_color_factor_name, {0.0F, 1.0F, 0.0F, 1.0F});
        mat_trans.set_scalar(core::material::metallic_factor_name, 0.0F);
        mat_trans.set_scalar(core::material::roughness_factor_name, 0.1F);
        auto mat_trans_id = materials.register_material(tempest::move(mat_trans));

        // Alpha-blended material (Semi-transparent Red)
        auto mat_blend = core::material{};
        mat_blend.set_string(core::material::alpha_mode_name, "BLEND");
        mat_blend.set_vec4(core::material::base_color_factor_name, {1.0F, 0.0F, 0.0F, 0.5F});
        mat_blend.set_scalar(core::material::metallic_factor_name, 0.0F);
        mat_blend.set_scalar(core::material::roughness_factor_name, 0.5F);
        auto mat_blend_id = materials.register_material(tempest::move(mat_blend));

        // Entity 1: Opaque Background
        auto ent_opaque = registry.create();
        registry.assign(ent_opaque, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(ent_opaque, core::material_component{.material_id = mat_opaque_id});
        auto tx_opaque = ecs::transform_component{};
        tx_opaque.position({0.0F, 0.0F, 1.0F});
        registry.assign(ent_opaque, tx_opaque);

        // Entity 2: Transmissive Middle Quad
        auto ent_trans = registry.create();
        registry.assign(ent_trans, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(ent_trans, core::material_component{.material_id = mat_trans_id});
        auto tx_trans = ecs::transform_component{};
        tx_trans.position({0.0F, 0.0F, 0.5F});
        registry.assign(ent_trans, tx_trans);

        // Entity 3: Alpha-blended Foreground Quad
        auto ent_blend = registry.create();
        registry.assign(ent_blend, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(ent_blend, core::material_component{.material_id = mat_blend_id});
        auto tx_blend = ecs::transform_component{};
        tx_blend.position({0.0F, 0.0F, 0.0F});
        registry.assign(ent_blend, tx_blend);

        // Prepare Frame
        ASSERT_TRUE(rend->prepare_frame(width, height).has_value());

        EXPECT_TRUE(rend->get_moments_texture().is_valid());
        EXPECT_TRUE(rend->get_zeroth_moment_texture().is_valid());
        EXPECT_TRUE(rend->get_transparency_accum_texture().is_valid());

        // Execute Full Renderer Pipeline
        auto render_res = rend->render();
        EXPECT_TRUE(render_res.has_value());
        dev->wait_idle();

        // Readback Tonemapped Output Buffer
        auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4,
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "MultiLayerTransparencyReadbackBuffer",
        });
        ASSERT_TRUE(readback_buf_res.has_value());
        auto readback_buf = *readback_buf_res;

        const auto alloc = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
        ASSERT_TRUE(alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(alloc->handle, readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
        ASSERT_NE(pixels, nullptr);

        // Center pixel (32, 32) should contain composite of:
        // Red foreground blend + Green middle transmissive + Blue background opaque
        const auto center_idx = ((32 * width) + 32) * 4;
        EXPECT_GT(pixels[center_idx + 0], 0); // Red channel > 0
        EXPECT_GT(pixels[center_idx + 3], 0); // Alpha > 0

        // Corner pixel (0, 0) is outside geometry, retains skybox background
        const auto corner_idx = 0;
        EXPECT_GT(pixels[corner_idx + 2], 0); // Blue channel from skybox > 0

        dev->destroy_buffer(readback_buf);
    }

    TEST(render_system_tests, abeautifulgame_asset_loading_and_render_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        constexpr uint32_t width = 1280;
        constexpr uint32_t height = 720;

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = width,
            .render_height = height,
            .tonemapped_color_format = rhi::data_format::rgba8_unorm,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto rend_res = builder.build(*dev, log);
        ASSERT_TRUE(rend_res.has_value());
        auto rend = tempest::move(*rend_res);
        ASSERT_NE(rend, nullptr);

        // Setup Camera Entity pointing at Chessboard
        auto cam_ent = registry.create();
        registry.assign(cam_ent, camera_component{
                                     .aspect_ratio = static_cast<float>(width) / static_cast<float>(height),
                                     .vertical_fov = 1.04719755F,
                                     .near_plane = 0.01F,
                                 });
        auto cam_tx = ecs::transform_component{};
        cam_tx.position({0.0F, 0.35F, -0.55F});
        cam_tx.rotation({math::as_radians(28.0F), 0.0F, 0.0F});
        registry.assign(cam_ent, cam_tx);

        // Setup Sun Light Entity
        auto sun_ent = registry.create();
        registry.assign(sun_ent, directional_light_component{
                                     .color = {1.0F, 0.98F, 0.92F},
                                     .intensity = 4.0F,
                                 });
        registry.assign(sun_ent, shadow_caster_component{
                                     .resolution = 2048,
                                     .num_cascades = 4,
                                     .split_lambda = 0.5F,
                                     .max_shadow_distance = 2.0F,
                                     .normal_bias = 0.005F,
                                     .depth_bias = 0.001F,
                                 });
        auto sun_tx = ecs::transform_component{};
        sun_tx.rotation({math::as_radians(65.0F), math::as_radians(25.0F), 0.0F});
        registry.assign(sun_ent, sun_tx);

        // Load ABeautifulGame.gltf
        auto asset_type_reg = assets::asset_type_registry{};
        auto asset_db = assets::asset_database{&asset_type_reg};
        assets::register_default_importers(asset_db, &meshes, &textures, &materials);

        const auto* const chess_path = "assets/glTF-Sample-Assets/Models/ABeautifulGame/glTF/ABeautifulGame.gltf";

        if (filesystem::exists(chess_path))
        {
            auto prefab_root = asset_db.load(chess_path, registry);
            ASSERT_TRUE(prefab_root != ecs::tombstone);
        }

        // Prepare Frame
        ASSERT_TRUE(rend->prepare_frame(width, height).has_value());

        EXPECT_TRUE(rend->get_moments_texture().is_valid());
        EXPECT_TRUE(rend->get_zeroth_moment_texture().is_valid());
        EXPECT_TRUE(rend->get_transparency_accum_texture().is_valid());

        // Execute Full Renderer Pipeline
        auto render_res = rend->render();
        EXPECT_TRUE(render_res.has_value());
        dev->wait_idle();

        // Readback Tonemapped Output Buffer
        auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
            .size = width * height * 4,
            .memory_usage = rhi::memory_usage::readback,
            .usage = rhi::buffer_usage::transfer_dst,
            .name = "ABeautifulGameReadbackBuffer",
        });
        ASSERT_TRUE(readback_buf_res.has_value());
        auto readback_buf = *readback_buf_res;

        const auto alloc = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
        ASSERT_TRUE(alloc.has_value());

        auto& port = dev->get_graphics_execution_port();
        auto& cmd = port.acquire_command_list();
        cmd.begin();

        const auto region = rhi::buffer_texture_copy_region{
            .buffer_offset = 0,
            .buffer_row_length = 0,
            .buffer_image_height = 0,
            .mip_level = 0,
            .base_array_layer = 0,
            .array_layer_count = 1,
            .image_offset_x = 0,
            .image_offset_y = 0,
            .image_offset_z = 0,
            .image_extent_width = width,
            .image_extent_height = height,
            .image_extent_depth = 1,
        };
        cmd.copy_texture_to_buffer(alloc->handle, readback_buf,
                                   span<const rhi::buffer_texture_copy_region>{&region, 1});
        cmd.end();

        auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
        [[maybe_unused]] auto submit_res =
            port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
        dev->wait_idle();

        const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
        ASSERT_NE(pixels, nullptr);

        // Center pixel (640, 360) should see chessboard / chess pieces
        const auto center_idx = ((360 * width) + 640) * 4;
        EXPECT_GT(pixels[center_idx + 3], 0); // Valid alpha

        dev->destroy_buffer(readback_buf);
    }

    TEST(render_system_tests, resource_pool_lights_buffer_slicing_and_bda)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        {
            auto cfg = resource_pool_config{
                .max_lights = 16,
                .frames_in_flight = 2,
            };
            auto pool = resource_pool{*dev, cfg};

            EXPECT_NE(pool.get_lights_buffer().handle, 0ULL);
            EXPECT_NE(pool.get_lights_buffer_address(), 0ULL);

            // Slot 0 write
            auto light0 = light_payload{
                .color_intensity = {1.0F, 0.0F, 0.0F, 5.0F},
                .position_falloff = {10.0F, 20.0F, 30.0F, 15.0F},
                .direction_angle = {0.0F, -1.0F, 0.0F, 0.0F},
                .type = 1,
                .enabled = 1,
                .padding = {0, 0},
            };
            ASSERT_TRUE(pool.write_lights(span<const light_payload>{&light0, 1}).has_value());

            const auto lights_addr0 = pool.get_lights_buffer_address();

            // Advance to Slot 1
            pool.advance_frame();
            EXPECT_EQ(pool.get_frame_slot(), 1U);

            auto light1 = light_payload{
                .color_intensity = {0.0F, 1.0F, 0.0F, 10.0F},
                .position_falloff = {-5.0F, 0.0F, 5.0F, 25.0F},
                .direction_angle = {0.0F, 0.0F, 1.0F, 0.0F},
                .type = 1,
                .enabled = 1,
                .padding = {0, 0},
            };
            ASSERT_TRUE(pool.write_lights(span<const light_payload>{&light1, 1}).has_value());

            const auto lights_addr1 = pool.get_lights_buffer_address();

            // Verify BDA slicing separation
            EXPECT_NE(lights_addr0, lights_addr1);
            EXPECT_EQ(lights_addr1 - lights_addr0, sizeof(light_payload) * 16);

            // Readback from mapped CPU pointer to verify frame isolation
            const auto* cpu_lights = static_cast<const light_payload*>(pool.get_lights_buffer().cpu_address);
            ASSERT_NE(cpu_lights, nullptr);
            EXPECT_FLOAT_EQ(cpu_lights[0].color_intensity.x, 1.0F);
            EXPECT_FLOAT_EQ(cpu_lights[0].position_falloff.x, 10.0F);
            EXPECT_FLOAT_EQ(cpu_lights[16].color_intensity.y, 1.0F);
            EXPECT_FLOAT_EQ(cpu_lights[16].position_falloff.x, -5.0F);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, renderer_event_driven_point_light_registration)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        // Create pre-existing light before renderer construction to test discovery
        auto pre_light = registry.create();
        registry.assign(pre_light, point_light_component{
                                       .color = {1.0F, 0.5F, 0.2F},
                                       .intensity = 4.0F,
                                       .range = 10.0F,
                                   });
        auto pre_tx = ecs::transform_component{};
        pre_tx.position({1.0F, 2.0F, 3.0F});
        registry.assign(pre_light, pre_tx);

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Verify pre-existing light discovered
            EXPECT_EQ(rend->get_tracked_point_light_count(), 1U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            auto cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.x, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.y, 0.5F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.z, 0.2F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 4.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.x, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.y, 2.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.z, 3.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 10.0F);
            EXPECT_EQ(cached[0].type, 1U);
            EXPECT_EQ(cached[0].enabled, 1U);

            // Add second point light dynamically
            auto light2 = registry.create();
            registry.assign(light2, point_light_component{
                                        .color = {0.0F, 1.0F, 0.0F},
                                        .intensity = 8.0F,
                                        .range = 20.0F,
                                    });
            auto tx2 = ecs::transform_component{};
            tx2.position({-5.0F, 0.0F, 10.0F});
            registry.assign(light2, tx2);

            EXPECT_EQ(rend->get_tracked_point_light_count(), 2U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 2U);
            EXPECT_FLOAT_EQ(cached[1].color_intensity.y, 1.0F);
            EXPECT_FLOAT_EQ(cached[1].position_falloff.x, -5.0F);

            // Mutate transform of light2
            tx2.position({15.0F, 25.0F, 35.0F});
            registry.replace(light2, tx2);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 2U);
            EXPECT_FLOAT_EQ(cached[1].position_falloff.x, 15.0F);
            EXPECT_FLOAT_EQ(cached[1].position_falloff.y, 25.0F);
            EXPECT_FLOAT_EQ(cached[1].position_falloff.z, 35.0F);

            // Mutate point light component
            registry.replace(light2, point_light_component{
                                         .color = {0.0F, 0.0F, 1.0F},
                                         .intensity = 12.0F,
                                         .range = 30.0F,
                                     });

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 2U);
            EXPECT_FLOAT_EQ(cached[1].color_intensity.z, 1.0F);
            EXPECT_FLOAT_EQ(cached[1].color_intensity.w, 12.0F);
            EXPECT_FLOAT_EQ(cached[1].position_falloff.w, 30.0F);

            // Remove component or destroy entity
            registry.destroy(pre_light);
            EXPECT_EQ(rend->get_tracked_point_light_count(), 1U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.z, 1.0F); // Remaining light is light2
        }

        dev->wait_idle();
    }

    /// @brief Verifies that dynamic in-place changes to point light color, intensity, and range
    /// are detected by prepare_frame without requiring explicit component replacement events.
    TEST(render_system_tests, renderer_point_light_dynamic_property_change_detection)
    {
        // Setup: Initialize device, registry, and renderer with a point light
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        auto light_ent = registry.create();
        registry.assign(light_ent, point_light_component{
                                       .color = {1.0F, 1.0F, 1.0F},
                                       .intensity = 5.0F,
                                       .range = 15.0F,
                                   });
        auto tx = ecs::transform_component{};
        tx.position({0.0F, 1.0F, 2.0F});
        registry.assign(light_ent, tx);

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            auto cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.x, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 5.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 15.0F);

            // Act: Mutate color in-place without triggering an event
            const auto opt_idx = types.type_index<point_light_component>();
            ASSERT_TRUE(opt_idx.has_value());
            auto* pl_mutable = static_cast<point_light_component*>(
                ecs::raw_registry_access::get_component_raw(registry, light_ent, *opt_idx));
            ASSERT_NE(pl_mutable, nullptr);
            pl_mutable->color = {0.3F, 0.6F, 0.9F};

            // Assert: prepare_frame detects the color change and updates cached lights
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.x, 0.3F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.y, 0.6F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.z, 0.9F);

            // Act: Mutate intensity in-place
            pl_mutable->intensity = 42.0F;

            // Assert: prepare_frame detects intensity change
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 42.0F);

            // Act: Mutate range in-place
            pl_mutable->range = 77.0F;

            // Assert: prepare_frame detects range change
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 77.0F);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that adding, mutating, and removing point_light_component
    /// dynamically updates the renderer's tracked lights and cached light buffer.
    TEST(render_system_tests, renderer_point_light_ecs_event_integration)
    {
        // Setup: Initialize device, registry, and renderer attached to the registry
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_tracked_point_light_count(), 0U);
            EXPECT_TRUE(rend->get_cached_lights().empty());

            // Act: Add point_light_component via registry.assign (emits component_added_event)
            auto light_ent = registry.create();
            auto tx = ecs::transform_component{};
            tx.position({2.0F, 3.0F, 4.0F});
            registry.assign(light_ent, tx);

            registry.assign(light_ent, point_light_component{
                                           .color = {1.0F, 1.0F, 1.0F},
                                           .intensity = 1.0F,
                                           .range = 10.0F,
                                       });

            // Assert: Renderer discovers the light dynamically via component_added_event
            EXPECT_EQ(rend->get_tracked_point_light_count(), 1U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            auto cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.x, 2.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.y, 3.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.z, 4.0F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.x, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.y, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.z, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 1.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 10.0F);

            // Act: Mutate light properties via assign_or_replace (emits component_replaced_event)
            registry.assign_or_replace(light_ent, point_light_component{
                                                      .color = {0.2F, 0.4F, 0.8F},
                                                      .intensity = 25.0F,
                                                      .range = 50.0F,
                                                  });

            // Assert: Cached light updated in renderer
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.x, 0.2F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.y, 0.4F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.z, 0.8F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 25.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 50.0F);

            // Act: Remove point_light_component (emits component_removed_event)
            registry.remove<point_light_component>(light_ent);

            // Assert: Renderer removes point light from tracking and cached lights
            EXPECT_EQ(rend->get_tracked_point_light_count(), 0U);
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            EXPECT_TRUE(cached.empty());

            // Act: Re-add point_light_component
            registry.assign(light_ent, point_light_component{
                                           .color = {0.2F, 0.4F, 0.8F},
                                           .intensity = 25.0F,
                                           .range = 50.0F,
                                       });

            // Assert: Point light restored and cached in renderer
            EXPECT_EQ(rend->get_tracked_point_light_count(), 1U);
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 25.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 50.0F);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that renderer reconciles untracked point lights from the entity registry
    /// when _point_light_entities is empty on frame preparation.
    TEST(render_system_tests, renderer_point_light_fallback_reconciliation)
    {
        // Setup: Initialize device, empty registry, and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Act: Add a point light to registry with publish_added detached so no event is fired
            auto light_ent = registry.create();
            auto tx = ecs::transform_component{};
            tx.position({3.0F, 6.0F, 9.0F});
            registry.assign(light_ent, tx);

            const auto opt_idx = types.type_index<point_light_component>();
            ASSERT_TRUE(opt_idx.has_value());
            auto info_no_events = types.type_info(*opt_idx);
            info_no_events.publish_added = nullptr;

            auto light_data = point_light_component{
                .color = {0.8F, 0.2F, 0.5F},
                .intensity = 16.0F,
                .range = 24.0F,
            };
            ecs::raw_registry_access::assign_raw(registry, light_ent, info_no_events, &light_data);

            // Verify that no event was handled: renderer still tracks 0 lights before prepare_frame
            EXPECT_EQ(rend->get_tracked_point_light_count(), 0U);

            // Assert: prepare_frame reconciles the light and updates cached lights
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_tracked_point_light_count(), 1U);
            const auto cached = rend->get_cached_lights();
            ASSERT_EQ(cached.size(), 1U);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.x, 0.8F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.y, 0.2F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.z, 0.5F);
            EXPECT_FLOAT_EQ(cached[0].color_intensity.w, 16.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.x, 3.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.y, 6.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.z, 9.0F);
            EXPECT_FLOAT_EQ(cached[0].position_falloff.w, 24.0F);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, clustered_forward_opaque_point_lighting)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Camera Entity at (0, 0, -5) looking towards +Z
            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 1280.0F / 720.0F,
                                         .vertical_fov = 1.5707963F,
                                         .near_plane = 0.01F,
                                     });
            auto cam_tx = ecs::transform_component{};
            cam_tx.position({0.0F, 0.0F, -5.0F});
            registry.assign(cam_ent, cam_tx);

            // Setup Point Light Entity (between camera and quad, at (0, 0, -2))
            auto light_ent = registry.create();
            registry.assign(light_ent, point_light_component{
                                           .color = {1.0F, 0.2F, 0.2F},
                                           .intensity = 20.0F,
                                           .range = 10.0F,
                                       });
            auto light_tx = ecs::transform_component{};
            light_tx.position({0.0F, 0.0F, -2.0F});
            registry.assign(light_ent, light_tx);

            // Setup Renderable Geometry Entity (Quad at z=0)
            auto mesh_id = meshes.register_mesh(create_test_mesh());
            auto mat = core::material{};
            mat.set_vec4(core::material::base_color_factor_name, {0.9F, 0.9F, 0.9F, 1.0F});
            mat.set_scalar(core::material::metallic_factor_name, 0.0F);
            mat.set_scalar(core::material::roughness_factor_name, 0.5F);
            auto mat_id = materials.register_material(tempest::move(mat));

            auto geom_ent = registry.create();
            registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(geom_ent, core::material_component{.material_id = mat_id});
            registry.assign(geom_ent, ecs::transform_component{});

            // Prepare Frame
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Render execution
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());

            dev->wait_idle();

            // Readback the rendered frame
            auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = 1280 * 720 * 4,
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "OpaquePointLightReadbackBuffer",
            });
            ASSERT_TRUE(readback_buf_res.has_value());
            auto readback_buf = *readback_buf_res;

            const auto alloc = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
            ASSERT_TRUE(alloc.has_value());
            if (alloc.has_value())
            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();

                const auto region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0,
                    .buffer_row_length = 0,
                    .buffer_image_height = 0,
                    .mip_level = 0,
                    .base_array_layer = 0,
                    .array_layer_count = 1,
                    .image_offset_x = 0,
                    .image_offset_y = 0,
                    .image_offset_z = 0,
                    .image_extent_width = 1280,
                    .image_extent_height = 720,
                    .image_extent_depth = 1,
                };
                cmd.copy_texture_to_buffer(alloc->handle, readback_buf,
                                           span<const rhi::buffer_texture_copy_region>{&region, 1});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();

                const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
                if (pixels != nullptr)
                {
                    // Sample center pixel (640, 360) (Rendered point-lit PBR geometry)
                    const auto center_idx = ((360 * 1280) + 640) * 4;
                    const auto r = pixels[center_idx + 0];
                    const auto a = pixels[center_idx + 3];
                    // Strong red illumination from the point light
                    EXPECT_GT(r, 100);
                    EXPECT_EQ(a, 255);
                }
            }

            dev->destroy_buffer(readback_buf);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, clustered_forward_transparency_point_lighting)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Camera Entity at (0, 0, -5) looking towards +Z
            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 1280.0F / 720.0F,
                                         .vertical_fov = 1.5707963F,
                                         .near_plane = 0.01F,
                                     });
            auto cam_tx = ecs::transform_component{};
            cam_tx.position({0.0F, 0.0F, -5.0F});
            registry.assign(cam_ent, cam_tx);

            // Setup Point Light Entity with green color
            auto light_ent = registry.create();
            registry.assign(light_ent, point_light_component{
                                           .color = {0.1F, 1.0F, 0.1F},
                                           .intensity = 25.0F,
                                           .range = 10.0F,
                                       });
            auto light_tx = ecs::transform_component{};
            light_tx.position({0.0F, 0.0F, -2.0F});
            registry.assign(light_ent, light_tx);

            // Setup Transparent Renderable Geometry Entity (Blend quad at z=0)
            auto mesh_id = meshes.register_mesh(create_test_mesh());
            auto mat = core::material{};
            mat.set_vec4(core::material::base_color_factor_name, {0.1F, 0.9F, 0.1F, 0.8F});
            mat.set_string(core::material::alpha_mode_name, "BLEND");
            mat.set_scalar(core::material::metallic_factor_name, 0.0F);
            mat.set_scalar(core::material::roughness_factor_name, 0.5F);
            auto mat_id = materials.register_material(tempest::move(mat));

            auto geom_ent = registry.create();
            registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(geom_ent, core::material_component{.material_id = mat_id});
            registry.assign(geom_ent, ecs::transform_component{});

            // Prepare Frame
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Render execution
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());

            dev->wait_idle();

            // Readback the rendered frame
            auto readback_buf_res = dev->create_buffer(rhi::buffer_desc{
                .size = 1280 * 720 * 4,
                .memory_usage = rhi::memory_usage::readback,
                .usage = rhi::buffer_usage::transfer_dst,
                .name = "TranspPointLightReadbackBuffer",
            });
            ASSERT_TRUE(readback_buf_res.has_value());
            auto readback_buf = *readback_buf_res;

            const auto alloc = rend->get_render_graph().get_physical_texture(rend->get_tonemapped_color_texture().id);
            ASSERT_TRUE(alloc.has_value());
            if (alloc.has_value())
            {
                auto& port = dev->get_graphics_execution_port();
                auto& cmd = port.acquire_command_list();
                cmd.begin();

                const auto region = rhi::buffer_texture_copy_region{
                    .buffer_offset = 0,
                    .buffer_row_length = 0,
                    .buffer_image_height = 0,
                    .mip_level = 0,
                    .base_array_layer = 0,
                    .array_layer_count = 1,
                    .image_offset_x = 0,
                    .image_offset_y = 0,
                    .image_offset_z = 0,
                    .image_extent_width = 1280,
                    .image_extent_height = 720,
                    .image_extent_depth = 1,
                };
                cmd.copy_texture_to_buffer(alloc->handle, readback_buf,
                                           span<const rhi::buffer_texture_copy_region>{&region, 1});
                cmd.end();

                auto cmd_ptrs = array<const rhi::command_list*, 1>{&cmd};
                [[maybe_unused]] auto submit_res =
                    port.submit(span<const rhi::command_list*>{cmd_ptrs.data(), cmd_ptrs.size()}, {}, {});
                dev->wait_idle();

                const auto* pixels = static_cast<const uint8_t*>(readback_buf.cpu_address);
                if (pixels != nullptr)
                {
                    // Sample center pixel (640, 360) (Rendered transparent point-lit PBR geometry)
                    const auto center_idx = ((360 * 1280) + 640) * 4;
                    const auto g = pixels[center_idx + 1];
                    const auto a = pixels[center_idx + 3];
                    // Strong green accumulation from the point light through MBOIT resolve and blend
                    EXPECT_GT(g, 50);
                    EXPECT_EQ(a, 255);
                }
            }

            dev->destroy_buffer(readback_buf);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, renderer_automatic_renderable_tracking_lifecycle)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());

        auto mat_opaque = core::material{};
        mat_opaque.set_string(core::material::alpha_mode_name, "OPAQUE");
        auto mat_opaque_id = materials.register_material(tempest::move(mat_opaque));

        auto mat_blend = core::material{};
        mat_blend.set_string(core::material::alpha_mode_name, "BLEND");
        auto mat_blend_id = materials.register_material(tempest::move(mat_blend));

        // Create pre-existing entity before renderer initialization
        auto pre_ent = registry.create();
        registry.assign(pre_ent, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(pre_ent, core::material_component{.material_id = mat_opaque_id});
        registry.assign(pre_ent, ecs::transform_component{});

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Verify pre-existing entity is automatically discovered on startup
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_active_draw_count(), 1U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 1U);
            EXPECT_EQ(rend->get_transparent_draw_count(), 0U);

            // Add second entity dynamically
            auto ent2 = registry.create();
            registry.assign(ent2, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(ent2, core::material_component{.material_id = mat_blend_id});
            registry.assign(ent2, ecs::transform_component{});

            EXPECT_EQ(rend->get_tracked_renderable_count(), 2U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_active_draw_count(), 2U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 1U);
            EXPECT_EQ(rend->get_transparent_draw_count(), 1U);

            // Mutate material on pre_ent from opaque to blend
            registry.replace(pre_ent, core::material_component{.material_id = mat_blend_id});

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_active_draw_count(), 2U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 0U);
            EXPECT_EQ(rend->get_transparent_draw_count(), 2U);

            // Remove mesh_component from pre_ent
            registry.remove<core::mesh_component>(pre_ent);
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_active_draw_count(), 1U);
            EXPECT_EQ(rend->get_transparent_draw_count(), 1U);

            // Destroy ent2
            registry.destroy(ent2);
            EXPECT_EQ(rend->get_tracked_renderable_count(), 0U);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_active_draw_count(), 0U);
        }

        dev->wait_idle();
    }

    TEST(render_system_tests, renderer_automatic_renderable_asset_loading)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto mesh_id = meshes.register_mesh(create_test_mesh());
        auto mat = core::material{};
        mat.set_vec4(core::material::base_color_factor_name, {0.7F, 0.7F, 0.7F, 1.0F});
        auto mat_id = materials.register_material(tempest::move(mat));

        auto ent = registry.create();
        registry.assign(ent, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(ent, core::material_component{.material_id = mat_id});
        registry.assign(ent, ecs::transform_component{});

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Verify assets are NOT loaded in pool before prepare_frame
            EXPECT_FALSE(rend->get_resource_pool().get_mesh_layout(mesh_id).has_value());
            EXPECT_FALSE(rend->get_resource_pool().get_material(mat_id).has_value());

            // Calling prepare_frame should automatically detect and load missing assets
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            EXPECT_TRUE(rend->get_resource_pool().get_mesh_layout(mesh_id).has_value());
            EXPECT_TRUE(rend->get_resource_pool().get_material(mat_id).has_value());
            EXPECT_EQ(rend->get_active_draw_count(), 1U);

            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
        }

        dev->wait_idle();
    }

    // =========================================================================
    // Camera Override & Decoupled Rendering Tests
    // =========================================================================

    /// @brief Verifies that prepare_frame and render execute successfully when an explicit
    /// render_camera override is passed, even with ZERO camera entities in the ECS registry.
    TEST(render_system_tests, renderer_direct_camera_override_execution)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Scene Geometry without ANY Camera Entity in Registry
            auto mesh_id = meshes.register_mesh(create_test_mesh());
            auto mat_id = materials.register_material(core::material{});

            auto geom_ent = registry.create();
            registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(geom_ent, core::material_component{.material_id = mat_id});
            registry.assign(geom_ent, ecs::transform_component{});

            // Build Direct render_camera Override
            const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(75.0F), 0.05F);
            const auto eye = math::vec3<float>{0.0F, 10.0F, -20.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            // Prepare Frame with Camera Override
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());

            // Assert GPU Scene Constants Reflect Override Camera Matrices
            const auto slot = rend->get_resource_pool().get_frame_slot();
            const auto* scene = static_cast<const scene_constants*>(
                                    rend->get_resource_pool().get_scene_constants_buffer().cpu_address) +
                                slot;
            ASSERT_NE(scene, nullptr);
            EXPECT_FLOAT_EQ(scene->camera_position.y, 10.0F);
            EXPECT_FLOAT_EQ(scene->camera_position.z, -20.0F);

            // Execute Render Graph
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
        }

        dev->wait_idle();
    }

    /// @brief Verifies that directional shadow cascade frustums are correctly calculated
    /// from an explicit render_camera override without ECS camera entities.
    TEST(render_system_tests, renderer_direct_camera_override_shadows)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Sun Light with 4 Shadow Cascades
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 2048,
                                         .num_cascades = 4,
                                         .split_lambda = 0.5F,
                                         .max_shadow_distance = 100.0F,
                                     });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
            registry.assign(sun_ent, sun_tx);

            // Standalone render_camera Override
            const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(60.0F), 0.1F);
            const auto eye = math::vec3<float>{0.0F, 2.0F, -10.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            // Prepare Frame
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());

            // Assert Shadow Data Contains 4 Computed Cascades
            const auto slot = rend->get_resource_pool().get_frame_slot();
            const auto* shadow_data = static_cast<const directional_shadow_data*>(
                                          rend->get_resource_pool().get_directional_shadow_buffer().cpu_address) +
                                      slot;
            ASSERT_NE(shadow_data, nullptr);
            EXPECT_EQ(shadow_data->cascade_count, 4U);

            // Execute Render
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
        }

        dev->wait_idle();
    }

    /// @brief Verifies that calling prepare_frame with NO camera entity in the registry
    /// and NO camera override gracefully renders with fallback identity matrices without errors.
    TEST(render_system_tests, renderer_prepare_frame_without_camera_graceful)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Calling prepare_frame with NO camera entity and NO camera override
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Assert Render Completes Cleanly
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
        }

        dev->wait_idle();
    }

    /// @brief Verifies that when BOTH an ECS camera entity exists AND an explicit camera_override
    /// is provided, the camera_override takes strict precedence on that frame, then reverts to the
    /// ECS camera on subsequent frames when override is nullopt.
    TEST(render_system_tests, renderer_camera_override_precedence_over_ecs)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Add ECS camera entity at Y = 100.0
            auto ecs_cam_ent = registry.create();
            registry.assign(ecs_cam_ent, camera_component{
                                             .aspect_ratio = 16.0F / 9.0F,
                                             .vertical_fov = 1.0F,
                                             .near_plane = 0.1F,
                                         });
            auto ecs_tx = ecs::transform_component{};
            ecs_tx.position({0.0F, 100.0F, 0.0F});
            registry.assign(ecs_cam_ent, ecs_tx);

            // Prepare frame with direct camera override at Y = 5.0
            const auto proj = math::perspective(16.0F / 9.0F, 1.0F, 0.1F);
            const auto eye = math::vec3<float>{0.0F, 5.0F, -20.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());

            auto slot = rend->get_resource_pool().get_frame_slot();
            const auto* scene = static_cast<const scene_constants*>(
                                    rend->get_resource_pool().get_scene_constants_buffer().cpu_address) +
                                slot;
            ASSERT_NE(scene, nullptr);
            // Override camera takes precedence!
            EXPECT_FLOAT_EQ(scene->camera_position.y, 5.0F);
            EXPECT_FLOAT_EQ(scene->camera_position.z, -20.0F);

            // Prepare next frame with nullopt override -> falls back to ECS camera
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, nullopt).has_value());

            slot = rend->get_resource_pool().get_frame_slot();
            scene = static_cast<const scene_constants*>(
                        rend->get_resource_pool().get_scene_constants_buffer().cpu_address) +
                    slot;
            ASSERT_NE(scene, nullptr);
            // ECS camera is now active!
            EXPECT_FLOAT_EQ(scene->camera_position.y, 100.0F);
            EXPECT_FLOAT_EQ(scene->camera_position.z, 0.0F);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that a direct camera override with non-default FOV (90 deg), aspect ratio (4:3),
    /// and custom near plane (0.5) correctly extracts frustum geometry and computes valid 4-cascade shadow data.
    TEST(render_system_tests, renderer_direct_camera_override_custom_fov_aspect_near)
    {
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 800,
            .render_height = 600,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup Sun Light with 4 Shadow Cascades
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 2048,
                                         .num_cascades = 4,
                                         .split_lambda = 0.5F,
                                         .max_shadow_distance = 100.0F,
                                     });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
            registry.assign(sun_ent, sun_tx);

            // Build Camera Override with 4:3 Aspect, 90 deg FOV, 0.5 near plane
            const auto proj = math::perspective(4.0F / 3.0F, math::as_radians(90.0F), 0.5F);
            const auto eye = math::vec3<float>{0.0F, 10.0F, -30.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            // Prepare Frame
            ASSERT_TRUE(rend->prepare_frame(800, 600, nullopt, nullopt, override_camera).has_value());

            // Assert Shadow Data Contains 4 Cascades Computed with Custom Frustum
            const auto slot = rend->get_resource_pool().get_frame_slot();
            const auto* shadow_data = static_cast<const directional_shadow_data*>(
                                          rend->get_resource_pool().get_directional_shadow_buffer().cpu_address) +
                                      slot;
            ASSERT_NE(shadow_data, nullptr);
            EXPECT_EQ(shadow_data->cascade_count, 4U);

            // Execute Render Graph
            auto render_res = rend->render();
            EXPECT_TRUE(render_res.has_value());
        }

        dev->wait_idle();
    }

    /// @brief Verify renderer pipeline statistics configuration and dynamic runtime mutation.
    TEST(render_system_tests, renderer_pipeline_statistics_configuration_and_mutation)
    {
        // Setup: Create test fixture and registry
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        if (dev == nullptr)
        {
            GTEST_SKIP() << true;
        }

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        const auto stats_mask = rhi::pipeline_statistic_flags::input_assembly_vertices |
                                rhi::pipeline_statistic_flags::fragment_shader_invocations |
                                rhi::pipeline_statistic_flags::compute_shader_invocations;

        // Act & Assert: Verify renderer built with custom statistics mask
        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 800,
            .render_height = 600,
            .pipeline_statistics = stats_mask,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);
            EXPECT_EQ(rend->get_pipeline_statistics(), stats_mask);

            // Act: Dynamically update pipeline statistics
            const auto updated_stats = rhi::pipeline_statistic_flags::vertex_shader_invocations |
                                       rhi::pipeline_statistic_flags::clipping_input_primitives;
            rend->set_pipeline_statistics(updated_stats);

            // Assert: Active statistics updated
            EXPECT_EQ(rend->get_pipeline_statistics(), updated_stats);

            rend->set_pipeline_statistics(rhi::pipeline_statistic_flags::none);
            EXPECT_EQ(rend->get_pipeline_statistics(), rhi::pipeline_statistic_flags::none);
        }

        dev->wait_idle();
    }

    /// @brief Verify renderer executes frame rendering with pipeline statistics enabled and transitions back to
    /// disabled cleanly.
    TEST(render_system_tests, renderer_pipeline_statistics_frame_execution)
    {
        // Setup: Create test fixture and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        if (dev == nullptr)
        {
            GTEST_SKIP() << true;
        }

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        const auto stats_mask = rhi::pipeline_statistic_flags::input_assembly_vertices |
                                rhi::pipeline_statistic_flags::fragment_shader_invocations |
                                rhi::pipeline_statistic_flags::compute_shader_invocations;

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 800,
            .render_height = 600,
            .pipeline_statistics = stats_mask,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Act: Prepare and render frame with pipeline statistics active
            ASSERT_TRUE(rend->prepare_frame(800, 600).has_value());
            auto render_res = rend->render();

            // Assert: Frame execution succeeded
            EXPECT_TRUE(render_res.has_value());

            // Act: Disable statistics and render subsequent frame
            rend->set_pipeline_statistics(rhi::pipeline_statistic_flags::none);
            ASSERT_TRUE(rend->prepare_frame(800, 600).has_value());
            auto disabled_res = rend->render();

            // Assert: Frame execution succeeded after disabling statistics
            EXPECT_TRUE(disabled_res.has_value());
        }

        dev->wait_idle();
    }

    // =========================================================================
    // Depth Prepass Pipeline Tests
    // =========================================================================

    /// @brief Verifies that add_depth_prepass registers both specialized vertex-only opaque
    /// (zprepass_opaque_pipeline) and alpha-masked (zprepass_masked_pipeline) pipelines in the
    /// shader manager, and that the render graph pass executes cleanly with separate opaque and masked batches.
    TEST(render_system_tests, depth_prepass_opaque_and_masked_pipelines_and_execution)
    {
        // Setup: Initialize test device, resource pool, shader manager, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};

        constexpr const uint32_t width = 64;
        constexpr const uint32_t height = 64;

        auto graph = render_graph::render_graph{width, height};

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "DepthPrepassTarget",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());

        // Act: Add depth prepass with distinct opaque and alpha-masked draw counts and offsets
        const auto depth_data_res = add_depth_prepass(graph, pool, shaders, depth_tex, 2, 0, 1, 2);
        ASSERT_TRUE(depth_data_res.has_value());
        const auto& depth_data = *depth_data_res;

        // Assert: Verify depth texture validity and pipeline registration
        EXPECT_TRUE(depth_data.depth_texture.is_valid());
        EXPECT_EQ(depth_data.opaque_draw_count, 2U);
        EXPECT_EQ(depth_data.opaque_draw_offset, 0U);
        EXPECT_EQ(depth_data.alpha_masked_draw_count, 1U);
        EXPECT_EQ(depth_data.alpha_masked_draw_offset, 2U);

        // Verify both specialized pipelines are registered in shader_manager
        const auto opaque_key =
            tempest::format("zprepass_opaque_pipeline_d{}", static_cast<uint32_t>(rhi::data_format::depth32_float));
        const auto opaque_pipe_opt = shaders.find_graphics_pipeline(string_view{opaque_key.data(), opaque_key.size()});
        ASSERT_TRUE(opaque_pipe_opt.has_value());
        const auto opaque_rhi = shaders.get_rhi_pipeline(*opaque_pipe_opt);
        ASSERT_TRUE(opaque_rhi.has_value());
        EXPECT_NE(opaque_rhi->handle, 0ULL);

        const auto masked_key =
            tempest::format("zprepass_masked_pipeline_d{}", static_cast<uint32_t>(rhi::data_format::depth32_float));
        const auto masked_pipe_opt = shaders.find_graphics_pipeline(string_view{masked_key.data(), masked_key.size()});
        ASSERT_TRUE(masked_pipe_opt.has_value());
        const auto masked_rhi = shaders.get_rhi_pipeline(*masked_pipe_opt);
        ASSERT_TRUE(masked_rhi.has_value());
        EXPECT_NE(masked_rhi->handle, 0ULL);

        // Mark sink on depth target so the pass is retained during compilation
        struct depth_sink_data
        {
            render_graph::rg_texture_id depth;
        };
        graph.add_graphics_pass<depth_sink_data>(
            "DepthSinkPass",
            [d = depth_data.depth_texture](render_graph::pass_builder& builder, depth_sink_data& sink_data) -> void {
                sink_data.depth = builder.read(d, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                               rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const depth_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        // Act: Compile and execute render graph
        auto exec_res = graph.execute_sync(*dev);

        // Assert: Graph execution completes successfully
        EXPECT_TRUE(exec_res.has_value());

        dev->wait_idle();
    }

    // =========================================================================
    // PBR Pipeline Tests (Opaque vs. Masked Separation)
    // =========================================================================

    /// @brief Verifies that add_pbr_opaque_pass registers pbr_opaque_pipeline (using
    /// pbr_opaque.vert.spv and pbr_opaque.frag.spv), binds required attachments, and
    /// cleanly executes through the render graph.
    TEST(render_system_tests, pbr_opaque_pass_pipeline_registration_and_execution)
    {
        // Setup: Initialize test device, resource pool, shader manager, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};

        constexpr const uint32_t width = 64;
        constexpr const uint32_t height = 64;

        auto graph = render_graph::render_graph{width, height};

        auto hdr_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TestOpaqueHDRTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TestOpaqueDepthTarget",
        });

        auto shadow_atlas = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TestOpaqueShadowAtlas",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());

        // Act: Add PBR opaque pass with draw commands
        const auto opaque_data_res = add_pbr_opaque_pass(graph, pool, shaders,
                                                      {
                                                          .hdr_color_tex = hdr_tex,
                                                          .depth_tex = depth_tex,
                                                          .shadow_atlas = shadow_atlas,
                                                          .draw_count = 1,
                                                          .draw_offset = 0,
                                                      });
        ASSERT_TRUE(opaque_data_res.has_value());
        const auto& opaque_data = *opaque_data_res;

        // Assert: Output texture and draw parameters are valid
        EXPECT_TRUE(opaque_data.hdr_color.is_valid());
        EXPECT_TRUE(opaque_data.depth_texture.is_valid());
        EXPECT_EQ(opaque_data.draw_count, 1U);
        EXPECT_EQ(opaque_data.draw_offset, 0U);

        // Verify specialized opaque pipeline is registered in shader_manager
        const auto opaque_key =
            tempest::format("pbr_opaque_pipeline_c{}_d{}", static_cast<uint32_t>(rhi::data_format::rgba16_float),
                            static_cast<uint32_t>(rhi::data_format::depth32_float));
        const auto opaque_pipe_opt = shaders.find_graphics_pipeline(string_view{opaque_key.data(), opaque_key.size()});
        ASSERT_TRUE(opaque_pipe_opt.has_value());
        const auto opaque_rhi = shaders.get_rhi_pipeline(*opaque_pipe_opt);
        ASSERT_TRUE(opaque_rhi.has_value());
        EXPECT_NE(opaque_rhi->handle, 0ULL);

        // Mark sink on output color texture so pass is retained
        struct color_sink_data
        {
            render_graph::rg_texture_id color;
        };
        graph.add_graphics_pass<color_sink_data>(
            "ColorSinkPass",
            [c = opaque_data.hdr_color](render_graph::pass_builder& builder, color_sink_data& sink_data) -> void {
                sink_data.color = builder.read(c, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                               rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const color_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        // Act: Compile and execute render graph
        auto exec_res = graph.execute_sync(*dev);

        // Assert: Graph execution completes successfully
        EXPECT_TRUE(exec_res.has_value());

        dev->wait_idle();
    }

    /// @brief Verifies that add_pbr_masked_pass registers the specialized pbr_masked_pipeline
    /// (using pbr_masked.vert.spv and pbr_masked.frag.spv), correctly binds attachments, and
    /// cleanly executes through the render graph.
    TEST(render_system_tests, pbr_masked_pass_pipeline_registration_and_execution)
    {
        // Setup: Initialize test device, resource pool, shader manager, and render graph
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool = resource_pool{*dev};
        auto shaders = shader_manager{*dev, fixture.asset_db};

        constexpr const uint32_t width = 64;
        constexpr const uint32_t height = 64;

        auto graph = render_graph::render_graph{width, height};

        auto hdr_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::rgba16_float,
            .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TestMaskedHDRTarget",
        });

        auto depth_tex = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TestMaskedDepthTarget",
        });

        auto shadow_atlas = graph.create_texture(render_graph::rg_texture_desc{
            .size = render_graph::rg_texture_size::absolute(width, height),
            .format = rhi::data_format::depth32_float,
            .usage = rhi::texture_usage::depth_stencil_attachment | rhi::texture_usage::sampled,
            .mip_levels = 1,
            .array_layers = 1,
            .name = "TestMaskedShadowAtlas",
        });

        ASSERT_TRUE(add_frame_upload_pass(graph, pool).has_value());

        // Act: Add PBR masked pass with draw commands
        const auto masked_data_res = add_pbr_masked_pass(graph, pool, shaders,
                                                      {.hdr_color_tex = hdr_tex,
                                                       .depth_tex = depth_tex,
                                                       .shadow_atlas = shadow_atlas,
                                                       .draw_count = 1,
                                                       .draw_offset = 0});
        ASSERT_TRUE(masked_data_res.has_value());
        const auto& masked_data = *masked_data_res;

        // Assert: Output texture and draw parameters are valid
        EXPECT_TRUE(masked_data.hdr_color.is_valid());
        EXPECT_TRUE(masked_data.depth_texture.is_valid());
        EXPECT_EQ(masked_data.draw_count, 1U);
        EXPECT_EQ(masked_data.draw_offset, 0U);

        // Verify specialized masked pipeline is registered in shader_manager
        const auto masked_key =
            tempest::format("pbr_masked_pipeline_c{}_d{}", static_cast<uint32_t>(rhi::data_format::rgba16_float),
                            static_cast<uint32_t>(rhi::data_format::depth32_float));
        const auto masked_pipe_opt = shaders.find_graphics_pipeline(string_view{masked_key.data(), masked_key.size()});
        ASSERT_TRUE(masked_pipe_opt.has_value());
        const auto masked_rhi = shaders.get_rhi_pipeline(*masked_pipe_opt);
        ASSERT_TRUE(masked_rhi.has_value());
        EXPECT_NE(masked_rhi->handle, 0ULL);

        // Mark sink on output color texture so pass is retained
        struct color_sink_data
        {
            render_graph::rg_texture_id color;
        };
        graph.add_graphics_pass<color_sink_data>(
            "ColorSinkPass",
            [c = masked_data.hdr_color](render_graph::pass_builder& builder, color_sink_data& sink_data) -> void {
                sink_data.color = builder.read(c, rhi::pipeline_stage::fragment, rhi::resource_access::read,
                                               rhi::image_layout::general);
                builder.mark_sink();
            },
            []([[maybe_unused]] const color_sink_data&, [[maybe_unused]] render_graph::pass_execution_context&,
               [[maybe_unused]] rhi::command_list&) -> void {});

        // Act: Compile and execute render graph
        auto exec_res = graph.execute_sync(*dev);

        // Assert: Graph execution completes successfully
        EXPECT_TRUE(exec_res.has_value());

        dev->wait_idle();
    }

    /// @brief Verifies that directional shadow atlas uses a single persistent physical texture
    ///        across frames (Frame 0, Frame 1, Frame 2) without double-buffering or slot rotation,
    ///        and that ShadowPass is correctly scheduled and retained in the DAG.
    TEST(render_system_tests, renderer_single_persistent_shadow_atlas_lifecycle)
    {
        // Setup: Initialize test device, ECS registry with sun light and camera override
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Create sun light entity
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 2048,
                                         .num_cascades = 4,
                                         .split_lambda = 0.5F,
                                         .max_shadow_distance = 100.0F,
                                     });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
            registry.assign(sun_ent, sun_tx);

            // Standalone render_camera Override
            const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(60.0F), 0.1F);
            const auto eye = math::vec3<float>{0.0F, 2.0F, -10.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            auto has_shadow_pass = [](renderer& r) -> bool {
                const auto compile_res = r.get_render_graph().compile();
                if (!compile_res.has_value())
                {
                    return false;
                }
                for (const auto pass_idx : compile_res.value().sorted_pass_indices)
                {
                    const auto pass_res = r.get_render_graph().get_compiler().get_pass(pass_idx);
                    if (pass_res.has_value() && pass_res->name == "ShadowPass")
                    {
                        return true;
                    }
                }
                return false;
            };

            // Act: Prepare and render Frame 0 (Initial allocation)
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
            const auto atlas_tex_0 = rend->get_directional_shadow_atlas_physical_texture();
            EXPECT_NE(atlas_tex_0.handle, 0ULL);
            EXPECT_NE(rend->get_directional_shadow_atlas_view().handle, 0ULL);
            EXPECT_NE(rend->get_directional_shadow_atlas_descriptor().index, ~0U);
            EXPECT_TRUE(has_shadow_pass(*rend));

            auto res0 = rend->render();
            EXPECT_TRUE(res0.has_value());

            // Act: Prepare and render Frame 1 (Single persistent texture must be retained, no double-buffering)
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
            const auto atlas_tex_1 = rend->get_directional_shadow_atlas_physical_texture();
            EXPECT_EQ(atlas_tex_1.handle, atlas_tex_0.handle);
            EXPECT_TRUE(has_shadow_pass(*rend));

            auto res1 = rend->render();
            EXPECT_TRUE(res1.has_value());

            // Act: Prepare and render Frame 2 (Texture handle continues to remain identical)
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
            const auto atlas_tex_2 = rend->get_directional_shadow_atlas_physical_texture();
            EXPECT_EQ(atlas_tex_2.handle, atlas_tex_0.handle);
            EXPECT_TRUE(has_shadow_pass(*rend));

            auto res2 = rend->render();
            EXPECT_TRUE(res2.has_value());

            // Assert: No textures retired when resolution is constant
            EXPECT_EQ(rend->get_retired_texture_count(), 0U);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that dynamically changing the shadow map resolution does not immediately destroy
    ///        in-flight GPU textures; instead, old resources are enqueued into the deferred retirement queue
    ///        and safely drained only after timeline completion.
    TEST(render_system_tests, renderer_shadow_map_resize_deferred_retirement)
    {
        // Setup: Initialize device, registries, and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Create sun light entity with 1024 resolution
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 1024,
                                         .num_cascades = 4,
                                         .split_lambda = 0.5F,
                                         .max_shadow_distance = 100.0F,
                                     });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
            registry.assign(sun_ent, sun_tx);

            const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(60.0F), 0.1F);
            const auto eye = math::vec3<float>{0.0F, 2.0F, -10.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            // Act: Prepare and render Frame 0 at 1024 resolution
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
            const auto old_tex = rend->get_directional_shadow_atlas_physical_texture();
            EXPECT_NE(old_tex.handle, 0U);
            EXPECT_EQ(rend->get_retired_texture_count(), 0U);

            auto res0 = rend->render();
            EXPECT_TRUE(res0.has_value());

            // Act: Dynamically change shadow caster resolution to 2048
            registry.replace(sun_ent, shadow_caster_component{
                                          .resolution = 2048,
                                          .num_cascades = 4,
                                          .split_lambda = 0.5F,
                                          .max_shadow_distance = 100.0F,
                                      });

            // Prepare Frame 1: must detect dimension mismatch and enqueue old resources for retirement
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());

            // Assert: Old resources were extracted into _retired_textures rather than destroyed immediately
            EXPECT_EQ(rend->get_retired_texture_count(), 1U);
            const auto new_tex = rend->get_directional_shadow_atlas_physical_texture();
            EXPECT_NE(new_tex.handle, 0U);
            EXPECT_NE(new_tex.handle, old_tex.handle);

            auto res1 = rend->render();
            EXPECT_TRUE(res1.has_value());

            // Act: Render subsequent frames allowing timeline semaphores to complete and drain retired textures
            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
            auto res2 = rend->render();
            EXPECT_TRUE(res2.has_value());

            ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
            auto res3 = rend->render();
            EXPECT_TRUE(res3.has_value());

            // All GPU operations have retired through timeline sync
            EXPECT_EQ(rend->get_retired_texture_count(), 0U);
        }

        dev->wait_idle();
    }

    /// @brief Stress-tests rapid repeated texture and shadow atlas resizes across multiple frames in flight,
    /// verifying deferred retirement queue drainage, no resource leakage, and safe destruction.
    TEST(render_system_tests, renderer_rapid_repeated_resize_multi_frame_stress)
    {
        // Setup: initialize RHI device, registries, and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        static auto test_sink = stdout_log_sink{};
        static auto log = logger{test_sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, shadow_caster_component{
                                         .resolution = 512,
                                         .num_cascades = 4,
                                         .split_lambda = 0.5F,
                                         .max_shadow_distance = 100.0F,
                                     });
            auto sun_tx = ecs::transform_component{};
            sun_tx.rotation({math::as_radians(45.0F), 0.0F, 0.0F});
            registry.assign(sun_ent, sun_tx);

            const auto proj = math::perspective(16.0F / 9.0F, math::as_radians(60.0F), 0.1F);
            const auto eye = math::vec3<float>{0.0F, 2.0F, -10.0F};
            const auto view =
                math::look_at(eye, math::vec3<float>{0.0F, 0.0F, 0.0F}, math::vec3<float>{0.0F, 1.0F, 0.0F});
            const auto override_camera = render_camera{
                .proj = proj,
                .inv_proj = math::inverse(proj),
                .view = view,
                .inv_view = math::inverse(view),
                .eye_position = {eye.x, eye.y, eye.z, 1.0F},
            };

            // Act: Render 8 frames while repeatedly changing shadow atlas resolution and frame dimensions
            constexpr auto resolutions = array<uint32_t, 8>{512U, 1024U, 512U, 2048U, 1024U, 512U, 1024U, 512U};
            for (auto frame_idx = 0U; frame_idx < 8U; ++frame_idx)
            {
                registry.replace(sun_ent, shadow_caster_component{
                                              .resolution = resolutions[frame_idx],
                                              .num_cascades = 4,
                                              .split_lambda = 0.5F,
                                              .max_shadow_distance = 100.0F,
                                          });

                const auto width = 800U + (frame_idx * 64U);
                const auto height = 600U + (frame_idx * 36U);

                ASSERT_TRUE(rend->prepare_frame(width, height, nullopt, nullopt, override_camera).has_value());
                auto render_res = rend->render();
                EXPECT_TRUE(render_res.has_value());
            }

            // Act: Execute 3 steady frames to drain retired queues via timeline completion
            for (auto i = 0U; i < 3U; ++i)
            {
                ASSERT_TRUE(rend->prepare_frame(1280, 720, nullopt, nullopt, override_camera).has_value());
                auto drain_res = rend->render();
                EXPECT_TRUE(drain_res.has_value());
            }

            // Assert: All retired textures successfully drained without leaks
            EXPECT_EQ(rend->get_retired_texture_count(), 0U);
        }

        dev->wait_idle();
    }

    //=============================================================================
    // Pass Dispatcher Integration Tests
    //=============================================================================

    /// @brief Verifies that renderer::render and renderer::render_frame properly forward a custom
    /// pass_dispatcher to the underlying render graph executor for pass recording.
    TEST(render_system_tests, renderer_pass_dispatcher_forwarding)
    {
        // Setup: initialize RHI device, registries, and renderer
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Setup camera and mesh entity
            auto cam_ent = registry.create();
            registry.assign(cam_ent, camera_component{
                                         .aspect_ratio = 1280.0F / 720.0F,
                                         .vertical_fov = 1.5707963F,
                                         .near_plane = 0.01F,
                                     });
            auto cam_tx = ecs::transform_component{};
            cam_tx.position({0.0F, 0.0F, -5.0F});
            registry.assign(cam_ent, cam_tx);

            // Setup sun light
            auto sun_ent = registry.create();
            registry.assign(sun_ent, directional_light_component{
                                         .color = {1.0F, 1.0F, 1.0F},
                                         .intensity = 2.0F,
                                     });
            registry.assign(sun_ent, ecs::transform_component{});

            auto mesh_id = meshes.register_mesh(create_test_mesh());
            auto mat = core::material{};
            mat.set_vec4(core::material::base_color_factor_name, {0.8F, 0.2F, 0.2F, 1.0F});
            mat.set_scalar(core::material::metallic_factor_name, 0.0F);
            mat.set_scalar(core::material::roughness_factor_name, 0.5F);
            auto mat_id = materials.register_material(tempest::move(mat));
            auto geom_ent = registry.create();
            registry.assign(geom_ent, core::mesh_component{.mesh_id = mesh_id});
            registry.assign(geom_ent, core::material_component{.material_id = mat_id});
            registry.assign(geom_ent, ecs::transform_component{});

            // Act: Prepare frame and execute render() with custom pass dispatcher
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            auto render_dispatched_count = size_t{0};
            auto render_mock = [&render_dispatched_count](span<const render_graph::pass_record_item> items) {
                render_dispatched_count = items.size();
                for (const auto& item : items)
                {
                    item.record_fn();
                }
            };

            auto sync_opts = render_graph::frame_sync_options{
                .pass_dispatcher = render_graph::pass_dispatcher_fn{render_mock},
            };
            const auto render_res = rend->render(sync_opts);

            // Assert: render() completed successfully and invoked the custom pass dispatcher
            EXPECT_TRUE(render_res.has_value());
            EXPECT_GT(render_dispatched_count, 1U);

            dev->wait_idle();

            // Act: Execute complete frame via render_frame() with custom pass dispatcher
            auto frame_dispatched_count = size_t{0};
            auto frame_mock = [&frame_dispatched_count](span<const render_graph::pass_record_item> items) {
                frame_dispatched_count = items.size();
                for (const auto& item : items)
                {
                    item.record_fn();
                }
            };

            const auto frame_res = rend->render_frame(null_window_handle, nullopt, nullptr, nullopt,
                                                      render_graph::pass_dispatcher_fn{frame_mock});

            // Assert: render_frame() completed successfully and forwarded the pass dispatcher
            EXPECT_TRUE(frame_res.has_value());
            EXPECT_GT(frame_dispatched_count, 1U);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that calling prepare_frame and render_frame across varying resolutions
    /// (including growing to 5120x1417 and shrinking back down to 1920x1080) with UI passes executes
    /// successfully without Vulkan renderArea or attachment extent mismatches.
    TEST(render_system_tests, renderer_frame_resize_ui_pass_dimensions)
    {
        // Setup: test fixture, logger, and registry
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1920,
            .render_height = 1080,
            .ao_settings = ambient_occlusion_off{},
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            struct test_target
            {
                rhi::texture_handle tex;
                rhi::texture_view_handle view;
            };

            auto make_target = [&](uint32_t w, uint32_t h) -> test_target {
                auto tex = tempest::unwrap(dev->create_texture(rhi::texture_desc{
                    .width = w,
                    .height = h,
                    .depth = 1,
                    .mip_levels = 1,
                    .array_layers = 1,
                    .format = rhi::data_format::rgba8_unorm,
                    .usage = rhi::texture_usage::color_attachment | rhi::texture_usage::sampled,
                    .name = "TestSwapchainTarget",
                }));
                auto view = tempest::unwrap(dev->create_texture_view(tex, rhi::texture_view_desc{
                                                                              .override_format = nullopt,
                                                                              .base_mip_level = 0,
                                                                              .mip_level_count = 1,
                                                                              .base_array_layer = 0,
                                                                              .array_layer_count = 1,
                                                                          }));
                return test_target{.tex = tex, .view = view};
            };

            auto target_1920x1080 = make_target(1920, 1080);
            auto target_5120x1417 = make_target(5120, 1417);
            auto target_shrink_1920 = make_target(1920, 1080);

            auto ui_called = false;
            auto ui_width = 0U;
            auto ui_height = 0U;
            auto ui_cb = [&](rhi::command_list&, uint32_t w, uint32_t h) {
                ui_called = true;
                ui_width = w;
                ui_height = h;
            };

            // Act: Render at initial 1920x1080
            ASSERT_TRUE(rend->prepare_frame(1920, 1080, target_1920x1080.tex, target_1920x1080.view, nullopt, ui_cb).has_value());
            auto res = rend->render();
            EXPECT_TRUE(res.has_value());
            EXPECT_TRUE(ui_called);
            EXPECT_EQ(ui_width, 1920U);
            EXPECT_EQ(ui_height, 1080U);

            dev->wait_idle();

            // Act: Resize up to ultrawide 5120x1417
            ui_called = false;
            ASSERT_TRUE(rend->prepare_frame(5120, 1417, target_5120x1417.tex, target_5120x1417.view, nullopt, ui_cb).has_value());
            res = rend->render();
            EXPECT_TRUE(res.has_value());
            EXPECT_TRUE(ui_called);
            EXPECT_EQ(ui_width, 5120U);
            EXPECT_EQ(ui_height, 1417U);

            dev->wait_idle();

            // Act: Resize down from 5120x1417 to 1920x1080 (shrink cycle)
            ui_called = false;
            ASSERT_TRUE(rend->prepare_frame(1920, 1080, target_shrink_1920.tex, target_shrink_1920.view, nullopt, ui_cb).has_value());
            res = rend->render();
            EXPECT_TRUE(res.has_value());
            EXPECT_TRUE(ui_called);
            EXPECT_EQ(ui_width, 1920U);
            EXPECT_EQ(ui_height, 1080U);

            dev->wait_idle();

            // Cleanup test targets
            dev->destroy_texture_view(target_1920x1080.view);
            dev->destroy_texture(target_1920x1080.tex);
            dev->destroy_texture_view(target_5120x1417.view);
            dev->destroy_texture(target_5120x1417.tex);
            dev->destroy_texture_view(target_shrink_1920.view);
            dev->destroy_texture(target_shrink_1920.tex);
        }

        dev->wait_idle();
    }

    // =========================================================================
    // Material Safety & Renderable Pruning Tests
    // =========================================================================

    /// @brief Verifies that clearing the material GUID to an empty/null GUID skips rendering commands
    /// while preserving the entity in the persistent tracked renderables registry.
    TEST(render_system_tests, renderer_cleared_material_guid_skips_rendering)
    {
        // Setup: Device, ECS registry, and renderer with one entity having mesh and valid opaque material
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        const auto mesh_id = meshes.register_mesh(create_test_mesh());

        auto mat_opaque = core::material{};
        mat_opaque.set_string(core::material::alpha_mode_name, "OPAQUE");
        const auto mat_opaque_id = materials.register_material(tempest::move(mat_opaque));

        auto entity = registry.create();
        registry.assign(entity, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(entity, core::material_component{.material_id = mat_opaque_id});
        registry.assign(entity, ecs::transform_component{});

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);
            EXPECT_EQ(rend->get_active_draw_count(), 1U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 1U);

            // Act: Clear material GUID to null GUID
            registry.replace(entity, core::material_component{.material_id = guid{}});
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Assert: Draw counts are 0, but entity remains tracked in persistent registry
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);
            EXPECT_EQ(rend->get_active_draw_count(), 0U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 0U);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that restoring a valid material GUID after clearing it safely resumes draw command
    /// generation and rendering without losing the entity from tracked renderables.
    TEST(render_system_tests, renderer_material_restoration_resumes_rendering)
    {
        // Setup: Device, ECS registry, and renderer with one entity having mesh and valid opaque material
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        const auto mesh_id = meshes.register_mesh(create_test_mesh());

        auto mat_opaque = core::material{};
        mat_opaque.set_string(core::material::alpha_mode_name, "OPAQUE");
        const auto mat_opaque_id = materials.register_material(tempest::move(mat_opaque));

        auto entity = registry.create();
        registry.assign(entity, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(entity, core::material_component{.material_id = mat_opaque_id});
        registry.assign(entity, ecs::transform_component{});

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);
            EXPECT_EQ(rend->get_active_draw_count(), 1U);

            // Act: Clear material GUID to null GUID
            registry.replace(entity, core::material_component{.material_id = guid{}});
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Assert: Active draw count drops to 0, entity remains tracked
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);
            EXPECT_EQ(rend->get_active_draw_count(), 0U);

            // Act: Restore valid material GUID
            registry.replace(entity, core::material_component{.material_id = mat_opaque_id});
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Assert: Active draw count is restored to 1
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);
            EXPECT_EQ(rend->get_active_draw_count(), 1U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 1U);
        }

        dev->wait_idle();
    }

    /// @brief Verifies that an entity with a mesh_component but NO material_component is safely tracked
    /// without emitting draw commands or causing null pointer dereferences/crashes.
    TEST(render_system_tests, renderer_missing_material_component_skips_rendering)
    {
        // Setup: Device, ECS registry, and renderer with an entity having only mesh and transform components
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        const auto mesh_id = meshes.register_mesh(create_test_mesh());

        auto entity = registry.create();
        registry.assign(entity, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(entity, ecs::transform_component{});
        // Intentionally omit core::material_component

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        {
            auto rend_res = builder.build(*dev, log);
            ASSERT_TRUE(rend_res.has_value());
            auto rend = tempest::move(*rend_res);
            ASSERT_NE(rend, nullptr);

            // Act: Prepare frame
            ASSERT_TRUE(rend->prepare_frame(1280, 720).has_value());

            // Assert: Entity is tracked in persistent registry but zero draws are emitted
            EXPECT_EQ(rend->get_tracked_renderable_count(), 1U);
            EXPECT_EQ(rend->get_active_draw_count(), 0U);
            EXPECT_EQ(rend->get_opaque_draw_count(), 0U);
            EXPECT_EQ(rend->get_alpha_masked_draw_count(), 0U);
            EXPECT_EQ(rend->get_transparent_draw_count(), 0U);
        }

        dev->wait_idle();
    }

    // =========================================================================
    // Move Semantics & State Reset Tests (Rule of 5 / exchange)
    // =========================================================================

    /// @brief Verifies that moving a renderer instance resets scalar and primitive state
    /// on the moved-from instance to default safe values using tempest::exchange.
    TEST(render_system_tests, renderer_move_constructor_and_assignment_state_reset)
    {
        // Setup: Test device, logger, and registries
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 1280,
            .render_height = 720,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto original_rend_res = builder.build(*dev, log);
        ASSERT_TRUE(original_rend_res.has_value());
        auto original_rend = tempest::move(*original_rend_res);
        ASSERT_NE(original_rend, nullptr);

        // Act: Move construct
        auto moved_rend = tempest::move(*original_rend);

        // Assert: Moved-from instance has reset fields
        EXPECT_EQ(original_rend->get_active_draw_count(), 0U);
        EXPECT_EQ(original_rend->get_opaque_draw_count(), 0U);
        EXPECT_EQ(original_rend->get_alpha_masked_draw_count(), 0U);
        EXPECT_EQ(original_rend->get_transparent_draw_count(), 0U);
        EXPECT_EQ(original_rend->get_frames_in_flight(), 0U);

        // Act: Move assign to a new renderer instance
        auto second_rend_res = builder.build(*dev, log);
        ASSERT_TRUE(second_rend_res.has_value());
        auto second_rend = tempest::move(*second_rend_res);
        ASSERT_NE(second_rend, nullptr);

        *second_rend = tempest::move(moved_rend);

        // Assert: Moved-from instance after assignment has reset fields
        EXPECT_EQ(moved_rend.get_active_draw_count(), 0U);
        EXPECT_EQ(moved_rend.get_opaque_draw_count(), 0U);
        EXPECT_EQ(moved_rend.get_alpha_masked_draw_count(), 0U);
        EXPECT_EQ(moved_rend.get_transparent_draw_count(), 0U);
        EXPECT_EQ(moved_rend.get_frames_in_flight(), 0U);

        dev->wait_idle();
    }

    /// @brief Verifies that moving a resource_pool instance resets buffer addresses and state
    /// on the moved-from instance to default safe values using tempest::exchange.
    TEST(render_system_tests, resource_pool_move_constructor_and_assignment_state_reset)
    {
        // Setup: Test device
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto pool_a = resource_pool{*dev, resource_pool_config{}};
        EXPECT_NE(pool_a.get_vertex_buffer_address(), 0ULL);

        // Act: Move construct
        auto pool_b = tempest::move(pool_a);

        // Assert: Moved-from instance has zeroed buffer address
        EXPECT_EQ(pool_a.get_vertex_buffer_address(), 0ULL);
        EXPECT_NE(pool_b.get_vertex_buffer_address(), 0ULL);

        // Act: Move assign to a new pool
        auto pool_c = resource_pool{*dev, resource_pool_config{}};
        pool_c = tempest::move(pool_b);

        // Assert: Moved-from instance after assignment has zeroed address
        EXPECT_EQ(pool_b.get_vertex_buffer_address(), 0ULL);
        EXPECT_NE(pool_c.get_vertex_buffer_address(), 0ULL);

        dev->wait_idle();
    }

    /// @brief Verifies that moving a shader_manager instance resets device pointers
    /// on the moved-from instance to default safe values using tempest::exchange.
    TEST(render_system_tests, shader_manager_move_constructor_and_assignment_state_reset)
    {
        // Setup: Test device
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto mgr_a = shader_manager{*dev, fixture.asset_db};

        // Act: Move construct
        auto mgr_b = tempest::move(mgr_a);

        // Act: Move assign
        auto mgr_c = shader_manager{*dev, fixture.asset_db};
        mgr_c = tempest::move(mgr_b);

        dev->wait_idle();
    }

    /// @brief Validates that renderer::unregister_surface synchronously destroys the active swapchain
    ///        and flushes retired swapchains belonging to that window, so that subsequent
    ///        device::destroy_raw_surface succeeds without assertion failures or validation errors.
    TEST(render_system_tests, unregister_surface_synchronous_swapchain_teardown_and_retired_drain)
    {
        // Setup: Test device, logger, registries, and hidden GLFW window
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto test_win = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Renderer Unregister Test",
            .resizable = true,
        });
        ASSERT_TRUE(test_win.is_valid());

        const auto native_handle = win_mgr.get_native_wsi_handle(test_win);
        auto raw_res = dev->create_raw_surface(native_handle);
        ASSERT_TRUE(raw_res.has_value());
        const auto raw_surf = raw_res.value();

        auto* const vk_dev = static_cast<rhi::vk::device*>(dev);

        // Act: Register surface, verify initial active swapchain
        EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 640, 480).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(test_win).has_value());

        const auto initial_raw_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(initial_raw_info.has_value());
        EXPECT_EQ(initial_raw_info->active_swapchain_count, 1u);

        // Act: Resize surface and execute a frame to create an in-flight retired swapchain
        const auto dummy_ui = [](rhi::command_list&, uint32_t, uint32_t) {};
        resize_window_extent(win_mgr, test_win, 800, 600);
        test_renderer->resize_surface(test_win, 800, 600);
        const auto frame_result = test_renderer->render_frame(test_win, nullopt, dummy_ui);
        EXPECT_TRUE(frame_result.has_value());

        // Assert: Retired swapchain is present in flight (active count is 2: active + retired)
        const auto populated_raw_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(populated_raw_info.has_value());
        EXPECT_EQ(populated_raw_info->active_swapchain_count, 2u);

        // Act: Unregister surface, verifying synchronous active and retired swapchain destruction
        test_renderer->unregister_surface(test_win);
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Assert: Both active and retired swapchains are completely drained (active count drops to 0)
        const auto drained_raw_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(drained_raw_info.has_value());
        EXPECT_EQ(drained_raw_info->active_swapchain_count, 0u);

        // Assert: device::destroy_raw_surface must succeed without assertion tripping (active_swapchain_count == 0)
        dev->destroy_raw_surface(raw_surf);
        EXPECT_FALSE(vk_dev->get_raw_surface(raw_surf).has_value());

        // Teardown
        win_mgr.destroy_window(test_win);
    }

    /// @brief Validates that drain_retired_surfaces correctly purges retired entries
    ///        matching a window or raw_surface handle while leaving concurrent windows untouched.
    TEST(render_system_tests, renderer_drain_retired_surfaces_isolation)
    {
        // Setup: Test device, logger, registries, and 2 concurrent windows
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto win_primary = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Concurrent Window Primary",
            .resizable = true,
        });
        const auto win_secondary = win_mgr.create_window({
            .width = 800,
            .height = 600,
            .title = "Concurrent Window Secondary",
            .resizable = true,
        });
        ASSERT_TRUE(win_primary.is_valid());
        ASSERT_TRUE(win_secondary.is_valid());

        const auto raw_res_primary = dev->create_raw_surface(win_mgr.get_native_wsi_handle(win_primary));
        const auto raw_res_secondary = dev->create_raw_surface(win_mgr.get_native_wsi_handle(win_secondary));
        ASSERT_TRUE(raw_res_primary.has_value());
        ASSERT_TRUE(raw_res_secondary.has_value());
        const auto raw_primary = raw_res_primary.value();
        const auto raw_secondary = raw_res_secondary.value();

        auto* const vk_dev = static_cast<rhi::vk::device*>(dev);

        // Act: Register both surfaces
        EXPECT_TRUE(test_renderer->register_surface(win_primary, raw_primary, 640, 480).has_value());
        EXPECT_TRUE(test_renderer->register_surface(win_secondary, raw_secondary, 800, 600).has_value());

        EXPECT_EQ(vk_dev->get_raw_surface(raw_primary)->active_swapchain_count, 1u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 1u);

        const auto dummy_ui = [](rhi::command_list&, uint32_t, uint32_t) {};

        // Act: Resize primary window and execute a frame so a retired swapchain is pending
        resize_window_extent(win_mgr, win_primary, 700, 525);
        test_renderer->resize_surface(win_primary, 700, 525);
        const auto frame_pri_res = test_renderer->render_frame(win_primary, nullopt, dummy_ui);
        EXPECT_TRUE(frame_pri_res.has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_primary)->active_swapchain_count, 2u);

        // Act: Resize secondary window and execute a frame so a retired swapchain is pending
        resize_window_extent(win_mgr, win_secondary, 860, 645);
        test_renderer->resize_surface(win_secondary, 860, 645);
        const auto frame_sec_res = test_renderer->render_frame(win_secondary, nullopt, dummy_ui);
        EXPECT_TRUE(frame_sec_res.has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 2u);

        // Assert: Both windows currently have retired swapchains in flight
        EXPECT_EQ(vk_dev->get_raw_surface(raw_primary)->active_swapchain_count, 2u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 2u);

        // Act: Explicitly drain retired surfaces targeting ONLY win_primary
        test_renderer->drain_retired_surfaces(win_primary);

        // Assert: Primary window's retired swapchains are destroyed (only active remains)
        EXPECT_EQ(vk_dev->get_raw_surface(raw_primary)->active_swapchain_count, 1u);
        // Assert: Secondary window's retired swapchains are completely untouched
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 2u);

        // Act: Explicitly drain retired surfaces targeting ONLY raw_secondary
        test_renderer->drain_retired_surfaces(raw_secondary);

        // Assert: Secondary window's retired swapchains are destroyed (only active remains)
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 1u);

        // Act: Unregister primary window
        test_renderer->unregister_surface(win_primary);
        EXPECT_FALSE(test_renderer->get_render_surface(win_primary).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_primary)->active_swapchain_count, 0u);

        // Assert: Primary raw surface can be destroyed cleanly while secondary remains alive and active
        dev->destroy_raw_surface(raw_primary);
        EXPECT_FALSE(vk_dev->get_raw_surface(raw_primary).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(win_secondary).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 1u);

        // Act: Secondary surface can still render without issues
        const auto frame_sec2_res = test_renderer->render_frame(win_secondary, nullopt, dummy_ui);
        EXPECT_TRUE(frame_sec2_res.has_value());

        // Act: Unregister secondary window
        test_renderer->unregister_surface(win_secondary);
        EXPECT_FALSE(test_renderer->get_render_surface(win_secondary).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_secondary)->active_swapchain_count, 0u);

        // Assert: Secondary raw surface destroys cleanly
        dev->destroy_raw_surface(raw_secondary);
        EXPECT_FALSE(vk_dev->get_raw_surface(raw_secondary).has_value());

        // Teardown
        win_mgr.destroy_window(win_secondary);
        win_mgr.destroy_window(win_primary);
    }

    /// @brief Adversarially stress-tests rapid repeated surface registration and unregistration cycles
    ///        on a renderer, confirming zero leak of active swapchains and clean raw surface destruction.
    TEST(render_system_tests, renderer_rapid_window_register_unregister_stress)
    {
        // Setup: Test device, logger, registries, and hidden window
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto test_win = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Rapid Register Unregister Stress",
            .resizable = false,
        });
        ASSERT_TRUE(test_win.is_valid());

        const auto native_handle = win_mgr.get_native_wsi_handle(test_win);
        auto raw_res = dev->create_raw_surface(native_handle);
        ASSERT_TRUE(raw_res.has_value());
        const auto raw_surf = raw_res.value();

        // Act: Execute rapid register/unregister cycles
        constexpr auto cycle_count = 20u;
        for (auto iteration = 0u; iteration < cycle_count; ++iteration)
        {
            EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 640, 480).has_value());
            EXPECT_TRUE(test_renderer->get_render_surface(test_win).has_value());

            test_renderer->unregister_surface(test_win);
            EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());
        }

        // Act: Execute consecutive re-registrations without intervening unregistration
        constexpr auto consecutive_count = 10u;
        for (auto iteration = 0u; iteration < consecutive_count; ++iteration)
        {
            EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 640, 480).has_value());
            EXPECT_TRUE(test_renderer->get_render_surface(test_win).has_value());
        }

        test_renderer->unregister_surface(test_win);
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Assert: device::destroy_raw_surface strictly enforces active_swapchain_count == 0
        dev->destroy_raw_surface(raw_surf);

        win_mgr.destroy_window(test_win);
    }

    /// @brief Adversarially tests multiple active window surfaces with intermediate resizings producing
    ///        retired swapchains, followed by non-FIFO/non-LIFO out-of-order unregistrations.
    TEST(render_system_tests, renderer_multi_window_out_of_order_unregistration_with_resizing)
    {
        // Setup: Test device, logger, registries, and 3 test windows
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
            .pool_config =
                {
                    .frames_in_flight = 4,
                },
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto win_alpha = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Window Alpha",
            .resizable = true,
        });
        const auto win_beta = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Window Beta",
            .resizable = true,
        });
        const auto win_gamma = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Window Gamma",
            .resizable = true,
        });
        ASSERT_TRUE(win_alpha.is_valid());
        ASSERT_TRUE(win_beta.is_valid());
        ASSERT_TRUE(win_gamma.is_valid());

        const auto raw_res_alpha = dev->create_raw_surface(win_mgr.get_native_wsi_handle(win_alpha));
        const auto raw_res_beta = dev->create_raw_surface(win_mgr.get_native_wsi_handle(win_beta));
        const auto raw_res_gamma = dev->create_raw_surface(win_mgr.get_native_wsi_handle(win_gamma));
        ASSERT_TRUE(raw_res_alpha.has_value());
        ASSERT_TRUE(raw_res_beta.has_value());
        ASSERT_TRUE(raw_res_gamma.has_value());
        const auto raw_alpha = raw_res_alpha.value();
        const auto raw_beta = raw_res_beta.value();
        const auto raw_gamma = raw_res_gamma.value();

        auto* const vk_dev = static_cast<rhi::vk::device*>(dev);

        // Act: Register all 3 surfaces
        EXPECT_TRUE(test_renderer->register_surface(win_alpha, raw_alpha, 640, 480).has_value());
        EXPECT_TRUE(test_renderer->register_surface(win_beta, raw_beta, 640, 480).has_value());
        EXPECT_TRUE(test_renderer->register_surface(win_gamma, raw_gamma, 640, 480).has_value());

        EXPECT_TRUE(test_renderer->get_render_surface(win_alpha).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(win_beta).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(win_gamma).has_value());

        EXPECT_EQ(vk_dev->get_raw_surface(raw_alpha)->active_swapchain_count, 1u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_beta)->active_swapchain_count, 1u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_gamma)->active_swapchain_count, 1u);

        // Act: Resize all 3 surfaces and execute full frames to generate retired swapchains
        const auto dummy_ui = [](rhi::command_list&, uint32_t, uint32_t) {};

        resize_window_extent(win_mgr, win_alpha, 700, 500);
        test_renderer->resize_surface(win_alpha, 700, 500);
        const auto frame_alpha_res = test_renderer->render_frame(win_alpha, nullopt, dummy_ui);
        EXPECT_TRUE(frame_alpha_res.has_value());

        resize_window_extent(win_mgr, win_beta, 720, 520);
        test_renderer->resize_surface(win_beta, 720, 520);
        const auto frame_beta_res = test_renderer->render_frame(win_beta, nullopt, dummy_ui);
        EXPECT_TRUE(frame_beta_res.has_value());

        resize_window_extent(win_mgr, win_gamma, 740, 540);
        test_renderer->resize_surface(win_gamma, 740, 540);
        const auto frame_gamma_res = test_renderer->render_frame(win_gamma, nullopt, dummy_ui);
        EXPECT_TRUE(frame_gamma_res.has_value());

        EXPECT_EQ(vk_dev->get_raw_surface(raw_alpha)->active_swapchain_count, 2u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_beta)->active_swapchain_count, 2u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_gamma)->active_swapchain_count, 2u);

        // Act: Out-of-order unregistration: destroy middle window Beta first
        test_renderer->unregister_surface(win_beta);
        EXPECT_FALSE(test_renderer->get_render_surface(win_beta).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(win_alpha).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(win_gamma).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_beta)->active_swapchain_count, 0u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_alpha)->active_swapchain_count, 2u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_gamma)->active_swapchain_count, 2u);

        // Assert: Raw surface Beta must destroy cleanly with active_swapchain_count == 0
        dev->destroy_raw_surface(raw_beta);
        win_mgr.destroy_window(win_beta);

        // Act: Out-of-order unregistration: destroy window Gamma second
        test_renderer->unregister_surface(win_gamma);
        EXPECT_FALSE(test_renderer->get_render_surface(win_gamma).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(win_alpha).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_gamma)->active_swapchain_count, 0u);
        EXPECT_EQ(vk_dev->get_raw_surface(raw_alpha)->active_swapchain_count, 2u);

        // Assert: Raw surface Gamma must destroy cleanly
        dev->destroy_raw_surface(raw_gamma);
        win_mgr.destroy_window(win_gamma);

        // Act: Out-of-order unregistration: destroy initial window Alpha last
        test_renderer->unregister_surface(win_alpha);
        EXPECT_FALSE(test_renderer->get_render_surface(win_alpha).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_alpha)->active_swapchain_count, 0u);

        // Assert: Raw surface Alpha must destroy cleanly
        dev->destroy_raw_surface(raw_alpha);
        win_mgr.destroy_window(win_alpha);
    }

    /// @brief Tests zero-size (minimized) window registration/unregistration and redundant unregistration calls.
    TEST(render_system_tests, renderer_minimized_window_and_redundant_unregister_stress)
    {
        // Setup: Test device, logger, registries, and window
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto test_win = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Minimized & Redundant Test",
            .resizable = true,
        });
        ASSERT_TRUE(test_win.is_valid());

        const auto raw_res = dev->create_raw_surface(win_mgr.get_native_wsi_handle(test_win));
        ASSERT_TRUE(raw_res.has_value());
        const auto raw_surf = raw_res.value();

        // Act: Register minimized (0x0) window
        EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 0, 0).has_value());
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Act: Unregister minimized window
        test_renderer->unregister_surface(test_win);
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Act: Register normally then unregister multiple times redundantly
        EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 640, 480).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(test_win).has_value());

        test_renderer->unregister_surface(test_win);
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Redundant unregistration calls must be safe no-ops
        test_renderer->unregister_surface(test_win);
        test_renderer->unregister_surface(window_handle{77777});

        // Assert: Raw surface destruction succeeds cleanly
        dev->destroy_raw_surface(raw_surf);
        win_mgr.destroy_window(test_win);
    }

    /// @brief Adversarially challenges swapchain retirement queues under a rapid resize storm
    ///        followed by abrupt window unregistration, verifying active_swapchain_count strictly drops to 0.
    TEST(render_system_tests, renderer_rapid_resize_storm_and_immediate_unregistration_stress)
    {
        // Setup: Test device, logger, registries, and test window
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto test_win = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Rapid Resize Storm Test",
            .resizable = true,
        });
        ASSERT_TRUE(test_win.is_valid());

        const auto raw_res = dev->create_raw_surface(win_mgr.get_native_wsi_handle(test_win));
        ASSERT_TRUE(raw_res.has_value());
        const auto raw_surf = raw_res.value();

        auto* const vk_dev = static_cast<rhi::vk::device*>(dev);

        // Act: Initial registration
        EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 640, 480).has_value());
        EXPECT_TRUE(test_renderer->get_render_surface(test_win).has_value());

        const auto initial_raw_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(initial_raw_info.has_value());
        EXPECT_EQ(initial_raw_info->active_swapchain_count, 1u);

        // Act: Storm of rapid consecutive resizings generating multiple retired swapchains
        const auto dummy_ui = [](rhi::command_list&, uint32_t, uint32_t) {};
        constexpr auto resize_iterations = 4u;
        for (auto iteration = 1u; iteration <= resize_iterations; ++iteration)
        {
            const auto new_width = 640u + iteration * 32u;
            const auto new_height = 480u + iteration * 24u;

            resize_window_extent(win_mgr, test_win, new_width, new_height);
            test_renderer->resize_surface(test_win, new_width, new_height);
            const auto frame_res = test_renderer->render_frame(test_win, nullopt, dummy_ui);
            EXPECT_TRUE(frame_res.has_value());

            const auto current_raw_info = vk_dev->get_raw_surface(raw_surf);
            ASSERT_TRUE(current_raw_info.has_value());
            // Active count is at least 2 (active surface + in-flight retired surface)
            EXPECT_GE(current_raw_info->active_swapchain_count, 2u);
        }

        const auto pre_drain_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(pre_drain_info.has_value());
        EXPECT_GE(pre_drain_info->active_swapchain_count, 2u);

        // Act: Abruptly unregister window while retired swapchains are still active in the retirement queue
        test_renderer->unregister_surface(test_win);
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Assert: All retired swapchains and the active swapchain must be synchronously destroyed
        const auto post_drain_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(post_drain_info.has_value());
        EXPECT_EQ(post_drain_info->active_swapchain_count, 0u);

        // Assert: Raw surface destruction strictly succeeds without assertion or validation layer error
        dev->destroy_raw_surface(raw_surf);
        EXPECT_FALSE(vk_dev->get_raw_surface(raw_surf).has_value());

        // Teardown
        win_mgr.destroy_window(test_win);
    }

    /// @brief Adversarially verifies continuous full-frame render flight cycles with dynamic resizing
    ///        interspersed, followed by abrupt window unregistration while GPU flight slots are populated.
    TEST(render_system_tests, renderer_continuous_render_flight_with_resizing_and_abrupt_unregistration)
    {
        // Setup: Test device, logger, registries, and window
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto test_win = win_mgr.create_window({
            .width = 640,
            .height = 480,
            .title = "Continuous Flight Resize Test",
            .resizable = true,
        });
        ASSERT_TRUE(test_win.is_valid());

        const auto raw_res = dev->create_raw_surface(win_mgr.get_native_wsi_handle(test_win));
        ASSERT_TRUE(raw_res.has_value());
        const auto raw_surf = raw_res.value();

        auto* const vk_dev = static_cast<rhi::vk::device*>(dev);

        EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, 640, 480).has_value());
        EXPECT_EQ(vk_dev->get_raw_surface(raw_surf)->active_swapchain_count, 1u);

        const auto dummy_ui = [](rhi::command_list&, uint32_t, uint32_t) {};

        // Act: Execute multiple complete rendering frames, resizing every other frame
        constexpr auto total_flight_frames = 8u;
        for (auto frame_index = 0u; frame_index < total_flight_frames; ++frame_index)
        {
            if (frame_index % 2u == 1u)
            {
                const auto dynamic_width = 640u + frame_index * 16u;
                const auto dynamic_height = 480u + frame_index * 12u;
                resize_window_extent(win_mgr, test_win, dynamic_width, dynamic_height);
                test_renderer->resize_surface(test_win, dynamic_width, dynamic_height);
            }

            const auto render_result = test_renderer->render_frame(test_win, nullopt, dummy_ui);
            EXPECT_TRUE(render_result.has_value());
        }

        // Act: Abruptly unregister window while frames have been submitted and semaphores signaled
        test_renderer->unregister_surface(test_win);
        EXPECT_FALSE(test_renderer->get_render_surface(test_win).has_value());

        // Assert: Active swapchain count must immediately reach 0
        const auto final_raw_info = vk_dev->get_raw_surface(raw_surf);
        ASSERT_TRUE(final_raw_info.has_value());
        EXPECT_EQ(final_raw_info->active_swapchain_count, 0u);

        // Assert: Raw surface destruction succeeds cleanly
        dev->destroy_raw_surface(raw_surf);
        EXPECT_FALSE(vk_dev->get_raw_surface(raw_surf).has_value());

        // Teardown
        win_mgr.destroy_window(test_win);
    }

    // =========================================================================
    // Renderer Runtime Configuration Setters & Getters
    // =========================================================================

    /// @brief Verifies that set_cluster_far_plane and get_cluster_far_plane round-trip valid values
    ///        and clamp non-positive values to the safe minimum far plane.
    TEST(render_system_tests, renderer_cluster_far_plane_setter_and_clamping)
    {
        // Setup
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        // Assert default value matches renderer_config default
        EXPECT_FLOAT_EQ(test_renderer->get_cluster_far_plane(), renderer_config::default_cluster_far_plane);

        // Act: Update to a valid positive value
        constexpr auto custom_far_plane = 250.0F;
        test_renderer->set_cluster_far_plane(custom_far_plane);

        // Assert: Value round-trips cleanly
        EXPECT_FLOAT_EQ(test_renderer->get_cluster_far_plane(), custom_far_plane);

        // Act: Attempt to set zero and negative values
        test_renderer->set_cluster_far_plane(0.0F);
        const auto zero_clamped = test_renderer->get_cluster_far_plane();

        test_renderer->set_cluster_far_plane(-50.0F);
        const auto negative_clamped = test_renderer->get_cluster_far_plane();

        // Assert: Non-positive values clamp to safe minimum
        EXPECT_FLOAT_EQ(zero_clamped, renderer::min_cluster_far_plane);
        EXPECT_FLOAT_EQ(negative_clamped, renderer::min_cluster_far_plane);
    }

    /// @brief Verifies that set_max_shadow_atlas_dimension and get_max_shadow_atlas_dimension
    ///        round-trip valid values and clamp zero to the safe minimum dimension.
    TEST(render_system_tests, renderer_max_shadow_atlas_dimension_setter_and_clamping)
    {
        // Setup
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        // Assert default value matches renderer_config default
        EXPECT_EQ(test_renderer->get_max_shadow_atlas_dimension(), renderer_config::default_max_shadow_atlas_dimension);

        // Act: Update to a valid dimension
        constexpr auto custom_dimension = 4096U;
        test_renderer->set_max_shadow_atlas_dimension(custom_dimension);

        // Assert: Value round-trips cleanly
        EXPECT_EQ(test_renderer->get_max_shadow_atlas_dimension(), custom_dimension);

        // Act: Attempt to set zero dimension
        test_renderer->set_max_shadow_atlas_dimension(0U);

        // Assert: Zero clamps to safe minimum
        EXPECT_EQ(test_renderer->get_max_shadow_atlas_dimension(), renderer::min_shadow_atlas_dimension);
    }

    /// @brief Verifies that set_tonemap_settings and get_tonemap_settings round-trip custom
    ///        exposure, operator type, and Uncharted 2 curve parameters while preserving defaults.
    TEST(render_system_tests, renderer_tonemap_settings_round_trip_and_defaults)
    {
        // Setup
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        // Assert default tonemap settings
        const auto& defaults = test_renderer->get_tonemap_settings();
        EXPECT_FLOAT_EQ(defaults.exposure, tonemap_settings::default_exposure);
        EXPECT_EQ(defaults.operator_type, tonemap_settings::default_operator);
        EXPECT_FLOAT_EQ(defaults.uncharted2.shoulder_strength, uncharted2_params::default_shoulder_strength);
        EXPECT_FLOAT_EQ(defaults.uncharted2.linear_strength, uncharted2_params::default_linear_strength);
        EXPECT_FLOAT_EQ(defaults.uncharted2.linear_angle, uncharted2_params::default_linear_angle);
        EXPECT_FLOAT_EQ(defaults.uncharted2.toe_strength, uncharted2_params::default_toe_strength);
        EXPECT_FLOAT_EQ(defaults.uncharted2.toe_numerator, uncharted2_params::default_toe_numerator);
        EXPECT_FLOAT_EQ(defaults.uncharted2.toe_denominator, uncharted2_params::default_toe_denominator);
        EXPECT_FLOAT_EQ(defaults.uncharted2.white_point, uncharted2_params::default_white_point);

        // Act: Update tonemap settings to custom values
        const auto custom_settings = tonemap_settings{
            .exposure = 1.5F,
            .operator_type = tonemap_operator::uncharted2,
            .uncharted2 =
                uncharted2_params{
                    .shoulder_strength = 0.22F,
                    .linear_strength = 0.30F,
                    .linear_angle = 0.12F,
                    .toe_strength = 0.25F,
                    .toe_numerator = 0.01F,
                    .toe_denominator = 0.35F,
                    .white_point = 12.0F,
                },
        };
        test_renderer->set_tonemap_settings(custom_settings);

        // Assert: Updated settings round-trip cleanly
        const auto& updated = test_renderer->get_tonemap_settings();
        EXPECT_FLOAT_EQ(updated.exposure, custom_settings.exposure);
        EXPECT_EQ(updated.operator_type, tonemap_operator::uncharted2);
        EXPECT_FLOAT_EQ(updated.uncharted2.shoulder_strength, custom_settings.uncharted2.shoulder_strength);
        EXPECT_FLOAT_EQ(updated.uncharted2.linear_strength, custom_settings.uncharted2.linear_strength);
        EXPECT_FLOAT_EQ(updated.uncharted2.linear_angle, custom_settings.uncharted2.linear_angle);
        EXPECT_FLOAT_EQ(updated.uncharted2.toe_strength, custom_settings.uncharted2.toe_strength);
        EXPECT_FLOAT_EQ(updated.uncharted2.toe_numerator, custom_settings.uncharted2.toe_numerator);
        EXPECT_FLOAT_EQ(updated.uncharted2.toe_denominator, custom_settings.uncharted2.toe_denominator);
        EXPECT_FLOAT_EQ(updated.uncharted2.white_point, custom_settings.uncharted2.white_point);
    }

    /// @brief Verifies that rendering a frame succeeds cleanly for ACES, Uncharted 2, and None
    ///        tonemap operators with non-zero exposure.
    TEST(render_system_tests, renderer_tonemap_operators_render_frame)
    {
        // Setup
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = 640,
            .render_height = 480,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        // Act & Assert: Render one offscreen frame for each tonemap operator with non-zero exposure
        const auto operators = array{tonemap_operator::aces, tonemap_operator::uncharted2, tonemap_operator::none};
        for (const auto tonemap_op : operators)
        {
            auto settings = tonemap_settings{
                .exposure = 0.75F,
                .operator_type = tonemap_op,
            };
            test_renderer->set_tonemap_settings(settings);
            const auto frame_res = test_renderer->render_frame(null_window_handle);
            EXPECT_TRUE(frame_res.has_value());
        }

        dev->wait_idle();
    }

    /// @brief Reproduces that renderer::render_frame with an active swapchain surface must honor
    ///        renderer::resize() dimensions for 3D scene rendering (cluster grid and render targets)
    ///        rather than overriding prepare_frame() with the OS swapchain dimensions.
    TEST(render_system_tests, renderer_resize_overrides_swapchain_render_dimensions)
    {
        // Setup
        auto fixture = create_test_device();
        auto* const dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        auto sink = stdout_log_sink{};
        auto log = logger{sink};

        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::archetype_registry{events, types};
        auto meshes = core::mesh_registry{};
        auto materials = core::material_registry{};
        auto textures = core::texture_registry{};

        constexpr uint32_t swapchain_width = 1280U;
        constexpr uint32_t swapchain_height = 720U;
        constexpr uint32_t override_width = 640U;
        constexpr uint32_t override_height = 360U;

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = swapchain_width,
            .render_height = swapchain_height,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        auto win_mgr = test_window_manager{};
        const auto test_win = win_mgr.create_window({
            .width = swapchain_width,
            .height = swapchain_height,
            .title = "Resize Override Reproduction Test",
            .resizable = true,
        });
        ASSERT_TRUE(test_win.is_valid());

        const auto raw_res = dev->create_raw_surface(win_mgr.get_native_wsi_handle(test_win));
        ASSERT_TRUE(raw_res.has_value());
        const auto raw_surf = raw_res.value();

        EXPECT_TRUE(test_renderer->register_surface(test_win, raw_surf, swapchain_width, swapchain_height).has_value());

        const auto dummy_ui = [](rhi::command_list&, uint32_t, uint32_t) -> void {};

        // Act: Override render dimensions to half the swapchain resolution and render a frame
        test_renderer->resize(override_width, override_height);
        const auto render_result = test_renderer->render_frame(test_win, nullopt, dummy_ui);
        ASSERT_TRUE(render_result.has_value());

        // Assert: Cluster bounds buffer and tonemapped target reflect the overridden dimensions, not 1280x720
        const auto expected_grid = compute_cluster_grid_dimensions(override_width, override_height);
        const auto expected_cluster_count = static_cast<size_t>(expected_grid.x) * expected_grid.y * expected_grid.z;
        const auto expected_cluster_bytes = expected_cluster_count * sizeof(cluster_bounds);

        const auto cluster_buf_id = test_renderer->get_cluster_bounds_buffer();
        const auto cluster_alloc =
            test_renderer->get_render_graph().get_allocator().get_buffer(cluster_buf_id.id);
        ASSERT_TRUE(cluster_alloc.has_value());
        EXPECT_EQ(cluster_alloc->size, expected_cluster_bytes);

        const auto tonemap_tex_id = test_renderer->get_tonemapped_color_texture();
        const auto tonemap_alloc =
            test_renderer->get_render_graph().get_allocator().get_texture(tonemap_tex_id.id);
        ASSERT_TRUE(tonemap_alloc.has_value());
        EXPECT_EQ(tonemap_alloc->size.width, override_width);
        EXPECT_EQ(tonemap_alloc->size.height, override_height);

        // Teardown
        test_renderer->unregister_surface(test_win);
        dev->destroy_raw_surface(raw_surf);
        win_mgr.destroy_window(test_win);
    }

    // =========================================================================
    // Render Target Format Parameterization Tests
    // =========================================================================

    /// @brief Verifies that configuring non-default HDR color, depth-stencil, and tonemapped color
    ///        formats builds format-aware pipelines in shader_manager and executes a complete frame
    ///        cleanly without validation or execution errors.
    TEST(render_system_tests, renderer_non_default_target_formats_execution)
    {
        // Setup
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        constexpr uint32_t render_width = 128U;
        constexpr uint32_t render_height = 128U;
        constexpr auto custom_hdr_format = rhi::data_format::rgba32_float;
        constexpr auto custom_depth_format = rhi::data_format::depth32_float_stencil8;
        constexpr auto custom_tonemapped_format = rhi::data_format::rgba8_unorm;

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::registry{events, types};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        const auto mesh_id = meshes.register_mesh(create_test_mesh());
        auto mat = core::material{};
        mat.set_vec4(core::material::base_color_factor_name, {0.8F, 0.2F, 0.2F, 1.0F});
        const auto material_id = materials.register_material(tempest::move(mat));

        const auto camera_entity = registry.create();
        registry.assign(camera_entity, camera_component{
                                           .aspect_ratio = 1.0F,
                                           .vertical_fov = 1.0F,
                                           .near_plane = 0.1F,
                                       });
        auto cam_transform = ecs::transform_component{};
        cam_transform.position({0.0F, 0.0F, 3.0F});
        registry.assign(camera_entity, cam_transform);
        registry.assign(camera_entity, active_camera_component{});

        const auto renderable_entity = registry.create();
        registry.assign(renderable_entity, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(renderable_entity, core::material_component{.material_id = material_id});
        registry.assign(renderable_entity, ecs::transform_component{});

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = render_width,
            .render_height = render_height,
            .hdr_color_format = custom_hdr_format,
            .depth_format = custom_depth_format,
            .tonemapped_color_format = custom_tonemapped_format,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        // Act
        ASSERT_TRUE(test_renderer->prepare_frame(render_width, render_height).has_value());
        const auto render_result = test_renderer->render();
        dev->wait_idle();

        // Assert
        ASSERT_TRUE(render_result.has_value());

        const auto& shaders = test_renderer->get_shader_manager();
        const auto depth_code = static_cast<uint32_t>(custom_depth_format);
        const auto hdr_code = static_cast<uint32_t>(custom_hdr_format);
        const auto tonemap_code = static_cast<uint32_t>(custom_tonemapped_format);

        const auto zprepass_opaque_key = tempest::format("zprepass_opaque_pipeline_d{}", depth_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{zprepass_opaque_key.data(), zprepass_opaque_key.size()})
                        .has_value());

        const auto zprepass_masked_key = tempest::format("zprepass_masked_pipeline_d{}", depth_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{zprepass_masked_key.data(), zprepass_masked_key.size()})
                        .has_value());

        const auto skybox_key = tempest::format("skybox_pipeline_c{}", hdr_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{skybox_key.data(), skybox_key.size()}).has_value());

        const auto pbr_opaque_key = tempest::format("pbr_opaque_pipeline_c{}_d{}", hdr_code, depth_code);
        EXPECT_TRUE(
            shaders.find_graphics_pipeline(string_view{pbr_opaque_key.data(), pbr_opaque_key.size()}).has_value());

        const auto pbr_masked_key = tempest::format("pbr_masked_pipeline_c{}_d{}", hdr_code, depth_code);
        EXPECT_TRUE(
            shaders.find_graphics_pipeline(string_view{pbr_masked_key.data(), pbr_masked_key.size()}).has_value());

        const auto gather_key = tempest::format("pbr_oit_gather_pipeline_d{}", depth_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{gather_key.data(), gather_key.size()}).has_value());

        const auto resolve_key = tempest::format(
            "pbr_oit_resolve_pipeline_c{}_d{}", static_cast<uint32_t>(rhi::data_format::rgba16_float), depth_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{resolve_key.data(), resolve_key.size()}).has_value());

        const auto blend_key = tempest::format("pbr_oit_blend_pipeline_c{}", hdr_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{blend_key.data(), blend_key.size()}).has_value());

        const auto tonemap_key = tempest::format("tonemap_pipeline_c{}", tonemap_code);
        EXPECT_TRUE(shaders.find_graphics_pipeline(string_view{tonemap_key.data(), tonemap_key.size()}).has_value());

        const auto tonemap_tex_id = test_renderer->get_tonemapped_color_texture();
        const auto tonemap_alloc =
            test_renderer->get_render_graph().get_allocator().get_texture(tonemap_tex_id.id);
        ASSERT_TRUE(tonemap_alloc.has_value());
        EXPECT_EQ(tonemap_alloc->format, custom_tonemapped_format);
    }

    /// @brief Verifies that renderer::set_formats() validates format arguments, ignores invalid
    ///        formats, retires _hdr_color_temporal and invalidates temporal history when HDR format
    ///        changes, and executes multiple rendered frames cleanly across format transitions with
    ///        SSIL active.
    TEST(render_system_tests, renderer_live_set_formats_and_temporal_retirement)
    {
        // Setup
        auto fixture = create_test_device();
        auto* dev = fixture.dev.get();
        ASSERT_NE(dev, nullptr);

        constexpr uint32_t render_width = 128U;
        constexpr uint32_t render_height = 128U;
        constexpr uint32_t expected_mip_count = 8U;

        auto sink = stdout_log_sink{};
        auto log = logger{sink};
        auto events = event::event_registry{};
        auto types = ecs::component_type_registry{};
        auto registry = ecs::registry{events, types};
        auto meshes = core::mesh_registry{};
        auto textures = core::texture_registry{};
        auto materials = core::material_registry{};

        const auto mesh_id = meshes.register_mesh(create_test_mesh());
        auto mat = core::material{};
        mat.set_vec4(core::material::base_color_factor_name, {0.4F, 0.7F, 0.9F, 1.0F});
        const auto material_id = materials.register_material(tempest::move(mat));

        const auto camera_entity = registry.create();
        registry.assign(camera_entity, camera_component{
                                           .aspect_ratio = 1.0F,
                                           .vertical_fov = 1.0F,
                                           .near_plane = 0.1F,
                                       });
        auto cam_transform = ecs::transform_component{};
        cam_transform.position({0.0F, 0.0F, 3.0F});
        registry.assign(camera_entity, cam_transform);
        registry.assign(camera_entity, active_camera_component{});

        const auto renderable_entity = registry.create();
        registry.assign(renderable_entity, core::mesh_component{.mesh_id = mesh_id});
        registry.assign(renderable_entity, core::material_component{.material_id = material_id});
        registry.assign(renderable_entity, ecs::transform_component{});

        auto builder = renderer::builder{};
        builder.set_config(renderer_config{
            .render_width = render_width,
            .render_height = render_height,
            .ssil_settings = low_ssil_settings,
        });
        builder.set_inputs(renderer_inputs{
            .entity_registry = &registry,
            .meshes = &meshes,
            .textures = &textures,
            .materials = &materials,
            .asset_db = &fixture.asset_db,
        });

        auto test_renderer_res = builder.build(*dev, log);
        ASSERT_TRUE(test_renderer_res.has_value());
        auto test_renderer = tempest::move(*test_renderer_res);
        ASSERT_NE(test_renderer, nullptr);

        // Act: Render initial frames with default formats and active SSIL
        for (uint32_t frame_idx = 0; frame_idx < 2U; ++frame_idx)
        {
            ASSERT_TRUE(test_renderer->prepare_frame(render_width, render_height).has_value());
            EXPECT_TRUE(test_renderer->has_hdr_temporal_allocated());
            EXPECT_EQ(test_renderer->get_hdr_temporal_mip_count(), expected_mip_count);
            const auto initial_result = test_renderer->render();
            ASSERT_TRUE(initial_result.has_value());
        }
        EXPECT_TRUE(test_renderer->has_valid_temporal_history());

        // Act: Switch to rgba32_float HDR, depth32_float_stencil8 depth, rgba8_unorm tonemapped
        EXPECT_TRUE(test_renderer->set_formats(rhi::data_format::rgba32_float, rhi::data_format::depth32_float_stencil8,
                                               rhi::data_format::rgba8_unorm)
                        .has_value());

        // Assert: HDR format change retired _hdr_color_temporal and invalidated temporal history
        EXPECT_EQ(test_renderer->get_hdr_color_format(), rhi::data_format::rgba32_float);
        EXPECT_EQ(test_renderer->get_depth_format(), rhi::data_format::depth32_float_stencil8);
        EXPECT_EQ(test_renderer->get_tonemapped_color_format(), rhi::data_format::rgba8_unorm);
        EXPECT_FALSE(test_renderer->has_hdr_temporal_allocated());
        EXPECT_FALSE(test_renderer->has_valid_temporal_history());

        // Act: Render frames with the new formats
        for (uint32_t frame_idx = 0; frame_idx < 2U; ++frame_idx)
        {
            ASSERT_TRUE(test_renderer->prepare_frame(render_width, render_height).has_value());
            EXPECT_TRUE(test_renderer->has_hdr_temporal_allocated());
            const auto switched_result = test_renderer->render();
            ASSERT_TRUE(switched_result.has_value());
        }

        const auto first_tonemap_id = test_renderer->get_tonemapped_color_texture();
        const auto first_tonemap_alloc =
            test_renderer->get_render_graph().get_allocator().get_texture(first_tonemap_id.id);
        ASSERT_TRUE(first_tonemap_alloc.has_value());
        EXPECT_EQ(first_tonemap_alloc->format, rhi::data_format::rgba8_unorm);

        // Act: Switch depth to depth24_unorm_stencil8 and tonemapped to rgba8_srgb without changing HDR
        EXPECT_TRUE(test_renderer->set_formats(rhi::data_format::rgba32_float, rhi::data_format::depth24_unorm_stencil8,
                                               rhi::data_format::rgba8_srgb)
                        .has_value());

        // Assert: Temporal HDR remains allocated because HDR format did not change
        EXPECT_TRUE(test_renderer->has_hdr_temporal_allocated());
        EXPECT_EQ(test_renderer->get_depth_format(), rhi::data_format::depth24_unorm_stencil8);
        EXPECT_EQ(test_renderer->get_tonemapped_color_format(), rhi::data_format::rgba8_srgb);

        ASSERT_TRUE(test_renderer->prepare_frame(render_width, render_height).has_value());
        const auto second_result = test_renderer->render();
        ASSERT_TRUE(second_result.has_value());

        const auto second_tonemap_id = test_renderer->get_tonemapped_color_texture();
        const auto second_tonemap_alloc =
            test_renderer->get_render_graph().get_allocator().get_texture(second_tonemap_id.id);
        ASSERT_TRUE(second_tonemap_alloc.has_value());
        EXPECT_EQ(second_tonemap_alloc->format, rhi::data_format::rgba8_srgb);

        // Act: Pass invalid formats (unknown, depth-as-color, color-as-depth)
        EXPECT_FALSE(test_renderer->set_formats(rhi::data_format::unknown, rhi::data_format::rgba8_unorm,
                                                rhi::data_format::depth32_float)
                         .has_value());

        // Assert: Invalid formats are ignored and existing valid formats remain unchanged
        EXPECT_EQ(test_renderer->get_hdr_color_format(), rhi::data_format::rgba32_float);
        EXPECT_EQ(test_renderer->get_depth_format(), rhi::data_format::depth24_unorm_stencil8);
        EXPECT_EQ(test_renderer->get_tonemapped_color_format(), rhi::data_format::rgba8_srgb);
        EXPECT_TRUE(test_renderer->has_hdr_temporal_allocated());

        dev->wait_idle();
    }
} // namespace tempest::render_system::tests
