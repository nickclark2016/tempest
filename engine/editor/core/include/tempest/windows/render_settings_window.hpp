#ifndef tempest_editor_core_render_settings_window_hpp
#define tempest_editor_core_render_settings_window_hpp

#include <tempest/api.hpp>
#include <tempest/checked.hpp>
#include <tempest/int.hpp>
#include <tempest/optional.hpp>
#include <tempest/render_system/renderer.hpp>
#include <tempest/string_view.hpp>
#include <tempest/windows/editor_window.hpp>

namespace tempest::editor
{
    class viewport_window;

    /// @brief Quality preset levels for indirect lighting algorithms.
    enum class quality_preset : uint8_t
    {
        low = 0,
        medium = 1,
        high = 2,
        custom = 3,
    };

    /// @brief Matches a GTAO settings struct against the built-in quality presets.
    /// @param settings Current GTAO settings to classify.
    /// @return Matching preset, or quality_preset::custom if values differ.
    [[nodiscard]] TEMPEST_EDITOR_API auto match_gtao_preset(const render_system::gtao_settings& settings) noexcept
        -> quality_preset;

    /// @brief Returns the GTAO settings corresponding to a built-in quality preset.
    /// @param preset Preset level to query.
    /// @return Preset settings, or nullopt for quality_preset::custom.
    [[nodiscard]] TEMPEST_EDITOR_API auto gtao_settings_for_preset(quality_preset preset) noexcept
        -> optional<render_system::gtao_settings>;

    /// @brief Matches an SSIL settings struct against the built-in quality presets.
    /// @param settings Current SSIL settings to classify.
    /// @return Matching preset, or quality_preset::custom if values differ.
    [[nodiscard]] TEMPEST_EDITOR_API auto match_ssil_preset(const render_system::ssil_settings& settings) noexcept
        -> quality_preset;

    /// @brief Returns the SSIL settings corresponding to a built-in quality preset.
    /// @param preset Preset level to query.
    /// @return Preset settings, or nullopt for quality_preset::custom.
    [[nodiscard]] TEMPEST_EDITOR_API auto ssil_settings_for_preset(quality_preset preset) noexcept
        -> optional<render_system::ssil_settings>;

    /// @brief Editor window for inspecting and configuring runtime renderer settings.
    class TEMPEST_EDITOR_API render_settings_window final : public editor_window
    {
      public:
        static constexpr bool default_open = false;
        static constexpr viewport_window* default_viewport = nullptr;

        /// @brief Constructs a render settings window bound to the editor engine context.
        /// @param engine_ctx Reference to the active editor engine context.
        /// @param viewport Optional non-owning pointer to the viewport window for render dimension controls.
        explicit render_settings_window(editor_engine_context& engine_ctx,
                                        viewport_window* viewport = default_viewport);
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
        viewport_window* _viewport = default_viewport;
        bool _open = default_open;
        render_system::gtao_settings _cached_gtao = render_system::medium_gtao_settings;
        render_system::ssil_settings _cached_ssil = render_system::low_ssil_settings;
    };
} // namespace tempest::editor

#endif // tempest_editor_core_render_settings_window_hpp
