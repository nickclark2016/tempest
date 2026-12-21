#include <tempest/windows/render_settings_window.hpp>

#include <tempest/algorithm.hpp>
#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/editor_engine_context.hpp>
#include <tempest/limits.hpp>
#include <tempest/variant.hpp>
#include <tempest/windows/viewport_window.hpp>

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

        constexpr float min_cluster_far_plane = 1.0F;
        constexpr float max_cluster_far_plane = 10000.0F;
        constexpr int min_shadow_atlas_dimension = 256;

        constexpr float min_tonemap_exposure = -10.0F;
        constexpr float max_tonemap_exposure = 10.0F;
        constexpr float uncharted2_curve_speed = 0.01F;
        constexpr float min_uncharted2_param = 0.0F;
        constexpr float max_uncharted2_param = 2.0F;
        constexpr float min_uncharted2_toe_denominator = 0.001F;
        constexpr float uncharted2_white_point_speed = 0.1F;
        constexpr float min_uncharted2_white_point = 0.1F;
        constexpr float max_uncharted2_white_point = 100.0F;
        constexpr float render_dimension_drag_speed = 1.0F;

        constexpr auto ao_mode_labels = array<const char*, 2>{"Off", "GTAO"};
        constexpr auto gi_mode_labels = array<const char*, 2>{"Off", "SSIL"};
        constexpr auto quality_preset_labels = array<const char*, 4>{"Low", "Medium", "High", "Custom"};
        constexpr auto far_field_mode_labels = array<const char*, 1>{"Sky Ambient"};
        constexpr auto shadow_debug_mode_labels =
            array<const char*, 5>{"None", "Cascades", "Shadow Factor", "Cascade & Shadow", "Scene Cascade Tint"};
        constexpr auto tonemap_operator_labels = array<const char*, 3>{"ACES", "Uncharted 2", "None / Clamp"};
        constexpr auto render_dimension_mode_labels = array<const char*, 3>{"Auto (Viewport)", "Scale", "Absolute"};

        struct format_option
        {
            rhi::data_format format = rhi::data_format::unknown;
            const char* label = "";
        };

        constexpr auto hdr_color_format_options = array<format_option, 2>{
            format_option{.format = rhi::data_format::rgba16_float, .label = "RGBA16 Float"},
            format_option{.format = rhi::data_format::rgba32_float, .label = "RGBA32 Float"},
        };

        constexpr auto depth_format_options = array<format_option, 3>{
            format_option{.format = rhi::data_format::depth32_float, .label = "Depth32 Float"},
            format_option{.format = rhi::data_format::depth24_unorm_stencil8, .label = "Depth24 Unorm Stencil8"},
            format_option{.format = rhi::data_format::depth32_float_stencil8, .label = "Depth32 Float Stencil8"},
        };

        constexpr auto tonemapped_color_format_options = array<format_option, 4>{
            format_option{.format = rhi::data_format::rgba8_srgb, .label = "RGBA8 sRGB"},
            format_option{.format = rhi::data_format::rgba8_unorm, .label = "RGBA8 Unorm"},
            format_option{.format = rhi::data_format::bgra8_srgb, .label = "BGRA8 sRGB"},
            format_option{.format = rhi::data_format::bgra8_unorm, .label = "BGRA8 Unorm"},
        };

        auto find_format_label(rhi::data_format format, const format_option* options, size_t option_count) noexcept
            -> const char*
        {
            for (size_t index = 0; index < option_count; ++index)
            {
                if (options[index].format == format)
                {
                    return options[index].label;
                }
            }
            return "Custom";
        }

        auto draw_format_combo(const char* combo_label, const format_option* options, size_t option_count,
                               rhi::data_format& target_format) -> bool
        {
            const auto* preview_label = find_format_label(target_format, options, option_count);
            auto changed = false;

            if (ImGui::BeginCombo(combo_label, preview_label))
            {
                for (size_t index = 0; index < option_count; ++index)
                {
                    const auto is_selected = options[index].format == target_format;
                    if (ImGui::Selectable(options[index].label, is_selected))
                    {
                        target_format = options[index].format;
                        changed = true;
                    }
                    if (is_selected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            return changed;
        }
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

        auto draw_shadows_and_clustering_section(render_system::renderer& renderer) -> void
        {
            if (!ImGui::CollapsingHeader("Shadows & Clustering", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            auto shadow_debug_index = static_cast<int>(renderer.get_shadow_debug_mode());
            if (ImGui::Combo("Shadow Debug", &shadow_debug_index, shadow_debug_mode_labels.data(),
                             static_cast<int>(shadow_debug_mode_labels.size())))
            {
                renderer.set_shadow_debug_mode(static_cast<render_system::shadow_debug_mode>(shadow_debug_index));
            }

            auto cluster_far_plane = renderer.get_cluster_far_plane();
            if (ImGui::SliderFloat("Cluster Far Plane", &cluster_far_plane, min_cluster_far_plane,
                                   max_cluster_far_plane))
            {
                renderer.set_cluster_far_plane(cluster_far_plane);
            }

            const auto device_max_dim = renderer.get_device().get_device_desc().limits.max_image_dimension_2d;
            const auto clamped_max_dim =
                tempest::min(device_max_dim, static_cast<uint32_t>(numeric_limits<int>::max()));
            const auto max_atlas_dim = tempest::max(min_shadow_atlas_dimension, static_cast<int>(clamped_max_dim));
            auto atlas_dim = static_cast<int>(
                tempest::min(renderer.get_max_shadow_atlas_dimension(), static_cast<uint32_t>(max_atlas_dim)));
            if (ImGui::SliderInt("Max Shadow Atlas Dimension", &atlas_dim, min_shadow_atlas_dimension, max_atlas_dim))
            {
                renderer.set_max_shadow_atlas_dimension(static_cast<uint32_t>(atlas_dim));
            }
        }

        auto draw_tonemapping_section(render_system::renderer& renderer) -> void
        {
            if (!ImGui::CollapsingHeader("Tonemapping", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            auto tonemap = renderer.get_tonemap_settings();
            auto changed = false;

            changed |= ImGui::SliderFloat("Exposure", &tonemap.exposure, min_tonemap_exposure, max_tonemap_exposure);

            auto operator_index = static_cast<int>(tonemap.operator_type);
            if (ImGui::Combo("Operator", &operator_index, tonemap_operator_labels.data(),
                             static_cast<int>(tonemap_operator_labels.size())))
            {
                tonemap.operator_type = static_cast<render_system::tonemap_operator>(operator_index);
                changed = true;
            }

            if (tonemap.operator_type == render_system::tonemap_operator::uncharted2)
            {
                changed |= ImGui::DragFloat("Shoulder Strength", &tonemap.uncharted2.shoulder_strength,
                                            uncharted2_curve_speed, min_uncharted2_param, max_uncharted2_param);
                changed |= ImGui::DragFloat("Linear Strength", &tonemap.uncharted2.linear_strength,
                                            uncharted2_curve_speed, min_uncharted2_param, max_uncharted2_param);
                changed |= ImGui::DragFloat("Linear Angle", &tonemap.uncharted2.linear_angle, uncharted2_curve_speed,
                                            min_uncharted2_param, max_uncharted2_param);
                changed |= ImGui::DragFloat("Toe Strength", &tonemap.uncharted2.toe_strength, uncharted2_curve_speed,
                                            min_uncharted2_param, max_uncharted2_param);
                changed |= ImGui::DragFloat("Toe Numerator", &tonemap.uncharted2.toe_numerator, uncharted2_curve_speed,
                                            min_uncharted2_param, max_uncharted2_param);
                changed |= ImGui::DragFloat("Toe Denominator", &tonemap.uncharted2.toe_denominator,
                                            uncharted2_curve_speed, min_uncharted2_toe_denominator,
                                            max_uncharted2_param);
                changed |= ImGui::DragFloat("White Point", &tonemap.uncharted2.white_point,
                                            uncharted2_white_point_speed, min_uncharted2_white_point,
                                            max_uncharted2_white_point);
            }

            if (changed)
            {
                renderer.set_tonemap_settings(tonemap);
            }
        }

        auto draw_render_dimensions_section(viewport_window* viewport, render_system::renderer& renderer) -> void
        {
            if (!ImGui::CollapsingHeader("Render Dimensions", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (viewport == nullptr)
            {
                ImGui::TextDisabled("Viewport is not available.");
                return;
            }

            auto override_cfg = viewport->get_dimension_override();
            auto changed = false;

            auto mode_index = static_cast<int>(override_cfg.mode);
            if (ImGui::Combo("Mode", &mode_index, render_dimension_mode_labels.data(),
                             static_cast<int>(render_dimension_mode_labels.size())))
            {
                override_cfg.mode = static_cast<render_dimension_mode>(mode_index);
                changed = true;
            }

            if (override_cfg.mode == render_dimension_mode::scale)
            {
                changed |= ImGui::SliderFloat("Scale", &override_cfg.scale, render_dimension_override::min_scale,
                                              render_dimension_override::max_scale, "%.2fx");
            }
            else if (override_cfg.mode == render_dimension_mode::absolute)
            {
                const auto device_max_dim = renderer.get_device().get_device_desc().limits.max_image_dimension_2d;
                const auto max_dim_limit =
                    tempest::min(tempest::min(device_max_dim, render_dimension_override::max_dimension),
                                 static_cast<uint32_t>(numeric_limits<int>::max()));
                const auto min_dim = static_cast<int>(render_dimension_override::min_dimension);
                const auto max_dim = tempest::max(min_dim, static_cast<int>(max_dim_limit));

                auto width_value =
                    static_cast<int>(tempest::clamp(override_cfg.width, render_dimension_override::min_dimension,
                                                    static_cast<uint32_t>(max_dim)));
                if (ImGui::DragInt("Width", &width_value, render_dimension_drag_speed, min_dim, max_dim))
                {
                    override_cfg.width = static_cast<uint32_t>(tempest::clamp(width_value, min_dim, max_dim));
                    changed = true;
                }

                auto height_value =
                    static_cast<int>(tempest::clamp(override_cfg.height, render_dimension_override::min_dimension,
                                                    static_cast<uint32_t>(max_dim)));
                if (ImGui::DragInt("Height", &height_value, render_dimension_drag_speed, min_dim, max_dim))
                {
                    override_cfg.height = static_cast<uint32_t>(tempest::clamp(height_value, min_dim, max_dim));
                    changed = true;
                }
            }

            if (changed)
            {
                viewport->set_dimension_override(override_cfg);
            }

            const auto target =
                compute_target_render_dimensions(viewport->get_viewport_size(), viewport->get_dimension_override());
            ImGui::Text("Effective: %u x %u", target.x, target.y);

            if (ImGui::Button("Reset to Viewport"))
            {
                viewport->reset_dimension_override();
            }
        }

        auto draw_formats_section(render_system::renderer& renderer) -> void
        {
            if (!ImGui::CollapsingHeader("Target Formats", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            auto hdr_color_format = renderer.get_hdr_color_format();
            auto depth_format = renderer.get_depth_format();
            auto tonemapped_color_format = renderer.get_tonemapped_color_format();
            auto changed = false;

            changed |= draw_format_combo("HDR Color", hdr_color_format_options.data(), hdr_color_format_options.size(),
                                         hdr_color_format);
            changed |=
                draw_format_combo("Depth", depth_format_options.data(), depth_format_options.size(), depth_format);
            changed |= draw_format_combo("Tonemapped Color", tonemapped_color_format_options.data(),
                                         tonemapped_color_format_options.size(), tonemapped_color_format);

            if (changed)
            {
                tempest::unwrap(renderer.set_formats(hdr_color_format, depth_format, tonemapped_color_format));
            }
        }
    } // namespace

    render_settings_window::render_settings_window(editor_engine_context& engine_ctx, viewport_window* viewport)
        : _engine_ctx{engine_ctx}, _viewport{viewport}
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

                draw_render_dimensions_section(_viewport, renderer);
                draw_formats_section(renderer);
                draw_shadows_and_clustering_section(renderer);
                draw_tonemapping_section(renderer);
            }
        }
        ImGui::End();
    }
} // namespace tempest::editor
