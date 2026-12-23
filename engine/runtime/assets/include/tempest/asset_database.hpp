#ifndef tempest_assets_asset_database_hpp
#define tempest_assets_asset_database_hpp

#include <tempest/archetype.hpp>
#include <tempest/array.hpp>
#include <tempest/asset_importer.hpp>
#include <tempest/asset_type_id.hpp>
#include <tempest/asset_type_registry.hpp>
#include <tempest/file_watcher.hpp>
#include <tempest/flat_unordered_map.hpp>
#include <tempest/functional.hpp>
#include <tempest/guid.hpp>
#include <tempest/memory.hpp>
#include <tempest/meta.hpp>
#include <tempest/optional.hpp>
#include <tempest/project_workspace.hpp>
#include <tempest/span.hpp>
#include <tempest/string.hpp>
#include <tempest/utility.hpp>
#include <tempest/vector.hpp>

namespace tempest::core
{
    class mesh_registry;
    class texture_registry;
    class material_registry;
} // namespace tempest::core

namespace tempest
{
    class logger;
} // namespace tempest

namespace tempest::assets
{
    struct TEMPEST_ASSETS_API content_hash
    {
        static constexpr size_t hash_size = 32;

        array<byte, hash_size> data{};

        auto operator==(const content_hash& rhs) const noexcept -> bool
        {
            return data == rhs.data;
        }

        auto operator!=(const content_hash& rhs) const noexcept -> bool
        {
            return data != rhs.data;
        }

        static auto compute(span<const byte> bytes) noexcept -> content_hash;
    };

    struct TEMPEST_ASSETS_API source_entry
    {
        guid id;
        string source_path;
        content_hash source_hash;
        uint64_t last_modified_time{0};
    };

    struct TEMPEST_ASSETS_API asset_entry
    {
        static constexpr uint64_t default_blob_offset = 0;
        static constexpr uint64_t default_blob_size = 0;
        static constexpr bool default_is_transient = false;

        guid id;
        asset_type_id type;
        uint64_t blob_offset = default_blob_offset;
        uint64_t blob_size = default_blob_size;
        guid source_id;
        vector<guid> dependencies;
        flat_unordered_map<string, string> user_metadata;
        bool is_transient = default_is_transient;
    };

    struct TEMPEST_ASSETS_API import_result
    {
        ecs::entity root_entity;
        vector<guid> produced_assets;
    };

    /// Callbacks for serializing/deserializing a single trivial ECS component
    /// to/from the entity hierarchy blob.
    struct TEMPEST_ASSETS_API component_serializer
    {
        size_t type_hash;
        size_t component_size;

        /// Try to serialize the component from `entity` into `out_bytes`.
        /// Returns true if the entity has this component and serialization succeeded.
        function<bool(const ecs::archetype_registry& registry, ecs::entity entity, vector<byte>& out_bytes)> serialize;

        /// Assign the component described by `bytes` onto `entity`.
        /// Returns true on success.
        function<bool(ecs::archetype_registry& registry, ecs::entity entity, span<const byte> bytes)> deserialize;
    };

    struct TEMPEST_ASSETS_API shader_asset
    {
    };

    struct TEMPEST_ASSETS_API scan_options
    {
        vector<string> extension_whitelist;
        vector<string> additional_ignored_directories;
        function<bool(string_view relative_path, bool is_directory)> predicate;
    };

    struct TEMPEST_ASSETS_API asset_lookup_info
    {
        guid id = {};
        asset_type_id type = {};
        string display_name = {};
    };

    class TEMPEST_ASSETS_API asset_database
    {
      public:
        struct TEMPEST_ASSETS_API asset_metadata
        {
            string path;
            flat_unordered_map<string, string> metadata;
        };

        static constexpr bool default_include_transient = false;
        [[nodiscard]] auto get_assets_by_type(asset_type_id type, bool include_transient = default_include_transient) const -> vector<asset_lookup_info>;
        [[nodiscard]] auto get_asset_display_name(const guid& id) const -> string;

        explicit asset_database(asset_type_registry* type_reg = nullptr) noexcept;

        auto open(string_view db_path) -> void;
        [[nodiscard]] auto save() const -> bool;

        [[nodiscard]] auto load(string_view source_path, ecs::archetype_registry& registry) -> ecs::entity;
        auto ensure_asset_loaded(const guid& asset_id) -> bool;
        [[nodiscard]] auto find_by_guid(const guid& asset_id) const -> const asset_entry*;
        [[nodiscard]] auto find_by_path(string_view path) const -> const asset_entry*;

        // Mount Root Management
        auto mount_root(string_view root_path, int32_t priority = 0, string_view alias = "") -> void;
        auto unmount_root(string_view root_path) -> void;
        auto clear_mount_roots() -> void;
        [[nodiscard]] auto get_mount_roots() const -> span<const mount_point>;

        // Directory Scanning & Indexing
        auto scan_and_index(const scan_options& options = {}) -> void;

        // Ignore Management
        auto add_ignored_directory(string_view dir_name) -> void;
        auto add_ignored_extension(string_view extension) -> void;
        auto clear_ignores() -> void;
        [[nodiscard]] auto get_ignored_directories() const -> span<const string>;
        [[nodiscard]] auto get_ignored_extensions() const -> span<const string>;

        // Asset & Path Resolution
        [[nodiscard]] auto find_asset(string_view path_or_name) -> const asset_entry*;
        [[nodiscard]] auto find_asset(string_view path_or_name) const -> const asset_entry*;
        [[nodiscard]] auto find_source_by_id(const guid& source_id) const -> const source_entry*;
        [[nodiscard]] auto resolve_source_path(string_view path_or_name) const -> optional<string>;
        [[nodiscard]] auto resolve_disk_path(string_view relative_path) const -> optional<string>;

        // File Watching & Hot-Reload Integration
        auto start_file_watcher(const filesystem::path& watch_path) -> bool;
        auto start_file_watcher(const filesystem::path& watch_path,
                                chrono::milliseconds debounce_interval) -> bool;
        auto stop_file_watcher() noexcept -> void;
        [[nodiscard]] auto is_file_watcher_running() const noexcept -> bool;
        auto tick_file_watcher() -> size_t;
        auto notify_file_changed(string_view disk_path) -> bool;

        /// @brief Notifies the asset database that a file was removed from disk, deregistering its source and any associated assets.
        /// @param disk_path Absolute or relative filesystem path of the removed source file.
        /// @return True if a matching source entry was found and removed; false otherwise.
        /// @post If true, the source and all associated asset entries, cached blobs, and registry items are unregistered, and any orphan .tmeta file is removed.
        auto notify_file_removed(string_view disk_path) -> bool;

        /// @brief Unregisters a source or asset entry by GUID from the asset database.
        /// @param source_id GUID of the source entry (or an asset belonging to the source) to remove.
        /// @return True if a matching source or asset entry was found and removed; false otherwise.
        /// @post If true, the source and all associated asset entries, cached blobs, and registry items are unregistered, and any orphan .tmeta file is removed.
        auto unregister_source(const guid& source_id) -> bool;

        // Resource Registry Associations
        auto set_mesh_registry(core::mesh_registry* mesh_reg) noexcept -> void;
        auto set_texture_registry(core::texture_registry* texture_reg) noexcept -> void;
        auto set_material_registry(core::material_registry* material_reg) noexcept -> void;
        auto set_resource_registries(core::mesh_registry* mesh_reg,
                                     core::texture_registry* texture_reg,
                                     core::material_registry* material_reg) noexcept -> void;

        [[nodiscard]] auto mesh_registry() const noexcept -> core::mesh_registry*;
        [[nodiscard]] auto texture_registry() const noexcept -> core::texture_registry*;
        [[nodiscard]] auto material_registry() const noexcept -> core::material_registry*;

        // Logger Association
        auto set_logger(logger* log) noexcept -> void;
        [[nodiscard]] auto get_logger() const noexcept -> logger*;

        auto register_asset(asset_type_id type, string_view source_path) -> guid;
        auto register_asset_with_guid(const guid& uid, asset_type_id type, string_view source_path) -> bool;
        auto store_blob(const guid& asset_id, span<const byte> blob_data) -> void;
        [[nodiscard]] auto get_blob(const guid& asset_id) -> span<const byte>;
        [[nodiscard]] auto get_blob(const guid& asset_id) const -> span<const byte>;
        [[nodiscard]] auto is_transient_asset(const guid& id) const -> bool;

        auto register_importer(unique_ptr<asset_importer> importer, string_view extension) -> void;
        [[nodiscard]] auto has_importer(string_view extension) const -> bool;
        [[nodiscard]] auto find_importer(string_view extension) const -> const asset_importer*;
        [[nodiscard]] auto deduce_importer_name(string_view extension) const -> optional<string_view>;
        [[nodiscard]] auto supported_importer_extensions() const -> vector<string_view>;

        [[nodiscard]] static auto default_importer_name_for_extension(string_view extension) noexcept -> optional<string_view>;
        [[nodiscard]] static auto is_default_supported_extension(string_view extension) noexcept -> bool;

        /// Register an ECS component type for entity hierarchy serialization.
        /// The component is serialized/deserialized via memcpy.
        template <typename T>
            requires ecs::component<T>
        auto register_component() -> void;

        [[nodiscard]] auto register_asset_metadata(asset_metadata meta) -> guid;
        [[nodiscard]] auto get_asset_metadata(guid asset_id) const -> optional<const asset_metadata&>;

        // Project Workspace & Sidecars
        static constexpr bool default_start_watching = false;
        auto rebuild_from_workspace(const project_workspace& workspace, bool start_watching = default_start_watching) -> bool;
        auto register_source_with_guid(const guid& uid, string_view source_path) -> source_entry&;
        auto resolve_sub_asset_guid(string_view source_path, string_view sub_asset_key,
                                    optional<asset_type_id> type = nullopt) -> guid;
        [[nodiscard]] auto find_sidecar(string_view source_path) const -> optional<sidecar_meta>;
        auto store_sidecar(string_view source_path, const sidecar_meta& meta) -> bool;

        [[nodiscard]] auto type_registry() noexcept -> asset_type_registry*
        {
            return _type_reg;
        }

        [[nodiscard]] auto type_registry() const noexcept -> const asset_type_registry*
        {
            return _type_reg;
        }

      private:
        asset_type_registry* _type_reg;

        string _db_path;

        vector<mount_point> _mount_roots;
        vector<string> _ignored_directories;
        vector<string> _ignored_extensions;
        flat_unordered_map<string, string> _basename_to_relative_path;
        flat_unordered_map<string, string> _relative_path_to_source_path;

        vector<unique_ptr<source_entry>> _sources;
        flat_unordered_map<string, size_t> _source_path_to_index;
        flat_unordered_map<guid, size_t> _source_id_to_index;

        vector<unique_ptr<asset_entry>> _assets;
        flat_unordered_map<guid, size_t> _asset_guid_to_index;

        mutable vector<unique_ptr<vector<byte>>> _blob_chunks;
        mutable unique_ptr<vector<byte>> _packing_chunk;
        mutable size_t _current_chunk_capacity{0};
        mutable size_t _current_chunk_used{0};
        mutable flat_unordered_map<guid, span<const byte>> _cached_blobs;

        flat_unordered_map<string, unique_ptr<asset_importer>> _importers;
        flat_unordered_map<guid, asset_metadata> _metadata;
        flat_unordered_map<string, sidecar_meta> _sidecars;

        vector<component_serializer> _component_serializers;
        flat_unordered_map<size_t, size_t> _component_hash_to_index;

        unique_ptr<file_watcher> _watcher = nullptr;
        core::mesh_registry* _mesh_reg = nullptr;
        core::texture_registry* _texture_reg = nullptr;
        core::material_registry* _material_reg = nullptr;

        auto _init_default_ignores() -> void;
        logger* _logger = nullptr;

        [[nodiscard]] auto _compute_canonical_entry_key(const filesystem::path& disk_path) const -> string;
        [[nodiscard]] auto _find_source_entry_by_disk_path(string_view disk_path) -> source_entry*;
        auto _remove_source(const guid& source_id) -> void;

        auto _log_warn(string_view message) const -> void;
        [[nodiscard]] auto _should_ignore_watch_event(const file_watch_event& event) const -> bool;
        auto _reimport_source_if_supported(string_view source_path) -> void;
        auto _hot_swap_mesh(const guid& asset_id) -> void;
        auto _hot_swap_texture(const guid& asset_id) -> void;
        auto _hot_swap_material(const guid& asset_id) -> void;
        auto _hot_swap_source_assets(const guid& source_id) -> void;
        auto _handle_watch_event_modified(const file_watch_event& event) -> void;
        auto _handle_watch_event_removed(const file_watch_event& event) -> void;
        [[nodiscard]] auto _find_source_entry_for_rename(const file_watch_event& event) -> source_entry*;
        auto _rename_source(source_entry& source, const filesystem::path& old_path, const filesystem::path& new_path) -> void;
        auto _handle_watch_event_renamed(const file_watch_event& event) -> void;
        auto _register_new_watch_source(string_view disk_path, const filesystem::path& file_path, string_view canonical_key) -> void;
        auto _handle_watch_event_added(const file_watch_event& event) -> void;

        [[nodiscard]] auto _load_from_blobs(string_view source_path, ecs::archetype_registry& registry) -> ecs::entity;
        [[nodiscard]] auto _load_via_import(string_view source_path, ecs::archetype_registry& registry) -> ecs::entity;

        auto _get_or_create_source(string_view source_path) -> source_entry&;

        bool _dirty = false;
    };

    template <typename T>
        requires ecs::component<T>
    void asset_database::register_component()
    {
        const auto hash = core::type_hash<T>::value();

        // Idempotent: skip if already registered
        if (_component_hash_to_index.find(hash) != _component_hash_to_index.end())
        {
            return;
        }

        auto serializer = component_serializer{
            .type_hash = hash,
            .component_size = sizeof(T),
            .serialize = [](const ecs::archetype_registry& registry, ecs::entity entity,
                            vector<byte>& out_bytes) -> bool {
                const auto* comp = registry.try_get<T>(entity);
                if (comp == nullptr)
                {
                    return false;
                }
                out_bytes.resize(sizeof(T));
                tempest::memcpy(out_bytes.data(), comp, sizeof(T));
                return true;
            },
            .deserialize = [](ecs::archetype_registry& registry, ecs::entity entity, span<const byte> bytes) -> bool {
                if (bytes.size() != sizeof(T))
                {
                    return false;
                }
                T comp;
                tempest::memcpy(&comp, bytes.data(), sizeof(T));
                registry.assign(entity, comp);
                return true;
            },
        };

        auto index = _component_serializers.size();
        _component_hash_to_index.insert({hash, index});
        _component_serializers.push_back(tempest::move(serializer));
    }

    struct TEMPEST_ASSETS_API asset_metadata_component
    {
        guid metadata_id;
    };
} // namespace tempest::assets


#endif // tempest_assets_asset_database_hpp