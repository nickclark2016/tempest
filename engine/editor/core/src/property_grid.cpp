#include <tempest/property_grid.hpp>

#include <tempest/algorithm.hpp>
#include <tempest/array.hpp>
#include <tempest/asset_database.hpp>
#include <tempest/format.hpp>
#include <tempest/guid.hpp>
#include <tempest/int.hpp>
#include <tempest/iterator.hpp>
#include <tempest/math_utils.hpp>
#include <tempest/memory.hpp>
#include <tempest/quat.hpp>
#include <tempest/string.hpp>
#include <tempest/utility.hpp>
#include <tempest/variant.hpp>
#include <tempest/vec2.hpp>
#include <tempest/vec3.hpp>
#include <tempest/vec4.hpp>

#include <imgui.h>

namespace tempest::editor
{
    namespace
    {
        constexpr size_t small_label_buffer_size = 64;
        constexpr size_t medium_label_buffer_size = 128;
        constexpr size_t large_label_buffer_size = 256;
        constexpr float override_bar_start_offset_x = 4.0F;
        constexpr float override_bar_end_offset_x = 1.0F;
        constexpr auto override_bar_color = IM_COL32(30, 144, 255, 255);
        constexpr auto override_text_color = ImVec4(0.35F, 0.75F, 1.0F, 1.0F);
        constexpr float asset_picker_list_width = 280.0F;
        constexpr float asset_picker_list_height = 250.0F;

        auto get_bound_float(const optional<ecs::ui_bound_value>& bound, float default_value) -> float
        {
            if (!bound.has_value())
            {
                return default_value;
            }
            const auto& val = *bound;
            if (holds_alternative<double>(val))
            {
                return static_cast<float>(get<double>(val));
            }
            if (holds_alternative<int64_t>(val))
            {
                return static_cast<float>(get<int64_t>(val));
            }
            if (holds_alternative<uint64_t>(val))
            {
                return static_cast<float>(get<uint64_t>(val));
            }
            return default_value;
        }

        auto get_bound_int(const optional<ecs::ui_bound_value>& bound, int default_value) -> int
        {
            if (!bound.has_value())
            {
                return default_value;
            }
            const auto& val = *bound;
            if (holds_alternative<int64_t>(val))
            {
                return static_cast<int>(get<int64_t>(val));
            }
            if (holds_alternative<uint64_t>(val))
            {
                return static_cast<int>(get<uint64_t>(val));
            }
            if (holds_alternative<double>(val))
            {
                return static_cast<int>(get<double>(val));
            }
            return default_value;
        }
    } // namespace

    auto prettify_field_name(string_view raw_name, ecs::field_kind kind) -> string
    {
        if (raw_name.empty())
        {
            return {};
        }

        auto effective_name = raw_name;
        if (kind == ecs::field_kind::asset_ref && effective_name.size() > 3 &&
            tempest::ends_with(effective_name, "_id"))
        {
            effective_name = string_view{effective_name.data(), effective_name.size() - 3};
        }

        auto result = string{};
        auto capitalize_next = true;
        auto pending_space = false;

        for (const auto character : effective_name)
        {
            if (character == '_')
            {
                if (!result.empty())
                {
                    pending_space = true;
                }
                capitalize_next = true;
            }
            else
            {
                if (pending_space)
                {
                    result.push_back(' ');
                    pending_space = false;
                }

                if (capitalize_next && character >= 'a' && character <= 'z')
                {
                    result.push_back(static_cast<char>(character - 'a' + 'A'));
                    capitalize_next = false;
                }
                else
                {
                    result.push_back(character);
                    capitalize_next = false;
                }
            }
        }

        return result;
    }

    auto property_grid::draw_component(property_grid_context& ctx, const ecs::type_descriptor& desc,
                                       void* component_ptr) -> bool
    {
        if (component_ptr == nullptr)
        {
            return false;
        }

        auto any_changed = false;
        for (const auto& field : desc.fields)
        {
            if ((field.flags & ecs::field_flags::hidden) != ecs::field_flags::none)
            {
                continue;
            }

            if (field.is_visible != nullptr && !field.is_visible(component_ptr))
            {
                continue;
            }

            if (draw_field(ctx, desc.name, field, component_ptr))
            {
                any_changed = true;
            }
        }

        return any_changed;
    }

    auto property_grid::draw_field(property_grid_context& ctx, string_view component_name,
                                   const ecs::field_descriptor& field, void* component_ptr) -> bool
    {
        if (component_ptr == nullptr)
        {
            return false;
        }

        auto is_overridden = false;
        if (ctx.prefab_instance != nullptr)
        {
            for (const auto& override_entry : ctx.prefab_instance->overrides.field_overrides)
            {
                if (override_entry.target == ctx.prefab_target_path && override_entry.component_name == component_name &&
                    override_entry.field_name == field.name)
                {
                    is_overridden = true;
                    break;
                }
            }
        }

        if (is_overridden)
        {
            const auto cursor_pos = ImGui::GetCursorScreenPos();
            const auto line_height = ImGui::GetTextLineHeightWithSpacing();
            auto* draw_list = ImGui::GetWindowDrawList();
            draw_list->AddRectFilled(ImVec2(cursor_pos.x - override_bar_start_offset_x, cursor_pos.y),
                                     ImVec2(cursor_pos.x - override_bar_end_offset_x, cursor_pos.y + line_height),
                                     override_bar_color);
            ImGui::PushStyleColor(ImGuiCol_Text, override_text_color);
        }

        const auto display_name = !field.hints.display_name.empty() ? string{field.hints.display_name}
                                                                     : prettify_field_name(field.name, field.kind);
        auto label_buf = array<char, large_label_buffer_size>{};
        format_to_buffer(label_buf, "{}##{}_{}", display_name, component_name, field.name);

        const auto read_bytes = [&](void* out_ptr, size_t size) -> void {
            if (field.get != nullptr)
            {
                field.get(component_ptr, out_ptr);
            }
            else if (field.offset != ecs::field_descriptor::no_offset)
            {
                tempest::memcpy(out_ptr, static_cast<const byte*>(component_ptr) + field.offset, size);
            }
        };

        auto field_mutated = false;
        const auto dispatch_change = [&](const void* new_data, size_t size) -> void {
            field_mutated = true;
            auto new_bytes = vector<byte>(size);
            tempest::memcpy(new_bytes.data(), new_data, size);

            if (ctx.history != nullptr && ctx.cmd_ctx != nullptr)
            {
                ctx.history->execute(
                    make_unique<set_field_command>(ctx.address, component_name, field.name, tempest::move(new_bytes)),
                    *ctx.cmd_ctx);
            }
            else
            {
                if (field.set != nullptr)
                {
                    field.set(component_ptr, new_data);
                }
                else if (field.offset != ecs::field_descriptor::no_offset)
                {
                    tempest::memcpy(static_cast<byte*>(component_ptr) + field.offset, new_data, size);
                }
            }
        };

        const auto is_read_only = (field.flags & ecs::field_flags::read_only) != ecs::field_flags::none;
        ImGui::BeginDisabled(is_read_only);

        switch (field.kind)
        {
        case ecs::field_kind::boolean: {
            auto val = false;
            read_bytes(&val, sizeof(val));
            if (ImGui::Checkbox(label_buf.data(), &val))
            {
                dispatch_change(&val, sizeof(val));
            }
            break;
        }

        case ecs::field_kind::int32: {
            auto val = int32_t{0};
            read_bytes(&val, sizeof(val));
            const auto min_val = get_bound_int(field.hints.min_value, 0);
            const auto max_val = get_bound_int(field.hints.max_value, 0);
            const auto* min_ptr = field.hints.min_value.has_value() ? &min_val : nullptr;
            const auto* max_ptr = field.hints.max_value.has_value() ? &max_val : nullptr;
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 1.0F;

            const auto changed = ImGui::DragScalar(label_buf.data(), ImGuiDataType_S32, &val, speed, min_ptr, max_ptr);
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::uint32: {
            auto val = uint32_t{0};
            read_bytes(&val, sizeof(val));
            const auto min_val = static_cast<uint32_t>(get_bound_int(field.hints.min_value, 0));
            const auto max_val = static_cast<uint32_t>(get_bound_int(field.hints.max_value, 0));
            const auto* min_ptr = field.hints.min_value.has_value() ? &min_val : nullptr;
            const auto* max_ptr = field.hints.max_value.has_value() ? &max_val : nullptr;
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 1.0F;

            const auto changed =
                ImGui::DragScalar(label_buf.data(), ImGuiDataType_U32, &val, speed, min_ptr, max_ptr);
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::int64: {
            auto val = int64_t{0};
            read_bytes(&val, sizeof(val));
            const auto min_val = static_cast<int64_t>(get_bound_int(field.hints.min_value, 0));
            const auto max_val = static_cast<int64_t>(get_bound_int(field.hints.max_value, 0));
            const auto* min_ptr = field.hints.min_value.has_value() ? &min_val : nullptr;
            const auto* max_ptr = field.hints.max_value.has_value() ? &max_val : nullptr;
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 1.0F;

            const auto changed = ImGui::DragScalar(label_buf.data(), ImGuiDataType_S64, &val, speed, min_ptr, max_ptr);
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::uint64: {
            auto val = uint64_t{0};
            read_bytes(&val, sizeof(val));
            const auto min_val = static_cast<uint64_t>(get_bound_int(field.hints.min_value, 0));
            const auto max_val = static_cast<uint64_t>(get_bound_int(field.hints.max_value, 0));
            const auto* min_ptr = field.hints.min_value.has_value() ? &min_val : nullptr;
            const auto* max_ptr = field.hints.max_value.has_value() ? &max_val : nullptr;
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 1.0F;

            const auto changed = ImGui::DragScalar(label_buf.data(), ImGuiDataType_U64, &val, speed, min_ptr, max_ptr);
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::float32: {
            auto val = 0.0F;
            read_bytes(&val, sizeof(val));
            const auto min_val = get_bound_float(field.hints.min_value, 0.0F);
            const auto max_val = get_bound_float(field.hints.max_value, 0.0F);
            const auto* min_ptr = field.hints.min_value.has_value() ? &min_val : nullptr;
            const auto* max_ptr = field.hints.max_value.has_value() ? &max_val : nullptr;
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 0.1F;

            const auto changed = ImGui::DragScalar(label_buf.data(), ImGuiDataType_Float, &val, speed, min_ptr, max_ptr, "%.3f");
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::float64: {
            auto val = 0.0;
            read_bytes(&val, sizeof(val));
            const auto min_val = field.hints.min_value.has_value() ? static_cast<double>(get_bound_float(field.hints.min_value, 0.0F)) : 0.0;
            const auto max_val = field.hints.max_value.has_value() ? static_cast<double>(get_bound_float(field.hints.max_value, 0.0F)) : 0.0;
            const auto* min_ptr = field.hints.min_value.has_value() ? &min_val : nullptr;
            const auto* max_ptr = field.hints.max_value.has_value() ? &max_val : nullptr;
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 0.1F;

            const auto changed = ImGui::DragScalar(label_buf.data(), ImGuiDataType_Double, &val, speed, min_ptr, max_ptr, "%.4f");
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::vec2: {
            auto val = math::vec2<float>{0.0F, 0.0F};
            read_bytes(&val, sizeof(val));
            auto arr = array<float, 2>{val.x, val.y};
            const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 0.1F;

            const auto changed = ImGui::DragFloat2(label_buf.data(), arr.data(), speed, 0.0F, 0.0F, "%.3f");
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                val = math::vec2<float>{arr[0], arr[1]};
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::vec3: {
            auto val = math::vec3<float>{0.0F, 0.0F, 0.0F};
            read_bytes(&val, sizeof(val));

            if (field.hints.widget == ecs::ui_widget_type::color_picker)
            {
                auto col = array<float, 3>{val.x, val.y, val.z};
                const auto changed = ImGui::ColorEdit3(label_buf.data(), col.data());
                if (ImGui::IsItemActivated() && ctx.history != nullptr)
                {
                    ctx.history->begin_gesture();
                }
                if (changed)
                {
                    val = math::vec3<float>{col[0], col[1], col[2]};
                    dispatch_change(&val, sizeof(val));
                }
                if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
                {
                    ctx.history->end_gesture();
                }
            }
            else
            {
                auto arr = array<float, 3>{val.x, val.y, val.z};
                const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 0.1F;
                const auto changed = ImGui::DragFloat3(label_buf.data(), arr.data(), speed, 0.0F, 0.0F, "%.3f");
                if (ImGui::IsItemActivated() && ctx.history != nullptr)
                {
                    ctx.history->begin_gesture();
                }
                if (changed)
                {
                    val = math::vec3<float>{arr[0], arr[1], arr[2]};
                    dispatch_change(&val, sizeof(val));
                }
                if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
                {
                    ctx.history->end_gesture();
                }
            }
            break;
        }

        case ecs::field_kind::vec4: {
            auto val = math::vec4<float>{0.0F, 0.0F, 0.0F, 0.0F};
            read_bytes(&val, sizeof(val));

            if (field.hints.widget == ecs::ui_widget_type::color_picker)
            {
                auto col = array<float, 4>{val.x, val.y, val.z, val.w};
                const auto changed = ImGui::ColorEdit4(label_buf.data(), col.data());
                if (ImGui::IsItemActivated() && ctx.history != nullptr)
                {
                    ctx.history->begin_gesture();
                }
                if (changed)
                {
                    val = math::vec4<float>{col[0], col[1], col[2], col[3]};
                    dispatch_change(&val, sizeof(val));
                }
                if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
                {
                    ctx.history->end_gesture();
                }
            }
            else
            {
                auto arr = array<float, 4>{val.x, val.y, val.z, val.w};
                const auto speed = field.hints.drag_speed > 0.0F ? field.hints.drag_speed : 0.1F;
                const auto changed = ImGui::DragFloat4(label_buf.data(), arr.data(), speed, 0.0F, 0.0F, "%.3f");
                if (ImGui::IsItemActivated() && ctx.history != nullptr)
                {
                    ctx.history->begin_gesture();
                }
                if (changed)
                {
                    val = math::vec4<float>{arr[0], arr[1], arr[2], arr[3]};
                    dispatch_change(&val, sizeof(val));
                }
                if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
                {
                    ctx.history->end_gesture();
                }
            }
            break;
        }

        case ecs::field_kind::color3: {
            auto val = math::vec3<float>{1.0F, 1.0F, 1.0F};
            read_bytes(&val, sizeof(val));
            auto col = array<float, 3>{val.x, val.y, val.z};
            const auto changed = ImGui::ColorEdit3(label_buf.data(), col.data());
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                val = math::vec3<float>{col[0], col[1], col[2]};
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::color4: {
            auto val = math::vec4<float>{1.0F, 1.0F, 1.0F, 1.0F};
            read_bytes(&val, sizeof(val));
            auto col = array<float, 4>{val.x, val.y, val.z, val.w};
            const auto changed = ImGui::ColorEdit4(label_buf.data(), col.data());
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                val = math::vec4<float>{col[0], col[1], col[2], col[3]};
                dispatch_change(&val, sizeof(val));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::quat: {
            auto val = math::quat<float>{0.0F, 0.0F, 0.0F, 1.0F};
            read_bytes(&val, sizeof(val));

            const auto euler_rad = math::euler(val);
            const auto euler_deg = math::as_degrees(euler_rad);
            auto arr = array<float, 3>{euler_deg.x, euler_deg.y, euler_deg.z};

            const auto changed = ImGui::DragFloat3(label_buf.data(), arr.data(), 0.5F, 0.0F, 0.0F, "%.2f deg");
            if (ImGui::IsItemActivated() && ctx.history != nullptr)
            {
                ctx.history->begin_gesture();
            }
            if (changed)
            {
                const auto new_deg = math::vec3<float>{arr[0], arr[1], arr[2]};
                const auto new_rad = math::as_radians(new_deg);
                const auto new_quat = math::quat<float>(new_rad);
                dispatch_change(&new_quat, sizeof(new_quat));
            }
            if (ImGui::IsItemDeactivated() && ctx.history != nullptr)
            {
                ctx.history->end_gesture();
            }
            break;
        }

        case ecs::field_kind::enumeration: {
            auto current_val = int64_t{0};
            if (field.size == sizeof(int8_t))
            {
                auto raw_val = int8_t{0};
                read_bytes(&raw_val, sizeof(raw_val));
                current_val = static_cast<int64_t>(static_cast<int32_t>(raw_val));
            }
            else if (field.size == sizeof(int16_t))
            {
                auto raw_val = int16_t{0};
                read_bytes(&raw_val, sizeof(raw_val));
                current_val = static_cast<int64_t>(raw_val);
            }
            else if (field.size == sizeof(int32_t))
            {
                auto raw_val = int32_t{0};
                read_bytes(&raw_val, sizeof(raw_val));
                current_val = static_cast<int64_t>(raw_val);
            }
            else
            {
                read_bytes(&current_val, tempest::min(field.size, sizeof(current_val)));
            }

            auto current_idx = optional<size_t>{};
            for (size_t idx = 0; idx < field.enum_entries.size(); ++idx)
            {
                if (field.enum_entries[idx].value == current_val)
                {
                    current_idx = idx;
                    break;
                }
            }

            const auto preview = (current_idx.has_value() && *current_idx < field.enum_entries.size())
                                     ? field.enum_entries[*current_idx].name
                                     : "Unknown";

            auto preview_buf = array<char, medium_label_buffer_size>{};
            const auto preview_len = tempest::min(preview.size(), preview_buf.size() - 1);
            tempest::memcpy(preview_buf.data(), preview.data(), preview_len);
            preview_buf[preview_len] = '\0';

            if (ImGui::BeginCombo(label_buf.data(), preview_buf.data()))
            {
                for (size_t idx = 0; idx < field.enum_entries.size(); ++idx)
                {
                    const auto is_sel = current_idx.has_value() && (*current_idx == idx);
                    auto item_buf = array<char, medium_label_buffer_size>{};
                    const auto item_len = tempest::min(field.enum_entries[idx].name.size(), item_buf.size() - 1);
                    tempest::memcpy(item_buf.data(), field.enum_entries[idx].name.data(), item_len);
                    item_buf[item_len] = '\0';

                    if (ImGui::Selectable(item_buf.data(), is_sel))
                    {
                        const auto new_val = field.enum_entries[idx].value;
                        dispatch_change(&new_val, field.size);
                    }
                    if (is_sel)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            break;
        }

        case ecs::field_kind::guid:
        case ecs::field_kind::asset_ref: {
            if (field.kind == ecs::field_kind::guid && field.asset_type_hash == 0)
            {
                auto raw_guid = guid{};
                read_bytes(&raw_guid, sizeof(raw_guid));
                const auto id_str = to_string(raw_guid);
                auto guid_buf = array<char, small_label_buffer_size>{};
                const auto copy_len = tempest::min(id_str.size(), guid_buf.size() - 1);
                tempest::memcpy(guid_buf.data(), id_str.data(), copy_len);
                guid_buf[copy_len] = '\0';

                ImGui::InputText(label_buf.data(), guid_buf.data(), guid_buf.size(), ImGuiInputTextFlags_ReadOnly);
                break;
            }

            auto asset_id = guid{};
            read_bytes(&asset_id, sizeof(asset_id));

            auto display_text = string{};
            if (asset_id == guid{})
            {
                display_text = "<None>";
            }
            else if (ctx.asset_db != nullptr)
            {
                display_text = ctx.asset_db->get_asset_display_name(asset_id);
            }
            else
            {
                display_text = to_string(asset_id);
            }

            auto popup_id = array<char, medium_label_buffer_size>{};
            format_to_buffer(popup_id, "AssetPickerPopup##{}_{}", component_name, field.name);

            ImGui::Text("%.*s", static_cast<int>(display_name.size()), display_name.data());
            ImGui::SameLine();

            auto button_label = array<char, large_label_buffer_size>{};
            format_to_buffer(button_label, "{}##btn_{}_{}", display_text, component_name, field.name);

            if (ImGui::Button(button_label.data()))
            {
                ImGui::OpenPopup(popup_id.data());
            }

            if (ImGui::BeginDragDropTarget())
            {
                if (const auto* payload = ImGui::AcceptDragDropPayload("TEMPEST_ASSET_PAYLOAD");
                    payload != nullptr && static_cast<size_t>(payload->DataSize) >= sizeof(guid))
                {
                    const auto dropped_guid = *static_cast<const guid*>(payload->Data);
                    dispatch_change(&dropped_guid, sizeof(dropped_guid));
                }
                ImGui::EndDragDropTarget();
            }

            if (asset_id != guid{})
            {
                ImGui::SameLine();
                auto clear_label = array<char, small_label_buffer_size>{};
                format_to_buffer(clear_label, "X##clear_{}_{}", component_name, field.name);
                if (ImGui::Button(clear_label.data()))
                {
                    const auto null_guid = guid{};
                    dispatch_change(&null_guid, sizeof(null_guid));
                }
            }

            if (ImGui::BeginPopup(popup_id.data()))
            {
                auto local_filter = ImGuiTextFilter{};
                auto& filter = (ctx.search_filter != nullptr) ? *ctx.search_filter : local_filter;
                if (ImGui::IsWindowAppearing())
                {
                    ImGui::SetKeyboardFocusHere();
                    filter.Clear();
                }

                filter.Draw("##search_filter", -1.0F);

                if (ImGui::Selectable("<None>", asset_id == guid{}))
                {
                    const auto null_guid = guid{};
                    dispatch_change(&null_guid, sizeof(null_guid));
                    ImGui::CloseCurrentPopup();
                }

                if (ctx.asset_db != nullptr)
                {
                    const auto target_type = assets::asset_type_id::from_hash(field.asset_type_hash);
                    const auto items = ctx.asset_db->get_assets_by_type(target_type, false);

                    if (ImGui::BeginChild("##AssetScrollList",
                                          ImVec2(asset_picker_list_width, asset_picker_list_height)))
                    {
                        for (const auto& item : items)
                        {
                            if (!filter.PassFilter(item.display_name.c_str()))
                            {
                                continue;
                            }

                            if (ImGui::Selectable(item.display_name.c_str(), item.id == asset_id))
                            {
                                dispatch_change(&item.id, sizeof(item.id));
                                ImGui::CloseCurrentPopup();
                            }
                        }
                    }
                    ImGui::EndChild();
                }

                ImGui::EndPopup();
            }
            break;
        }

        case ecs::field_kind::entity_ref: {
            auto ref_ent = ecs::entity{ecs::tombstone};
            read_bytes(&ref_ent, sizeof(ref_ent));
            auto ent_name = string{};
            if (ctx.registry->is_valid(ref_ent))
            {
                const auto name_opt = ctx.registry->name(ref_ent);
                if (name_opt.has_value() && !name_opt->empty())
                {
                    ent_name = string(*name_opt);
                }
                else
                {
                    ent_name = format("Entity #{}", static_cast<uint32_t>(ref_ent));
                }
            }
            else
            {
                ent_name = "None (Null Entity)";
            }
            ImGui::Text("%.*s: %s", static_cast<int>(display_name.size()), display_name.data(), ent_name.c_str());
            break;
        }

        case ecs::field_kind::fixed_string: {
            auto text_buf = array<char, large_label_buffer_size>{};
            read_bytes(text_buf.data(), tempest::min(field.size, text_buf.size() - 1));
            ImGui::InputText(label_buf.data(), text_buf.data(), text_buf.size());
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                dispatch_change(text_buf.data(), tempest::min(field.size, text_buf.size()));
            }
            break;
        }

        default:
            break;
        }

        ImGui::EndDisabled();

        if (!field.hints.tooltip.empty() && ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(field.hints.tooltip.data(), field.hints.tooltip.data() + field.hints.tooltip.size());
            ImGui::EndTooltip();
        }

        if (is_overridden)
        {
            ImGui::PopStyleColor();
        }

        return field_mutated;
    }
} // namespace tempest::editor
