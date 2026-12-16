#include <tempest/algorithm.hpp>
#include <tempest/checked.hpp>
#include <tempest/editor.hpp>

#include <tempest/editor_engine_context.hpp>
#include <tempest/filesystem.hpp>
#include <tempest/play_mode_controller.hpp>
#include <tempest/functional.hpp>
#include <tempest/memory.hpp>
#include <tempest/menus/menu_item.hpp>
#include <tempest/move.hpp>
#include <tempest/render_system/camera_system.hpp>
#include <tempest/render_system/render_components.hpp>
#include <tempest/string.hpp>
#include <tempest/tempest.hpp>
#include <tempest/transform_component.hpp>
#include <tempest/windows/hierarchy_window.hpp>
#include <tempest/windows/inspector_window.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <tempest/format.hpp>
#include <tempest/math_utils.hpp>

namespace tempest::editor
{
    namespace
    {
        class open_project_menu_item final : public menu_item
        {
          public:
            explicit open_project_menu_item(project_launcher_dialog& launcher)
                : menu_item("File", "Open Project..."), _launcher{launcher}
            {
            }

            [[nodiscard]] auto get_shortcut() const noexcept -> string_view override
            {
                return "Ctrl+O";
            }

            auto on_press() noexcept -> void override
            {
                _launcher->open(launcher_tab::open_browse);
            }

          private:
            non_null<project_launcher_dialog> _launcher;
        };

        class new_project_menu_item final : public menu_item
        {
          public:
            explicit new_project_menu_item(project_launcher_dialog& launcher)
                : menu_item("File", "New Project..."), _launcher{launcher}
            {
            }

            [[nodiscard]] auto get_shortcut() const noexcept -> string_view override
            {
                return "Ctrl+Shift+N";
            }

            auto on_press() noexcept -> void override
            {
                _launcher->open(launcher_tab::create_project);
            }

          private:
            non_null<project_launcher_dialog> _launcher;
        };

        class exit_menu_item final : public menu_item
        {
          public:
            exit_menu_item(engine_context& ctx) : menu_item("File", "Exit"), _ctx{&ctx}
            {
            }

            auto on_press() noexcept -> void override
            {
                _ctx->request_close(true);
            }

          private:
            engine_context* _ctx;
        };

        class create_empty_entity_menu final : public menu_item
        {
          public:
            create_empty_entity_menu(engine_context& ctx, hierarchy_window& hierarchy)
                : menu_item("Entities", "Create Empty"), _ctx{&ctx}, _hierarchy{&hierarchy}
            {
            }

            auto on_press() noexcept -> void override
            {
                auto& entities = _ctx->get_entities();
                const auto created = entities.create();
                _hierarchy->set_selected_entity(created);
            }

          private:
            engine_context* _ctx;
            hierarchy_window* _hierarchy;
        };

        class web_profiler_menu_item final : public menu_item
        {
          public:
            web_profiler_menu_item(editor_engine_context& ctx) : menu_item("Tools", "Web Profiler"), _ctx{&ctx}
            {
            }

            [[nodiscard]] auto get_shortcut() const noexcept -> string_view override
            {
                return "Ctrl+Alt+P";
            }

            auto on_press() noexcept -> void override
            {
                _ctx->open_profiler_in_browser();
            }

          private:
            editor_engine_context* _ctx;
        };

        class live_stream_menu_item final : public menu_item
        {
          public:
            live_stream_menu_item(editor_engine_context& ctx)
                : menu_item("Tools", "Enable Live Telemetry Stream"), _ctx{&ctx}
            {
            }

            [[nodiscard]] auto is_checked() const noexcept -> bool override
            {
                return _ctx->is_live_stream_enabled();
            }

            auto on_press() noexcept -> void override
            {
                _ctx->set_live_stream_enabled(!_ctx->is_live_stream_enabled());
            }

          private:
            editor_engine_context* _ctx;
        };

        class gpu_stats_menu_item final : public menu_item
        {
          public:
            gpu_stats_menu_item(editor_engine_context& ctx)
                : menu_item("Tools", "Capture GPU Pipeline Statistics"), _ctx{&ctx}
            {
            }

            [[nodiscard]] auto is_checked() const noexcept -> bool override
            {
                return _ctx->is_gpu_stats_enabled();
            }

            auto on_press() noexcept -> void override
            {
                _ctx->set_gpu_stats_enabled(!_ctx->is_gpu_stats_enabled());
            }

          private:
            editor_engine_context* _ctx;
        };

        class open_captures_folder_menu_item final : public menu_item
        {
          public:
            open_captures_folder_menu_item(editor_engine_context& ctx)
                : menu_item("Tools", "Open Captures Folder..."), _ctx{&ctx}
            {
            }

            auto on_press() noexcept -> void override
            {
                _ctx->open_captures_folder();
            }

          private:
            editor_engine_context* _ctx;
        };

        class log_view_menu_item final : public menu_item
        {
          public:
            explicit log_view_menu_item(log_view_window& window)
                : menu_item("Window", "Log View"), _window{&window}
            {
            }

            [[nodiscard]] auto is_checked() const noexcept -> bool override
            {
                return _window->open;
            }

            auto on_press() noexcept -> void override
            {
                _window->open = !_window->open;
            }

          private:
            log_view_window* _window;
        };

        class project_view_menu_item final : public menu_item
        {
          public:
            explicit project_view_menu_item(project_view_window& window)
                : menu_item("Window", "Project"), _window{window}
            {
            }

            [[nodiscard]] auto is_checked() const noexcept -> bool override
            {
                return _window->is_open();
            }

            auto on_press() noexcept -> void override
            {
                _window->set_open(!_window->is_open());
            }

          private:
            non_null<project_view_window> _window;
        };

        class render_settings_menu_item final : public menu_item
        {
          public:
            explicit render_settings_menu_item(render_settings_window& window)
                : menu_item("Window", "Render Settings"), _window{window}
            {
            }

            [[nodiscard]] auto is_checked() const noexcept -> bool override
            {
                return _window->is_open();
            }

            auto on_press() noexcept -> void override
            {
                _window->set_open(!_window->is_open());
            }

          private:
            non_null<render_settings_window> _window;
        };

        class undo_menu_item final : public menu_item
        {
          public:
            undo_menu_item(command_history& history, editor_engine_context& ctx)
                : menu_item("Edit", "Undo"), _history{&history}, _ctx{&ctx}
            {
            }

            [[nodiscard]] auto get_shortcut() const noexcept -> string_view override
            {
                return "Ctrl+Z";
            }

            [[nodiscard]] auto validate() const noexcept -> bool override
            {
                return _history->can_undo();
            }

            auto on_press() noexcept -> void override
            {
                auto cmd_ctx = command_context{
                    .registry = _ctx->get_entities(),
                    .scene_manager = _ctx->get_scene_manager(),
                    .events = &_ctx->get_events(),
                };
                _history->undo(cmd_ctx);
            }

          private:
            command_history* _history;
            editor_engine_context* _ctx;
        };

        class redo_menu_item final : public menu_item
        {
          public:
            redo_menu_item(command_history& history, editor_engine_context& ctx)
                : menu_item("Edit", "Redo"), _history{&history}, _ctx{&ctx}
            {
            }

            [[nodiscard]] auto get_shortcut() const noexcept -> string_view override
            {
                return "Ctrl+Y";
            }

            [[nodiscard]] auto validate() const noexcept -> bool override
            {
                return _history->can_redo();
            }

            auto on_press() noexcept -> void override
            {
                auto cmd_ctx = command_context{
                    .registry = _ctx->get_entities(),
                    .scene_manager = _ctx->get_scene_manager(),
                    .events = &_ctx->get_events(),
                };
                _history->redo(cmd_ctx);
            }

          private:
            command_history* _history;
            editor_engine_context* _ctx;
        };
    } // namespace

    editor_context::menu_hierarchy::menu_node::~menu_node() = default;

    void editor_context::menu_hierarchy::draw()
    {
        auto draw_node = [](menu_node& node, auto&& draw) -> void {
            const auto& title = node.name;
            const auto enabled = node.menu ? node.menu->validate() : true;

            if (node.menu)
            {
                const auto shortcut = node.menu->get_shortcut();
                const auto *const shortcut_str = shortcut.empty() ? nullptr : string(shortcut).c_str();
                const auto selected = node.menu->is_checked();
                const auto pressed = ImGui::MenuItem(title.c_str(), shortcut_str, selected, enabled);
                if (pressed)
                {
                    node.menu->on_press();
                }
            }
            else
            {
                if (ImGui::BeginMenu(title.c_str(), enabled))
                {
                    for (auto& child : node.children)
                    {
                        draw(*child, draw);
                    }

                    ImGui::EndMenu();
                }
            }
        };

        for (auto& menu : _root_nodes)
        {
            draw_node(*menu, draw_node);
        }
    }

    void editor_context::menu_hierarchy::add_menu_item(unique_ptr<menu_item> menu)
    {
        auto* menus_to_search = &_root_nodes;
        const auto *path_begin_it = menu->get_menu_path().begin();

        for (const auto& path_elem : menu->get_menu_path())
        {
            // Find the matching element
            auto found = false;
            for (auto& elem : *menus_to_search)
            {
                if (elem->name == path_elem)
                {
                    found = true;
                    menus_to_search = &elem->children;
                    break;
                }
            }

            if (!found)
            {
                break;
            }

            path_begin_it++;
        }

        // Insert the elements
        for (const auto *it = path_begin_it; it != menu->get_menu_path().end(); ++it)
        {
            auto node = make_unique<menu_node>();
            node->name = string(*it);

            menus_to_search->push_back(tempest::move(node));
            menus_to_search = &menus_to_search->back()->children;
        }

        auto menu_elem = make_unique<menu_node>();
        menu_elem->name = string(menu->get_menu_item_name());
        menu_elem->menu = tempest::move(menu);
        menus_to_search->push_back(tempest::move(menu_elem));
    }

    editor_context::~editor_context()
    {
        if (_engine_ctx != nullptr)
        {
            _engine_ctx->clear_editor_callbacks();
        }
    }

    editor_context::editor_context(editor_engine_context& ctx, window_handle win, ui_context& ui_ctx)
        : _engine_ctx{&ctx}, _win{win}, _ui_ctx{&ui_ctx},
          _inspector_view{register_window(make_unique<inspector_window>(
              ctx.get_entities(), &ctx.get_scene_manager(), &_selection, &_history, nullptr,
              &ctx.get_events(), nullptr, &ctx.get_play_mode_controller().get_session_diff()))},
          _hierarchy_view{register_window(make_unique<hierarchy_window>(
              ctx.get_entities(), ctx.get_scene_manager(), _selection, ctx.get_logger(), &_history,
              &ctx.get_play_mode_controller().get_session_diff()))},
          _viewport_view{register_window(make_unique<viewport_window>(ctx, &_history))},
          _log_view{register_window(make_unique<log_view_window>(ctx.get_log_store()))},
          _project_view{register_window(make_unique<project_view_window>(
              ctx.get_scene_manager(), _selection, ctx.get_scene_manager().get_asset_database(),
              &_history, &ctx.get_entities(), ctx.get_scene_manager().get_reverse_dependency_index()))},
          _render_settings_view{register_window(make_unique<render_settings_window>(ctx, _viewport_view))}
    {
        ctx.set_ui_context(&ui_ctx);
        _selection.attach_event_registry(ctx.get_events());

        _launcher_dialog.set_session_file_path(ctx.get_session_file_path());

        _launcher_dialog.set_on_open_project([this](string_view path) -> bool {
            return open_project(path);
        });

        _launcher_dialog.set_on_create_project([this](string_view name, string_view parent_dir) -> bool {
            return create_project(name, parent_dir);
        });

        _launcher_dialog.set_on_exit([this]() -> void {
            if (_engine_ctx != nullptr)
            {
                _engine_ctx->request_close(true);
            }
        });

        _launcher_dialog.set_has_active_project([this]() -> bool {
            return _engine_ctx != nullptr && _engine_ctx->has_project();
        });

        register_on_paint_callback([&, this](engine_context& engine_ctx) -> void {
            // Sync aspect ratio to editor camera
            const auto current_aspect = _viewport_view->aspect_ratio();
            _engine_ctx->get_editor_camera().set_aspect_ratio(current_aspect);

            // If a game camera exists, sync its aspect ratio too (only on delta to prevent event spam)
            auto& cam_sys = _engine_ctx->get_renderer().get_camera_system();
            auto active_cam_opt = cam_sys.get_active_camera_entity();
            if (active_cam_opt.has_value())
            {
                const auto active_ent = active_cam_opt.value();
                if (const auto* cam = engine_ctx.get_entities().try_get<render_system::camera_component>(active_ent))
                {
                    if (tempest::abs(cam->aspect_ratio - current_aspect) > 1e-4F)
                    {
                        auto camera_copy = *cam;
                        camera_copy.aspect_ratio = current_aspect;
                        engine_ctx.get_entities().assign_or_replace(active_ent, camera_copy);
                    }
                }
            }

            _ui_ctx->begin_ui_commands();
            draw();
            _ui_ctx->finish_ui_commands();
        });

        register_menu_item(make_unique<new_project_menu_item>(_launcher_dialog));
        register_menu_item(make_unique<open_project_menu_item>(_launcher_dialog));
        register_menu_item(make_unique<exit_menu_item>(ctx));
        register_menu_item(make_unique<undo_menu_item>(_history, ctx));
        register_menu_item(make_unique<redo_menu_item>(_history, ctx));
        register_menu_item(make_unique<create_empty_entity_menu>(ctx, *_hierarchy_view));
        register_menu_item(make_unique<web_profiler_menu_item>(ctx));
        register_menu_item(make_unique<live_stream_menu_item>(ctx));
        register_menu_item(make_unique<gpu_stats_menu_item>(ctx));
        register_menu_item(make_unique<open_captures_folder_menu_item>(ctx));
        register_menu_item(make_unique<log_view_menu_item>(*_log_view));
        register_menu_item(make_unique<project_view_menu_item>(*_project_view));
        register_menu_item(make_unique<render_settings_menu_item>(*_render_settings_view));
    }

    auto editor_context::_process_shortcuts() -> void
    {
        if (_engine_ctx == nullptr)
        {
            return;
        }

        const auto ctrl = ImGui::IsKeyDown(ImGuiMod_Ctrl);
        const auto alt = ImGui::IsKeyDown(ImGuiMod_Alt);
        const auto shift = ImGui::IsKeyDown(ImGuiMod_Shift);

        // Ctrl + Z: Undo
        if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Z, false))
        {
            auto cmd_ctx = command_context{
                .registry = _engine_ctx->get_entities(),
                .scene_manager = _engine_ctx->get_scene_manager(),
                .events = &_engine_ctx->get_events(),
            };
            _history.undo(cmd_ctx);
        }

        // Ctrl + Y or Ctrl + Shift + Z: Redo
        if ((ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Y, false)) ||
            (ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Z, false)))
        {
            auto cmd_ctx = command_context{
                .registry = _engine_ctx->get_entities(),
                .scene_manager = _engine_ctx->get_scene_manager(),
                .events = &_engine_ctx->get_events(),
            };
            _history.redo(cmd_ctx);
        }

        // Ctrl + Alt + P: Open Web Profiler in default browser
        if (ctrl && alt && !shift && ImGui::IsKeyPressed(ImGuiKey_P, false))
        {
            _engine_ctx->open_profiler_in_browser();
        }

        // Ctrl + Shift + R or F8: Toggle Capture Recording
        if ((ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_R, false)) ||
            ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            _engine_ctx->toggle_recording();
        }

        // Ctrl + Shift + M or F9: Insert Debug Marker
        if ((ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_M, false)) ||
            ImGui::IsKeyPressed(ImGuiKey_F9, false))
        {
            _engine_ctx->insert_bookmark_marker();
        }

        // Escape in play mode: pause simulation and release cursor
        if (_engine_ctx->get_simulation_state() == simulation_state::playing && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            _engine_ctx->get_play_mode_controller().pause();
        }
    }

    auto editor_context::_calculate_log_pill_width() const -> float
    {
        const auto& store = _engine_ctx->get_log_store();
        const auto warn_count = store.filter().warn_count;
        const auto error_count = store.filter().error_count;

        const auto warn_str = tempest::format("{}", warn_count);
        const auto error_str = tempest::format("{}", error_count);

        const auto bracket_left_size = ImGui::CalcTextSize("[ ");
        const auto warn_icon_size = ImGui::CalcTextSize("⚠ ");
        const auto warn_text_size = ImGui::CalcTextSize(warn_str.c_str());
        const auto separator_size = ImGui::CalcTextSize(" | ");
        const auto error_icon_size = ImGui::CalcTextSize("❌ ");
        const auto error_text_size = ImGui::CalcTextSize(error_str.c_str());
        const auto bracket_right_size = ImGui::CalcTextSize(" ]");

        return bracket_left_size.x + warn_icon_size.x + warn_text_size.x + separator_size.x +
               error_icon_size.x + error_text_size.x + bracket_right_size.x + 16.0F;
    }

    auto editor_context::_calculate_profiler_pill_width() const -> float
    {
        const auto* server = _engine_ctx->get_web_server();
        const auto port = (server != nullptr) ? server->get_bound_port() : uint16_t{0};
        const auto clients = (server != nullptr) ? server->connected_client_count() : size_t{0};

        const auto fps = _engine_ctx->get_rolling_fps();
        const auto frame_ms = _engine_ctx->get_rolling_frame_time_ms();
        const auto cpu_ms = _engine_ctx->get_rolling_cpu_time_ms();
        const auto gpu_ms = _engine_ctx->get_rolling_gpu_time_ms();

        const auto pill_text = tempest::format(" {:.1f} FPS | {:.1f}ms (CPU {:.1f}ms / GPU {:.1f}ms) | :{} ({}) ]", fps,
                                               frame_ms, cpu_ms, gpu_ms, port, clients);

        const auto bracket_left_size = ImGui::CalcTextSize("[ ");
        const auto dot_size = ImGui::CalcTextSize("●");
        const auto text_size = ImGui::CalcTextSize(pill_text.c_str());
        return bracket_left_size.x + dot_size.x + text_size.x + 16.0F;
    }

    auto editor_context::_draw_status_bar() -> void
    {
        if (_engine_ctx == nullptr)
        {
            return;
        }

        auto* const viewport = ImGui::GetMainViewport();
        const auto height = ImGui::GetFrameHeight() * 1.35F;

        if (ImGui::BeginViewportSideBar("##EditorStatusBar", viewport, ImGuiDir_Down, height,
                                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_MenuBar))
        {
            if (ImGui::BeginMenuBar())
            {
                ImGui::TextUnformatted("Status: Ready");

                const auto log_pill_width = _calculate_log_pill_width();
                const auto server_pill_width = _calculate_server_status_pill_width();
                const auto profiler_pill_width = _calculate_profiler_pill_width();
                constexpr auto pill_spacing = 8.0F;
                const auto total_width =
                    log_pill_width + pill_spacing + server_pill_width + pill_spacing + profiler_pill_width;
                const auto avail_width = ImGui::GetContentRegionAvail().x;

                if (avail_width > total_width)
                {
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail_width - total_width);
                }

                _draw_log_status_pill();
                ImGui::SameLine(0.0F, pill_spacing);
                _draw_server_status_pill();
                ImGui::SameLine(0.0F, pill_spacing);
                _draw_profiler_status_pill();

                ImGui::EndMenuBar();
            }
            ImGui::End();
        }
    }

    auto editor_context::_draw_log_status_pill() -> void
    {
        const auto& store = _engine_ctx->get_log_store();
        const auto warn_count = store.filter().warn_count;
        const auto error_count = store.filter().error_count;

        const auto warn_str = tempest::format("{}", warn_count);
        const auto error_str = tempest::format("{}", error_count);

        const auto bracket_left_size = ImGui::CalcTextSize("[ ");
        const auto warn_icon_size = ImGui::CalcTextSize("⚠ ");
        const auto warn_text_size = ImGui::CalcTextSize(warn_str.c_str());
        const auto separator_size = ImGui::CalcTextSize(" | ");
        const auto error_icon_size = ImGui::CalcTextSize("❌ ");
        const auto error_text_size = ImGui::CalcTextSize(error_str.c_str());
        const auto bracket_right_size = ImGui::CalcTextSize(" ]");

        const auto total_width = bracket_left_size.x + warn_icon_size.x + warn_text_size.x + separator_size.x +
                                 error_icon_size.x + error_text_size.x + bracket_right_size.x + 16.0F;

        const auto pos = ImGui::GetCursorScreenPos();
        const auto size = ImVec2(total_width, ImGui::GetFrameHeight());

        auto* draw_list = ImGui::GetWindowDrawList();
        const auto bg_color = ImGui::GetColorU32(ImGuiCol_FrameBg);
        const auto border_color = ImGui::GetColorU32(ImGuiCol_Border);
        draw_list->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), bg_color, 4.0F);
        draw_list->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), border_color, 4.0F);

        ImGui::InvisibleButton("##LogStatusPill", size);

        const auto is_hovered = ImGui::IsItemHovered();
        const auto is_left_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);

        if (is_hovered)
        {
            draw_list->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                               ImGui::GetColorU32(ImGuiCol_ButtonHovered), 4.0F);
        }

        const auto text_pos_y = pos.y + ((size.y - bracket_left_size.y) * 0.5F);
        auto cur_x = pos.x + 8.0F;

        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), "[ ");
        cur_x += bracket_left_size.x;

        const auto warn_color = (warn_count > 0) ? ImVec4(1.0F, 0.8F, 0.2F, 1.0F) : ImVec4(0.6F, 0.6F, 0.6F, 1.0F);
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(warn_color), "⚠ ");
        cur_x += warn_icon_size.x;

        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(warn_color), warn_str.c_str());
        cur_x += warn_text_size.x;

        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), " | ");
        cur_x += separator_size.x;

        const auto error_color = (error_count > 0) ? ImVec4(1.0F, 0.3F, 0.3F, 1.0F) : ImVec4(0.6F, 0.6F, 0.6F, 1.0F);
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(error_color), "❌ ");
        cur_x += error_icon_size.x;

        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(error_color), error_str.c_str());
        cur_x += error_text_size.x;

        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), " ]");

        if (is_left_clicked)
        {
            if (_log_view != nullptr)
            {
                _log_view->open = true;
                _log_view->request_scroll_to_bottom = true;
                ImGui::SetWindowFocus(_log_view->window_name().data());
            }
        }

        if (is_hovered)
        {
            ImGui::BeginTooltip();
            ImGui::TextColored(ImVec4(0.4F, 0.8F, 1.0F, 1.0F), "Tempest Diagnostics");
            ImGui::Separator();
            ImGui::Text("Retained Logs : %zu", store.size());
            ImGui::Text("Visible Logs  : %zu", store.visible_count());
            ImGui::TextColored(ImVec4(1.0F, 0.8F, 0.2F, 1.0F), "Warnings      : %zu", warn_count);
            ImGui::TextColored(ImVec4(1.0F, 0.3F, 0.3F, 1.0F), "Errors        : %zu", error_count);
            ImGui::Separator();
            ImGui::TextDisabled("Click to open Log View");
            ImGui::EndTooltip();
        }
    }

    auto editor_context::_calculate_server_status_pill_width() const -> float
    {
        const auto& play_ctrl = _engine_ctx->get_play_mode_controller();
        const auto running = play_ctrl.is_server_running();
        const auto* const dot_symbol = running ? "●" : "○";
        const auto pill_text = running
                                   ? tempest::format(" Server: :{} ({} clients) ]", play_ctrl.get_server_port(),
                                                     play_ctrl.get_server_client_count())
                                   : string(" Server: Stopped ]");

        const auto bracket_left_size = ImGui::CalcTextSize("[ ");
        const auto dot_size = ImGui::CalcTextSize(dot_symbol);
        const auto text_size = ImGui::CalcTextSize(pill_text.c_str());
        return bracket_left_size.x + dot_size.x + text_size.x + 16.0F;
    }

    auto editor_context::_draw_server_status_pill() -> void
    {
        const auto& play_ctrl = _engine_ctx->get_play_mode_controller();
        const auto running = play_ctrl.is_server_running();

        const auto* const dot_symbol = running ? "●" : "○";
        const auto dot_color = running ? ImVec4(0.2F, 0.9F, 0.2F, 1.0F) : ImVec4(0.6F, 0.6F, 0.6F, 1.0F);
        const auto pill_text = running
                                   ? tempest::format(" Server: :{} ({} clients) ]", play_ctrl.get_server_port(),
                                                     play_ctrl.get_server_client_count())
                                   : string(" Server: Stopped ]");

        const auto bracket_left_size = ImGui::CalcTextSize("[ ");
        const auto dot_size = ImGui::CalcTextSize(dot_symbol);
        const auto text_size = ImGui::CalcTextSize(pill_text.c_str());
        const auto total_width = bracket_left_size.x + dot_size.x + text_size.x + 16.0F;

        const auto pos = ImGui::GetCursorScreenPos();
        const auto size = ImVec2(total_width, ImGui::GetFrameHeight());

        auto* draw_list = ImGui::GetWindowDrawList();
        const auto bg_color = ImGui::GetColorU32(ImGuiCol_FrameBg);
        const auto border_color = ImGui::GetColorU32(ImGuiCol_Border);
        draw_list->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), bg_color, 4.0F);
        draw_list->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), border_color, 4.0F);

        ImGui::InvisibleButton("##ServerStatusPill", size);

        const auto is_hovered = ImGui::IsItemHovered();
        if (is_hovered)
        {
            draw_list->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::GetColorU32(ImGuiCol_ButtonHovered),
                               4.0F);
        }

        const auto text_pos_y = pos.y + ((size.y - dot_size.y) * 0.5F);
        auto cur_x = pos.x + 8.0F;
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), "[ ");
        cur_x += bracket_left_size.x;
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(dot_color), dot_symbol);
        cur_x += dot_size.x;
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), pill_text.c_str());

        if (is_hovered)
        {
            ImGui::BeginTooltip();
            ImGui::TextColored(ImVec4(0.4F, 0.8F, 1.0F, 1.0F), "Tempest Dedicated Server");
            ImGui::Separator();
            if (running)
            {
                ImGui::Text("State   : Running");
                ImGui::Text("Port    : %u", play_ctrl.get_server_port());
                ImGui::Text("Clients : %zu", play_ctrl.get_server_client_count());
            }
            else
            {
                ImGui::TextDisabled("State   : Stopped");
            }
            ImGui::EndTooltip();
        }
    }

    auto editor_context::_draw_profiler_status_pill() -> void
    {
        const auto* server = _engine_ctx->get_web_server();
        const auto port = (server != nullptr) ? server->get_bound_port() : uint16_t{0};
        const auto clients = (server != nullptr) ? server->connected_client_count() : size_t{0};
        const auto is_rec = _engine_ctx->is_recording();

        const auto fps = _engine_ctx->get_rolling_fps();
        const auto frame_ms = _engine_ctx->get_rolling_frame_time_ms();
        const auto cpu_ms = _engine_ctx->get_rolling_cpu_time_ms();
        const auto gpu_ms = _engine_ctx->get_rolling_gpu_time_ms();

        const auto pill_text = tempest::format(" {:.1f} FPS | {:.1f}ms (CPU {:.1f}ms / GPU {:.1f}ms) | :{} ({}) ]", fps,
                                               frame_ms, cpu_ms, gpu_ms, port, clients);

        auto dot_color = ImVec4(0.6F, 0.6F, 0.6F, 1.0F); // Gray (idle, 0 clients)
        const auto* dot_symbol = "○";

        if (is_rec)
        {
            const auto alpha = 0.4F + (0.6F * static_cast<float>(tempest::math::sin(ImGui::GetTime() * 6.0)));
            dot_color = ImVec4(1.0F, 0.2F, 0.2F, alpha); // Pulsing Red
            dot_symbol = "●";
        }
        else if (clients > 0)
        {
            dot_color = ImVec4(0.2F, 0.9F, 0.2F, 1.0F); // Green
            dot_symbol = "●";
        }

        const auto bracket_left_size = ImGui::CalcTextSize("[ ");
        const auto dot_size = ImGui::CalcTextSize(dot_symbol);
        const auto text_size = ImGui::CalcTextSize(pill_text.c_str());
        const auto total_width = bracket_left_size.x + dot_size.x + text_size.x + 16.0F;

        const auto pos = ImGui::GetCursorScreenPos();
        const auto size = ImVec2(total_width, ImGui::GetFrameHeight());

        auto* draw_list = ImGui::GetWindowDrawList();
        const auto bg_color = ImGui::GetColorU32(ImGuiCol_FrameBg);
        const auto border_color = ImGui::GetColorU32(ImGuiCol_Border);
        draw_list->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), bg_color, 4.0F);
        draw_list->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), border_color, 4.0F);

        ImGui::InvisibleButton("##ProfilerStatusPill", size);

        const auto is_hovered = ImGui::IsItemHovered();
        const auto is_left_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);

        if (is_hovered)
        {
            draw_list->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::GetColorU32(ImGuiCol_ButtonHovered),
                               4.0F);
        }

        const auto text_pos_y = pos.y + ((size.y - dot_size.y) * 0.5F);
        auto cur_x = pos.x + 8.0F;
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), "[ ");
        cur_x += bracket_left_size.x;
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(dot_color), dot_symbol);
        cur_x += dot_size.x;
        draw_list->AddText(ImVec2(cur_x, text_pos_y), ImGui::GetColorU32(ImGuiCol_Text), pill_text.c_str());

        if (is_left_clicked)
        {
            _engine_ctx->open_profiler_in_browser();
        }

        if (ImGui::BeginPopupContextItem("##ProfilerStatusContextMenu", ImGuiPopupFlags_MouseButtonRight))
        {
            if (ImGui::MenuItem("Open in Browser", "Ctrl+Alt+P"))
            {
                _engine_ctx->open_profiler_in_browser();
            }

            const auto server_url = (server != nullptr) ? server->get_server_url() : string{};
            auto copy_label = tempest::format("Copy Profiler URL ({})", server_url.c_str());
            if (ImGui::MenuItem(copy_label.c_str(), nullptr, false, !server_url.empty()))
            {
                ImGui::SetClipboardText(server_url.c_str());
            }

            ImGui::Separator();

            const auto* const rec_text = is_rec ? "Stop Recording" : "Start Recording";
            if (ImGui::MenuItem(rec_text, "Ctrl+Shift+R"))
            {
                _engine_ctx->toggle_recording();
            }

            if (ImGui::MenuItem("Insert Bookmark Marker", "Ctrl+Shift+M"))
            {
                _engine_ctx->insert_bookmark_marker();
            }

            ImGui::Separator();

            auto gpu_stats = _engine_ctx->is_gpu_stats_enabled();
            if (ImGui::MenuItem("Capture GPU Pipeline Statistics", nullptr, &gpu_stats))
            {
                _engine_ctx->set_gpu_stats_enabled(gpu_stats);
            }

            ImGui::EndPopup();
        }

        if (is_hovered)
        {
            _draw_profiler_tooltip();
        }
    }

    auto editor_context::_draw_profiler_tooltip() -> void
    {
        const auto& frame = _engine_ctx->get_last_telemetry_frame();
        const auto* server = _engine_ctx->get_web_server();
        const auto clients = (server != nullptr) ? server->connected_client_count() : size_t{0};

        const auto fps = _engine_ctx->get_rolling_fps();
        const auto frame_ms = _engine_ctx->get_rolling_frame_time_ms();
        const auto cpu_ms = _engine_ctx->get_rolling_cpu_time_ms();
        const auto gpu_ms = _engine_ctx->get_rolling_gpu_time_ms();

        ImGui::BeginTooltip();

        ImGui::TextColored(ImVec4(0.4F, 0.8F, 1.0F, 1.0F), "Tempest Telemetry (Frame #%llu)",
                           static_cast<unsigned long long>(frame.frame_index));
        ImGui::Separator();

        ImGui::Text("Total Frame Time : %.2f ms (%.1f FPS)", frame_ms, fps);
        ImGui::Text("CPU Time         : %.2f ms", cpu_ms);
        ImGui::Text("GPU Time         : %.2f ms", gpu_ms);
        ImGui::Text("Active Clients   : %zu connected", clients);

        const auto cpu_zones = _engine_ctx->get_top_cpu_hot_zones(5);

        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0F, 0.8F, 0.3F, 1.0F), "Top CPU Zones (Rolling):");
        if (cpu_zones.empty())
        {
            ImGui::TextDisabled("  (No CPU zones recorded)");
        }
        else
        {
            for (const auto& z : cpu_zones)
            {
                ImGui::Text("  • %-24s : %.2f ms", z.name.c_str(), z.exclusive_duration_ms);
            }
        }

        const auto gpu_zones = _engine_ctx->get_top_gpu_hot_zones(5);

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.3F, 1.0F, 0.5F, 1.0F), "Top GPU Passes (Rolling):");
        if (gpu_zones.empty())
        {
            ImGui::TextDisabled("  (No GPU passes recorded)");
        }
        else
        {
            for (const auto& z : gpu_zones)
            {
                ImGui::Text("  • %-24s : %.2f ms", z.name.c_str(), z.exclusive_duration_ms);
            }
        }

        ImGui::EndTooltip();
    }

    auto editor_context::draw() -> void
    {
        const auto sim_state = _engine_ctx->get_simulation_state();
        const auto is_play_mode = (sim_state == simulation_state::playing);

        _process_shortcuts();

        ImGui::BeginDisabled(is_play_mode);

        if (ImGui::BeginMainMenuBar())
        {
            _menus.draw();
            ImGui::EndMainMenuBar();
        }

        ImGui::EndDisabled();

        const auto dockspace_id = ImGui::GetID("Tempest Editor Dockspace");
        auto* const viewport = ImGui::GetMainViewport();

        if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
        {
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);

            auto dock_id_main = dockspace_id;

            auto dock_id_bottom = ImGuiID{};
            ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Down, 0.2F, &dock_id_bottom, &dock_id_main);

            auto dock_id_left = ImGuiID{};
            ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Left, 0.2F, &dock_id_left, &dock_id_main);

            auto dock_id_right = ImGuiID{};
            ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Right, 0.25F, &dock_id_right, &dock_id_main);

            for (const auto& window : _windows)
            {
                const auto desired_dock_location = window->desired_initial_dock();
                switch (desired_dock_location)
                {
                case editor_window::dock_location::center: {
                    ImGui::DockBuilderDockWindow(window->window_name().data(), dock_id_main);
                    break;
                }
                case editor_window::dock_location::left: {
                    ImGui::DockBuilderDockWindow(window->window_name().data(), dock_id_left);
                    break;
                }
                case editor_window::dock_location::right: {
                    ImGui::DockBuilderDockWindow(window->window_name().data(), dock_id_right);
                    break;
                }
                case editor_window::dock_location::bottom: {
                    ImGui::DockBuilderDockWindow(window->window_name().data(), dock_id_bottom);
                    break;
                }
                default:
                    break;
                }
            }

            ImGui::DockBuilderFinish(dockspace_id);
        }

        ImGui::DockSpaceOverViewport(dockspace_id, viewport, ImGuiDockNodeFlags_PassthruCentralNode);

        for (auto& window : _windows)
        {
            const auto is_available = window->is_mode_supported(sim_state);
            ImGui::BeginDisabled(!is_available);
            window->draw();
            ImGui::EndDisabled();
        }

        _draw_status_bar();
        _launcher_dialog.draw();
    }

    auto editor_context::register_on_paint_callback(function<void(engine_context&)> callback) -> void
    {
        _engine_ctx->register_on_editor_paint_callback(tempest::move(callback));
    }

    auto editor_context::register_on_update_callback(function<void(engine_context&)> callback) -> void
    {
        _engine_ctx->register_on_editor_update_callback(tempest::move(callback));
    }

    auto editor_context::register_menu_item(unique_ptr<menu_item> menu) -> void
    {
        _menus.add_menu_item(tempest::move(menu));
    }

    auto editor_context::open_project(string_view tproject_path) -> bool
    {
        if (_engine_ctx == nullptr)
        {
            return false;
        }

        const auto success = _engine_ctx->open_project(tproject_path);
        if (success)
        {
            _launcher_dialog.close();
            if (_project_view != nullptr)
            {
                const auto& workspace_opt = _engine_ctx->get_current_project();
                if (workspace_opt.has_value())
                {
                    _project_view->get_model().rebuild_from_workspace(*workspace_opt);
                }
            }
        }
        return success;
    }

    auto editor_context::create_project(string_view project_name, string_view directory_path) -> bool
    {
        if (project_name.empty() || directory_path.empty())
        {
            return false;
        }

        const auto parent_path = filesystem::path(directory_path);
        const auto project_dir =
            (parent_path.filename() == project_name) ? parent_path : (parent_path / project_name);

        if (!filesystem::exists(project_dir))
        {
            if (!filesystem::create_directories(project_dir))
            {
                if (_engine_ctx != nullptr)
                {
                    _engine_ctx->get_logger().error(
                        format("Failed to create project directory: {}", project_dir.generic_string()));
                }
                return false;
            }
        }

        const auto assets_dir = project_dir / "assets";
        if (!filesystem::exists(assets_dir))
        {
            if (!filesystem::create_directories(assets_dir))
            {
                if (_engine_ctx != nullptr)
                {
                    _engine_ctx->get_logger().error(
                        format("Failed to create assets directory: {}", assets_dir.generic_string()));
                }
                return false;
            }
        }

        auto workspace = assets::project_workspace{};
        workspace.name = string(project_name);
        workspace.root_directory = project_dir.generic_string();

        auto default_mount = assets::mount_point{
            .path = "assets",
            .priority = 0,
            .alias = "assets",
        };
        workspace.mounts.push_back(tempest::move(default_mount));

        const auto project_file_name = tempest::format("{}.tproject", project_name);
        const auto tproject_file_path = (project_dir / project_file_name).generic_string();

        if (!workspace.save_to_file(tproject_file_path))
        {
            if (_engine_ctx != nullptr)
            {
                _engine_ctx->get_logger().error(
                    format("Failed to save project file: {}", tproject_file_path));
            }
            return false;
        }

        return open_project(tproject_file_path);
    }

    auto editor_context::initialize_project_from_startup(span<const string_view> args) -> bool
    {
        static constexpr string_view project_prefix = "--project=";
        for (auto index = static_cast<size_t>(0); index < args.size(); ++index)
        {
            const auto arg = args[index];
            if (arg.size() > project_prefix.size() &&
                string_view{arg.data(), project_prefix.size()} == project_prefix)
            {
                const auto candidate_path =
                    string_view{arg.data() + project_prefix.size(), arg.size() - project_prefix.size()};
                if (!candidate_path.empty() && filesystem::exists(candidate_path))
                {
                    if (open_project(candidate_path))
                    {
                        return true;
                    }
                }
            }
            else if (arg == "--project" && (index + 1) < args.size())
            {
                const auto candidate_path = args[index + 1];
                if (!candidate_path.empty() && filesystem::exists(candidate_path))
                {
                    if (open_project(candidate_path))
                    {
                        return true;
                    }
                }
            }
        }

        _launcher_dialog.open(launcher_tab::recent_projects);
        return false;
    }
} // namespace tempest::editor
