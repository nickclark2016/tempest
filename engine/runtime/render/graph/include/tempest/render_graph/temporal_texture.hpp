#ifndef tempest_render_graph_temporal_texture_hpp
#define tempest_render_graph_temporal_texture_hpp

#include <tempest/algorithm.hpp>
#include <tempest/api.hpp>
#include <tempest/expected.hpp>
#include <tempest/memory.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/rhi.hpp>
#include <tempest/span.hpp>
#include <tempest/utility.hpp>
#include <tempest/vector.hpp>

namespace tempest::render_graph
{
    /// \brief Container holding extracted GPU resources from a temporal texture for safe retirement handover.
    struct temporal_resources
    {
        vector<rhi::texture_handle> textures{};
        vector<rhi::texture_view_handle> views{};
        vector<rhi::descriptor_handle> sampled_descriptors{};
        vector<rhi::descriptor_handle> storage_descriptors{};
    };

    /// \brief Persistent, double/multi-buffered GPU texture container for temporal accumulation and history.
    ///
    /// Manages K physical texture allocations (where K = max(history_count + 1, min_slots)) in a ring buffer.
    /// Resources persist across render_graph::reset() calls and are automatically swapped upon execution.
    class TEMPEST_API temporal_texture
    {
      public:
        [[nodiscard]] static auto create(rhi::device& dev, const temporal_texture_desc& desc, uint32_t surface_width,
                                         uint32_t surface_height, uint32_t min_slots = 2)
            -> expected<unique_ptr<temporal_texture>, rhi::resource_creation_error>;

        temporal_texture(const temporal_texture&) = delete;
        temporal_texture(temporal_texture&&) noexcept = default;
        ~temporal_texture() = default;

        auto operator=(const temporal_texture&) -> temporal_texture& = delete;
        auto operator=(temporal_texture&&) noexcept -> temporal_texture& = default;

        /// \brief Reallocate physical GPU textures on viewport/surface resize, invalidate history, and return old
        /// resources for deferred retirement.
        [[nodiscard]] auto on_resize(rhi::device& dev, uint32_t surface_width, uint32_t surface_height)
            -> temporal_resources;

        /// \brief Destroy all allocated GPU texture and view resources.
        auto release(rhi::device& dev) -> void;

        /// \brief Extract allocated GPU resources for deferred deletion handover, leaving container unallocated.
        auto extract_resources() noexcept -> temporal_resources
        {
            auto res = temporal_resources{
                .textures = tempest::move(_textures),
                .views = tempest::move(_views),
                .sampled_descriptors = tempest::move(_sampled_descriptors),
                .storage_descriptors = tempest::move(_mip_storage_descriptors),
            };
            for (const auto& mip_view : _mip_views)
            {
                res.views.push_back(mip_view);
            }
            for (const auto& mip_desc : _mip_sampled_descriptors)
            {
                res.sampled_descriptors.push_back(mip_desc);
            }
            _textures.clear();
            _views.clear();
            _mip_views.clear();
            _sampled_descriptors.clear();
            _mip_sampled_descriptors.clear();
            _mip_storage_descriptors.clear();
            _current_slot = 0;
            _valid_history_frames = 0;
            _mip_count = 0;
            return res;
        }

        /// \brief Logically invalidate all past history frames (e.g. on scene cuts or camera teleports).
        auto invalidate() noexcept -> void
        {
            _valid_history_frames = 0;
        }

        /// \brief Query if history at a specific past frame delta is valid.
        /// \param frame_delta 1 = Frame N-1, 2 = Frame N-2, etc.
        [[nodiscard]] auto is_history_valid(uint32_t frame_delta = 1) const noexcept -> bool
        {
            return frame_delta > 0 && _valid_history_frames >= frame_delta;
        }

        /// \brief Query the number of consecutively valid history frames currently recorded.
        [[nodiscard]] auto get_valid_history_count() const noexcept -> uint32_t
        {
            return _valid_history_frames;
        }

        /// \brief Advance the ring buffer by 1 slot and increment valid history count.
        auto swap() noexcept -> void
        {
            if (_textures.empty())
            {
                return;
            }
            _current_slot = static_cast<uint32_t>((_current_slot + 1) % _textures.size());
            _valid_history_frames = tempest::min(_valid_history_frames + 1U, _desc.history_count);
        }

        /// \brief Access physical texture handle for current write target (Frame N).
        [[nodiscard]] auto get_write_texture() const noexcept
            -> expected<rhi::texture_handle, resource_lookup_error>
        {
            if (_textures.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            return _textures[_current_slot];
        }

        /// \brief Access physical texture view handle for current write target (Frame N).
        [[nodiscard]] auto get_write_view() const noexcept
            -> expected<rhi::texture_view_handle, resource_lookup_error>
        {
            if (_views.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            return _views[_current_slot];
        }

        /// \brief Access physical texture handle for history from frame N - frame_delta.
        /// \param frame_delta 1 = Frame N-1, 2 = Frame N-2, etc.
        [[nodiscard]] auto get_history_texture(uint32_t frame_delta = 1) const noexcept
            -> expected<rhi::texture_handle, resource_lookup_error>
        {
            if (_textures.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            const auto count = static_cast<uint32_t>(_textures.size());
            const auto slot = (_current_slot + count - (frame_delta % count)) % count;
            return _textures[slot];
        }

        /// \brief Access physical texture view handle for history from frame N - frame_delta.
        /// \param frame_delta 1 = Frame N-1, 2 = Frame N-2, etc.
        [[nodiscard]] auto get_history_view(uint32_t frame_delta = 1) const noexcept
            -> expected<rhi::texture_view_handle, resource_lookup_error>
        {
            if (_views.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            const auto count = static_cast<uint32_t>(_views.size());
            const auto slot = (_current_slot + count - (frame_delta % count)) % count;
            return _views[slot];
        }

        /// \brief Access all physical textures in the ring buffer.
        [[nodiscard]] auto get_all_textures() const noexcept -> span<const rhi::texture_handle>
        {
            return span<const rhi::texture_handle>{_textures.data(), _textures.size()};
        }

        /// \brief Access all physical texture views in the ring buffer.
        [[nodiscard]] auto get_all_views() const noexcept -> span<const rhi::texture_view_handle>
        {
            return span<const rhi::texture_view_handle>{_views.data(), _views.size()};
        }

        /// \brief Access sampled image descriptor for current write target (Frame N).
        [[nodiscard]] auto get_write_sampled_descriptor() const noexcept
            -> expected<rhi::descriptor_handle, resource_lookup_error>
        {
            if (_sampled_descriptors.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            return _sampled_descriptors[_current_slot];
        }

        /// \brief Access sampled image descriptor for history from frame N - frame_delta.
        /// \param frame_delta 1 = Frame N-1, 2 = Frame N-2, etc.
        [[nodiscard]] auto get_history_sampled_descriptor(uint32_t frame_delta = 1) const noexcept
            -> expected<rhi::descriptor_handle, resource_lookup_error>
        {
            if (_sampled_descriptors.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            const auto count = static_cast<uint32_t>(_sampled_descriptors.size());
            const auto slot = (_current_slot + count - (frame_delta % count)) % count;
            return _sampled_descriptors[slot];
        }

        /// \brief Access all sampled descriptors in the ring buffer.
        [[nodiscard]] auto get_all_sampled_descriptors() const noexcept -> span<const rhi::descriptor_handle>
        {
            return span<const rhi::descriptor_handle>{_sampled_descriptors.data(), _sampled_descriptors.size()};
        }

        /// \brief Access the configuration descriptor.
        [[nodiscard]] auto get_desc() const noexcept -> const temporal_texture_desc&
        {
            return _desc;
        }

        /// \brief Access single-level mip-0 attachment view for current write target (Frame N).
        [[nodiscard]] auto get_write_attachment_view() const noexcept
            -> expected<rhi::texture_view_handle, resource_lookup_error>
        {
            return get_write_mip_view(0);
        }

        /// \brief Access single-level view for a specific mip of the current write target (Frame N).
        [[nodiscard]] auto get_write_mip_view(uint32_t mip) const noexcept
            -> expected<rhi::texture_view_handle, resource_lookup_error>
        {
            if (_textures.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            if (mip >= _mip_count)
            {
                return unexpected(resource_lookup_error::invalid_mip);
            }
            if (_mip_count <= 1)
            {
                return _views[_current_slot];
            }
            return _mip_views[_current_slot * _mip_count + mip];
        }

        /// \brief Access per-mip sampled image descriptor for a specific mip of the current write target (Frame N).
        [[nodiscard]] auto get_write_mip_sampled_descriptor(uint32_t mip) const noexcept
            -> expected<rhi::descriptor_handle, resource_lookup_error>
        {
            if (_sampled_descriptors.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            if (mip >= _mip_count)
            {
                return unexpected(resource_lookup_error::invalid_mip);
            }
            if (_mip_count <= 1)
            {
                return _sampled_descriptors[_current_slot];
            }
            return _mip_sampled_descriptors[_current_slot * _mip_count + mip];
        }

        /// \brief Access per-mip storage image descriptor for a specific mip of the current write target (Frame N).
        [[nodiscard]] auto get_write_mip_storage_descriptor(uint32_t mip) const noexcept
            -> expected<rhi::descriptor_handle, resource_lookup_error>
        {
            if (_mip_storage_descriptors.empty())
            {
                return unexpected(resource_lookup_error::unallocated);
            }
            if (mip >= _mip_count)
            {
                return unexpected(resource_lookup_error::invalid_mip);
            }
            return _mip_storage_descriptors[_current_slot * _mip_count + mip];
        }

        /// \brief Query the number of mip levels allocated per slot.
        [[nodiscard]] auto get_mip_count() const noexcept -> uint32_t
        {
            return _mip_count;
        }

        /// \brief Check if physical resources are currently allocated.
        [[nodiscard]] auto is_allocated() const noexcept -> bool
        {
            return !_textures.empty();
        }

      private:
        temporal_texture() noexcept = default;

        temporal_texture_desc _desc{};
        uint32_t _current_slot{0};
        uint32_t _valid_history_frames{0};
        uint32_t _mip_count{0};
        uint32_t _min_slots{2};

        vector<rhi::texture_handle> _textures{};
        vector<rhi::texture_view_handle> _views{};
        vector<rhi::texture_view_handle> _mip_views{};
        vector<rhi::descriptor_handle> _sampled_descriptors{};
        vector<rhi::descriptor_handle> _mip_sampled_descriptors{};
        vector<rhi::descriptor_handle> _mip_storage_descriptors{};

        /// \brief Allocate K physical GPU textures and views according to the descriptor.
        auto _init(rhi::device& dev, const temporal_texture_desc& desc, uint32_t surface_width, uint32_t surface_height,
                   uint32_t min_slots) -> expected<void, rhi::resource_creation_error>;
    };
} // namespace tempest::render_graph

#endif // tempest_render_graph_temporal_texture_hpp
