#include "example_registry.hpp"
#include "examples/render_system_example.hpp"

#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/format.hpp>
#include <tempest/logger.hpp>
#include <tempest/print.hpp>
#include <tempest/rhi.hpp>
#include <tempest/span.hpp>
#include <tempest/string_view.hpp>
#include <tempest/vk/context.hpp>

#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#ifdef TEMPEST_PLATFORM_WINDOWS
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#elif defined(TEMPEST_PLATFORM_LINUX)
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#endif

namespace
{
    using namespace tempest;
    using namespace tempest::rhi;
    using namespace tempest::rhi::examples;

    auto parse_u32(string_view s) -> uint32_t
    {
        auto val = uint32_t{0};
        for (auto ch : s)
        {
            if (ch >= '0' && ch <= '9')
            {
                val = (val * 10) + static_cast<uint32_t>(ch - '0');
            }
            else
            {
                break;
            }
        }
        return val;
    }

    struct cli_options
    {
        string_view example_name = "triangle";
        string_view model_name = "";
        uint32_t width = 1920;
        uint32_t height = 1080;
        uint32_t max_frames = 0;
        bool list_examples = false;
        bool show_help = false;
    };

    auto print_help(const char* prog_name) -> void
    {
        println("Tempest RHI Examples\n"
                "Usage: {} [options] [example-name]\n\n"
                "Options:\n"
                "  -l, --list             List all available examples\n"
                "  -e, --example <name>   Select an example to run (default: triangle)\n"
                "  -m, --model <name>     Select model for render_system (sponza, chess, abeautifulgame)\n"
                "  -w, --width <pixels>   Window width (default: 1280)\n"
                "  -h, --height <pixels>  Window height (default: 720)\n"
                "  -f, --frames <count>   Run for N frames and exit (0 = infinite)\n"
                "  --help                 Show this help message\n\n"
                "Available Examples:",
                prog_name);

        for (const auto& ex : example_registry::get_examples())
        {
            println("  {}\t- {}", ex.name, ex.description);
        }
    }

    auto print_list() -> void
    {
        println("Tempest RHI Examples - Available Examples:");
        for (const auto& ex : example_registry::get_examples())
        {
            if (ex.name == "triangle")
            {
                println("  * {} (Default)\n    {}", ex.name, ex.description);
            }
            else
            {
                println("  * {}\n    {}", ex.name, ex.description);
            }
        }
    }

    auto parse_args(int argc, char** argv) -> optional<cli_options>
    {
        auto options = cli_options{};

        for (int i = 1; i < argc; ++i)
        {
            auto arg = string_view{static_cast<const char*>(argv[i])};

            if (arg == "--list" || arg == "-l")
            {
                options.list_examples = true;
                return options;
            }
            if (arg == "--help" || arg == "-h")
            {
                options.show_help = true;
                return options;
            }
            if (arg == "--example" || arg == "-e")
            {
                if (i + 1 < argc)
                {
                    options.example_name = static_cast<const char*>(argv[++i]);
                }
                else
                {
                    println_to(stderr_stream, "Error: --example requires an argument.");
                    return nullopt;
                }
            }
            else if (arg == "--model" || arg == "-m")
            {
                if (i + 1 < argc)
                {
                    options.model_name = static_cast<const char*>(argv[++i]);
                }
                else
                {
                    println_to(stderr_stream,
                               "Error: --model requires an argument (e.g. sponza, chess, abeautifulgame).");
                    return nullopt;
                }
            }
            else if (arg == "--width" || arg == "-w")
            {
                if (i + 1 < argc)
                {
                    options.width = parse_u32(argv[++i]);
                }
                else
                {
                    println_to(stderr_stream, "Error: --width requires a numeric argument.");
                    return nullopt;
                }
            }
            else if (arg == "--height")
            {
                if (i + 1 < argc)
                {
                    options.height = parse_u32(argv[++i]);
                }
                else
                {
                    println_to(stderr_stream, "Error: --height requires a numeric argument.");
                    return nullopt;
                }
            }
            else if (arg == "--frames" || arg == "-f")
            {
                if (i + 1 < argc)
                {
                    options.max_frames = parse_u32(argv[++i]);
                }
                else
                {
                    println_to(stderr_stream, "Error: --frames requires a numeric argument.");
                    return nullopt;
                }
            }
            else if (!arg.empty() && arg[0] == '-')
            {
                println_to(stderr_stream, "Error: Unknown option '{}'. Use --help for usage.", arg);
                return nullopt;
            }
            else
            {
                // Positional example name
                options.example_name = arg;
            }
        }

        return options;
    }

    struct frame_sync
    {
        semaphore_handle acquire_sem{};
        semaphore_handle timeline_sem{};
        uint64_t timeline_value{0};
    };
} // namespace

auto main(int argc, char** argv) -> int
{
    auto parsed_opts = parse_args(argc, argv);
    if (!parsed_opts.has_value())
    {
        return 1;
    }

    auto opts = *parsed_opts;

    if (opts.show_help)
    {
        print_help(argv[0]);
        return 0;
    }

    if (opts.list_examples)
    {
        print_list();
        return 0;
    }

    auto example_meta = example_registry::find_example(opts.example_name);
    if (!example_meta.has_value())
    {
        println_to(stderr_stream, "Error: Unknown example '{}'.\n", opts.example_name);
        print_list();
        return 1;
    }

    println("Starting Tempest RHI Example: {}\nDescription: {}", example_meta->name, example_meta->description);

    // Initialize GLFW
    if (glfwInit() != GLFW_TRUE)
    {
        println_to(stderr_stream, "Failed to initialize GLFW.");
        return 1;
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    auto title = format("Tempest RHI - {}", example_meta->name);
    auto* window =
        glfwCreateWindow(static_cast<int>(opts.width), static_cast<int>(opts.height), title.c_str(), nullptr, nullptr);
    if (window == nullptr)
    {
        println_to(stderr_stream, "Failed to create GLFW window.");
        glfwTerminate();
        return 1;
    }

    // Create RHI Context and Device
    auto log_sink = stdout_log_sink{};
    auto log = logger{log_sink};

    auto ctx_desc = context_desc{
        .application_name = "Tempest RHI Examples",
        .version_major = 1,
        .version_minor = 0,
        .version_patch = 0,
        .enable_api_validation = true,
        .api = graphics_api::vulkan,
    };

    auto ctx_res = vk::create_context(ctx_desc, log);
    if (!ctx_res.has_value())
    {
        println_to(stderr_stream, "Failed to create RHI context.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    auto context = tempest::move(ctx_res).value();
    auto devices = context->enumerate_devices();
    if (devices.empty())
    {
        println_to(stderr_stream, "No compatible GPU devices found.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    println("Using GPU: {}", devices[0].name);
    auto dev_res = context->create_device(devices[0].device_uuid);
    if (!dev_res.has_value())
    {
        println_to(stderr_stream, "Failed to create RHI device.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    auto dev = tempest::move(*dev_res);

    // Create WSI Surface & Negotiate sRGB Swapchain Format
#ifdef TEMPEST_PLATFORM_WINDOWS
    auto native_handle = native_wsi_handle{
        .display = GetModuleHandle(nullptr),
        .window = glfwGetWin32Window(window),
    };
#elif defined(TEMPEST_PLATFORM_LINUX)
    auto native_handle = native_wsi_handle{
        .display = static_cast<void*>(glfwGetX11Display()),
        .window = reinterpret_cast<void*>(static_cast<uintptr_t>(glfwGetX11Window(window))),
    };
#else
    auto native_handle = native_wsi_handle{};
#endif

    auto raw_res = dev->create_raw_surface(native_handle);
    if (!raw_res.has_value())
    {
        println_to(stderr_stream, "Failed to create raw surface.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    auto raw_surf = raw_res.value();

    auto caps = dev->get_surface_capabilities(raw_surf);
    if (caps.supported_formats.empty() || caps.supported_present_modes.empty())
    {
        println_to(stderr_stream, "Surface capabilities query returned no formats or present modes.");
        dev->destroy_raw_surface(raw_surf);
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // Negotiate sRGB non-linear color space with bgra8_srgb or rgba8_srgb
    auto selected_surface_format = optional<surface_format>{};
    for (const auto& fmt : caps.supported_formats)
    {
        if (fmt.color_space == surface_color_space::srgb_nonlinear &&
            (fmt.format == render_surface_format::bgra8_srgb || fmt.format == render_surface_format::rgba8_srgb))
        {
            selected_surface_format = fmt;
            break;
        }
    }
    if (!selected_surface_format)
    {
        // Fallback to first available format
        selected_surface_format = caps.supported_formats[0];
    }

    auto selected_present_mode = present_mode::vsync;
    for (const auto& mode : caps.supported_present_modes)
    {
        if (mode == present_mode::vsync)
        {
            selected_present_mode = mode;
            break;
        }
    }

    println("Selected Surface Format: {} (sRGB Non-linear)",
            selected_surface_format->format == render_surface_format::bgra8_srgb    ? "BGRA8_SRGB"
            : selected_surface_format->format == render_surface_format::rgba8_srgb  ? "RGBA8_SRGB"
            : selected_surface_format->format == render_surface_format::bgra8_unorm ? "BGRA8_UNORM"
                                                                                    : "RGBA8_UNORM");

    auto surf_desc = render_surface_desc{
        .raw_surface = raw_surf,
        .present_mode = selected_present_mode,
        .format = *selected_surface_format,
        .width = opts.width,
        .height = opts.height,
        .min_image_count = caps.min_image_count,
        .preferred_image_count = caps.min_image_count + 1,
    };

    auto surf_res = dev->create_render_surface(surf_desc);
    if (!surf_res.has_value())
    {
        println_to(stderr_stream, "Failed to create render surface.");
        dev->destroy_raw_surface(raw_surf);
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    auto surface = tempest::move(*surf_res);

    // Initialize Example Instance
    if (!opts.model_name.empty())
    {
        if (opts.model_name == "chess" || opts.model_name == "abeautifulgame")
        {
            render_system_example::set_default_model(scene_model::chess);
        }
        else if (opts.model_name == "sponza")
        {
            render_system_example::set_default_model(scene_model::sponza);
        }
    }

    auto example_instance = example_meta->factory();
    if (!example_instance->init(*dev, surface->get_format()))
    {
        println_to(stderr_stream, "Failed to initialize example '{}'.", example_meta->name);
        dev->destroy_render_surface(tempest::move(surface));
        dev->destroy_raw_surface(raw_surf);
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // Setup Synchronization Objects
    // - Acquire and timeline semaphores are per frame in flight
    // - Render (present) semaphores are indexed per swapchain image to ensure safe reuse
    constexpr auto max_frames_in_flight = size_t{2};
    auto frame_syncs = array<frame_sync, max_frames_in_flight>{};
    for (auto& sync : frame_syncs)
    {
        sync.acquire_sem = tempest::unwrap(dev->create_binary_semaphore());
        sync.timeline_sem = tempest::unwrap(dev->create_timeline_semaphore());
        sync.timeline_value = 0;
    }

    auto render_semaphores = vector<semaphore_handle>{};
    auto get_render_semaphore = [&](uint32_t image_index) -> semaphore_handle {
        while (image_index >= render_semaphores.size())
        {
            render_semaphores.push_back(tempest::unwrap(dev->create_binary_semaphore()));
        }
        return render_semaphores[image_index];
    };

    auto& graphics_port = dev->get_graphics_execution_port();
    auto frame_index = uint64_t{0};
    auto need_recreate = false;

    // Main Render Loop
    while (glfwWindowShouldClose(window) == GLFW_FALSE && (opts.max_frames == 0 || frame_index < opts.max_frames))
    {
        glfwPollEvents();

        auto cur_w = 0;
        auto cur_h = 0;
        glfwGetFramebufferSize(window, &cur_w, &cur_h);

        if (cur_w == 0 || cur_h == 0)
        {
            // Window is minimized
            continue;
        }

        if (static_cast<uint32_t>(cur_w) != surface->get_width() ||
            static_cast<uint32_t>(cur_h) != surface->get_height() || need_recreate)
        {
            dev->wait_idle();

            auto new_caps = dev->get_surface_capabilities(raw_surf);
            auto new_surf_desc = render_surface_desc{
                .raw_surface = raw_surf,
                .present_mode = selected_present_mode,
                .format = *selected_surface_format,
                .width = static_cast<uint32_t>(cur_w),
                .height = static_cast<uint32_t>(cur_h),
                .min_image_count = new_caps.min_image_count,
                .preferred_image_count = new_caps.min_image_count + 1,
                .old_surface = surface.get(),
            };

            auto new_surf_res = dev->create_render_surface(new_surf_desc);
            if (new_surf_res.has_value())
            {
                dev->destroy_render_surface(tempest::move(surface));
                surface = tempest::move(*new_surf_res);
                example_instance->on_resize(*dev, surface->get_format(), surface->get_width(), surface->get_height());
                need_recreate = false;
            }
            else
            {
                continue;
            }
        }

        auto& sync = frame_syncs[frame_index % max_frames_in_flight];

        // Wait for previous frame using this flight slot to finish
        if (sync.timeline_value > 0)
        {
            dev->wait_for_sync(host_sync_point{
                .semaphore = sync.timeline_sem,
                .value = sync.timeline_value,
            });
        }

        // Acquire next swapchain image
        auto acquire_res = surface->acquire_next_image(device_sync_point{
            .semaphore = sync.acquire_sem,
            .value = 0,
            .stages = pipeline_stage::attachment_output,
        });

        if (!acquire_res.has_value())
        {
            if (acquire_res.error() == swapchain_error::out_of_date ||
                acquire_res.error() == swapchain_error::suboptimal)
            {
                need_recreate = true;
            }
            continue;
        }

        auto sc_img = acquire_res.value();

        auto render_sem = get_render_semaphore(sc_img.swapchain_image_index);
        sync.timeline_value = frame_index + 1;

        const auto frame_info = frame_render_info{
            .dev = *dev,
            .swapchain_texture = sc_img.texture,
            .swapchain_view = sc_img.view,
            .width = surface->get_width(),
            .height = surface->get_height(),
            .acquire_semaphore = sync.acquire_sem,
            .render_semaphore = render_sem,
            .timeline_semaphore = sync.timeline_sem,
            .timeline_value = sync.timeline_value,
        };

        example_instance->render(frame_info);

        // Present swapchain image
        auto present_res = surface->present(graphics_port, device_sync_point{
                                                               .semaphore = render_sem,
                                                               .value = 0,
                                                           });
        if (!present_res.has_value() &&
            (present_res.error() == swapchain_error::out_of_date || present_res.error() == swapchain_error::suboptimal))
        {
            need_recreate = true;
        }

        frame_index++;
    }

    // Cleanup & Shutdown
    dev->wait_idle();

    example_instance->shutdown(*dev);

    for (auto& sync : frame_syncs)
    {
        dev->destroy_semaphore(sync.acquire_sem);
        dev->destroy_semaphore(sync.timeline_sem);
    }

    for (auto sem : render_semaphores)
    {
        dev->destroy_semaphore(sem);
    }

    dev->destroy_render_surface(tempest::move(surface));
    dev->destroy_raw_surface(raw_surf);

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
