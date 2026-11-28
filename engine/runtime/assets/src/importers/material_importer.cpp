#include "material_importer.hpp"

#include <tempest/asset_database.hpp>
#include <tempest/asset_serializers.hpp>
#include <tempest/guid.hpp>
#include <tempest/json.hpp>
#include <tempest/memory.hpp>
#include <tempest/utility.hpp>

namespace tempest::assets
{
    namespace
    {
        auto extract_vec4(const json_value& val, const math::vec4<float>& fallback) -> math::vec4<float>
        {
            auto arr = json_array{};
            if (val.get(arr) && arr.size() >= 4)
            {
                return math::vec4<float>{
                    static_cast<float>(arr[0].as_number().value_or(fallback.x)),
                    static_cast<float>(arr[1].as_number().value_or(fallback.y)),
                    static_cast<float>(arr[2].as_number().value_or(fallback.z)),
                    static_cast<float>(arr[3].as_number().value_or(fallback.w)),
                };
            }
            return fallback;
        }

        auto extract_vec3(const json_value& val, const math::vec3<float>& fallback) -> math::vec3<float>
        {
            auto arr = json_array{};
            if (val.get(arr) && arr.size() >= 3)
            {
                return math::vec3<float>{
                    static_cast<float>(arr[0].as_number().value_or(fallback.x)),
                    static_cast<float>(arr[1].as_number().value_or(fallback.y)),
                    static_cast<float>(arr[2].as_number().value_or(fallback.z)),
                };
            }
            return fallback;
        }

        auto parse_tmaterial_to_core(string_view json_str) -> optional<core::material>
        {
            auto allocator = system_allocator{};
            const auto doc_res = json_document::from_string(json_str, allocator);
            if (!doc_res.has_value())
            {
                return nullopt;
            }

            const auto root = doc_res.value().root();
            auto obj = json_object{};
            if (!root.get(obj))
            {
                return nullopt;
            }

            auto mat = core::material{};

            if (const auto val = obj["name"]; val.is_string())
            {
                if (const auto s = val.as_string(); s.has_value())
                {
                    mat.set_name(*s);
                }
            }

            if (const auto val = obj["shading_model"]; val.is_string())
            {
                if (const auto s = val.as_string(); s.has_value())
                {
                    mat.set_string("t__shading_model", *s);
                }
            }
            else
            {
                mat.set_string("t__shading_model", "openpbr");
            }

            mat.set_vec4(core::material::base_color_factor_name,
                         extract_vec4(obj["base_color_factor"], {1.0F, 1.0F, 1.0F, 1.0F}));
            mat.set_scalar(core::material::roughness_factor_name,
                           static_cast<float>(obj["roughness_factor"].as_number().value_or(0.5)));
            mat.set_scalar(core::material::metallic_factor_name,
                           static_cast<float>(obj["metallic_factor"].as_number().value_or(0.0)));
            mat.set_scalar(core::material::transmissive_factor_name,
                           static_cast<float>(obj["transmission_factor"].as_number().value_or(0.0)));
            mat.set_vec3(core::material::emissive_factor_name,
                         extract_vec3(obj["emissive_factor"], {0.0F, 0.0F, 0.0F}));
            mat.set_scalar(core::material::normal_scale_name,
                           static_cast<float>(obj["normal_scale"].as_number().value_or(1.0)));
            mat.set_scalar(core::material::occlusion_strength_name,
                           static_cast<float>(obj["occlusion_strength"].as_number().value_or(1.0)));
            mat.set_scalar(core::material::alpha_cutoff_name,
                           static_cast<float>(obj["alpha_cutoff"].as_number().value_or(0.5)));

            if (const auto val = obj["alpha_mode"]; val.is_string())
            {
                if (const auto s = val.as_string(); s.has_value())
                {
                    mat.set_string(core::material::alpha_mode_name, *s);
                }
            }
            else
            {
                mat.set_string(core::material::alpha_mode_name, "opaque");
            }

            mat.set_bool(core::material::double_sided_name, obj["double_sided"].as_bool().value_or(false));

            auto assign_texture_if_present = [&](string_view json_key, string_view mat_key) -> void {
                const auto val = obj[json_key];
                if (val.is_string())
                {
                    if (const auto s = val.as_string(); s.has_value())
                    {
                        if (const auto g = parse_guid(*s); g.has_value())
                        {
                            mat.set_texture(mat_key, *g);
                        }
                    }
                }
            };

            assign_texture_if_present("base_color_map", core::material::base_color_texture_name);
            assign_texture_if_present("metallic_roughness_map", core::material::metallic_roughness_texture_name);
            assign_texture_if_present("normal_map", core::material::normal_texture_name);
            assign_texture_if_present("occlusion_map", core::material::occlusion_texture_name);
            assign_texture_if_present("emissive_map", core::material::emissive_texture_name);
            assign_texture_if_present("transmission_map", core::material::transmissive_texture_name);

            return mat;
        }
    } // namespace

    material_importer::material_importer(core::material_registry* material_reg)
        : _material_reg{material_reg}
    {
    }

    auto material_importer::import(asset_database& db, span<const byte> data, ecs::archetype_registry& registry,
                                   optional<string_view> path) -> ecs::entity
    {
        const auto json_str = string_view{reinterpret_cast<const char*>(data.data()), data.size()};
        auto mat_opt = parse_tmaterial_to_core(json_str);
        if (!mat_opt.has_value())
        {
            return ecs::tombstone;
        }

        auto asset_id = guid{};
        if (path.has_value())
        {
            asset_id = db.resolve_sub_asset_guid(*path, "root", asset_type_id::of<core::material>());
        }
        else
        {
            asset_id = guid::generate_random_guid();
            db.register_asset_with_guid(asset_id, asset_type_id::of<core::material>(), "memory://material");
        }

        auto core_mat = tempest::move(*mat_opt);

        auto archive = serialization::binary_archive{};
        serialization::serializer<serialization::binary_archive, core::material>::serialize(archive, core_mat);
        const auto serialized = archive.read(archive.written_size());
        db.store_blob(asset_id, serialized);

        if (_material_reg != nullptr)
        {
            if (_material_reg->find(asset_id).has_value())
            {
                _material_reg->update_material(asset_id, [&](core::material& existing) {
                    existing = tempest::move(core_mat);
                });
            }
            else
            {
                [[maybe_unused]] const auto registered =
                    _material_reg->register_material_with_id(asset_id, tempest::move(core_mat));
            }
        }

        const auto ent = registry.create_initialized<core::material_component>(core::material_component{
            .material_id = asset_id,
        });

        const auto meta = asset_database::asset_metadata{
            .path = path.has_value() ? string{*path} : string{"Material"},
            .metadata = {},
        };
        const auto meta_id = db.register_asset_metadata(meta);
        registry.assign(ent, asset_metadata_component{
                                 .metadata_id = meta_id,
                             });

        return ent;
    }
} // namespace tempest::assets
