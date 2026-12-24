#include <tempest/editor.hpp>
#include <tempest/editor_engine_context.hpp>
#include <tempest/game_module.hpp>
#include <tempest/memory.hpp>
#include <tempest/move.hpp>
#include <tempest/play_mode_controller.hpp>
#include <tempest/rhi.hpp>
#include <tempest/shared_library.hpp>
#include <tempest/span.hpp>
#include <tempest/string.hpp>
#include <tempest/string_view.hpp>
#include <tempest/tempest.hpp>
#include <tempest/ui.hpp>
#include <tempest/vector.hpp>

#if defined(TEMPEST_STATIC_LINK)
extern "C"
{
    void on_load(tempest::engine_context* engine, tempest::editor::editor_context* editor,
                 tempest::span<tempest::string_view> args);
    void on_unload();
}
#endif

namespace
{
    using namespace tempest;

#if !defined(TEMPEST_STATIC_LINK)
#if defined(TEMPEST_PLATFORM_WINDOWS)
    inline constexpr auto game_library_name = L"game-runtime.dll";
    inline constexpr auto game_editor_library_name = L"game-editor.dll";
#elif defined(TEMPEST_PLATFORM_LINUX)
    inline constexpr auto game_library_name = "libgame-runtime.so";
    inline constexpr auto game_editor_library_name = "libgame-editor.so";
#endif
#endif

    auto run(span<string_view> args) -> int
    {
#if defined(TEMPEST_STATIC_LINK)
        const auto game_register_types_result =
            optional<void (*)(ecs::component_type_registry&)>(&tempest_game_register_types);
        const auto game_on_load_result =
            optional<game_runtime_context* (*)(engine_context&, span<const string_view>)>(&tempest_game_on_load);
        const auto game_on_unload_result = optional<void (*)(game_runtime_context*)>(&tempest_game_on_unload);
        const auto game_on_play_begin_result =
            optional<void (*)(game_runtime_context*, const play_settings&)>(&tempest_game_on_play_begin);
        const auto game_on_play_end_result = optional<void (*)(game_runtime_context*)>(&tempest_game_on_play_end);
        const auto game_editor_on_load_result =
            optional<void (*)(engine_context*, editor::editor_context*, span<string_view>)>(&on_load);
        const auto game_editor_on_unload_result = optional<void (*)()>(&on_unload);
#else
        auto game_shared_library_result = shared_library::load(game_library_name);
        if (!game_shared_library_result)
        {
            return 1;
        }

        auto game_editor_shared_library_result = shared_library::load(game_editor_library_name);
        if (!game_editor_shared_library_result)
        {
            return 1;
        }

        const auto& game_shared_library = *game_shared_library_result;
        const auto game_register_types_result =
            game_shared_library.get_function_handle<void, ecs::component_type_registry&>("tempest_game_register_types");
        const auto game_on_load_result =
            game_shared_library.get_function_handle<game_runtime_context*, engine_context&, span<const string_view>>(
                "tempest_game_on_load");
        const auto game_on_unload_result =
            game_shared_library.get_function_handle<void, game_runtime_context*>("tempest_game_on_unload");
        const auto game_on_play_begin_result =
            game_shared_library.get_function_handle<void, game_runtime_context*, const play_settings&>(
                "tempest_game_on_play_begin");
        const auto game_on_play_end_result =
            game_shared_library.get_function_handle<void, game_runtime_context*>("tempest_game_on_play_end");

        if (!game_on_load_result)
        {
            return 1;
        }

        const auto& game_editor_shared_library = *game_editor_shared_library_result;
        const auto game_editor_on_load_result =
            game_editor_shared_library
                .get_function_handle<void, engine_context*, editor::editor_context*, span<string_view>>("on_load");
        const auto game_editor_on_unload_result = game_editor_shared_library.get_function_handle<void>("on_unload");

        if (!game_editor_on_load_result || !game_editor_on_unload_result)
        {
            return 1;
        }
#endif

        {
            auto tempest_engine = editor::editor_engine_context();

            auto window_data = tempest_engine.register_window(
                {
                    .width = 1920,
                    .height = 1080,
                    .title = "Tempest Editor",
                    .fullscreen = false,
                    .resizable = true,
                    .present_mode = rhi::present_mode::mailbox,
                },
                false);

            if (!window_data.handle.is_valid())
            {
                tempest_engine.get_logger().fatal("Failed to create editor window.");
                return 1;
            }

            auto* const render_surface = tempest_engine.get_render_surface(window_data.handle);
            auto const target_format =
                render_surface ? rhi::to_data_format(render_surface->get_format()) : rhi::data_format::rgba8_unorm;

            auto ui_ctx =
                editor::ui_context(tempest_engine.get_window_manager(), window_data.handle, tempest_engine.get_device(),
                                   tempest_engine.get_assets(), target_format, 3);

            auto ui_editor = editor::editor_context(tempest_engine, window_data.handle, ui_ctx);

            if (game_register_types_result)
            {
                (*game_register_types_result)(tempest_engine.get_components());
            }

            auto* const game =
                (*game_on_load_result)(tempest_engine, span<const string_view>{args.data(), args.size()});

            if (game_on_play_begin_result)
            {
                tempest_engine.get_play_mode_controller().set_on_play_begin(
                    [fn = *game_on_play_begin_result, game](const play_settings& settings) {
                        fn(game, settings);
                    });
            }

            if (game_on_play_end_result)
            {
                tempest_engine.get_play_mode_controller().set_on_play_end(
                    [fn = *game_on_play_end_result, game]() {
                        fn(game);
                    });
            }

            (*game_editor_on_load_result)(&tempest_engine, &ui_editor, args);

            const auto project_initialized = ui_editor.initialize_project_from_startup(args);
            if (project_initialized)
            {
                tempest_engine.load_startup_scene_if_needed();
            }

            tempest_engine.run();

            (*game_editor_on_unload_result)();

            if (game_on_unload_result)
            {
                (*game_on_unload_result)(game);
            }
        }

        return 0;
    }
} // namespace

#if defined(TEMPEST_PLATFORM_WINDOWS)

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <shellapi.h>
#include <windows.h>

auto WINAPI WinMain(HINSTANCE /*unused*/, HINSTANCE /*unused*/, LPSTR /*cmdline*/, int /*unused*/) -> int
{
    // Try to attach to parent console if invoked from terminal
    [[maybe_unused]] const auto console_attached = AttachConsole(ATTACH_PARENT_PROCESS);

    auto arg_count = 0;
    auto* const args = CommandLineToArgvW(GetCommandLineW(), &arg_count);

    auto utf8_args = tempest::vector<tempest::string>{};
    for (auto arg_idx = 0; arg_idx < arg_count; ++arg_idx)
    {
        const auto utf8_size = WideCharToMultiByte(CP_UTF8, 0, args[arg_idx], -1, nullptr, 0, nullptr, nullptr);
        if (utf8_size > 0)
        {
            auto utf8_arg = tempest::string(utf8_size - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, args[arg_idx], -1, utf8_arg.data(), utf8_size, nullptr, nullptr);
            utf8_args.push_back(tempest::move(utf8_arg));
        }
        else
        {
            utf8_args.push_back({});
        }
    }

    LocalFree(args);

    // Convert to vector of string_view for easier handling
    auto arg_views = tempest::vector<tempest::string_view>{};
    for (const auto& arg : utf8_args)
    {
        arg_views.push_back(arg);
    }

    return run(arg_views);
}
#else
int main(int argc, char* argv[])
{
    auto arg_views = tempest::vector<tempest::string_view>{};
    for (auto arg_idx = 0; arg_idx < argc; ++arg_idx)
    {
        arg_views.push_back(argv[arg_idx]);
    }

    return run(arg_views);
}
#endif