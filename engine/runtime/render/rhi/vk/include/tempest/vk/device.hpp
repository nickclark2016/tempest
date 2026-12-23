#ifndef tempest_rhi_vk_device_hpp
#define tempest_rhi_vk_device_hpp

#include <tempest/inplace_vector.hpp>
#include <tempest/mutex.hpp>
#include <tempest/rhi.hpp>
#include <tempest/slot_map.hpp>
#include <tempest/vk/calibration.hpp>

#include <tempest/vk/bootstrap.hpp>
#include <vk_mem_alloc.h>

namespace tempest::rhi::vk
{
    class execution_port;

    struct query_pool
    {
        VkQueryPool handle;
        query_type type;
        uint32_t count;
        enum_mask<pipeline_statistic_flags> pipeline_statistics;
    };

    struct buffer
    {
        VkBuffer handle;
        VmaAllocation allocation;
        VmaAllocationInfo allocation_info;
    };

    struct texture
    {
        VkImage handle;
        VmaAllocation allocation;
        VmaAllocationInfo allocation_info;

        VkFormat format;
        VkImageUsageFlags usage_flags;
        uint32_t width;
        uint32_t height;
        uint32_t depth;
        uint32_t mip_levels;
        uint32_t array_layers;
    };

    struct texture_view
    {
        VkImageView handle;
        VkImageViewType view_type;
        VkFormat format;
        VkImageSubresourceRange subresource_range;
    };

    struct sampler
    {
        VkSampler handle;
    };

    struct graphics_pipeline
    {
        VkPipeline handle;
    };

    struct compute_pipeline
    {
        VkPipeline handle;
    };

    struct raw_surface
    {
        VkSurfaceKHR handle;
        native_wsi_handle native_surface_handles;
        uint32_t active_swapchain_count = 0;
    };

    class TEMPEST_RHI_VK_API device final : public rhi::device
    {
      public:
        static auto create(const native_instance& instance, const physical_device_info& physical_device,
                           const native_device& dev, const device_desc& desc) -> unique_ptr<rhi::device>;

        device(const device&) = delete;
        device(device&&) noexcept = delete;
        ~device() override;

        device& operator=(const device&) = delete;     // NOLINT(modernize-use-trailing-return-type)
        device& operator=(device&&) noexcept = delete; // NOLINT(modernize-use-trailing-return-type)

        auto wait_idle() -> void override;
        auto wait_for_sync(host_sync_point sync_point) -> void override;

        [[nodiscard]] auto get_device_desc() const noexcept -> const device_desc& override
        {
            return _desc;
        }

        [[nodiscard]] auto is_ray_tracing_supported() const -> bool override;
        [[nodiscard]] auto is_mesh_shading_supported() const -> bool override;
        [[nodiscard]] auto is_ray_query_supported() const -> bool override;

        [[nodiscard]] auto create_raw_surface(native_wsi_handle native_window_handle)
            -> expected<raw_surface_handle, raw_surface_creation_error> override;
        [[nodiscard]] auto get_surface_capabilities(raw_surface_handle surface) -> surface_capabilities override;
        [[nodiscard]] auto create_render_surface(const render_surface_desc& desc)
            -> expected<unique_ptr<rhi::render_surface>, swapchain_error> override;
        auto destroy_render_surface(unique_ptr<rhi::render_surface> surface) -> void override;
        auto destroy_raw_surface(raw_surface_handle surface) -> void override;

        [[nodiscard]] auto get_semaphore_value(semaphore_handle semaphore) const -> uint64_t override;
        auto signal_semaphore(semaphore_handle semaphore, uint64_t value) -> void override;
        auto wait_semaphores(span<const host_sync_point> sync_points, uint64_t timeout_ns = ~uint64_t{0},
                             bool wait_any = false) -> wait_status override;

        [[nodiscard]] auto get_graphics_execution_port() -> rhi::execution_port& override;
        [[nodiscard]] auto get_async_compute_execution_port() -> rhi::execution_port& override;
        [[nodiscard]] auto get_async_transfer_execution_port() -> rhi::execution_port& override;

        [[nodiscard]] auto create_buffer(const buffer_desc& desc)
            -> expected<buffer_handle, resource_creation_error> override;
        [[nodiscard]] auto create_texture(const texture_desc& desc)
            -> expected<texture_handle, resource_creation_error> override;
        [[nodiscard]] auto create_texture_view(texture_handle texture, const texture_view_desc& desc)
            -> expected<texture_view_handle, resource_creation_error> override;
        [[nodiscard]] auto create_sampler(const sampler_desc& desc)
            -> expected<sampler_handle, resource_creation_error> override;
        [[nodiscard]] auto create_graphics_pipeline(const graphics_pipeline_desc& desc)
            -> expected<graphics_pipeline_handle, pipeline_creation_error> override;
        [[nodiscard]] auto create_compute_pipeline(const compute_pipeline_desc& desc)
            -> expected<compute_pipeline_handle, pipeline_creation_error> override;
        [[nodiscard]] auto create_event() -> expected<event_handle, resource_creation_error> override;
        [[nodiscard]] auto create_timeline_semaphore() -> expected<semaphore_handle, resource_creation_error> override;
        [[nodiscard]] auto create_binary_semaphore() -> expected<semaphore_handle, resource_creation_error> override;
        [[nodiscard]] auto create_query_pool(const query_pool_desc& desc)
            -> expected<query_pool_handle, query_error> override;

        auto destroy_buffer(buffer_handle buffer) -> void override;
        auto destroy_texture(texture_handle texture) -> void override;
        auto destroy_texture_view(texture_view_handle view) -> void override;
        auto destroy_sampler(sampler_handle sampler) -> void override;
        auto destroy_graphics_pipeline(graphics_pipeline_handle pipeline) -> void override;
        auto destroy_compute_pipeline(compute_pipeline_handle pipeline) -> void override;
        auto destroy_event(event_handle event) -> void override;
        auto destroy_semaphore(semaphore_handle semaphore) -> void override;
        auto destroy_query_pool(query_pool_handle pool) -> void override;

        [[nodiscard]] auto get_query_pool_results(query_pool_handle pool, uint32_t first_query, uint32_t query_count,
                                                  span<uint64_t> results, bool wait = false)
            -> expected<void, query_error> override;
        [[nodiscard]] auto get_timestamp_period_ns() const noexcept -> float override;
        [[nodiscard]] auto get_calibrated_gpu_timestamp_offset_ns() const noexcept -> uint64_t override;
        [[nodiscard]] auto convert_gpu_timestamp_to_cpu_ns(uint64_t gpu_ticks) const noexcept -> uint64_t override;

        [[nodiscard]] auto allocate_descriptor(descriptor_type type)
            -> expected<descriptor_handle, descriptor_allocation_error> override;
        auto free_descriptor(descriptor_type type, descriptor_handle descriptor) -> void override;
        auto write_sampler_descriptor(descriptor_handle slot, sampler_handle sampler) -> void override;
        auto write_sampled_image_descriptor(descriptor_handle slot, texture_view_handle view,
                                            image_layout layout = image_layout::general) -> void override;
        auto write_storage_image_descriptor(descriptor_handle slot, texture_view_handle view,
                                            image_layout layout = image_layout::general) -> void override;

        auto set_debug_name(buffer_handle handle, cstring_view name) -> void override;
        auto set_debug_name(texture_handle handle, cstring_view name) -> void override;
        auto set_debug_name(texture_view_handle handle, cstring_view name) -> void override;
        auto set_debug_name(sampler_handle handle, cstring_view name) -> void override;
        auto set_debug_name(graphics_pipeline_handle handle, cstring_view name) -> void override;
        auto set_debug_name(compute_pipeline_handle handle, cstring_view name) -> void override;
        auto set_debug_name(event_handle handle, cstring_view name) -> void override;
        auto set_debug_name(semaphore_handle handle, cstring_view name) -> void override;
        auto set_debug_name(query_pool_handle handle, cstring_view name) -> void override;

        auto set_object_name(uint64_t object_handle, VkObjectType object_type, cstring_view name) const -> void;

        [[nodiscard]] auto get_sampler_descriptor_buffer_address() const noexcept -> VkDeviceAddress
        {
            return _sampler_descriptor_buffer_address;
        }

        [[nodiscard]] auto get_resource_descriptor_buffer_address() const noexcept -> VkDeviceAddress
        {
            return _resource_descriptor_buffer_address;
        }

        [[nodiscard]] auto get_storage_image_descriptor_buffer_offset() const noexcept -> VkDeviceSize
        {
            return _storage_image_buffer_offset;
        }

        [[nodiscard]] auto get_retired_descriptor_count() const noexcept -> size_t
        {
            return _retired_descriptors.size();
        }

        auto set_frames_in_flight(uint32_t count) noexcept -> void
        {
            _frames_in_flight = count > 0 ? count : 1U;
        }

        [[nodiscard]] auto get_frames_in_flight() const noexcept -> uint32_t
        {
            return _frames_in_flight;
        }

        [[nodiscard]] auto is_descriptor_memory_zeroed(descriptor_type type, uint32_t index) const -> bool;

        [[nodiscard]] auto get_buffer(buffer_handle handle) const -> optional<buffer>
        {
            const auto iter = _buffers.find(handle.handle);
            if (iter == _buffers.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_texture(texture_handle handle) const -> optional<texture>
        {
            const auto iter = _textures.find(handle.handle);
            if (iter == _textures.end())
            {
                return nullopt;
            }
            return *iter;
        }

        auto release_texture_handle(texture_handle handle) -> void
        {
            _textures.erase(handle.handle);
        }

        [[nodiscard]] auto get_texture_view(texture_view_handle handle) const -> optional<texture_view>
        {
            const auto iter = _texture_views.find(handle.handle);
            if (iter == _texture_views.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_sampler(sampler_handle handle) const -> optional<sampler>
        {
            const auto iter = _samplers.find(handle.handle);
            if (iter == _samplers.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_graphics_pipeline(graphics_pipeline_handle handle) const -> optional<graphics_pipeline>
        {
            const auto iter = _graphics_pipelines.find(handle.handle);
            if (iter == _graphics_pipelines.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_compute_pipeline(compute_pipeline_handle handle) const -> optional<compute_pipeline>
        {
            const auto iter = _compute_pipelines.find(handle.handle);
            if (iter == _compute_pipelines.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_semaphore(semaphore_handle handle) const -> VkSemaphore
        {
            const auto iter = _semaphores.find(handle.handle);
            if (iter == _semaphores.end())
            {
                return VK_NULL_HANDLE;
            }
            return *iter;
        }

        [[nodiscard]] auto get_event(event_handle handle) const -> VkEvent
        {
            const auto iter = _events.find(handle.handle);
            if (iter == _events.end())
            {
                return VK_NULL_HANDLE;
            }
            return *iter;
        }

        [[nodiscard]] auto get_raw_surface(raw_surface_handle handle) const -> optional<raw_surface>
        {
            const auto iter = _raw_surfaces.find(handle.handle);
            if (iter == _raw_surfaces.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_query_pool(query_pool_handle handle) const -> optional<query_pool>
        {
            const auto iter = _query_pools.find(handle.handle);
            if (iter == _query_pools.end())
            {
                return nullopt;
            }
            return *iter;
        }

        [[nodiscard]] auto get_calibrator() noexcept -> timeline_calibrator&
        {
            return _calibrator;
        }

        [[nodiscard]] auto get_calibrator() const noexcept -> const timeline_calibrator&
        {
            return _calibrator;
        }

        [[nodiscard]] auto get_global_pipeline_layout() const noexcept -> VkPipelineLayout
        {
            return _default_pipeline_layout;
        }

        auto wait_for_sync(span<const host_sync_point> wait_values, uint64_t timeout_ns = ~0ULL) const
            -> expected<void, submit_error>;

        [[nodiscard]] auto get_device() const noexcept -> const native_device&
        {
            return _device;
        }

        [[nodiscard]] auto get_physical_device() const noexcept -> const physical_device_info&
        {
            return _physical_device;
        }

        [[nodiscard]] auto get_dispatch_table() const noexcept -> const dispatch_table&
        {
            return _dispatch_table;
        }

        [[nodiscard]] auto get_allocator() const noexcept -> VmaAllocator
        {
            return _allocator;
        }

        auto process_deferred_retirements() -> void override;

      private:
        enum class descriptor_slot_status : uint8_t
        {
            free,
            allocated,
            retiring,
        };

        struct descriptor_slot_state
        {
            static constexpr uint32_t initial_generation = 1;
            static constexpr auto default_status = descriptor_slot_status::free;

            uint32_t generation = initial_generation;
            descriptor_slot_status status = default_status;
        };

        struct queue_sync_context
        {
            VkQueue queue{VK_NULL_HANDLE};
            unique_ptr<mutex> submit_mutex{};
        };

        struct retired_descriptor_sync
        {
            semaphore_handle semaphore{};
            uint64_t snapshot_value{0};
            const execution_port* port{nullptr};
        };

        struct retired_descriptor_entry
        {
            descriptor_type type;
            uint32_t index;
            uint32_t generation;
            inplace_vector<retired_descriptor_sync, 3> required_sync_points;
            uint32_t frames_remaining{0};
        };

        auto get_or_create_queue_mutex(VkQueue queue) -> mutex&;
        auto process_deferred_descriptor_retirements(bool force_flush = false) -> void;
        auto _recycle_descriptor_slot(descriptor_type type, uint32_t index) -> void;

        device(const native_instance& instance, const physical_device_info& physical_device, const native_device& dev,
               const device_desc& desc);

        physical_device_info _physical_device;
        native_device _device;
        device_desc _desc;

        instance_dispatch_table _instance_dispatch_table;
        dispatch_table _dispatch_table;
        VmaAllocator _allocator = VK_NULL_HANDLE;

        slot_map<buffer> _buffers;
        slot_map<texture> _textures;
        slot_map<texture_view> _texture_views;
        slot_map<sampler> _samplers;
        slot_map<graphics_pipeline> _graphics_pipelines;
        slot_map<compute_pipeline> _compute_pipelines;
        slot_map<VkSemaphore> _semaphores;
        slot_map<VkEvent> _events;
        slot_map<raw_surface> _raw_surfaces;
        slot_map<query_pool> _query_pools;

        mutable timeline_calibrator _calibrator;
        mutable uint32_t _calibration_query_counter{0};

        unique_ptr<execution_port> _graphics_execution_port = nullptr;
        unique_ptr<execution_port> _async_compute_execution_port = nullptr;
        unique_ptr<execution_port> _async_transfer_execution_port = nullptr;

        static constexpr uint32_t max_active_samplers = 1024;
        static constexpr uint32_t max_active_textures = 4096;
        static constexpr uint32_t max_active_storage_images = 1024;

        // All pipelines created by the device will use this pipeline layout by default.
        // This allows us to emulate descriptor heaps.
        VkDescriptorSetLayout _storage_image_set_layout = VK_NULL_HANDLE;
        VkDescriptorSetLayout _sampled_image_set_layout = VK_NULL_HANDLE;
        VkDescriptorSetLayout _sampler_set_layout = VK_NULL_HANDLE;
        VkPipelineLayout _default_pipeline_layout = VK_NULL_HANDLE;

        // Descriptor buffer properties & memory
        size_t _sampler_descriptor_size = 0;
        size_t _sampled_image_descriptor_size = 0;
        size_t _storage_image_descriptor_size = 0;
        VkDeviceSize _descriptor_buffer_offset_alignment = 0;
        VkDeviceSize _storage_image_buffer_offset = 0;

        VkBuffer _sampler_descriptor_buffer = VK_NULL_HANDLE;
        VmaAllocation _sampler_descriptor_allocation = VK_NULL_HANDLE;
        byte* _sampler_descriptor_buffer_ptr = nullptr;
        VkDeviceAddress _sampler_descriptor_buffer_address = 0;

        VkBuffer _resource_descriptor_buffer = VK_NULL_HANDLE;
        VmaAllocation _resource_descriptor_allocation = VK_NULL_HANDLE;
        byte* _resource_descriptor_buffer_ptr = nullptr;
        VkDeviceAddress _resource_descriptor_buffer_address = 0;

        vector<descriptor_slot_state> _sampler_slots;
        vector<uint32_t> _sampler_free_list;
        vector<descriptor_slot_state> _sampled_image_slots;
        vector<uint32_t> _sampled_image_free_list;
        vector<descriptor_slot_state> _storage_image_slots;
        vector<uint32_t> _storage_image_free_list;

        static constexpr uint32_t default_frames_in_flight = 1;
        uint32_t _frames_in_flight = default_frames_in_flight;

        inplace_vector<queue_sync_context, 3> _queue_mutexes;
        vector<retired_descriptor_entry> _retired_descriptors;
    };
} // namespace tempest::rhi::vk

#endif // tempest_rhi_vk_device_hpp
