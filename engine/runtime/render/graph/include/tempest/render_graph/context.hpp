#ifndef tempest_render_graph_context_hpp
#define tempest_render_graph_context_hpp

#include <tempest/api.hpp>
#include <tempest/expected.hpp>
#include <tempest/int.hpp>
#include <tempest/render_graph/types.hpp>
#include <tempest/rhi.hpp>

namespace tempest::render_graph
{
    class render_graph;

    /// \brief Execution context passed to pass execution callbacks.
    /// Provides access to physical RHI handles, bindless descriptor indices, and GPU buffer device addresses.
    class TEMPEST_API pass_execution_context
    {
      public:
        explicit pass_execution_context(const render_graph* graph) noexcept : _graph{graph}
        {
        }

        [[nodiscard]] auto get_texture(rg_texture_id tex) const
            -> expected<rhi::texture_handle, resource_lookup_error>;
        [[nodiscard]] auto get_texture_view(rg_texture_id tex) const
            -> expected<rhi::texture_view_handle, resource_lookup_error>;
        [[nodiscard]] auto get_buffer(rg_buffer_id buf) const -> expected<rhi::buffer_handle, resource_lookup_error>;
        [[nodiscard]] auto get_buffer_device_address(rg_buffer_id buf) const
            -> expected<uint64_t, resource_lookup_error>;
        [[nodiscard]] auto get_texture_descriptor(rg_texture_id tex) const -> expected<uint32_t, resource_lookup_error>;
        [[nodiscard]] auto get_texture_mip_descriptor(rg_texture_id tex, uint32_t mip) const
            -> expected<uint32_t, resource_lookup_error>;
        [[nodiscard]] auto get_storage_texture_descriptor(rg_texture_id tex) const
            -> expected<uint32_t, resource_lookup_error>;
        [[nodiscard]] auto get_storage_texture_mip_descriptor(rg_texture_id tex, uint32_t mip) const
            -> expected<uint32_t, resource_lookup_error>;
        [[nodiscard]] auto get_resolved_size(rg_texture_id tex) const -> expected<resolved_size, resource_lookup_error>;

      private:
        const render_graph* _graph{nullptr};
    };
} // namespace tempest::render_graph

#endif // tempest_render_graph_context_hpp
