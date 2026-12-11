#include <tempest/windows/render_settings_window.hpp>

#include <tempest/array.hpp>
#include <tempest/editor_engine_context.hpp>
#include <tempest/variant.hpp>

#include <imgui.h>

namespace tempest::editor
{
    namespace
    {
        constexpr int min_gtao_slice_count = 1;
        constexpr int max_gtao_slice_count = 16;
        constexpr int min_gtao_steps_per_slice = 1;
        constexpr int max_gtao_steps_per_slice = 32;
        constexpr float gtao_radius_speed = 0.02F;
        constexpr float min_gtao_radius = 0.05F;
        constexpr float max_gtao_radius = 10.0F;
        constexpr float gtao_thickness_speed = 0.01F;
        constexpr float min_gtao_thickness = 0.01F;
        constexpr float max_gtao_thickness = 5.0F;
        constexpr float gtao_power_speed = 0.02F;
        constexpr float min_gtao_power = 0.1F;
        constexpr float max_gtao_power = 8.0F;
        constexpr float gtao_depth_threshold_speed = 0.005F;
        constexpr float min_gtao_depth_threshold = 0.001F;
        constexpr float max_gtao_depth_threshold = 2.0F;

        constexpr float min_ssil_resolution_scale = 0.25F;
        constexpr float max_ssil_resolution_scale = 1.0F;
        constexpr float ssil_intensity_speed = 0.02F;
        constexpr float min_ssil_indirect_intensity = 0.0F;
        constexpr float max_ssil_indirect_intensity = 5.0F;
        constexpr float ssil_luminance_speed = 0.25F;
        constexpr float min_ssil_max_luminance = 0.1F;
        constexpr float max_ssil_max_luminance = 100.0F;
        constexpr float ssil_edge_fade_speed = 0.005F;
        constexpr float min_ssil_edge_fade_margin = 0.0F;
        constexpr float max_ssil_edge_fade_margin = 0.5F;
        constexpr float ssil_depth_tolerance_speed = 0.005F;
        constexpr float min_ssil_depth_tolerance = 0.001F;
        constexpr float max_ssil_depth_tolerance = 2.0F;

        constexpr auto ao_mode_labels = array<const char*, 2>{"Off", "GTAO"};
        constexpr auto gi_mode_labels = array<const char*, 2>{"Off", "SSIL"};
        constexpr auto quality_preset_labels = array<const char*, 4>{"Low", "Medium", "High", "Custom"};
        constexpr auto far_field_mode_labels = array<const char*, 1>{"Sky Ambient"};
    } // namespace

    auto match_gtao_preset(const render_system::gtao_settings& settings) noexcept -> quality_preset
    {
        if (settings == render_system::low_gtao_settings)
        {
            return quality_preset::low;
        }
        if (settings == render_system::medium_gtao_settings)
        {
            return quality_preset::medium;
        }
        if (settings == render_system::high_gtao_settings)
        {
            return quality_preset::high;
        }
        return quality_preset::custom;
    }

    auto gtao_settings_for_preset(quality_preset preset) noexcept -> optional<render_system::gtao_settings>
    {
        switch (preset)
        {
        case quality_preset::low:
            return render_system::low_gtao_settings;
        case quality_preset::medium:
            return render_system::medium_gtao_settings;
        case quality_preset::high:
            return render_system::high_gtao_settings;
        case quality_preset::custom:
            return nullopt;
        }
        return nullopt;
    }

    auto match_ssil_preset(const render_system::ssil_settings& settings) noexcept -> quality_preset
    {
        if (settings == render_system::low_ssil_settings)
        {
            return quality_preset::low;
        }
        if (settings == render_system::medium_ssil_settings)
        {
            return quality_preset::medium;
        }
        if (settings == render_system::high_ssil_settings)
        {
            return quality_preset::high;
        }
        return quality_preset::custom;
    }

    auto ssil_settings_for_preset(quality_preset preset) noexcept -> optional<render_system::ssil_settings>
    {
        switch (preset)
        {
        case quality_preset::low:
            return render_system::low_ssil_settings;
        case quality_preset::medium:
            return render_system::medium_ssil_settings;
        case quality_preset::high:
            return render_system::high_ssil_settings;
        case quality_preset::custom:
            return nullopt;
        }
        return nullopt;
    }

    namespace
    {
        auto draw_ao_section(render_system::ambient_occlusion_settings& ao_settings,
                             render_system::gtao_settings& cached_gtao) -> bool
        {
            ImGui::SeparatorText("Ambient Occlusion");

            auto changed = false;
            const auto ao_is_gtao = holds_alternative<render_system::gtao_settings>(ao_settings);
            auto ao_mode_index = ao_is_gtao ? 1 : 0;
            if (ImGui::Combo("AO Mode", &ao_mode_index, ao_mode_labels.data(),
                             static_cast<int>(ao_mode_labels.size())))
            {
                if (ao_mode_index == 0 && ao_is_gtao)
                {
                    ao_settings = render_system::ambient_occlusion_off{};
                    changed = true;
                }
                else if (ao_mode_index == 1 && !ao_is_gtao)
                {
                    ao_settings = cached_gtao;
                    changed = true;
                }
            }

            auto* const gtao = get_if<render_system::gtao_settings>(&ao_settings);
            if (gtao == nullptr)
            {
                return changed;
            }

            const auto current_preset = match_gtao_preset(*gtao);
            auto preset_index = static_cast<int>(current_preset);
            if (ImGui::Combo("AO Preset", &preset_index, quality_preset_labels.data(),
                             static_cast<int>(quality_preset_labels.size())))
            {
                const auto selected_preset = static_cast<quality_preset>(preset_index);
                if (const auto preset_values = gtao_settings_for_preset(selected_preset); preset_values.has_value())
                {
                    *gtao = *preset_values;
                    changed = true;
                }
            }

            auto slice_count = static_cast<int>(gtao->slice_count);
            if (ImGui::SliderInt("Slice Count", &slice_count, min_gtao_slice_count, max_gtao_slice_count))
            {
                gtao->slice_count = static_cast<uint32_t>(slice_count);
                changed = true;
            }

            auto steps_per_slice = static_cast<int>(gtao->steps_per_slice);
            if (ImGui::SliderInt("Steps Per Slice", &steps_per_slice, min_gtao_steps_per_slice,
                                 max_gtao_steps_per_slice))
            {
                gtao->steps_per_slice = static_cast<uint32_t>(steps_per_slice);
                changed = true;
            }

            changed |= ImGui::DragFloat("Radius", &gtao->radius, gtao_radius_speed, min_gtao_radius, max_gtao_radius);
            changed |= ImGui::DragFloat("Thickness", &gtao->thickness, gtao_thickness_speed, min_gtao_thickness,
                                        max_gtao_thickness);
            changed |= ImGui::DragFloat("Power", &gtao->power, gtao_power_speed, min_gtao_power, max_gtao_power);
            changed |= ImGui::DragFloat("Depth Discontinuity Threshold", &gtao->depth_discontinuity_threshold,
                                        gtao_depth_threshold_speed, min_gtao_depth_threshold,
                                        max_gtao_depth_threshold);

            cached_gtao = *gtao;
            return changed;
        }

        auto draw_diffuse_gi_section(render_system::screen_space_indirect_settings& gi_settings,
                                     render_system::ssil_settings& cached_ssil) -> bool
        {
            ImGui::SeparatorText("Diffuse GI");

            auto changed = false;
            const auto ssil_is_active = holds_alternative<render_system::ssil_settings>(gi_settings);
            auto gi_mode_index = ssil_is_active ? 1 : 0;
            if (ImGui::Combo("GI Mode", &gi_mode_index, gi_mode_labels.data(),
                             static_cast<int>(gi_mode_labels.size())))
            {
                if (gi_mode_index == 0 && ssil_is_active)
                {
                    gi_settings = render_system::ssil_off{};
                    changed = true;
                }
                else if (gi_mode_index == 1 && !ssil_is_active)
                {
                    gi_settings = cached_ssil;
                    changed = true;
                }
            }

            auto* const ssil = get_if<render_system::ssil_settings>(&gi_settings);
            if (ssil == nullptr)
            {
                return changed;
            }

            const auto current_preset = match_ssil_preset(*ssil);
            auto preset_index = static_cast<int>(current_preset);
            if (ImGui::Combo("GI Preset", &preset_index, quality_preset_labels.data(),
                             static_cast<int>(quality_preset_labels.size())))
            {
                const auto selected_preset = static_cast<quality_preset>(preset_index);
                if (const auto preset_values = ssil_settings_for_preset(selected_preset); preset_values.has_value())
                {
                    *ssil = *preset_values;
                    changed = true;
                }
            }

            changed |= ImGui::SliderFloat("Resolution Scale", &ssil->resolution_scale, min_ssil_resolution_scale,
                                          max_ssil_resolution_scale);
            changed |= ImGui::DragFloat("Indirect Intensity", &ssil->indirect_intensity, ssil_intensity_speed,
                                        min_ssil_indirect_intensity, max_ssil_indirect_intensity);
            changed |= ImGui::DragFloat("Max Luminance", &ssil->max_luminance, ssil_luminance_speed,
                                        min_ssil_max_luminance, max_ssil_max_luminance);
            changed |= ImGui::DragFloat("Edge Fade Margin", &ssil->edge_fade_margin, ssil_edge_fade_speed,
                                        min_ssil_edge_fade_margin, max_ssil_edge_fade_margin);
            changed |= ImGui::DragFloat("Disocclusion Depth Tolerance", &ssil->disocclusion_depth_tolerance,
                                        ssil_depth_tolerance_speed, min_ssil_depth_tolerance, max_ssil_depth_tolerance);

            cached_ssil = *ssil;
            return changed;
        }

        auto draw_far_field_section(render_system::far_field_gi_mode& far_field_mode) -> bool
        {
            ImGui::SeparatorText("Far-Field GI");

            auto changed = false;
            auto far_field_index = static_cast<int>(far_field_mode);
            if (ImGui::Combo("Far-Field Mode", &far_field_index, far_field_mode_labels.data(),
                             static_cast<int>(far_field_mode_labels.size())))
            {
                far_field_mode = static_cast<render_system::far_field_gi_mode>(far_field_index);
                changed = true;
            }

            if (far_field_mode == render_system::far_field_gi_mode::sky_ambient)
            {
                // Sky ambient currently has no tunable parameters; future modes can expose controls here.
            }

            return changed;
        }
    } // namespace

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
            if (!_engine_ctx->has_renderer())
            {
                ImGui::TextDisabled("Renderer is not available.");
            }
            else
            {
                auto& renderer = _engine_ctx->get_renderer();
                auto indirect = renderer.get_indirect_lighting_settings();
                auto changed = false;

                if (ImGui::CollapsingHeader("Indirect Lighting", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    changed |= draw_ao_section(indirect.ao, _cached_gtao);
                    changed |= draw_diffuse_gi_section(indirect.ssil, _cached_ssil);
                    changed |= draw_far_field_section(indirect.far_field_mode);
                }

                if (changed)
                {
                    renderer.set_indirect_lighting_settings(indirect);
                }
            }
        }
        ImGui::End();
    }
} // namespace tempest::editor
