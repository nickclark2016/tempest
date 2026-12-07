#include <tempest/windows/render_settings_window.hpp>

#include <imgui.h>

namespace tempest::editor
{
    render_settings_window::render_settings_window(editor_engine_context& engine_ctx) : _engine_ctx{engine_ctx}
    {
    }

    auto render_settings_window::draw() -> void
    {
        if (!_open || ImGui::GetCurrentContext() == nullptr)
        {
            return;
        }

        if (ImGui::Begin(window_name().data(), &_open))
        {
            ImGui::TextDisabled("Render settings coming soon.");
        }
        ImGui::End();
    }
} // namespace tempest::editor
