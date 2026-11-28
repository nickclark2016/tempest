#include <tempest/asset_importer.hpp>

#include <tempest/asset_database.hpp>
#include <tempest/files.hpp>

namespace tempest::assets
{
    auto asset_importer::import(asset_database& asset_db, string_view path, ecs::archetype_registry& registry)
        -> ecs::entity
    {
        const auto resolved = asset_db.resolve_disk_path(path);
        const auto disk_path = resolved.has_value()
                                   ? string_view{resolved->c_str(), resolved->size()}
                                   : path;
        auto bytes = read_file_to_vector(disk_path).value_or(vector<byte>{});
        return import(asset_db, bytes, registry, some(path));
    }
} // namespace tempest::assets