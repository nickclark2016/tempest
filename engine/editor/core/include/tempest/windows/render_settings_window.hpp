#ifndef tempest_editor_core_render_settings_window_hpp
#define tempest_editor_core_render_settings_window_hpp

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/string_view.hpp>
#include <tempest/windows/editor_window.hpp>

namespace tempest::editor
{
    /// @brief Editor window for inspecting and configuring runtime renderer settings.
    class TEMPEST_EDITOR_API render_settings_window final : public editor_window
    {
      public:
        static constexpr bool default_open = false;

        /// @brief Constructs a render settings window bound to the editor engine context.
        /// @param engine_ctx Reference to the active editor engine context.
        explicit render_settings_window(editor_engine_context& engine_ctx);
        ~render_settings_window() override = default;

        render_settings_window(const render_settings_window&) = delete;
        render_settings_window(render_settings_window&&) noexcept = delete;
        auto operator=(const render_settings_window&) -> render_settings_window& = delete;
        auto operator=(render_settings_window&&) noexcept -> render_settings_window& = delete;

        [[nodiscard]] auto desired_initial_dock() const -> dock_location override
        {
            return dock_location::right;
        }

        [[nodiscard]] auto window_name() const -> string_view override
        {
            return "Render Settings";
        }

        [[nodiscard]] auto is_mode_supported(simulation_state) const noexcept -> bool override
        {
            return true;
        }

        auto draw() -> void override;

        /// @brief Checks whether the render settings window is currently open.
        /// @return True if open, false otherwise.
        [[nodiscard]] auto is_open() const noexcept -> bool
        {
            return _open;
        }

        /// @brief Sets the visibility state of the render settings window.
        /// @param value True to show the window, false to hide it.
        auto set_open(bool value) noexcept -> void
        {
            _open = value;
        }

      private:
        non_null<editor_engine_context> _engine_ctx;
        bool _open = default_open;
    };
} // namespace tempest::editor

#endif // tempest_editor_core_render_settings_window_hpp
