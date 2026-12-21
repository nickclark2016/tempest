#include <tempest/assert.hpp>
#include <tempest/bit.hpp>
#include <tempest/exception.hpp>
#include <tempest/utility.hpp>
#include <tempest/vector.hpp>
#ifdef TEMPEST_PLATFORM_WINDOWS
#define VK_USE_PLATFORM_WIN32_KHR
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#elif defined(TEMPEST_PLATFORM_LINUX)
#define VK_USE_PLATFORM_XLIB_KHR
#define VK_USE_PLATFORM_XCB_KHR
#endif

#include <tempest/vk/device.hpp>

#include <tempest/vk/execution_port.hpp>
#include <tempest/vk/render_surface.hpp>

#include <vulkan/vulkan.hpp>

namespace tempest::rhi::vk
{
    namespace
    {
        auto as_tempest_color_space(VkColorSpaceKHR color_space) -> optional<surface_color_space>
        {
            switch (color_space)
            {
            case VK_COLOR_SPACE_SRGB_NONLINEAR_KHR:
                return surface_color_space::srgb_nonlinear;
            case VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT:
                return surface_color_space::extended_srgb_linear;
            case VK_COLOR_SPACE_HDR10_ST2084_EXT:
                return surface_color_space::hdr10_st2084;
            default:
                return nullopt;
            }
        }

        auto as_vulkan(surface_color_space color_space) -> VkColorSpaceKHR
        {
            switch (color_space)
            {
            case surface_color_space::srgb_nonlinear:
                return VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
            case surface_color_space::extended_srgb_linear:
                return VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT;
            case surface_color_space::hdr10_st2084:
                return VK_COLOR_SPACE_HDR10_ST2084_EXT;
            default:
                tempest::unreachable();
            }
        }

        auto as_tempest_render_surface_format(VkFormat format) -> optional<render_surface_format>
        {
            switch (format)
            {
            case VK_FORMAT_B8G8R8A8_UNORM:
                return render_surface_format::bgra8_unorm;
            case VK_FORMAT_R8G8B8A8_UNORM:
                return render_surface_format::rgba8_unorm;
            case VK_FORMAT_B8G8R8A8_SRGB:
                return render_surface_format::bgra8_srgb;
            case VK_FORMAT_R8G8B8A8_SRGB:
                return render_surface_format::rgba8_srgb;
            default:
                return nullopt;
            }
        }

        auto as_vulkan(render_surface_format format) -> VkFormat
        {
            switch (format)
            {
            case render_surface_format::bgra8_unorm:
                return VK_FORMAT_B8G8R8A8_UNORM;
            case render_surface_format::rgba8_unorm:
                return VK_FORMAT_R8G8B8A8_UNORM;
            case render_surface_format::bgra8_srgb:
                return VK_FORMAT_B8G8R8A8_SRGB;
            case render_surface_format::rgba8_srgb:
                return VK_FORMAT_R8G8B8A8_SRGB;
            default:
                tempest::unreachable();
            }
        }

        auto as_tempest_present_mode(VkPresentModeKHR mode) -> optional<present_mode>
        {
            switch (mode)
            {
            case VK_PRESENT_MODE_FIFO_KHR:
                return present_mode::vsync;
            case VK_PRESENT_MODE_IMMEDIATE_KHR:
                return present_mode::immediate;
            case VK_PRESENT_MODE_MAILBOX_KHR:
                return present_mode::mailbox;
            default:
                return nullopt;
            }
        }

        auto as_vulkan(present_mode mode) -> VkPresentModeKHR
        {
            switch (mode)
            {
            case present_mode::vsync:
                return VK_PRESENT_MODE_FIFO_KHR;
            case present_mode::immediate:
                return VK_PRESENT_MODE_IMMEDIATE_KHR;
            case present_mode::mailbox:
                return VK_PRESENT_MODE_MAILBOX_KHR;
            default:
                tempest::unreachable();
            }
        }

        auto as_vulkan(data_format format) -> VkFormat
        {
            switch (format)
            {
            case data_format::r8_unorm:
                return VK_FORMAT_R8_UNORM;
            case data_format::r16_float:
                return VK_FORMAT_R16_SFLOAT;
            case data_format::r32_float:
                return VK_FORMAT_R32_SFLOAT;
            case data_format::rg8_unorm:
                return VK_FORMAT_R8G8_UNORM;
            case data_format::rg16_float:
                return VK_FORMAT_R16G16_SFLOAT;
            case data_format::rg32_float:
                return VK_FORMAT_R32G32_SFLOAT;
            case data_format::rgba8_unorm:
                return VK_FORMAT_R8G8B8A8_UNORM;
            case data_format::rgba8_srgb:
                return VK_FORMAT_R8G8B8A8_SRGB;
            case data_format::bgra8_unorm:
                return VK_FORMAT_B8G8R8A8_UNORM;
            case data_format::bgra8_srgb:
                return VK_FORMAT_B8G8R8A8_SRGB;
            case data_format::rgba16_float:
                return VK_FORMAT_R16G16B16A16_SFLOAT;
            case data_format::rgba32_float:
                return VK_FORMAT_R32G32B32A32_SFLOAT;
            case data_format::depth16_unorm:
                return VK_FORMAT_D16_UNORM;
            case data_format::depth24_unorm_stencil8:
                return VK_FORMAT_D24_UNORM_S8_UINT;
            case data_format::depth32_float:
                return VK_FORMAT_D32_SFLOAT;
            case data_format::depth32_float_stencil8:
                return VK_FORMAT_D32_SFLOAT_S8_UINT;
            case data_format::unknown:
            default:
                return VK_FORMAT_UNDEFINED;
            }
        }

        auto infer_aspect_flags(VkFormat format) -> VkImageAspectFlags
        {
            switch (format)
            {
            case VK_FORMAT_D16_UNORM:
            case VK_FORMAT_X8_D24_UNORM_PACK32:
            case VK_FORMAT_D32_SFLOAT:
                return VK_IMAGE_ASPECT_DEPTH_BIT;
            case VK_FORMAT_S8_UINT:
                return VK_IMAGE_ASPECT_STENCIL_BIT;
            case VK_FORMAT_D16_UNORM_S8_UINT:
            case VK_FORMAT_D24_UNORM_S8_UINT:
            case VK_FORMAT_D32_SFLOAT_S8_UINT:
                return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
            default:
                return VK_IMAGE_ASPECT_COLOR_BIT;
            }
        }

        auto as_vulkan(filter_mode mode) -> VkFilter
        {
            switch (mode)
            {
            case filter_mode::nearest:
                return VK_FILTER_NEAREST;
            case filter_mode::linear:
                return VK_FILTER_LINEAR;
            default:
                tempest::unreachable();
            }
        }

        auto as_vulkan(mipmap_mode mode) -> VkSamplerMipmapMode
        {
            switch (mode)
            {
            case mipmap_mode::nearest:
                return VK_SAMPLER_MIPMAP_MODE_NEAREST;
            case mipmap_mode::linear:
                return VK_SAMPLER_MIPMAP_MODE_LINEAR;
            default:
                tempest::unreachable();
            }
        }

        auto as_vulkan(address_mode mode) -> VkSamplerAddressMode
        {
            switch (mode)
            {
            case address_mode::repeat:
                return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            case address_mode::mirrored_repeat:
                return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case address_mode::clamp_to_edge:
                return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case address_mode::clamp_to_border:
                return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            default:
                tempest::unreachable();
            }
        }

        auto as_vulkan(compare_op operation) -> VkCompareOp
        {
            switch (operation)
            {
            case compare_op::never:
                return VK_COMPARE_OP_NEVER;
            case compare_op::less:
                return VK_COMPARE_OP_LESS;
            case compare_op::equal:
                return VK_COMPARE_OP_EQUAL;
            case compare_op::less_or_equal:
                return VK_COMPARE_OP_LESS_OR_EQUAL;
            case compare_op::greater:
                return VK_COMPARE_OP_GREATER;
            case compare_op::not_equal:
                return VK_COMPARE_OP_NOT_EQUAL;
            case compare_op::greater_or_equal:
                return VK_COMPARE_OP_GREATER_OR_EQUAL;
            case compare_op::always:
                return VK_COMPARE_OP_ALWAYS;
            default:
                tempest::unreachable();
            }
        }

        auto as_vulkan(enum_mask<buffer_usage> usage) -> VkBufferUsageFlags
        {
            auto flags = VkBufferUsageFlags{0};
            if (usage & buffer_usage::transfer_src)
            {
                flags |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            }
            if (usage & buffer_usage::transfer_dst)
            {
                flags |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            }
            if (usage & buffer_usage::uniform_buffer)
            {
                flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
            }
            if (usage & buffer_usage::storage_buffer)
            {
                flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
            }
            if (usage & buffer_usage::index_buffer)
            {
                flags |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
            }
            if (usage & buffer_usage::vertex_buffer)
            {
                flags |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            }
            if (usage & buffer_usage::indirect_buffer)
            {
                flags |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
            }
            if (usage & buffer_usage::device_address)
            {
                flags |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
            }
            return flags;
        }

        auto as_vulkan(enum_mask<texture_usage> usage) -> VkImageUsageFlags
        {
            auto flags = VkImageUsageFlags{0};
            if (usage & texture_usage::transfer_src)
            {
                flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            }
            if (usage & texture_usage::transfer_dst)
            {
                flags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            }
            if (usage & texture_usage::sampled)
            {
                flags |= VK_IMAGE_USAGE_SAMPLED_BIT;
            }
            if (usage & texture_usage::storage)
            {
                flags |= VK_IMAGE_USAGE_STORAGE_BIT;
            }
            if (usage & texture_usage::color_attachment)
            {
                flags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            }
            if (usage & texture_usage::depth_stencil_attachment)
            {
                flags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            }
            return flags;
        }

        auto as_vulkan(shader_stage stage) noexcept -> VkShaderStageFlagBits
        {
            switch (stage)
            {
            case shader_stage::vertex:
                return VK_SHADER_STAGE_VERTEX_BIT;
            case shader_stage::tessellation_control:
                return VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
            case shader_stage::tessellation_evaluation:
                return VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
            case shader_stage::geometry:
                return VK_SHADER_STAGE_GEOMETRY_BIT;
            case shader_stage::fragment:
                return VK_SHADER_STAGE_FRAGMENT_BIT;
            case shader_stage::compute:
                return VK_SHADER_STAGE_COMPUTE_BIT;
            case shader_stage::raygen:
                return VK_SHADER_STAGE_RAYGEN_BIT_KHR;
            case shader_stage::any_hit:
                return VK_SHADER_STAGE_ANY_HIT_BIT_KHR;
            case shader_stage::closest_hit:
                return VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR;
            case shader_stage::miss:
                return VK_SHADER_STAGE_MISS_BIT_KHR;
            case shader_stage::intersection:
                return VK_SHADER_STAGE_INTERSECTION_BIT_KHR;
            case shader_stage::callable:
                return VK_SHADER_STAGE_CALLABLE_BIT_KHR;
            }
            return VK_SHADER_STAGE_ALL;
        }

        auto as_vulkan(primitive_topology topology) noexcept -> VkPrimitiveTopology
        {
            switch (topology)
            {
            case primitive_topology::point_list:
                return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
            case primitive_topology::line_list:
                return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            case primitive_topology::line_strip:
                return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
            case primitive_topology::triangle_list:
                return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            case primitive_topology::triangle_strip:
                return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            }
            return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        }

        auto as_vulkan(polygon_mode mode) noexcept -> VkPolygonMode
        {
            switch (mode)
            {
            case polygon_mode::fill:
                return VK_POLYGON_MODE_FILL;
            case polygon_mode::line:
                return VK_POLYGON_MODE_LINE;
            case polygon_mode::point:
                return VK_POLYGON_MODE_POINT;
            }
            return VK_POLYGON_MODE_FILL;
        }

        auto as_vulkan(cull_mode mode) noexcept -> VkCullModeFlags
        {
            switch (mode)
            {
            case cull_mode::none:
                return VK_CULL_MODE_NONE;
            case cull_mode::front:
                return VK_CULL_MODE_FRONT_BIT;
            case cull_mode::back:
                return VK_CULL_MODE_BACK_BIT;
            }
            return VK_CULL_MODE_BACK_BIT;
        }

        auto as_vulkan(vertex_winding_order order) noexcept -> VkFrontFace
        {
            switch (order)
            {
            case vertex_winding_order::clockwise:
                return VK_FRONT_FACE_CLOCKWISE;
            case vertex_winding_order::counter_clockwise:
                return VK_FRONT_FACE_COUNTER_CLOCKWISE;
            }
            return VK_FRONT_FACE_COUNTER_CLOCKWISE;
        }

        auto as_vulkan(blend_factor factor) noexcept -> VkBlendFactor
        {
            switch (factor)
            {
            case blend_factor::zero:
                return VK_BLEND_FACTOR_ZERO;
            case blend_factor::one:
                return VK_BLEND_FACTOR_ONE;
            case blend_factor::src_color:
                return VK_BLEND_FACTOR_SRC_COLOR;
            case blend_factor::one_minus_src_color:
                return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
            case blend_factor::dst_color:
                return VK_BLEND_FACTOR_DST_COLOR;
            case blend_factor::one_minus_dst_color:
                return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
            case blend_factor::src_alpha:
                return VK_BLEND_FACTOR_SRC_ALPHA;
            case blend_factor::one_minus_src_alpha:
                return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            case blend_factor::dst_alpha:
                return VK_BLEND_FACTOR_DST_ALPHA;
            case blend_factor::one_minus_dst_alpha:
                return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
            }
            return VK_BLEND_FACTOR_ZERO;
        }

        auto as_vulkan(stencil_op operation) noexcept -> VkStencilOp
        {
            switch (operation)
            {
            case stencil_op::keep:
                return VK_STENCIL_OP_KEEP;
            case stencil_op::zero:
                return VK_STENCIL_OP_ZERO;
            case stencil_op::replace:
                return VK_STENCIL_OP_REPLACE;
            case stencil_op::increment_and_clamp:
                return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
            case stencil_op::decrement_and_clamp:
                return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
            case stencil_op::invert:
                return VK_STENCIL_OP_INVERT;
            case stencil_op::increment_and_wrap:
                return VK_STENCIL_OP_INCREMENT_AND_WRAP;
            case stencil_op::decrement_and_wrap:
                return VK_STENCIL_OP_DECREMENT_AND_WRAP;
            }
            return VK_STENCIL_OP_KEEP;
        }

        auto as_vulkan(image_layout layout) noexcept -> VkImageLayout
        {
            switch (layout)
            {
            case image_layout::undefined:
                return VK_IMAGE_LAYOUT_UNDEFINED;
            case image_layout::general:
                return VK_IMAGE_LAYOUT_GENERAL;
            case image_layout::present:
                return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            }
            return VK_IMAGE_LAYOUT_GENERAL;
        }

        auto create_shader_module(const dispatch_table& dispatch_table, span<const byte> ir_code) -> VkShaderModule
        {
            if (ir_code.empty() || (ir_code.size() % sizeof(uint32_t) != 0))
            {
                return VK_NULL_HANDLE;
            }

            auto module_ci = VkShaderModuleCreateInfo{
                .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .codeSize = ir_code.size(),
                .pCode = reinterpret_cast<const uint32_t*>(ir_code.data()),
            };

            auto* shader_module = VkShaderModule{VK_NULL_HANDLE};
            auto result = dispatch_table.createShaderModule(&module_ci, nullptr, &shader_module);
            if (result != VK_SUCCESS)
            {
                return VK_NULL_HANDLE;
            }
            return shader_module;
        }
    } // namespace

    auto device::create(const native_instance& instance, const physical_device_info& physical_device,
                        const native_device& dev, const device_desc& desc) -> unique_ptr<rhi::device>
    {
        return unique_ptr<rhi::device>{
            new device{instance, tempest::move(physical_device), tempest::move(dev), tempest::move(desc)}};
    }

    device::~device()
    {
        wait_idle();

        _graphics_execution_port.reset();
        _async_compute_execution_port.reset();
        _async_transfer_execution_port.reset();

        for (const auto& raw_surface : _raw_surfaces)
        {
            TEMPEST_ASSERT(raw_surface.active_swapchain_count == 0 &&
                           "~device: Cannot destroy VkSurfaceKHR while child VkSwapchainKHR handles still exist");
            _instance_dispatch_table.destroySurfaceKHR(raw_surface.handle, nullptr);
        }
        _raw_surfaces.clear();

        for (const auto& view : _texture_views)
        {
            _dispatch_table.destroyImageView(view.handle, nullptr);
        }
        _texture_views.clear();

        for (const auto& samp : _samplers)
        {
            _dispatch_table.destroySampler(samp.handle, nullptr);
        }
        _samplers.clear();

        for (const auto& tex : _textures)
        {
            if (tex.allocation != VK_NULL_HANDLE)
            {
                vmaDestroyImage(_allocator, tex.handle, tex.allocation);
            }
        }
        _textures.clear();

        for (const auto& buf : _buffers)
        {
            if (buf.allocation != VK_NULL_HANDLE)
            {
                vmaDestroyBuffer(_allocator, buf.handle, buf.allocation);
            }
        }
        _buffers.clear();

        for (const auto& sem : _semaphores)
        {
            _dispatch_table.destroySemaphore(sem, nullptr);
        }
        _semaphores.clear();

        for (const auto& event : _events)
        {
            _dispatch_table.destroyEvent(event, nullptr);
        }
        _events.clear();

        for (const auto& pool : _query_pools)
        {
            if (pool.handle != VK_NULL_HANDLE)
            {
                _dispatch_table.destroyQueryPool(pool.handle, nullptr);
            }
        }
        _query_pools.clear();

        for (const auto& pipeline : _graphics_pipelines)
        {
            _dispatch_table.destroyPipeline(pipeline.handle, nullptr);
        }
        _graphics_pipelines.clear();

        for (const auto& pipeline : _compute_pipelines)
        {
            _dispatch_table.destroyPipeline(pipeline.handle, nullptr);
        }
        _compute_pipelines.clear();

        if (_default_pipeline_layout != VK_NULL_HANDLE)
        {
            _dispatch_table.destroyPipelineLayout(_default_pipeline_layout, nullptr);
        }
        if (_sampler_set_layout != VK_NULL_HANDLE)
        {
            _dispatch_table.destroyDescriptorSetLayout(_sampler_set_layout, nullptr);
        }
        if (_sampled_image_set_layout != VK_NULL_HANDLE)
        {
            _dispatch_table.destroyDescriptorSetLayout(_sampled_image_set_layout, nullptr);
        }
        if (_storage_image_set_layout != VK_NULL_HANDLE)
        {
            _dispatch_table.destroyDescriptorSetLayout(_storage_image_set_layout, nullptr);
        }

        if (_sampler_descriptor_buffer != VK_NULL_HANDLE)
        {
            vmaDestroyBuffer(_allocator, _sampler_descriptor_buffer, _sampler_descriptor_allocation);
            _sampler_descriptor_buffer = VK_NULL_HANDLE;
            _sampler_descriptor_allocation = VK_NULL_HANDLE;
            _sampler_descriptor_buffer_ptr = nullptr;
        }

        if (_resource_descriptor_buffer != VK_NULL_HANDLE)
        {
            vmaDestroyBuffer(_allocator, _resource_descriptor_buffer, _resource_descriptor_allocation);
            _resource_descriptor_buffer = VK_NULL_HANDLE;
            _resource_descriptor_allocation = VK_NULL_HANDLE;
            _resource_descriptor_buffer_ptr = nullptr;
        }

        if (_allocator != VK_NULL_HANDLE)
        {
            vmaDestroyAllocator(_allocator);
            _allocator = VK_NULL_HANDLE;
        }

        destroy_device(_device);
    }

    auto device::wait_idle() -> void
    {
        [[maybe_unused]] const auto result = _dispatch_table.deviceWaitIdle();
        process_deferred_descriptor_retirements(/*force_flush=*/true);
    }

    auto device::process_deferred_retirements() -> void
    {
        for (auto& entry : _retired_descriptors)
        {
            if (entry.frames_remaining > 0)
            {
                --entry.frames_remaining;
            }
        }
        process_deferred_descriptor_retirements(/*force_flush=*/false);
    }

    auto device::wait_for_sync(host_sync_point sync_point) -> void
    {
        auto* sem = get_semaphore(sync_point.semaphore);
        if (sem != VK_NULL_HANDLE)
        {
            auto timeline_info = VkSemaphoreWaitInfo{
                .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
                .pNext = nullptr,
                .flags = 0,
                .semaphoreCount = 1,
                .pSemaphores = &sem,
                .pValues = &sync_point.value,
            };
            _dispatch_table.waitSemaphores(&timeline_info, UINT64_MAX);
        }
    }

    auto device::get_semaphore_value(semaphore_handle semaphore) const -> uint64_t
    {
        auto* sem = get_semaphore(semaphore);
        if (sem == VK_NULL_HANDLE)
        {
            return 0;
        }
        auto current_val = uint64_t{0};
        _dispatch_table.getSemaphoreCounterValue(sem, &current_val);
        return current_val;
    }

    auto device::signal_semaphore(semaphore_handle semaphore, uint64_t value) -> void
    {
        auto* sem = get_semaphore(semaphore);
        if (sem == VK_NULL_HANDLE)
        {
            return;
        }

        const auto signal_info = VkSemaphoreSignalInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO,
            .pNext = nullptr,
            .semaphore = sem,
            .value = value,
        };
        _dispatch_table.signalSemaphore(&signal_info);
    }

    auto device::wait_semaphores(span<const host_sync_point> sync_points, uint64_t timeout_ns,
                                 bool wait_any) -> wait_status
    {
        if (sync_points.empty())
        {
            return wait_status::success;
        }

        auto vk_semaphores = tempest::vector<VkSemaphore>{};
        auto vk_values = tempest::vector<uint64_t>{};
        vk_semaphores.reserve(sync_points.size());
        vk_values.reserve(sync_points.size());

        for (const auto& sp : sync_points)
        {
            auto* sem = get_semaphore(sp.semaphore);
            if (sem != VK_NULL_HANDLE)
            {
                vk_semaphores.push_back(sem);
                vk_values.push_back(sp.value);
            }
        }

        if (vk_semaphores.empty())
        {
            return wait_status::success;
        }

        const auto wait_info = VkSemaphoreWaitInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
            .pNext = nullptr,
            .flags = wait_any ? static_cast<VkSemaphoreWaitFlags>(VK_SEMAPHORE_WAIT_ANY_BIT) : 0u,
            .semaphoreCount = static_cast<uint32_t>(vk_semaphores.size()),
            .pSemaphores = vk_semaphores.data(),
            .pValues = vk_values.data(),
        };

        const auto res = _dispatch_table.waitSemaphores(&wait_info, timeout_ns);
        if (res == VK_SUCCESS)
        {
            return wait_status::success;
        }
        if (res == VK_TIMEOUT)
        {
            return wait_status::timeout;
        }
        if (res == VK_ERROR_DEVICE_LOST)
        {
            return wait_status::device_lost;
        }
        return wait_status::error;
    }

    auto device::is_ray_tracing_supported() const -> bool
    {
        return _desc.features.ray_tracing;
    }

    auto device::is_mesh_shading_supported() const -> bool
    {
        return _desc.features.mesh_shading;
    }

    auto device::is_ray_query_supported() const -> bool
    {
        return _desc.features.ray_query;
    }

    auto device::create_raw_surface(native_wsi_handle native_window_handle)
        -> expected<raw_surface_handle, raw_surface_creation_error>
    {
#ifdef TEMPEST_PLATFORM_WINDOWS
        auto surface_create_info = VkWin32SurfaceCreateInfoKHR{
            .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
            .pNext = nullptr,
            .flags = 0,
            .hinstance = static_cast<HINSTANCE>(native_window_handle.display),
            .hwnd = static_cast<HWND>(native_window_handle.window),
        };

        auto* surface = VkSurfaceKHR{VK_NULL_HANDLE};

        // Get the pointer to the vkCreateWin32SurfaceKHR function from the Vulkan dispatch table
        const auto create_ptr =
            reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(_instance_dispatch_table.fp_vkCreateWin32SurfaceKHR);

        [[maybe_unused]] const auto result =
            create_ptr(_instance_dispatch_table.instance, &surface_create_info, nullptr, &surface);
        TEMPEST_ASSERT(result == VK_SUCCESS);

        const auto raw_surface_desc = raw_surface{
            .handle = surface,
            .native_surface_handles = native_window_handle,
        };

        auto handle = _raw_surfaces.insert(tempest::move(raw_surface_desc));

        return raw_surface_handle{
            .handle = handle,
        };
#elif defined(TEMPEST_PLATFORM_LINUX)
        auto surface_create_info = VkXlibSurfaceCreateInfoKHR{
            .sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR,
            .pNext = nullptr,
            .flags = 0,
            .dpy = static_cast<Display*>(native_window_handle.display),
            .window = static_cast<Window>(reinterpret_cast<uintptr_t>(native_window_handle.window)),
        };

        auto* surface = VkSurfaceKHR{VK_NULL_HANDLE};

        const auto create_ptr =
            reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(_instance_dispatch_table.fp_vkCreateXlibSurfaceKHR);

        [[maybe_unused]] const auto result =
            create_ptr(_instance_dispatch_table.instance, &surface_create_info, nullptr, &surface);
        TEMPEST_ASSERT(result == VK_SUCCESS);

        const auto raw_surface_desc = raw_surface{
            .handle = surface,
            .native_surface_handles = native_window_handle,
        };

        auto handle = _raw_surfaces.insert(tempest::move(raw_surface_desc));

        return raw_surface_handle{
            .handle = handle,
        };
#else
        return unexpected(raw_surface_creation_error::unknown);
#endif
    }

    auto device::get_surface_capabilities(raw_surface_handle surface) -> surface_capabilities
    {
        auto* const vk_surface = get_raw_surface(surface)->handle;
        auto vk_surface_caps = VkSurfaceCapabilitiesKHR{}; // NOLINT(bugprone-invalid-enum-default-initialization)
        [[maybe_unused]] auto result = _instance_dispatch_table.getPhysicalDeviceSurfaceCapabilitiesKHR(
            _physical_device.physical_device, vk_surface, &vk_surface_caps);
        TEMPEST_ASSERT(result == VK_SUCCESS);

        // Get the supported surface formats
        uint32_t format_count = 0;
        result = _instance_dispatch_table.getPhysicalDeviceSurfaceFormatsKHR(_physical_device.physical_device,
                                                                             vk_surface, &format_count, nullptr);
        TEMPEST_ASSERT(result == VK_SUCCESS);
        auto vk_supported_formats = vector<VkSurfaceFormatKHR>(format_count);
        result = _instance_dispatch_table.getPhysicalDeviceSurfaceFormatsKHR(
            _physical_device.physical_device, vk_surface, &format_count, vk_supported_formats.data());
        TEMPEST_ASSERT(result == VK_SUCCESS);

        auto supported_formats = vector<surface_format>{};
        supported_formats.reserve(vk_supported_formats.size());

        for (const auto& vk_format : vk_supported_formats)
        {
            auto tempest_format = as_tempest_render_surface_format(vk_format.format);
            auto tempest_color_space = as_tempest_color_space(vk_format.colorSpace);

            if (tempest_format && tempest_color_space)
            {
                supported_formats.emplace_back(surface_format{
                    .format = *tempest_format,
                    .color_space = *tempest_color_space,
                });
            }
        }

        auto vk_supported_present_modes = vector<VkPresentModeKHR>{};
        result = _instance_dispatch_table.getPhysicalDeviceSurfacePresentModesKHR(_physical_device.physical_device,
                                                                                  vk_surface, &format_count, nullptr);
        TEMPEST_ASSERT(result == VK_SUCCESS);
        vk_supported_present_modes.resize(format_count);
        result = _instance_dispatch_table.getPhysicalDeviceSurfacePresentModesKHR(
            _physical_device.physical_device, vk_surface, &format_count, vk_supported_present_modes.data());
        TEMPEST_ASSERT(result == VK_SUCCESS);

        auto supported_present_modes = vector<present_mode>{};
        supported_present_modes.reserve(vk_supported_present_modes.size());

        for (const auto& vk_present_mode : vk_supported_present_modes)
        {
            auto tempest_present_mode = as_tempest_present_mode(vk_present_mode);
            if (tempest_present_mode)
            {
                supported_present_modes.emplace_back(*tempest_present_mode);
            }
        }

        return surface_capabilities{
            .min_image_count = vk_surface_caps.minImageCount,
            .max_image_count = vk_surface_caps.maxImageCount,
            .max_image_array_layers = vk_surface_caps.maxImageArrayLayers,
            .supported_formats = tempest::move(supported_formats),
            .supported_present_modes = tempest::move(supported_present_modes),
        };
    }

    auto device::create_render_surface(const render_surface_desc& desc)
        -> expected<unique_ptr<rhi::render_surface>, swapchain_error>
    {
        auto* vk_raw_surface = get_raw_surface(desc.raw_surface)->handle;

        auto* old_vk_swapchain = VkSwapchainKHR{VK_NULL_HANDLE};
        if (desc.old_surface != nullptr)
        {
            const auto* const old_vk_surface = static_cast<const vk::render_surface*>(desc.old_surface);
            old_vk_swapchain = old_vk_surface->get_swapchain();
        }

        const auto vk_swapchain_ci = VkSwapchainCreateInfoKHR{
            .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
            .pNext = nullptr,
            .flags = 0,
            .surface = vk_raw_surface,
            .minImageCount = desc.preferred_image_count,
            .imageFormat = as_vulkan(desc.format.format),
            .imageColorSpace = as_vulkan(desc.format.color_space),
            .imageExtent =
                VkExtent2D{
                    .width = desc.width,
                    .height = desc.height,
                },
            .imageArrayLayers = 1,
            .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .queueFamilyIndexCount = 0,
            .pQueueFamilyIndices = nullptr,
            .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
            .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
            .presentMode = as_vulkan(desc.present_mode),
            .clipped = VK_TRUE,
            .oldSwapchain = old_vk_swapchain,
        };

        auto* vk_swapchain = VkSwapchainKHR{VK_NULL_HANDLE};
        const auto result = _dispatch_table.createSwapchainKHR(&vk_swapchain_ci, nullptr, &vk_swapchain);
        if (result != VK_SUCCESS)
        {
            return unexpected(swapchain_error::unspecified);
        }

        auto surface_iter = _raw_surfaces.find(desc.raw_surface.handle);
        if (surface_iter != _raw_surfaces.end())
        {
            ++surface_iter->active_swapchain_count;
        }

        auto image_count = uint32_t{0};
        _dispatch_table.getSwapchainImagesKHR(vk_swapchain, &image_count, nullptr);
        auto swapchain_images = vector<VkImage>{};
        swapchain_images.resize(image_count);
        _dispatch_table.getSwapchainImagesKHR(vk_swapchain, &image_count, swapchain_images.data());

        auto attachments = vector<swapchain_attachment>{};
        attachments.reserve(image_count);

        for (auto* vk_image : swapchain_images)
        {
            auto tex = texture{
                .handle = vk_image,
                .allocation = VK_NULL_HANDLE,
                .format = as_vulkan(desc.format.format),
                .width = desc.width,
                .height = desc.height,
                .depth = 1,
                .mip_levels = 1,
                .array_layers = 1,
            };
            auto tex_slot = _textures.insert(tex);
            auto tex_h = texture_handle{.handle = tex_slot};

            auto view_desc = texture_view_desc{
                .base_mip_level = 0,
                .mip_level_count = 1,
                .base_array_layer = 0,
                .array_layer_count = 1,
            };
            auto view_res = create_texture_view(tex_h, view_desc);
            if (!view_res.has_value())
            {
                for (const auto& attachment : attachments)
                {
                    destroy_texture_view(attachment.view);
                    _textures.erase(attachment.image.handle);
                }
                _textures.erase(tex_h.handle);
                if (surface_iter != _raw_surfaces.end())
                {
                    --surface_iter->active_swapchain_count;
                }
                _dispatch_table.destroySwapchainKHR(vk_swapchain, nullptr);
                return unexpected(swapchain_error::unspecified);
            }
            attachments.emplace_back(swapchain_attachment{
                .image = tex_h,
                .view = *view_res,
            });
        }

        return make_unique<vk::render_surface>(swapchain_create_desc{
            .rhi_device = this,
            .surface = vk_raw_surface,
            .swapchain = vk_swapchain,
            .attachments = tempest::move(attachments),
            .width = desc.width,
            .height = desc.height,
            .format = desc.format.format,
            .present = desc.present_mode,
        });
    }

    auto device::destroy_render_surface(unique_ptr<rhi::render_surface> surface) -> void
    {
        if (!surface)
        {
            return;
        }

        auto* const vk_surface = static_cast<vk::render_surface*>(surface.get());
        const auto raw_surface_handle = vk_surface->get_raw_surface();
        for (auto& raw_surface_entry : _raw_surfaces)
        {
            if (raw_surface_entry.handle == raw_surface_handle && raw_surface_entry.active_swapchain_count > 0)
            {
                --raw_surface_entry.active_swapchain_count;
                break;
            }
        }
        surface.reset();
    }

    auto device::destroy_raw_surface(raw_surface_handle surface) -> void
    {
        const auto raw_surface_iter = _raw_surfaces.find(surface.handle);
        if (raw_surface_iter != _raw_surfaces.end())
        {
            TEMPEST_ASSERT(raw_surface_iter->active_swapchain_count == 0 &&
                           "destroy_raw_surface: Cannot destroy VkSurfaceKHR while child VkSwapchainKHR handles still exist");
            _instance_dispatch_table.destroySurfaceKHR(raw_surface_iter->handle, nullptr);
            _raw_surfaces.erase(surface.handle);
        }
    }

    auto device::get_graphics_execution_port() -> rhi::execution_port&
    {
        return *_graphics_execution_port;
    }

    auto device::get_async_compute_execution_port() -> rhi::execution_port&
    {
        return *_async_compute_execution_port;
    }

    auto device::get_async_transfer_execution_port() -> rhi::execution_port&
    {
        return *_async_transfer_execution_port;
    }

    auto device::create_buffer(const buffer_desc& desc) -> expected<buffer_handle, resource_creation_error>
    {
        auto buffer_usage_flags = as_vulkan(desc.usage);
        auto vma_usage = VMA_MEMORY_USAGE_AUTO;
        auto vma_flags = VmaAllocationCreateFlags{0};

        switch (desc.memory_usage)
        {
        case memory_usage::device_only:
            vma_usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            break;
        case memory_usage::upload:
            vma_usage = VMA_MEMORY_USAGE_AUTO;
            vma_flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            break;
        case memory_usage::readback:
            vma_usage = VMA_MEMORY_USAGE_AUTO;
            vma_flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            break;
        }

        auto buffer_ci = VkBufferCreateInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .size = desc.size,
            .usage = buffer_usage_flags,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .queueFamilyIndexCount = 0,
            .pQueueFamilyIndices = nullptr,
        };

        auto alloc_ci = VmaAllocationCreateInfo{
            .flags = vma_flags,
            .usage = vma_usage,
            .requiredFlags = 0,
            .preferredFlags = 0,
            .memoryTypeBits = 0,
            .pool = VK_NULL_HANDLE,
            .pUserData = nullptr,
            .priority = 0.0F,
        };

        auto* vk_buffer = VkBuffer{VK_NULL_HANDLE};
        auto* allocation = VmaAllocation{VK_NULL_HANDLE};
        auto alloc_info = VmaAllocationInfo{};

        auto result = vmaCreateBuffer(_allocator, &buffer_ci, &alloc_ci, &vk_buffer, &allocation, &alloc_info);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto gpu_address = uint64_t{0};
        if ((buffer_usage_flags & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) != 0U)
        {
            auto bda_info = VkBufferDeviceAddressInfo{
                .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
                .pNext = nullptr,
                .buffer = vk_buffer,
            };
            gpu_address = _dispatch_table.getBufferDeviceAddress(&bda_info);
        }

        auto buf = buffer{
            .handle = vk_buffer,
            .allocation = allocation,
            .allocation_info = alloc_info,
        };

        auto slot_handle = _buffers.insert(buf);

        if (!desc.name.empty())
        {
            set_object_name(reinterpret_cast<uint64_t>(vk_buffer), VK_OBJECT_TYPE_BUFFER, desc.name);
        }

        return buffer_handle{
            .handle = slot_handle,
            .gpu_address = gpu_address,
            .cpu_address = alloc_info.pMappedData,
        };
    }

    auto device::create_texture(const texture_desc& desc) -> expected<texture_handle, resource_creation_error>
    {
        auto vk_format = as_vulkan(desc.format);

        auto image_type = VK_IMAGE_TYPE_2D;
        if (desc.depth > 1)
        {
            image_type = VK_IMAGE_TYPE_3D;
        }
        else if (desc.height == 1 && desc.width > 1)
        {
            image_type = VK_IMAGE_TYPE_1D;
        }

        auto usage_flags = as_vulkan(desc.usage);
        auto vma_usage = VMA_MEMORY_USAGE_AUTO;
        auto vma_flags = VmaAllocationCreateFlags{0};

        switch (desc.memory_usage)
        {
        case memory_usage::device_only:
            vma_usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            break;
        case memory_usage::upload:
            vma_usage = VMA_MEMORY_USAGE_AUTO;
            vma_flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            break;
        case memory_usage::readback:
            vma_usage = VMA_MEMORY_USAGE_AUTO;
            vma_flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            break;
        }

        auto image_ci = VkImageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .imageType = image_type,
            .format = vk_format,
            .extent =
                {
                    .width = desc.width,
                    .height = desc.height,
                    .depth = desc.depth,
                },
            .mipLevels = desc.mip_levels,
            .arrayLayers = desc.array_layers,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = usage_flags,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .queueFamilyIndexCount = 0,
            .pQueueFamilyIndices = nullptr,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };

        auto alloc_ci = VmaAllocationCreateInfo{
            .flags = vma_flags,
            .usage = vma_usage,
            .requiredFlags = 0,
            .preferredFlags = 0,
            .memoryTypeBits = 0,
            .pool = VK_NULL_HANDLE,
            .pUserData = nullptr,
            .priority = 0.0F,
        };

        auto* vk_image = VkImage{VK_NULL_HANDLE};
        auto* allocation = VmaAllocation{VK_NULL_HANDLE};
        auto alloc_info = VmaAllocationInfo{};

        auto result = vmaCreateImage(_allocator, &image_ci, &alloc_ci, &vk_image, &allocation, &alloc_info);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto tex = texture{
            .handle = vk_image,
            .allocation = allocation,
            .allocation_info = alloc_info,
            .format = vk_format,
            .usage_flags = usage_flags,
            .width = desc.width,
            .height = desc.height,
            .depth = desc.depth,
            .mip_levels = desc.mip_levels,
            .array_layers = desc.array_layers,
        };

        auto slot_handle = _textures.insert(tex);

        if (!desc.name.empty())
        {
            set_object_name(reinterpret_cast<uint64_t>(vk_image), VK_OBJECT_TYPE_IMAGE, desc.name);
        }

        return texture_handle{
            .handle = slot_handle,
        };
    }

    auto device::create_texture_view(texture_handle texture, const texture_view_desc& desc)
        -> expected<texture_view_handle, resource_creation_error>
    {
        auto tex_opt = get_texture(texture);
        if (!tex_opt.has_value())
        {
            return unexpected(resource_creation_error::invalid_handle);
        }

        const auto& tex = *tex_opt;
        auto view_format = desc.override_format.has_value() ? as_vulkan(*desc.override_format) : tex.format;
        auto aspect_flags = VkImageAspectFlags{0};
        switch (desc.aspect)
        {
        case texture_aspect::all:
            aspect_flags = infer_aspect_flags(view_format);
            break;
        case texture_aspect::color:
            aspect_flags = VK_IMAGE_ASPECT_COLOR_BIT;
            break;
        case texture_aspect::depth:
            aspect_flags = VK_IMAGE_ASPECT_DEPTH_BIT;
            break;
        case texture_aspect::stencil:
            aspect_flags = VK_IMAGE_ASPECT_STENCIL_BIT;
            break;
        }

        auto view_type = VK_IMAGE_VIEW_TYPE_2D;
        if (tex.depth > 1)
        {
            view_type = VK_IMAGE_VIEW_TYPE_3D;
        }
        else if (tex.array_layers > 1)
        {
            view_type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        }
        else if (tex.height == 1 && tex.width > 1)
        {
            view_type = VK_IMAGE_VIEW_TYPE_1D;
        }

        auto mip_count = desc.mip_level_count == ~0U ? (tex.mip_levels - desc.base_mip_level) : desc.mip_level_count;
        auto layer_count =
            desc.array_layer_count == ~0U ? (tex.array_layers - desc.base_array_layer) : desc.array_layer_count;

        auto subresource_range = VkImageSubresourceRange{
            .aspectMask = aspect_flags,
            .baseMipLevel = desc.base_mip_level,
            .levelCount = mip_count,
            .baseArrayLayer = desc.base_array_layer,
            .layerCount = layer_count,
        };

        auto view_ci = VkImageViewCreateInfo{
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .image = tex.handle,
            .viewType = view_type,
            .format = view_format,
            .components =
                {
                    .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .a = VK_COMPONENT_SWIZZLE_IDENTITY,
                },
            .subresourceRange = subresource_range,
        };

        auto* vk_view = VkImageView{VK_NULL_HANDLE};
        auto result = _dispatch_table.createImageView(&view_ci, nullptr, &vk_view);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto tex_view = texture_view{
            .handle = vk_view,
            .view_type = view_type,
            .format = view_format,
            .subresource_range = subresource_range,
        };

        auto slot_handle = _texture_views.insert(tex_view);
        return texture_view_handle{
            .handle = slot_handle,
        };
    }

    auto device::create_sampler(const sampler_desc& desc) -> expected<sampler_handle, resource_creation_error>
    {
        auto sampler_ci = VkSamplerCreateInfo{
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .magFilter = as_vulkan(desc.mag_filter),
            .minFilter = as_vulkan(desc.min_filter),
            .mipmapMode = as_vulkan(desc.mipmap_mode),
            .addressModeU = as_vulkan(desc.address_u),
            .addressModeV = as_vulkan(desc.address_v),
            .addressModeW = as_vulkan(desc.address_w),
            .mipLodBias = desc.mip_lod_bias,
            .anisotropyEnable = desc.max_anisotropy.has_value() ? VK_TRUE : VK_FALSE,
            .maxAnisotropy = desc.max_anisotropy.value_or(1.0F),
            .compareEnable = desc.compare_op.has_value() ? VK_TRUE : VK_FALSE,
            .compareOp = desc.compare_op.has_value() ? as_vulkan(*desc.compare_op) : VK_COMPARE_OP_NEVER,
            .minLod = desc.min_lod,
            .maxLod = desc.max_lod,
            .borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
            .unnormalizedCoordinates = VK_FALSE,
        };

        auto* vk_sampler = VkSampler{VK_NULL_HANDLE};
        auto result = _dispatch_table.createSampler(&sampler_ci, nullptr, &vk_sampler);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto samp = sampler{
            .handle = vk_sampler,
        };

        auto slot_handle = _samplers.insert(samp);

        if (!desc.name.empty())
        {
            set_object_name(reinterpret_cast<uint64_t>(vk_sampler), VK_OBJECT_TYPE_SAMPLER, desc.name);
        }

        return sampler_handle{
            .handle = slot_handle,
        };
    }

    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    auto device::create_graphics_pipeline(const graphics_pipeline_desc& desc)
        -> expected<graphics_pipeline_handle, pipeline_creation_error>
    {
        auto shader_modules = vector<VkShaderModule>{};
        shader_modules.reserve(desc.shader_modules.size());
        auto stages = vector<VkPipelineShaderStageCreateInfo>{};
        stages.reserve(desc.shader_modules.size());

        for (const auto& sm_desc : desc.shader_modules)
        {
            auto* const shader_mod = create_shader_module(_dispatch_table, sm_desc.ir_code);
            if (shader_mod == VK_NULL_HANDLE)
            {
                for (auto* mod : shader_modules)
                {
                    _dispatch_table.destroyShaderModule(mod, nullptr);
                }
                return unexpected(pipeline_creation_error::invalid_shader_module);
            }
            shader_modules.push_back(shader_mod);

            const auto* const entry_name = sm_desc.entry_point.empty() ? "main" : sm_desc.entry_point.data();
            stages.push_back(VkPipelineShaderStageCreateInfo{
                .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .stage = as_vulkan(sm_desc.stage),
                .module = shader_mod,
                .pName = entry_name,
                .pSpecializationInfo = nullptr,
            });
        }

        // Dynamic rendering color and depth/stencil format configuration
        auto color_formats = vector<VkFormat>{};
        color_formats.reserve(desc.color_attachment_formats.size());
        for (auto fmt : desc.color_attachment_formats)
        {
            color_formats.push_back(as_vulkan(fmt));
        }

        auto depth_format = VK_FORMAT_UNDEFINED;
        auto stencil_format = VK_FORMAT_UNDEFINED;
        if (desc.depth_stencil_attachment_format.has_value())
        {
            depth_format = as_vulkan(*desc.depth_stencil_attachment_format);
            const auto fmt = *desc.depth_stencil_attachment_format;
            if (fmt == data_format::depth24_unorm_stencil8 || fmt == data_format::depth32_float_stencil8)
            {
                stencil_format = depth_format;
            }
        }

        auto rendering_ci = VkPipelineRenderingCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .pNext = nullptr,
            .viewMask = 0,
            .colorAttachmentCount = static_cast<uint32_t>(color_formats.size()),
            .pColorAttachmentFormats = color_formats.data(),
            .depthAttachmentFormat = depth_format,
            .stencilAttachmentFormat = stencil_format,
        };

        // Programmable vertex pulling (empty vertex input state)
        auto vertex_input_ci = VkPipelineVertexInputStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .vertexBindingDescriptionCount = 0,
            .pVertexBindingDescriptions = nullptr,
            .vertexAttributeDescriptionCount = 0,
            .pVertexAttributeDescriptions = nullptr,
        };

        // Input assembly
        auto input_assembly_ci = VkPipelineInputAssemblyStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .topology = as_vulkan(desc.primitive_topology),
            .primitiveRestartEnable = VK_FALSE,
        };

        // Viewport state (dynamic viewport and scissor)
        auto viewport_state_ci = VkPipelineViewportStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .viewportCount = 1,
            .pViewports = nullptr,
            .scissorCount = 1,
            .pScissors = nullptr,
        };

        // Rasterization state
        auto rasterization_ci = VkPipelineRasterizationStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthClampEnable = VK_FALSE,
            .rasterizerDiscardEnable = VK_FALSE,
            .polygonMode = as_vulkan(desc.rasterization_state.polygon_mode),
            .cullMode = as_vulkan(desc.rasterization_state.cull_mode),
            .frontFace = as_vulkan(desc.rasterization_state.front_face),
            .depthBiasEnable = desc.rasterization_state.depth_bias.has_value() ? VK_TRUE : VK_FALSE,
            .depthBiasConstantFactor = desc.rasterization_state.depth_bias.has_value()
                                           ? desc.rasterization_state.depth_bias->constant_factor
                                           : 0.0F,
            .depthBiasClamp =
                desc.rasterization_state.depth_bias.has_value() ? desc.rasterization_state.depth_bias->clamp : 0.0F,
            .depthBiasSlopeFactor = desc.rasterization_state.depth_bias.has_value()
                                        ? desc.rasterization_state.depth_bias->slope_factor
                                        : 0.0F,
            .lineWidth = 1.0F,
        };

        // Multisample state
        auto multisample_ci = VkPipelineMultisampleStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            .sampleShadingEnable = VK_FALSE,
            .minSampleShading = 1.0F,
            .pSampleMask = nullptr,
            .alphaToCoverageEnable = VK_FALSE,
            .alphaToOneEnable = VK_FALSE,
        };

        // Depth Stencil State
        auto depth_stencil_ci = VkPipelineDepthStencilStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthTestEnable = desc.depth_stencil_state.depth_test_enable ? VK_TRUE : VK_FALSE,
            .depthWriteEnable = desc.depth_stencil_state.depth_write_enable ? VK_TRUE : VK_FALSE,
            .depthCompareOp = as_vulkan(desc.depth_stencil_state.depth_compare_op),
            .depthBoundsTestEnable = desc.depth_stencil_state.depth_bounds.has_value() ? VK_TRUE : VK_FALSE,
            .stencilTestEnable = desc.depth_stencil_state.stencil.has_value() ? VK_TRUE : VK_FALSE,
            .front =
                desc.depth_stencil_state.stencil.has_value()
                    ? VkStencilOpState{
                          .failOp = as_vulkan(desc.depth_stencil_state.stencil->front.fail_op),
                          .passOp = as_vulkan(desc.depth_stencil_state.stencil->front.pass_op),
                          .depthFailOp = as_vulkan(desc.depth_stencil_state.stencil->front.depth_fail_op),
                          .compareOp = as_vulkan(desc.depth_stencil_state.stencil->front.compare_op),
                          .compareMask = desc.depth_stencil_state.stencil->front.compare_mask,
                          .writeMask = desc.depth_stencil_state.stencil->front.write_mask,
                          .reference = desc.depth_stencil_state.stencil->front.reference,
                      }
                    : VkStencilOpState{},
            .back =
                desc.depth_stencil_state.stencil.has_value()
                    ? VkStencilOpState{
                          .failOp = as_vulkan(desc.depth_stencil_state.stencil->back.fail_op),
                          .passOp = as_vulkan(desc.depth_stencil_state.stencil->back.pass_op),
                          .depthFailOp = as_vulkan(desc.depth_stencil_state.stencil->back.depth_fail_op),
                          .compareOp = as_vulkan(desc.depth_stencil_state.stencil->back.compare_op),
                          .compareMask = desc.depth_stencil_state.stencil->back.compare_mask,
                          .writeMask = desc.depth_stencil_state.stencil->back.write_mask,
                          .reference = desc.depth_stencil_state.stencil->back.reference,
                      }
                    : VkStencilOpState{},
            .minDepthBounds =
                desc.depth_stencil_state.depth_bounds.has_value() ? desc.depth_stencil_state.depth_bounds->min_depth : 0.0F,
            .maxDepthBounds =
                desc.depth_stencil_state.depth_bounds.has_value() ? desc.depth_stencil_state.depth_bounds->max_depth : 1.0F,
        };

        // Blend State
        auto blend_attachments = vector<VkPipelineColorBlendAttachmentState>{};
        blend_attachments.reserve(desc.color_attachment_blend_states.size());
        for (const auto& blend : desc.color_attachment_blend_states)
        {
            blend_attachments.push_back(VkPipelineColorBlendAttachmentState{
                .blendEnable = blend.blend_enable ? VK_TRUE : VK_FALSE,
                .srcColorBlendFactor = as_vulkan(blend.src_color_blend_factor),
                .dstColorBlendFactor = as_vulkan(blend.dst_color_blend_factor),
                .colorBlendOp = VK_BLEND_OP_ADD,
                .srcAlphaBlendFactor = as_vulkan(blend.src_alpha_blend_factor),
                .dstAlphaBlendFactor = as_vulkan(blend.dst_alpha_blend_factor),
                .alphaBlendOp = VK_BLEND_OP_ADD,
                .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                                  VK_COLOR_COMPONENT_A_BIT,
            });
        }

        // Default blend state for color attachments without explicit blend states
        while (blend_attachments.size() < color_formats.size())
        {
            blend_attachments.push_back(VkPipelineColorBlendAttachmentState{
                .blendEnable = VK_FALSE,
                .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
                .dstColorBlendFactor = VK_BLEND_FACTOR_ZERO,
                .colorBlendOp = VK_BLEND_OP_ADD,
                .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
                .alphaBlendOp = VK_BLEND_OP_ADD,
                .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                                  VK_COLOR_COMPONENT_A_BIT,
            });
        }

        auto has_fragment_stage = false;
        for (const auto& stage : stages)
        {
            if (stage.stage == VK_SHADER_STAGE_FRAGMENT_BIT)
            {
                has_fragment_stage = true;
                break;
            }
        }

        auto color_blend_ci = VkPipelineColorBlendStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .logicOpEnable = VK_FALSE,
            .logicOp = VK_LOGIC_OP_COPY,
            .attachmentCount = static_cast<uint32_t>(blend_attachments.size()),
            .pAttachments = blend_attachments.data(),
            .blendConstants = {0.0F, 0.0F, 0.0F, 0.0F},
        };

        // Dynamic states
        auto dynamic_states = vector<VkDynamicState>{};
        dynamic_states.reserve(9);
        dynamic_states.push_back(VK_DYNAMIC_STATE_VIEWPORT);
        dynamic_states.push_back(VK_DYNAMIC_STATE_SCISSOR);
        dynamic_states.push_back(VK_DYNAMIC_STATE_LINE_WIDTH);
        dynamic_states.push_back(VK_DYNAMIC_STATE_DEPTH_BIAS);
        if (has_fragment_stage)
        {
            dynamic_states.push_back(VK_DYNAMIC_STATE_BLEND_CONSTANTS);
        }
        dynamic_states.push_back(VK_DYNAMIC_STATE_DEPTH_BOUNDS);
        dynamic_states.push_back(VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK);
        dynamic_states.push_back(VK_DYNAMIC_STATE_STENCIL_WRITE_MASK);
        dynamic_states.push_back(VK_DYNAMIC_STATE_STENCIL_REFERENCE);

        auto dynamic_state_ci = VkPipelineDynamicStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .dynamicStateCount = static_cast<uint32_t>(dynamic_states.size()),
            .pDynamicStates = dynamic_states.data(),
        };

        auto pipeline_ci = VkGraphicsPipelineCreateInfo{
            .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .pNext = &rendering_ci,
            .flags = VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
            .stageCount = static_cast<uint32_t>(stages.size()),
            .pStages = stages.data(),
            .pVertexInputState = &vertex_input_ci,
            .pInputAssemblyState = &input_assembly_ci,
            .pTessellationState = nullptr,
            .pViewportState = &viewport_state_ci,
            .pRasterizationState = &rasterization_ci,
            .pMultisampleState = &multisample_ci,
            .pDepthStencilState = &depth_stencil_ci,
            .pColorBlendState = has_fragment_stage ? &color_blend_ci : nullptr,
            .pDynamicState = &dynamic_state_ci,
            .layout = _default_pipeline_layout,
            .renderPass = VK_NULL_HANDLE,
            .subpass = 0,
            .basePipelineHandle = VK_NULL_HANDLE,
            .basePipelineIndex = -1,
        };

        auto* vk_pipeline = VkPipeline{VK_NULL_HANDLE};
        auto result = _dispatch_table.createGraphicsPipelines(VK_NULL_HANDLE, 1, &pipeline_ci, nullptr, &vk_pipeline);

        for (auto* mod : shader_modules)
        {
            _dispatch_table.destroyShaderModule(mod, nullptr);
        }

        if (result != VK_SUCCESS)
        {
            return unexpected(pipeline_creation_error::creation_failed);
        }

        auto slot_handle = _graphics_pipelines.insert(graphics_pipeline{
            .handle = vk_pipeline,
        });

        if (!desc.name.empty())
        {
            set_object_name(reinterpret_cast<uint64_t>(vk_pipeline), VK_OBJECT_TYPE_PIPELINE, desc.name);
        }

        return graphics_pipeline_handle{
            .handle = slot_handle,
        };
    }

    auto device::create_compute_pipeline(const compute_pipeline_desc& desc)
        -> expected<compute_pipeline_handle, pipeline_creation_error>
    {
        auto* shader_module = create_shader_module(_dispatch_table, desc.shader_module.ir_code);
        if (shader_module == VK_NULL_HANDLE)
        {
            return unexpected(pipeline_creation_error::invalid_shader_module);
        }

        const auto* const entry_point =
            desc.shader_module.entry_point.empty() ? "main" : desc.shader_module.entry_point.data();

        auto stage_ci = VkPipelineShaderStageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .stage = VK_SHADER_STAGE_COMPUTE_BIT,
            .module = shader_module,
            .pName = entry_point,
            .pSpecializationInfo = nullptr,
        };

        auto pipeline_ci = VkComputePipelineCreateInfo{
            .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
            .pNext = nullptr,
            .flags = VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
            .stage = stage_ci,
            .layout = _default_pipeline_layout,
            .basePipelineHandle = VK_NULL_HANDLE,
            .basePipelineIndex = -1,
        };

        auto* vk_pipeline = VkPipeline{VK_NULL_HANDLE};
        auto result = _dispatch_table.createComputePipelines(VK_NULL_HANDLE, 1, &pipeline_ci, nullptr, &vk_pipeline);

        _dispatch_table.destroyShaderModule(shader_module, nullptr);

        if (result != VK_SUCCESS)
        {
            return unexpected(pipeline_creation_error::creation_failed);
        }

        auto slot_handle = _compute_pipelines.insert(compute_pipeline{
            .handle = vk_pipeline,
        });

        if (!desc.name.empty())
        {
            set_object_name(reinterpret_cast<uint64_t>(vk_pipeline), VK_OBJECT_TYPE_PIPELINE, desc.name);
        }

        return compute_pipeline_handle{
            .handle = slot_handle,
        };
    }

    auto device::create_event() -> expected<event_handle, resource_creation_error>
    {
        auto event_ci = VkEventCreateInfo{
            .sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO,
            .pNext = nullptr,
            .flags = VK_EVENT_CREATE_DEVICE_ONLY_BIT,
        };

        auto* vk_event = VkEvent{VK_NULL_HANDLE};
        auto result = _dispatch_table.createEvent(&event_ci, nullptr, &vk_event);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto slot_handle = _events.insert(vk_event);
        return event_handle{
            .handle = slot_handle,
        };
    }

    auto device::create_timeline_semaphore() -> expected<semaphore_handle, resource_creation_error>
    {
        auto type_ci = VkSemaphoreTypeCreateInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
            .pNext = nullptr,
            .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
            .initialValue = 0,
        };

        auto sem_ci = VkSemaphoreCreateInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            .pNext = &type_ci,
            .flags = 0,
        };

        auto* vk_semaphore = VkSemaphore{VK_NULL_HANDLE};
        auto result = _dispatch_table.createSemaphore(&sem_ci, nullptr, &vk_semaphore);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto slot_handle = _semaphores.insert(vk_semaphore);
        return semaphore_handle{
            .handle = slot_handle,
        };
    }

    auto device::create_binary_semaphore() -> expected<semaphore_handle, resource_creation_error>
    {
        auto sem_ci = VkSemaphoreCreateInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
        };

        auto* vk_semaphore = VkSemaphore{VK_NULL_HANDLE};
        auto result = _dispatch_table.createSemaphore(&sem_ci, nullptr, &vk_semaphore);
        if (result != VK_SUCCESS)
        {
            return unexpected((result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
                                  ? resource_creation_error::out_of_memory
                                  : resource_creation_error::creation_failed);
        }

        auto slot_handle = _semaphores.insert(vk_semaphore);
        return semaphore_handle{
            .handle = slot_handle,
        };
    }

    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    auto device::create_query_pool(const query_pool_desc& desc) -> expected<query_pool_handle, query_error>
    {
        auto vk_flags = VkQueryPipelineStatisticFlags{0};
        auto vk_type = VK_QUERY_TYPE_TIMESTAMP;

        if (desc.type == query_type::timestamp)
        {
            vk_type = VK_QUERY_TYPE_TIMESTAMP;
        }
        else if (desc.type == query_type::pipeline_statistics)
        {
            vk_type = VK_QUERY_TYPE_PIPELINE_STATISTICS;
            if (desc.pipeline_statistics & pipeline_statistic_flags::input_assembly_vertices)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_VERTICES_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::input_assembly_primitives)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_PRIMITIVES_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::vertex_shader_invocations)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::geometry_shader_invocations)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_GEOMETRY_SHADER_INVOCATIONS_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::geometry_shader_primitives)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_GEOMETRY_SHADER_PRIMITIVES_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::clipping_input_primitives)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_CLIPPING_INVOCATIONS_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::clipping_output_primitives)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_CLIPPING_PRIMITIVES_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::fragment_shader_invocations)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::tessellation_control_shader_patches)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_TESSELLATION_CONTROL_SHADER_PATCHES_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::tessellation_evaluation_shader_invocations)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_TESSELLATION_EVALUATION_SHADER_INVOCATIONS_BIT;
            }
            if (desc.pipeline_statistics & pipeline_statistic_flags::compute_shader_invocations)
            {
                vk_flags |= VK_QUERY_PIPELINE_STATISTIC_COMPUTE_SHADER_INVOCATIONS_BIT;
            }
        }

        const auto pool_create_info = VkQueryPoolCreateInfo{
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .queryType = vk_type,
            .queryCount = desc.query_count,
            .pipelineStatistics = vk_flags,
        };

        auto* pool = VkQueryPool{VK_NULL_HANDLE};
        const auto result = _dispatch_table.createQueryPool(&pool_create_info, nullptr, &pool);
        if (result != VK_SUCCESS)
        {
            return unexpected(query_error::creation_failed);
        }

        if (!desc.name.empty())
        {
            set_object_name(reinterpret_cast<uint64_t>(pool), VK_OBJECT_TYPE_QUERY_POOL, desc.name);
        }

        const auto slot_handle = _query_pools.insert(query_pool{
            .handle = pool,
            .type = desc.type,
            .count = desc.query_count,
            .pipeline_statistics = desc.pipeline_statistics,
        });

        return query_pool_handle{
            .handle = slot_handle,
        };
    }

    auto device::destroy_buffer(buffer_handle buffer) -> void
    {
        auto buf_opt = get_buffer(buffer);
        if (buf_opt.has_value())
        {
            vmaDestroyBuffer(_allocator, buf_opt->handle, buf_opt->allocation);
            _buffers.erase(buffer.handle);
        }
    }

    auto device::destroy_texture(texture_handle texture) -> void
    {
        auto tex_opt = get_texture(texture);
        if (tex_opt.has_value())
        {
            if (tex_opt->allocation != VK_NULL_HANDLE)
            {
                vmaDestroyImage(_allocator, tex_opt->handle, tex_opt->allocation);
            }
            _textures.erase(texture.handle);
        }
    }

    auto device::destroy_texture_view(texture_view_handle view) -> void
    {
        auto view_opt = get_texture_view(view);
        if (view_opt.has_value())
        {
            _dispatch_table.destroyImageView(view_opt->handle, nullptr);
            _texture_views.erase(view.handle);
        }
    }

    auto device::destroy_sampler(sampler_handle sampler) -> void
    {
        auto samp_opt = get_sampler(sampler);
        if (samp_opt.has_value())
        {
            _dispatch_table.destroySampler(samp_opt->handle, nullptr);
            _samplers.erase(sampler.handle);
        }
    }

    auto device::destroy_graphics_pipeline(graphics_pipeline_handle pipeline) -> void
    {
        auto pipe_opt = get_graphics_pipeline(pipeline);
        if (pipe_opt.has_value())
        {
            _dispatch_table.destroyPipeline(pipe_opt->handle, nullptr);
            _graphics_pipelines.erase(pipeline.handle);
        }
    }

    auto device::destroy_compute_pipeline(compute_pipeline_handle pipeline) -> void
    {
        auto pipe_opt = get_compute_pipeline(pipeline);
        if (pipe_opt.has_value())
        {
            _dispatch_table.destroyPipeline(pipe_opt->handle, nullptr);
            _compute_pipelines.erase(pipeline.handle);
        }
    }

    auto device::destroy_event(event_handle event) -> void
    {
        auto* vk_event = get_event(event);
        if (vk_event != VK_NULL_HANDLE)
        {
            _dispatch_table.destroyEvent(vk_event, nullptr);
            _events.erase(event.handle);
        }
    }

    auto device::destroy_semaphore(semaphore_handle semaphore) -> void
    {
        auto* vk_sem = get_semaphore(semaphore);
        if (vk_sem != VK_NULL_HANDLE)
        {
            _dispatch_table.destroySemaphore(vk_sem, nullptr);
            _semaphores.erase(semaphore.handle);
        }
    }

    auto device::destroy_query_pool(query_pool_handle pool) -> void
    {
        const auto qp_opt = get_query_pool(pool);
        if (qp_opt.has_value())
        {
            if (qp_opt->handle != VK_NULL_HANDLE)
            {
                _dispatch_table.destroyQueryPool(qp_opt->handle, nullptr);
            }
            _query_pools.erase(pool.handle);
        }
    }

    auto device::get_query_pool_results(query_pool_handle pool, uint32_t first_query, uint32_t query_count,
                                        span<uint64_t> results, bool wait) -> expected<void, query_error>
    {
        const auto qp_opt = get_query_pool(pool);
        if (!qp_opt.has_value() || qp_opt->handle == VK_NULL_HANDLE)
        {
            return unexpected(query_error::invalid_pool);
        }
        if (query_count == 0)
        {
            return unexpected(query_error::invalid_query_range);
        }

        auto stats_count = uint32_t{1};
        if (qp_opt->type == query_type::pipeline_statistics)
        {
            stats_count =
                static_cast<uint32_t>(tempest::popcount(static_cast<uint32_t>(qp_opt->pipeline_statistics.value())));
            if (stats_count == 0)
            {
                stats_count = 1;
            }
        }

        const auto required_size = static_cast<size_t>(query_count) * stats_count;
        if (results.size() < required_size)
        {
            return unexpected(query_error::insufficient_buffer);
        }

        auto flags = VkQueryResultFlags{VK_QUERY_RESULT_64_BIT};
        if (wait)
        {
            flags |= VK_QUERY_RESULT_WAIT_BIT;
        }

        const auto stride = static_cast<VkDeviceSize>(stats_count * sizeof(uint64_t));
        const auto data_size = static_cast<size_t>(query_count) * stride;

        const auto result = _dispatch_table.getQueryPoolResults(qp_opt->handle, first_query, query_count, data_size,
                                                                results.data(), stride, flags);

        if (result == VK_NOT_READY)
        {
            return unexpected(query_error::not_ready);
        }
        if (result != VK_SUCCESS)
        {
            return unexpected(query_error::invalid_pool);
        }

        return {};
    }

    auto device::get_timestamp_period_ns() const noexcept -> float
    {
        return _calibrator.get_timestamp_period_ns();
    }

    auto device::get_calibrated_gpu_timestamp_offset_ns() const noexcept -> uint64_t
    {
        return _calibrator.get_calibrated_offset_ns();
    }

    auto device::convert_gpu_timestamp_to_cpu_ns(uint64_t gpu_ticks) const noexcept -> uint64_t
    {
        constexpr uint32_t calibration_interval_frames = 180;
        if (++_calibration_query_counter >= calibration_interval_frames)
        {
            _calibration_query_counter = 0;
            _calibrator.calibrate(_dispatch_table, _device.device);
        }
        return _calibrator.convert_gpu_timestamp_to_cpu_ns(gpu_ticks);
    }

    namespace
    {
        auto create_sampler_set_layout(const native_device& dev, const physical_device_info& phys,
                                       uint32_t implementation_max_samplers) -> VkDescriptorSetLayout
        {
            const auto max_samplers =
                tempest::max(phys.properties.limits.maxPerStageDescriptorSamplers, implementation_max_samplers);

            // Variable descriptor count for samplers
            auto sampler_binding_layout = VkDescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
                .descriptorCount = max_samplers,
                .stageFlags = VK_SHADER_STAGE_ALL,
                .pImmutableSamplers = nullptr,
            };

            auto binding_flags = VkDescriptorBindingFlags{VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT |
                                                          VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT};

            auto binding_flags_create_info = VkDescriptorSetLayoutBindingFlagsCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
                .pNext = nullptr,
                .bindingCount = 1,
                .pBindingFlags = &binding_flags,
            };

            auto sampler_set_layout = VkDescriptorSetLayoutCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                .pNext = &binding_flags_create_info,
                .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
                .bindingCount = 1,
                .pBindings = &sampler_binding_layout,
            };

            auto* layout = VkDescriptorSetLayout{VK_NULL_HANDLE};
            [[maybe_unused]] auto result =
                dev.dispatch.createDescriptorSetLayout(&sampler_set_layout, nullptr, &layout);
            TEMPEST_ASSERT(result == VK_SUCCESS);
            return layout;
        }

        auto create_sampled_image_set_layout(const native_device& dev, const physical_device_info& phys,
                                             uint32_t implementation_max_textures) -> VkDescriptorSetLayout
        {
            const auto max_textures =
                tempest::max(phys.properties.limits.maxPerStageDescriptorSampledImages, implementation_max_textures);

            // Variable descriptor count for images
            auto image_binding_layout = VkDescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                .descriptorCount = max_textures,
                .stageFlags = VK_SHADER_STAGE_ALL,
                .pImmutableSamplers = nullptr,
            };

            auto binding_flags = VkDescriptorBindingFlags{VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT |
                                                          VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT};

            auto binding_flags_create_info = VkDescriptorSetLayoutBindingFlagsCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
                .pNext = nullptr,
                .bindingCount = 1,
                .pBindingFlags = &binding_flags,
            };

            auto image_set_layout = VkDescriptorSetLayoutCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                .pNext = &binding_flags_create_info,
                .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
                .bindingCount = 1,
                .pBindings = &image_binding_layout,
            };

            auto* layout = VkDescriptorSetLayout{VK_NULL_HANDLE};
            [[maybe_unused]] auto result = dev.dispatch.createDescriptorSetLayout(&image_set_layout, nullptr, &layout);
            TEMPEST_ASSERT(result == VK_SUCCESS);
            return layout;
        }

        auto create_storage_image_set_layout(const native_device& dev, const physical_device_info& phys,
                                             uint32_t implementation_max_storage_images) -> VkDescriptorSetLayout
        {
            const auto max_storage_images = tempest::max(phys.properties.limits.maxPerStageDescriptorStorageImages,
                                                         implementation_max_storage_images);

            // Variable descriptor count for images
            auto image_binding_layout = VkDescriptorSetLayoutBinding{
                .binding = 0,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                .descriptorCount = max_storage_images,
                .stageFlags = VK_SHADER_STAGE_ALL,
                .pImmutableSamplers = nullptr,
            };

            auto binding_flags = VkDescriptorBindingFlags{VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT |
                                                          VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT};

            auto binding_flags_create_info = VkDescriptorSetLayoutBindingFlagsCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
                .pNext = nullptr,
                .bindingCount = 1,
                .pBindingFlags = &binding_flags,
            };

            auto image_set_layout = VkDescriptorSetLayoutCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                .pNext = &binding_flags_create_info,
                .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
                .bindingCount = 1,
                .pBindings = &image_binding_layout,
            };

            auto* layout = VkDescriptorSetLayout{VK_NULL_HANDLE};
            [[maybe_unused]] auto result = dev.dispatch.createDescriptorSetLayout(&image_set_layout, nullptr, &layout);
            TEMPEST_ASSERT(result == VK_SUCCESS);
            return layout;
        }

        auto create_default_pipeline_layout(const native_device& dev, VkDescriptorSetLayout sampler_set_layout,
                                            VkDescriptorSetLayout sampled_image_set_layout,
                                            VkDescriptorSetLayout storage_image_set_layout) -> VkPipelineLayout
        {
            auto set_layouts = array<VkDescriptorSetLayout, 3>{
                sampler_set_layout,
                sampled_image_set_layout,
                storage_image_set_layout,
            };

            constexpr uint32_t default_push_constant_size = 128;
            auto push_constant_range = VkPushConstantRange{
                .stageFlags = VK_SHADER_STAGE_ALL,
                .offset = 0,
                .size = default_push_constant_size,
            };

            auto pipeline_layout_create_info = VkPipelineLayoutCreateInfo{
                .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .setLayoutCount = static_cast<uint32_t>(set_layouts.size()),
                .pSetLayouts = set_layouts.data(),
                .pushConstantRangeCount = 1,
                .pPushConstantRanges = &push_constant_range,
            };

            auto* layout = VkPipelineLayout{VK_NULL_HANDLE};
            [[maybe_unused]] auto result =
                dev.dispatch.createPipelineLayout(&pipeline_layout_create_info, nullptr, &layout);
            TEMPEST_ASSERT(result == VK_SUCCESS);
            return layout;
        }
    } // namespace

    device::device(const native_instance& instance, const physical_device_info& physical_device,
                   const native_device& dev, const device_desc& desc)
        : _physical_device{tempest::move(physical_device)}, _device{tempest::move(dev)}, _desc{tempest::move(desc)},
          _instance_dispatch_table{instance.dispatch}, _dispatch_table{_device.dispatch},
          _storage_image_set_layout{
              create_storage_image_set_layout(_device, _physical_device, max_active_storage_images)},
          _sampled_image_set_layout{create_sampled_image_set_layout(_device, _physical_device, max_active_textures)},
          _sampler_set_layout{create_sampler_set_layout(_device, _physical_device, max_active_samplers)},
          _default_pipeline_layout{create_default_pipeline_layout(
              _device, _sampler_set_layout, _sampled_image_set_layout, _storage_image_set_layout)},
          _calibrator{_physical_device.properties.limits.timestampPeriod, _dispatch_table, _device.device}
    {
        auto vulkan_functions = VmaVulkanFunctions{
            .vkGetInstanceProcAddr = _instance_dispatch_table.fp_vkGetInstanceProcAddr,
            .vkGetDeviceProcAddr = _device.dispatch.fp_vkGetDeviceProcAddr,
        };

        auto allocator_create_info = VmaAllocatorCreateInfo{
            .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
            .physicalDevice = _physical_device.physical_device,
            .device = _device.device,
            .pVulkanFunctions = &vulkan_functions,
            .instance = _instance_dispatch_table.instance,
            .vulkanApiVersion = VK_API_VERSION_1_3,
        };

        [[maybe_unused]] auto vma_result = vmaCreateAllocator(&allocator_create_info, &_allocator);
        TEMPEST_ASSERT(vma_result == VK_SUCCESS);

        auto graphics_queue = _device.get_queue(queue_type::graphics);
        auto graphics_queue_index = _device.get_queue_index(queue_type::graphics);
        if (graphics_queue && graphics_queue_index)
        {
            auto& queue_mutex = get_or_create_queue_mutex(graphics_queue.value());
            _graphics_execution_port = make_unique<execution_port>(
                *this, graphics_queue_index.value(), queue_type::graphics, graphics_queue.value(), _dispatch_table,
                queue_mutex);
        }

        auto compute_queue = _device.get_queue(queue_type::compute);
        auto compute_queue_index = _device.get_queue_index(queue_type::compute);
        if (compute_queue && compute_queue_index)
        {
            auto& queue_mutex = get_or_create_queue_mutex(compute_queue.value());
            _async_compute_execution_port = make_unique<execution_port>(
                *this, compute_queue_index.value(), queue_type::compute, compute_queue.value(), _dispatch_table,
                queue_mutex);
        }

        auto transfer_queue = _device.get_queue(queue_type::transfer);
        auto transfer_queue_index = _device.get_queue_index(queue_type::transfer);
        if (transfer_queue && transfer_queue_index)
        {
            auto& queue_mutex = get_or_create_queue_mutex(transfer_queue.value());
            _async_transfer_execution_port = make_unique<execution_port>(
                *this, transfer_queue_index.value(), queue_type::transfer, transfer_queue.value(), _dispatch_table,
                queue_mutex);
        }

        if (!_calibrator.is_calibrated() && _graphics_execution_port)
        {
            const auto cal_pool_res = create_query_pool(query_pool_desc{
                .type = query_type::timestamp,
                .query_count = 1,
                .pipeline_statistics = pipeline_statistic_flags::none,
                .name = "Device Calibration Pool",
            });
            const auto cal_sem_res = create_timeline_semaphore();
            if (cal_pool_res.has_value() && cal_sem_res.has_value())
            {
                const auto cal_pool = *cal_pool_res;
                const auto cal_sem = *cal_sem_res;
                auto& cal_cmd = _graphics_execution_port->acquire_command_list(0, command_list_lifetime::transient);
                cal_cmd.begin();
                cal_cmd.reset_query_pool(cal_pool, 0, 1);
                cal_cmd.write_timestamp(cal_pool, 0, pipeline_stage::bottom_of_pipe);
                cal_cmd.end();

                const auto* cmd_ptr = &cal_cmd;
                const auto sync = device_sync_point{
                    .semaphore = cal_sem,
                    .value = 1,
                    .stages = pipeline_stage::bottom_of_pipe,
                };
                const auto submit_res = _graphics_execution_port->submit(span<const rhi::command_list*>{&cmd_ptr, 1}, {},
                                                                         span<const device_sync_point>{&sync, 1});
                if (submit_res.has_value())
                {
                    const auto cpu_submitted_ns = timeline_calibrator::query_cpu_timestamp_ns();
                    wait_for_sync(host_sync_point{.semaphore = cal_sem, .value = 1});
                    const auto cpu_completed_ns = timeline_calibrator::query_cpu_timestamp_ns();
                    auto gpu_ticks = uint64_t{0};
                    if (get_query_pool_results(cal_pool, 0, 1, span<uint64_t>{&gpu_ticks, 1}, true).has_value())
                    {
                        _calibrator.calibrate_fallback(cpu_submitted_ns, cpu_completed_ns, gpu_ticks);
                    }
                }
                destroy_semaphore(cal_sem);
                destroy_query_pool(cal_pool);
            }
            else
            {
                if (cal_sem_res.has_value())
                {
                    destroy_semaphore(*cal_sem_res);
                }
                if (cal_pool_res.has_value())
                {
                    destroy_query_pool(*cal_pool_res);
                }
            }
        }

        // Query descriptor buffer properties
        auto descriptor_buffer_properties = VkPhysicalDeviceDescriptorBufferPropertiesEXT{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_PROPERTIES_EXT,
            .pNext = nullptr,
        };
        auto device_properties2 = VkPhysicalDeviceProperties2{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
            .pNext = &descriptor_buffer_properties,
        };
        _instance_dispatch_table.getPhysicalDeviceProperties2(_physical_device.physical_device, &device_properties2);

        _sampler_descriptor_size = descriptor_buffer_properties.samplerDescriptorSize;
        _sampled_image_descriptor_size = descriptor_buffer_properties.sampledImageDescriptorSize;
        _storage_image_descriptor_size = descriptor_buffer_properties.storageImageDescriptorSize;
        _descriptor_buffer_offset_alignment = descriptor_buffer_properties.descriptorBufferOffsetAlignment;

        // Calculate buffer sizes
        auto sampler_buffer_size = max_active_samplers * _sampler_descriptor_size;
        auto sampled_images_size = max_active_textures * _sampled_image_descriptor_size;
        _storage_image_buffer_offset =
            ((sampled_images_size + _descriptor_buffer_offset_alignment - 1) / _descriptor_buffer_offset_alignment) *
            _descriptor_buffer_offset_alignment;
        auto resource_buffer_size =
            _storage_image_buffer_offset + (max_active_storage_images * _storage_image_descriptor_size);

        // Allocate Sampler Descriptor Buffer
        auto sampler_buf_ci = VkBufferCreateInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .size = sampler_buffer_size,
            .usage = VK_BUFFER_USAGE_SAMPLER_DESCRIPTOR_BUFFER_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        };
        auto sampler_alloc_ci = VmaAllocationCreateInfo{
            .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO,
        };
        auto sampler_alloc_info = VmaAllocationInfo{};
        [[maybe_unused]] auto s_res =
            vmaCreateBuffer(_allocator, &sampler_buf_ci, &sampler_alloc_ci, &_sampler_descriptor_buffer,
                            &_sampler_descriptor_allocation, &sampler_alloc_info);
        TEMPEST_ASSERT(s_res == VK_SUCCESS);
        _sampler_descriptor_buffer_ptr = static_cast<byte*>(sampler_alloc_info.pMappedData);
        tempest::memset(_sampler_descriptor_buffer_ptr, 0, sampler_buffer_size);

        auto sampler_bda_info = VkBufferDeviceAddressInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
            .pNext = nullptr,
            .buffer = _sampler_descriptor_buffer,
        };
        _sampler_descriptor_buffer_address = _dispatch_table.getBufferDeviceAddress(&sampler_bda_info);

        // Allocate Resource Descriptor Buffer
        auto resource_buf_ci = VkBufferCreateInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .size = resource_buffer_size,
            .usage = VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        };
        auto resource_alloc_ci = VmaAllocationCreateInfo{
            .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO,
        };
        auto resource_alloc_info = VmaAllocationInfo{};
        [[maybe_unused]] auto r_res =
            vmaCreateBuffer(_allocator, &resource_buf_ci, &resource_alloc_ci, &_resource_descriptor_buffer,
                            &_resource_descriptor_allocation, &resource_alloc_info);
        TEMPEST_ASSERT(r_res == VK_SUCCESS);
        _resource_descriptor_buffer_ptr = static_cast<byte*>(resource_alloc_info.pMappedData);
        tempest::memset(_resource_descriptor_buffer_ptr, 0, resource_buffer_size);

        auto resource_bda_info = VkBufferDeviceAddressInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
            .pNext = nullptr,
            .buffer = _resource_descriptor_buffer,
        };
        _resource_descriptor_buffer_address = _dispatch_table.getBufferDeviceAddress(&resource_bda_info);

        // Initialize slot tracking and free lists
        _sampler_slots.resize(max_active_samplers);
        _sampler_free_list.reserve(max_active_samplers);
        for (auto index = max_active_samplers; index > 0; --index)
        {
            _sampler_free_list.push_back(index - 1);
        }

        _sampled_image_slots.resize(max_active_textures);
        _sampled_image_free_list.reserve(max_active_textures);
        for (auto index = max_active_textures; index > 0; --index)
        {
            _sampled_image_free_list.push_back(index - 1);
        }

        _storage_image_slots.resize(max_active_storage_images);
        _storage_image_free_list.reserve(max_active_storage_images);
        for (auto index = max_active_storage_images; index > 0; --index)
        {
            _storage_image_free_list.push_back(index - 1);
        }

        set_object_name(reinterpret_cast<uint64_t>(_sampler_descriptor_buffer), VK_OBJECT_TYPE_BUFFER,
                        "Sampler Descriptor Buffer");
        set_object_name(reinterpret_cast<uint64_t>(_resource_descriptor_buffer), VK_OBJECT_TYPE_BUFFER,
                        "Resource Descriptor Buffer");
        set_object_name(reinterpret_cast<uint64_t>(_default_pipeline_layout), VK_OBJECT_TYPE_PIPELINE_LAYOUT,
                        "Default Pipeline Layout");
        set_object_name(reinterpret_cast<uint64_t>(_storage_image_set_layout), VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT,
                        "Storage Image Set Layout");
        set_object_name(reinterpret_cast<uint64_t>(_sampled_image_set_layout), VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT,
                        "Sampled Image Set Layout");
        set_object_name(reinterpret_cast<uint64_t>(_sampler_set_layout), VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT,
                        "Sampler Set Layout");
    }

    auto device::get_or_create_queue_mutex(VkQueue queue) -> mutex&
    {
        for (auto& ctx : _queue_mutexes)
        {
            if (ctx.queue == queue)
            {
                return *ctx.submit_mutex;
            }
        }
        _queue_mutexes.push_back(queue_sync_context{
            .queue = queue,
            .submit_mutex = make_unique<mutex>(),
        });
        return *_queue_mutexes.back().submit_mutex;
    }

    auto device::_recycle_descriptor_slot(descriptor_type type, uint32_t index) -> void
    {
        switch (type)
        {
        case descriptor_type::sampler:
            TEMPEST_ASSERT(_sampler_slots[index].status == descriptor_slot_status::retiring);
            _sampler_slots[index].status = descriptor_slot_status::free;
            ++_sampler_slots[index].generation;
            _sampler_free_list.push_back(index);
            tempest::memset(_sampler_descriptor_buffer_ptr + (index * _sampler_descriptor_size), 0,
                            _sampler_descriptor_size);
            break;
        case descriptor_type::sampled_image:
            TEMPEST_ASSERT(_sampled_image_slots[index].status == descriptor_slot_status::retiring);
            _sampled_image_slots[index].status = descriptor_slot_status::free;
            ++_sampled_image_slots[index].generation;
            _sampled_image_free_list.push_back(index);
            tempest::memset(_resource_descriptor_buffer_ptr + (index * _sampled_image_descriptor_size), 0,
                            _sampled_image_descriptor_size);
            break;
        case descriptor_type::storage_image:
            TEMPEST_ASSERT(_storage_image_slots[index].status == descriptor_slot_status::retiring);
            _storage_image_slots[index].status = descriptor_slot_status::free;
            ++_storage_image_slots[index].generation;
            _storage_image_free_list.push_back(index);
            tempest::memset(_resource_descriptor_buffer_ptr + _storage_image_buffer_offset +
                                (index * _storage_image_descriptor_size),
                            0, _storage_image_descriptor_size);
            break;
        }
    }

    auto device::process_deferred_descriptor_retirements(bool force_flush) -> void
    {
        for (auto* iter = _retired_descriptors.begin(); iter != _retired_descriptors.end();)
        {
            auto can_recycle = false;
            if (force_flush)
            {
                can_recycle = true;
            }
            else if (iter->frames_remaining == 0)
            {
                auto all_completed = true;
                for (const auto& sync_info : iter->required_sync_points)
                {
                    if (sync_info.semaphore.handle != 0 && sync_info.snapshot_value > 0)
                    {
                        const auto gpu_value = get_semaphore_value(sync_info.semaphore);
                        if (sync_info.port != nullptr)
                        {
                            const auto current_port_value = sync_info.port->get_current_timeline_value();
                            if (current_port_value > sync_info.snapshot_value)
                            {
                                if (gpu_value < (sync_info.snapshot_value + 1))
                                {
                                    all_completed = false;
                                    break;
                                }
                                continue;
                            }
                        }

                        if (gpu_value < sync_info.snapshot_value)
                        {
                            all_completed = false;
                            break;
                        }
                    }
                }
                can_recycle = all_completed;
            }

            if (can_recycle)
            {
                _recycle_descriptor_slot(iter->type, iter->index);
                iter = _retired_descriptors.erase(iter);
            }
            else
            {
                ++iter;
            }
        }
    }

    auto device::allocate_descriptor(descriptor_type type)
        -> expected<descriptor_handle, descriptor_allocation_error>
    {
        process_deferred_descriptor_retirements(/*force_flush=*/false);

        switch (type)
        {
        case descriptor_type::sampler: {
            if (_sampler_free_list.empty())
            {
                return unexpected(descriptor_allocation_error::pool_exhausted);
            }
            const auto index = _sampler_free_list.back();
            _sampler_free_list.pop_back();
            TEMPEST_ASSERT(_sampler_slots[index].status == descriptor_slot_status::free);
            _sampler_slots[index].status = descriptor_slot_status::allocated;
            return descriptor_handle{.index = index, .generation = _sampler_slots[index].generation};
        }
        case descriptor_type::sampled_image: {
            if (_sampled_image_free_list.empty())
            {
                return unexpected(descriptor_allocation_error::pool_exhausted);
            }
            const auto index = _sampled_image_free_list.back();
            _sampled_image_free_list.pop_back();
            TEMPEST_ASSERT(_sampled_image_slots[index].status == descriptor_slot_status::free);
            _sampled_image_slots[index].status = descriptor_slot_status::allocated;
            return descriptor_handle{.index = index, .generation = _sampled_image_slots[index].generation};
        }
        case descriptor_type::storage_image: {
            if (_storage_image_free_list.empty())
            {
                return unexpected(descriptor_allocation_error::pool_exhausted);
            }
            const auto index = _storage_image_free_list.back();
            _storage_image_free_list.pop_back();
            TEMPEST_ASSERT(_storage_image_slots[index].status == descriptor_slot_status::free);
            _storage_image_slots[index].status = descriptor_slot_status::allocated;
            return descriptor_handle{.index = index, .generation = _storage_image_slots[index].generation};
        }
        }
        return unexpected(descriptor_allocation_error::invalid_type);
    }

    auto device::free_descriptor(descriptor_type type, descriptor_handle descriptor) -> void
    {
        switch (type)
        {
        case descriptor_type::sampler:
            if (descriptor.index >= _sampler_slots.size() ||
                _sampler_slots[descriptor.index].status != descriptor_slot_status::allocated ||
                _sampler_slots[descriptor.index].generation != descriptor.generation)
            {
                return;
            }
            _sampler_slots[descriptor.index].status = descriptor_slot_status::retiring;
            break;
        case descriptor_type::sampled_image:
            if (descriptor.index >= _sampled_image_slots.size() ||
                _sampled_image_slots[descriptor.index].status != descriptor_slot_status::allocated ||
                _sampled_image_slots[descriptor.index].generation != descriptor.generation)
            {
                return;
            }
            _sampled_image_slots[descriptor.index].status = descriptor_slot_status::retiring;
            break;
        case descriptor_type::storage_image:
            if (descriptor.index >= _storage_image_slots.size() ||
                _storage_image_slots[descriptor.index].status != descriptor_slot_status::allocated ||
                _storage_image_slots[descriptor.index].generation != descriptor.generation)
            {
                return;
            }
            _storage_image_slots[descriptor.index].status = descriptor_slot_status::retiring;
            break;
        }

        auto sync_points = inplace_vector<retired_descriptor_sync, 3>{};
        if (_graphics_execution_port != nullptr)
        {
            const auto sync_point = _graphics_execution_port->get_timeline_sync_point();
            if (sync_point.semaphore.handle != 0 && sync_point.value > 0)
            {
                sync_points.push_back(retired_descriptor_sync{
                    .semaphore = sync_point.semaphore,
                    .snapshot_value = sync_point.value,
                    .port = _graphics_execution_port.get(),
                });
            }
        }
        if (_async_compute_execution_port != nullptr)
        {
            const auto sync_point = _async_compute_execution_port->get_timeline_sync_point();
            if (sync_point.semaphore.handle != 0 && sync_point.value > 0)
            {
                sync_points.push_back(retired_descriptor_sync{
                    .semaphore = sync_point.semaphore,
                    .snapshot_value = sync_point.value,
                    .port = _async_compute_execution_port.get(),
                });
            }
        }
        if (_async_transfer_execution_port != nullptr)
        {
            const auto sync_point = _async_transfer_execution_port->get_timeline_sync_point();
            if (sync_point.semaphore.handle != 0 && sync_point.value > 0)
            {
                sync_points.push_back(retired_descriptor_sync{
                    .semaphore = sync_point.semaphore,
                    .snapshot_value = sync_point.value,
                    .port = _async_transfer_execution_port.get(),
                });
            }
        }

        if (sync_points.empty())
        {
            _recycle_descriptor_slot(type, descriptor.index);
            return;
        }

        _retired_descriptors.push_back(retired_descriptor_entry{
            .type = type,
            .index = descriptor.index,
            .generation = descriptor.generation,
            .required_sync_points = tempest::move(sync_points),
            .frames_remaining = _frames_in_flight,
        });
    }

    auto device::write_sampler_descriptor(descriptor_handle slot, sampler_handle sampler) -> void
    {
        auto samp_opt = get_sampler(sampler);
        if (!samp_opt.has_value() || slot.index >= max_active_samplers)
        {
            return;
        }

        if (_sampler_slots[slot.index].status != descriptor_slot_status::allocated ||
            _sampler_slots[slot.index].generation != slot.generation)
        {
            return;
        }

        auto get_info = VkDescriptorGetInfoEXT{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_GET_INFO_EXT,
            .pNext = nullptr,
            .type = VK_DESCRIPTOR_TYPE_SAMPLER,
            .data =
                {
                    .pSampler = &samp_opt->handle,
                },
        };

        auto* dest_ptr = _sampler_descriptor_buffer_ptr + (slot.index * _sampler_descriptor_size);
        _dispatch_table.getDescriptorEXT(&get_info, _sampler_descriptor_size, dest_ptr);
    }

    auto device::write_sampled_image_descriptor(descriptor_handle slot, texture_view_handle view, image_layout layout)
        -> void
    {
        auto view_opt = get_texture_view(view);
        if (!view_opt.has_value() || slot.index >= max_active_textures)
        {
            return;
        }

        if (_sampled_image_slots[slot.index].status != descriptor_slot_status::allocated ||
            _sampled_image_slots[slot.index].generation != slot.generation)
        {
            return;
        }

        auto image_info = VkDescriptorImageInfo{
            .sampler = VK_NULL_HANDLE,
            .imageView = view_opt->handle,
            .imageLayout = as_vulkan(layout),
        };

        auto get_info = VkDescriptorGetInfoEXT{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_GET_INFO_EXT,
            .pNext = nullptr,
            .type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
            .data =
                {
                    .pSampledImage = &image_info,
                },
        };

        auto* dest_ptr = _resource_descriptor_buffer_ptr + (slot.index * _sampled_image_descriptor_size);
        _dispatch_table.getDescriptorEXT(&get_info, _sampled_image_descriptor_size, dest_ptr);
    }

    auto device::write_storage_image_descriptor(descriptor_handle slot, texture_view_handle view, image_layout layout)
        -> void
    {
        auto view_opt = get_texture_view(view);
        if (!view_opt.has_value() || slot.index >= max_active_storage_images)
        {
            return;
        }

        if (_storage_image_slots[slot.index].status != descriptor_slot_status::allocated ||
            _storage_image_slots[slot.index].generation != slot.generation)
        {
            return;
        }

        auto image_info = VkDescriptorImageInfo{
            .sampler = VK_NULL_HANDLE,
            .imageView = view_opt->handle,
            .imageLayout = as_vulkan(layout),
        };

        auto get_info = VkDescriptorGetInfoEXT{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_GET_INFO_EXT,
            .pNext = nullptr,
            .type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
            .data =
                {
                    .pStorageImage = &image_info,
                },
        };

        auto* dest_ptr = _resource_descriptor_buffer_ptr + _storage_image_buffer_offset +
                         (slot.index * _storage_image_descriptor_size);
        _dispatch_table.getDescriptorEXT(&get_info, _storage_image_descriptor_size, dest_ptr);
    }

    auto device::is_descriptor_memory_zeroed(descriptor_type type, uint32_t index) const -> bool
    {
        const byte* ptr = nullptr;
        auto size = size_t{0};
        switch (type)
        {
        case descriptor_type::sampler:
            if (index >= max_active_samplers)
            {
                return true;
            }
            ptr = _sampler_descriptor_buffer_ptr + (index * _sampler_descriptor_size);
            size = _sampler_descriptor_size;
            break;
        case descriptor_type::sampled_image:
            if (index >= max_active_textures)
            {
                return true;
            }
            ptr = _resource_descriptor_buffer_ptr + (index * _sampled_image_descriptor_size);
            size = _sampled_image_descriptor_size;
            break;
        case descriptor_type::storage_image:
            if (index >= max_active_storage_images)
            {
                return true;
            }
            ptr = _resource_descriptor_buffer_ptr + _storage_image_buffer_offset +
                  (index * _storage_image_descriptor_size);
            size = _storage_image_descriptor_size;
            break;
        }

        if (ptr == nullptr || size == 0)
        {
            return true;
        }

        for (auto byte_index = size_t{0}; byte_index < size; ++byte_index)
        {
            if (ptr[byte_index] != byte{0})
            {
                return false;
            }
        }
        return true;
    }

    auto device::set_object_name([[maybe_unused]] uint64_t object_handle, [[maybe_unused]] VkObjectType object_type,
                                 [[maybe_unused]] cstring_view name) const -> void
    {
#ifdef TEMPEST_ENABLE_DEBUG_MARKERS
        if (_dispatch_table.fp_vkSetDebugUtilsObjectNameEXT == nullptr || name.empty() || object_handle == 0)
        {
            return;
        }

        const auto name_info = VkDebugUtilsObjectNameInfoEXT{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
            .pNext = nullptr,
            .objectType = object_type,
            .objectHandle = object_handle,
            .pObjectName = name.data(),
        };

        _dispatch_table.setDebugUtilsObjectNameEXT(&name_info);
#endif
    }

    auto device::set_debug_name(buffer_handle handle, cstring_view name) -> void
    {
        const auto buf = get_buffer(handle);
        if (buf.has_value())
        {
            set_object_name(reinterpret_cast<uint64_t>(buf->handle), VK_OBJECT_TYPE_BUFFER, name);
        }
    }

    auto device::set_debug_name(texture_handle handle, cstring_view name) -> void
    {
        const auto tex = get_texture(handle);
        if (tex.has_value())
        {
            set_object_name(reinterpret_cast<uint64_t>(tex->handle), VK_OBJECT_TYPE_IMAGE, name);
        }
    }

    auto device::set_debug_name(texture_view_handle handle, cstring_view name) -> void
    {
        const auto view = get_texture_view(handle);
        if (view.has_value())
        {
            set_object_name(reinterpret_cast<uint64_t>(view->handle), VK_OBJECT_TYPE_IMAGE_VIEW, name);
        }
    }

    auto device::set_debug_name(sampler_handle handle, cstring_view name) -> void
    {
        const auto samp = get_sampler(handle);
        if (samp.has_value())
        {
            set_object_name(reinterpret_cast<uint64_t>(samp->handle), VK_OBJECT_TYPE_SAMPLER, name);
        }
    }

    auto device::set_debug_name(graphics_pipeline_handle handle, cstring_view name) -> void
    {
        const auto pipe = get_graphics_pipeline(handle);
        if (pipe.has_value())
        {
            set_object_name(reinterpret_cast<uint64_t>(pipe->handle), VK_OBJECT_TYPE_PIPELINE, name);
        }
    }

    auto device::set_debug_name(compute_pipeline_handle handle, cstring_view name) -> void
    {
        const auto pipe = get_compute_pipeline(handle);
        if (pipe.has_value())
        {
            set_object_name(reinterpret_cast<uint64_t>(pipe->handle), VK_OBJECT_TYPE_PIPELINE, name);
        }
    }

    auto device::set_debug_name(event_handle handle, cstring_view name) -> void
    {
        auto* const evt = get_event(handle);
        if (evt != VK_NULL_HANDLE)
        {
            set_object_name(reinterpret_cast<uint64_t>(evt), VK_OBJECT_TYPE_EVENT, name);
        }
    }

    auto device::set_debug_name(semaphore_handle handle, cstring_view name) -> void
    {
        auto* const sem = get_semaphore(handle);
        if (sem != VK_NULL_HANDLE)
        {
            set_object_name(reinterpret_cast<uint64_t>(sem), VK_OBJECT_TYPE_SEMAPHORE, name);
        }
    }

    auto device::set_debug_name(query_pool_handle handle, cstring_view name) -> void
    {
        const auto query_pool_opt = get_query_pool(handle);
        if (query_pool_opt.has_value() && query_pool_opt->handle != VK_NULL_HANDLE)
        {
            set_object_name(reinterpret_cast<uint64_t>(query_pool_opt->handle), VK_OBJECT_TYPE_QUERY_POOL, name);
        }
    }
} // namespace tempest::rhi::vk