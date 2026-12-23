#ifndef tempest_rhi_api_rhi_hpp
#define tempest_rhi_api_rhi_hpp

#include <tempest/array.hpp>
#include <tempest/bit.hpp>
#include <tempest/cstring_view.hpp>
#include <tempest/enum.hpp>
#include <tempest/expected.hpp>
#include <tempest/guid.hpp>
#include <tempest/int.hpp>
#include <tempest/optional.hpp>
#include <tempest/span.hpp>
#include <tempest/string.hpp>
#include <tempest/vector.hpp>

namespace tempest
{
    class logger;
}

namespace tempest::rhi
{
    class context;
    class device;
    class execution_port;
    class command_list;
    class render_surface;

    /// \brief A handle to a semaphore object. Semaphores are used for synchronization between command lists and
    /// execution ports.
    struct semaphore_handle
    {
        /// \brief The handle to the semaphore object. This handle is unique to the device that created it and should
        /// not be used with other devices.
        uint64_t handle;

        [[nodiscard]] constexpr auto operator==(const semaphore_handle&) const noexcept -> bool = default;
    };

    /// \brief A handle to an event object. Events are used for synchronization between commands on the same execution
    /// port. Using events across execution ports is undefined behavior.
    struct event_handle
    {
        /// \brief The handle to the event object. This handle is unique to the device that created it and should not be
        /// used with other devices.
        uint64_t handle;
    };

    /// \brief A handle to a buffer object. Buffers are used for storing data on the GPU, such as vertex data, index
    /// data, uniform data, and shader storage data.
    struct buffer_handle
    {
        /// \brief The handle to the buffer object. This handle is unique to the device that created it and should not
        /// be used with other devices.
        uint64_t handle;

        /// \brief The GPU address of the buffer object. This address can be used for shader access to the buffer, such
        /// as for shader storage buffers or uniform buffers. This address is only valid for the device that created the
        /// buffer and should not be used with other devices.
        uint64_t gpu_address;

        /// \brief The CPU address of the buffer object. This address can be used for CPU access to the buffer, such as
        /// for uploading data to the buffer or reading data from the buffer. This address is only valid for the device
        /// that created the buffer and should not be used with other devices.
        void* cpu_address;
    };

    /// \brief A handle to a texture object. Textures are used for storing image data on the GPU, such as render
    /// targets, textures for sampling, or general purpose storage images.
    struct texture_handle
    {
        /// \brief The handle to the texture object. This handle is unique to the device that created it and should not
        /// be used with other devices.
        uint64_t handle;
    };

    /// \brief A handle to a texture view object. Texture views are used for accessing a subset of a texture's data.
    /// They can be used to view all or part of a texture's mip levels, array layers, or format. Texture views are used
    /// for sampling textures in shaders, as well as for rendering to textures. They can also be used as views to
    /// general purpose storage images.
    struct texture_view_handle
    {
        /// \brief The handle to the texture view object. This handle is unique to the device that created it and should
        /// not be used with other devices.
        uint64_t handle;
    };

    /// \brief A handle to a texture view in the global descriptor heap.
    /// \note This handle is specific to the global descriptor heap that it is associated with. The same texture view
    /// can be associated with multiple global descriptor heaps, and each heap will have its own unique descriptor for
    /// the same texture view.
    struct texture_view_descriptor
    {
        /// \brief The index of the texture view in the global descriptor heap. This index is used for accessing the
        /// texture on the global texture view heap.
        uint32_t heap_index;

        /// \brief The generation of the slot in the global descriptor heap. This generation is used for validating that
        /// the texture view is still valid and has not been destroyed or replaced with a new texture view.
        uint32_t heap_generation;
    };

    /// \brief A handle to a sampler object. Samplers are used for sampling textures in shaders, and are used for
    /// filtering, addressing, and mipmapping of textures. Samplers are used in conjunction with texture views to sample
    /// textures in shaders.
    struct sampler_handle
    {
        /// \brief The handle to the sampler object. This handle is unique to the device that created it and should not
        /// be used with other devices.
        uint64_t handle;
    };

    /// \brief A handle to a query pool object.
    struct query_pool_handle
    {
        /// \brief The handle to the query pool object. This handle is unique to the device that created it and should
        /// not be used with other devices.
        uint64_t handle;
    };

    /// \brief A handle to a sampler in the global descriptor heap.
    struct sampler_descriptor
    {
        /// \brief The index of the sampler in the global descriptor heap. This index is used for accessing the sampler
        /// on the global sampler heap.
        uint32_t heap_index;

        /// \brief The generation of the slot in the global descriptor heap. This generation is used for validating that
        /// the sampler is still valid and has not been destroyed or replaced with a new sampler.
        uint32_t heap_generation;
    };

    enum class descriptor_type : uint8_t
    {
        sampler,
        sampled_image,
        storage_image,
    };

    struct descriptor_handle
    {
        uint32_t index = ~0U;
        uint32_t generation = 0;
    };

    struct debug_label
    {
        cstring_view name;
        array<float, 4> color = {0.0F, 0.0F, 0.0F, 0.0F};
    };

    /// \brief A handle to the window system integration (WSI) handle for a window or display. This handle is used for
    /// creating render surfaces that are associated with that window or display. The WSI handle is platform specific
    /// and is used for creating render surfaces that are compatible with the window system.
    struct native_wsi_handle
    {
        void* display;
        void* window;
    };

    enum class present_mode : uint8_t
    {
        vsync,
        immediate,
        mailbox,
    };

    enum class render_surface_format : uint8_t
    {
        unknown,
        rgba8_unorm,
        rgba8_srgb,
        bgra8_unorm,
        bgra8_srgb,
    };

    enum class memory_usage : int8_t
    {
        device_only,
        upload,
        readback,
    };

    enum class data_format : uint8_t
    {
        unknown,
        // 1 channel formats
        r8_unorm,
        r16_float,
        r32_float,
        // 2 channel formats
        rg8_unorm,
        rg16_float,
        rg32_float,
        // 4 channel formats
        rgba8_unorm,
        rgba8_srgb,
        bgra8_unorm,
        bgra8_srgb,
        rgba16_float,
        rgba32_float,
        // depth stencil formats
        depth16_unorm,
        depth24_unorm_stencil8,
        depth32_float,
        depth32_float_stencil8,
    };

    constexpr auto to_data_format(render_surface_format format) noexcept -> data_format
    {
        switch (format)
        {
        case render_surface_format::rgba8_unorm:
            return data_format::rgba8_unorm;
        case render_surface_format::rgba8_srgb:
            return data_format::rgba8_srgb;
        case render_surface_format::bgra8_unorm:
            return data_format::bgra8_unorm;
        case render_surface_format::bgra8_srgb:
            return data_format::bgra8_srgb;
        default:
            return data_format::unknown;
        }
    }

    constexpr auto is_depth_format(data_format format) noexcept -> bool
    {
        return format == data_format::depth16_unorm || format == data_format::depth24_unorm_stencil8 ||
               format == data_format::depth32_float || format == data_format::depth32_float_stencil8;
    }

    constexpr auto is_depth_stencil_format(data_format format) noexcept -> bool
    {
        return format == data_format::depth24_unorm_stencil8 || format == data_format::depth32_float_stencil8;
    }

    enum class buffer_usage : uint8_t
    {
        none = 0,
        transfer_src = 1 << 0,
        transfer_dst = 1 << 1,
        uniform_buffer = 1 << 2,
        storage_buffer = 1 << 3,
        index_buffer = 1 << 4,
        vertex_buffer = 1 << 5,
        indirect_buffer = 1 << 6,
        device_address = 1 << 7,
    };

    enum class texture_usage : uint8_t
    {
        none = 0,
        transfer_src = 1 << 0,
        transfer_dst = 1 << 1,
        sampled = 1 << 2,
        storage = 1 << 3,
        color_attachment = 1 << 4,
        depth_stencil_attachment = 1 << 5,
    };

    struct buffer_desc
    {
        uint64_t size;
        memory_usage memory_usage = memory_usage::device_only;
        enum_mask<buffer_usage> usage = buffer_usage::storage_buffer | buffer_usage::device_address;
        cstring_view name;
    };

    struct texture_desc
    {
        uint32_t width;
        uint32_t height;
        uint32_t depth = 1;
        uint32_t mip_levels = 1;
        uint32_t array_layers = 1;
        data_format format;
        memory_usage memory_usage = memory_usage::device_only;
        enum_mask<texture_usage> usage = texture_usage::sampled;
        cstring_view name;
    };

    enum class texture_aspect : uint8_t
    {
        all = 0,
        color = 1,
        depth = 2,
        stencil = 3,
    };

    struct texture_view_desc
    {
        optional<data_format> override_format = nullopt;
        uint32_t base_mip_level = 0;
        uint32_t mip_level_count = ~0U;
        uint32_t base_array_layer = 0;
        uint32_t array_layer_count = ~0U;
        texture_aspect aspect = texture_aspect::all;
    };

    enum class filter_mode : uint8_t
    {
        nearest,
        linear,
    };

    enum class address_mode : uint8_t
    {
        repeat,
        mirrored_repeat,
        clamp_to_edge,
        clamp_to_border,
    };

    enum class mipmap_mode : uint8_t
    {
        nearest,
        linear,
    };

    enum class compare_op : uint8_t
    {
        never,
        less,
        equal,
        less_or_equal,
        greater,
        not_equal,
        greater_or_equal,
        always,
    };

    struct sampler_desc
    {
        filter_mode min_filter;
        filter_mode mag_filter;
        mipmap_mode mipmap_mode;
        address_mode address_u;
        address_mode address_v;
        address_mode address_w;
        float mip_lod_bias = 0.0F;
        float min_lod = 0.0F;
        float max_lod = 1000.0F; // NOLINT(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers) -- Arbitrary
                                 // large value to allow all mip levels by default.
        optional<float> max_anisotropy = nullopt;
        optional<compare_op> compare_op = nullopt;
        cstring_view name;
    };

    enum class query_type : uint8_t
    {
        timestamp,
        pipeline_statistics,
    };

    enum class pipeline_statistic_flags : uint16_t
    {
        none = 0x00,
        input_assembly_vertices = 0x01,
        input_assembly_primitives = 0x02,
        vertex_shader_invocations = 0x04,
        geometry_shader_invocations = 0x08,
        geometry_shader_primitives = 0x10,
        clipping_input_primitives = 0x20,
        clipping_output_primitives = 0x40,
        fragment_shader_invocations = 0x80,
        tessellation_control_shader_patches = 0x100,
        tessellation_evaluation_shader_invocations = 0x200,
        compute_shader_invocations = 0x400,
    };

    struct query_pool_desc
    {
        query_type type{query_type::timestamp};
        uint32_t query_count{0};
        enum_mask<pipeline_statistic_flags> pipeline_statistics{pipeline_statistic_flags::none};
        cstring_view name;
    };

    enum class pipeline_stage : uint32_t
    {
        top_of_pipe = 1 << 0,
        copy = 1 << 1,
        blit = 1 << 2,
        resolve = 1 << 3,
        clear = 1 << 4,
        all_transfer = copy | blit | resolve | clear,
        indirect_commands = 1 << 5,
        index_input = 1 << 6,
        vertex = 1 << 7,
        tessellation_control = 1 << 8,
        tessellation_evaluation = 1 << 9,
        geometry = 1 << 10,
        fragment = 1 << 11,
        early_fragment_tests = 1 << 12,
        late_fragment_tests = 1 << 13,
        attachment_output = 1 << 14,
        all_graphics = indirect_commands | index_input | vertex | tessellation_control | tessellation_evaluation |
                       geometry | fragment | early_fragment_tests | late_fragment_tests | attachment_output,
        compute = 1 << 15,
        build_acceleration_structure = 1 << 16,
        copy_acceleration_structure = 1 << 17,
        ray_tracing = 1 << 18,
        all_compute = compute | build_acceleration_structure | copy_acceleration_structure | ray_tracing,
        bottom_of_pipe = 1 << 19,
    };

    enum class resource_access : uint8_t
    {
        none = 0,
        read = 1 << 0,
        write = 1 << 1,
        read_write = read | write,
    };

    enum class image_layout : uint8_t
    {
        undefined,
        general,
        present,
    };

    enum class shader_stage : uint16_t
    {
        vertex = 1 << 0,
        tessellation_control = 1 << 1,
        tessellation_evaluation = 1 << 2,
        geometry = 1 << 3,
        fragment = 1 << 4,
        compute = 1 << 5,
        raygen = 1 << 6,
        any_hit = 1 << 7,
        closest_hit = 1 << 8,
        miss = 1 << 9,
        intersection = 1 << 10,
        callable = 1 << 11,
    };

    enum class polygon_mode : uint8_t
    {
        fill,
        line,
        point,
    };

    enum class cull_mode : uint8_t
    {
        none,
        front,
        back,
    };

    enum class vertex_winding_order : uint8_t
    {
        clockwise,
        counter_clockwise,
    };

    enum class blend_factor : uint8_t
    {
        zero,
        one,
        src_color,
        one_minus_src_color,
        dst_color,
        one_minus_dst_color,
        src_alpha,
        one_minus_src_alpha,
        dst_alpha,
        one_minus_dst_alpha,
    };

    enum class primitive_topology : uint8_t
    {
        point_list,
        line_list,
        line_strip,
        triangle_list,
        triangle_strip,
    };

    enum class stencil_op : uint8_t
    {
        keep,
        zero,
        replace,
        increment_and_clamp,
        decrement_and_clamp,
        invert,
        increment_and_wrap,
        decrement_and_wrap,
    };

    enum class stencil_face : uint8_t
    {
        front = 1 << 0,
        back = 1 << 1,
        front_and_back = front | back,
    };

    struct specialization_constant
    {
        uint32_t constant_id;
        span<const byte> data;
    };

    struct shader_module_desc
    {
        shader_stage stage;
        span<const byte> ir_code;
        cstring_view entry_point;
        span<const specialization_constant> specialization_constants;
    };

    struct depth_bias_state
    {
        float constant_factor = 0.0F;
        float clamp = 0.0F;
        float slope_factor = 0.0F;
    };

    struct depth_bounds_state
    {
        float min_depth = 0.0F;
        float max_depth = 1.0F;
    };

    struct stencil_op_state
    {
        stencil_op fail_op = stencil_op::keep;
        stencil_op pass_op = stencil_op::keep;
        stencil_op depth_fail_op = stencil_op::keep;
        compare_op compare_op = compare_op::always;
        uint32_t compare_mask = 0xFFFFFFFFU; // NOLINT(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
                                             // -- Mask for all bits of the stencil buffer by default.
        uint32_t write_mask = 0xFFFFFFFFU; // NOLINT(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers) --
                                           // Mask for all bits of the stencil buffer by default.
        uint32_t reference = 0;
    };

    struct stencil_state
    {
        stencil_op_state front;
        stencil_op_state back;
    };

    struct rasterization_state
    {
        polygon_mode polygon_mode = polygon_mode::fill;
        cull_mode cull_mode = cull_mode::back;
        vertex_winding_order front_face = vertex_winding_order::counter_clockwise;
        optional<depth_bias_state> depth_bias;
    };

    struct depth_stencil_state
    {
        bool depth_test_enable = true;
        bool depth_write_enable = true;
        compare_op depth_compare_op = compare_op::less;
        optional<depth_bounds_state> depth_bounds;
        optional<stencil_state> stencil;
    };

    struct attachment_blend_state
    {
        bool blend_enable = false;
        blend_factor src_color_blend_factor = blend_factor::one;
        blend_factor dst_color_blend_factor = blend_factor::zero;
        blend_factor src_alpha_blend_factor = blend_factor::one;
        blend_factor dst_alpha_blend_factor = blend_factor::zero;
    };

    struct graphics_pipeline_desc
    {
        span<const shader_module_desc> shader_modules;
        span<const data_format> color_attachment_formats;
        optional<data_format> depth_stencil_attachment_format;
        primitive_topology primitive_topology = primitive_topology::triangle_list;
        rasterization_state rasterization_state;
        depth_stencil_state depth_stencil_state;
        span<const attachment_blend_state> color_attachment_blend_states;
        cstring_view name;
    };

    struct graphics_pipeline_handle
    {
        uint64_t handle;
    };

    struct compute_pipeline_desc
    {
        shader_module_desc shader_module;
        cstring_view name;
    };

    struct compute_pipeline_handle
    {
        uint64_t handle;
    };

    struct texture_half_barrier
    {
        enum_mask<pipeline_stage> stages;
        enum_mask<resource_access> access;
        image_layout layout;
    };

    struct texture_barrier
    {
        texture_handle texture;
        texture_half_barrier src;
        texture_half_barrier dst;

        uint32_t base_mip_level = 0;
        uint32_t mip_level_count = ~0U;
        uint32_t base_array_layer = 0;
        uint32_t array_layer_count = ~0U;

        execution_port* src_queue = nullptr;
        execution_port* dst_queue = nullptr;
    };

    struct buffer_half_barrier
    {
        enum_mask<pipeline_stage> stages;
        enum_mask<resource_access> access;
    };

    struct buffer_barrier
    {
        buffer_handle buffer;
        buffer_half_barrier src;
        buffer_half_barrier dst;

        size_t offset = 0;
        size_t size = ~0ULL;

        execution_port* src_queue = nullptr;
        execution_port* dst_queue = nullptr;
    };

    enum class load_op : uint8_t
    {
        load,
        clear,
        dont_care,
    };

    enum class store_op : uint8_t
    {
        store,
        dont_care,
    };

    enum class index_type : uint8_t
    {
        uint16,
        uint32,
    };

    struct clear_color_value
    {
        float r;
        float g;
        float b;
        float a;
    };

    struct clear_depth_stencil_value
    {
        float depth;
        uint32_t stencil;
    };

    struct color_attachment
    {
        texture_view_handle view;
        load_op load_op;
        store_op store_op;
        clear_color_value clear_value;
    };

    struct depth_stencil_attachment
    {
        texture_view_handle view;
        load_op depth_load_op;
        store_op depth_store_op;
        load_op stencil_load_op;
        store_op stencil_store_op;
        clear_depth_stencil_value clear_value;
    };

    struct buffer_copy_region
    {
        uint64_t src_offset;
        uint64_t dst_offset;
        uint64_t size;
    };

    struct buffer_texture_copy_region
    {
        uint64_t buffer_offset;
        uint32_t buffer_row_length;
        uint32_t buffer_image_height;
        uint32_t mip_level;
        uint32_t base_array_layer;
        uint32_t array_layer_count;
        int32_t image_offset_x;
        int32_t image_offset_y;
        int32_t image_offset_z;
        uint32_t image_extent_width;
        uint32_t image_extent_height;
        uint32_t image_extent_depth;
    };

    struct texture_subresource_layers
    {
        uint32_t mip_level = 0;
        uint32_t base_array_layer = 0;
        uint32_t array_layer_count = 1;
    };

    struct offset_3d
    {
        int32_t x = 0;
        int32_t y = 0;
        int32_t z = 0;
    };

    struct texture_blit_region
    {
        texture_subresource_layers src_subresource;
        array<offset_3d, 2> src_offsets;
        texture_subresource_layers dst_subresource;
        array<offset_3d, 2> dst_offsets;
    };

    struct device_sync_point
    {
        semaphore_handle semaphore;
        uint64_t value;
        enum_mask<pipeline_stage> stages;
    };

    struct host_sync_point
    {
        semaphore_handle semaphore;
        uint64_t value;
    };

    enum class wait_status : uint8_t
    {
        success = 0,
        timeout,
        device_lost,
        error,
    };

    class TEMPEST_RHI_API_API command_list
    {
      public:
        command_list(const command_list&) = delete;
        command_list(command_list&&) noexcept = delete;
        virtual ~command_list() = default;

        command_list& operator=(const command_list&) = delete;     // NOLINT(modernize-use-trailing-return-type)
        command_list& operator=(command_list&&) noexcept = delete; // NOLINT(modernize-use-trailing-return-type)

        virtual auto begin() const -> void = 0;
        virtual auto end() const -> void = 0;

        // Synchronization
        virtual auto pipeline_barrier(span<const texture_barrier> texture_barriers,
                                      span<const buffer_barrier> buffer_barriers) const -> void = 0;
        virtual auto signal_event(event_handle event, span<const texture_barrier> texture_sources,
                                  span<const buffer_barrier> buffer_sources) const -> void = 0;
        virtual auto wait_event(event_handle event, span<const texture_barrier> texture_destinations,
                                span<const buffer_barrier> buffer_destinations) const -> void = 0;
        virtual auto reset_event(event_handle event,
                                 enum_mask<pipeline_stage> stages = enum_mask{pipeline_stage::bottom_of_pipe}) const
            -> void = 0;

        // General commands
        virtual auto push_constants(enum_mask<shader_stage> stages, uint32_t offset, span<const byte> data) -> void = 0;

        // Rendering
        virtual auto begin_render_pass(span<const color_attachment> color_attachments,
                                       optional<depth_stencil_attachment> depth_stencil_attachment, uint32_t width,
                                       uint32_t height) -> void = 0;
        virtual auto end_render_pass() -> void = 0;
        virtual auto bind_pipeline(graphics_pipeline_handle pipeline) -> void = 0;
        virtual auto set_viewport(float x, float y, float width, float height, // NOLINT(readability-identifier-length)
                                  float min_depth, float max_depth) -> void = 0;
        virtual auto set_scissor(int32_t x, int32_t y, uint32_t width, // NOLINT(readability-identifier-length)
                                 uint32_t height) -> void = 0;
        virtual auto clear_depth_attachment(int32_t x, int32_t y, uint32_t width, // NOLINT(readability-identifier-length)
                                            uint32_t height, float depth) -> void = 0;
        virtual auto clear_stencil_attachment(int32_t x, int32_t y, uint32_t width, // NOLINT(readability-identifier-length)
                                              uint32_t height, uint32_t stencil) -> void = 0;
        virtual auto set_depth_bias(float constant_factor, float clamp, float slope_factor) -> void = 0;
        virtual auto set_stencil_reference(uint32_t reference) -> void = 0;
        virtual auto set_stencil_compare_mask(uint32_t compare_mask) -> void = 0;
        virtual auto set_stencil_write_mask(uint32_t write_mask) -> void = 0;
        virtual auto bind_index_buffer(buffer_handle buffer, index_type type, uint64_t offset) -> void = 0;
        virtual auto draw(uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex,
                          uint32_t first_instance) -> void = 0;
        virtual auto draw_indexed(uint32_t index_count, uint32_t instance_count, uint32_t first_index,
                                  int32_t vertex_offset, uint32_t first_instance) -> void = 0;
        virtual auto draw_indirect(buffer_handle buffer, uint64_t offset, uint32_t draw_count, uint32_t stride)
            -> void = 0;
        virtual auto draw_indexed_indirect(buffer_handle buffer, uint64_t offset, uint32_t draw_count, uint32_t stride)
            -> void = 0;
        virtual auto draw_indirect_count(buffer_handle buffer, uint64_t offset, buffer_handle count_buffer,
                                         uint64_t count_buffer_offset, uint32_t max_draw_count, uint32_t stride)
            -> void = 0;
        virtual auto draw_indexed_indirect_count(buffer_handle buffer, uint64_t offset, buffer_handle count_buffer,
                                                 uint64_t count_buffer_offset, uint32_t max_draw_count, uint32_t stride)
            -> void = 0;

        // Compute
        virtual auto bind_pipeline(compute_pipeline_handle pipeline) -> void = 0;
        virtual auto dispatch(uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z) -> void = 0;
        virtual auto dispatch_indirect(buffer_handle buffer, uint64_t offset) -> void = 0;

        // Transfer
        virtual auto copy_buffer(buffer_handle src, buffer_handle dst, span<const buffer_copy_region> regions)
            -> void = 0;
        virtual auto copy_buffer_to_texture(buffer_handle src, texture_handle dst,
                                            span<const buffer_texture_copy_region> regions) -> void = 0;
        virtual auto copy_texture_to_buffer(texture_handle src, buffer_handle dst,
                                            span<const buffer_texture_copy_region> regions) -> void = 0;
        virtual auto blit_texture(texture_handle src, texture_handle dst, span<const texture_blit_region> regions,
                                  filter_mode filter = filter_mode::linear) -> void = 0;

        // Queries
        virtual auto write_timestamp([[maybe_unused]] query_pool_handle pool, [[maybe_unused]] uint32_t query_index,
                                     [[maybe_unused]] pipeline_stage stage = pipeline_stage::bottom_of_pipe) -> void
        {
        }
        virtual auto begin_query([[maybe_unused]] query_pool_handle pool, [[maybe_unused]] uint32_t query_index) -> void
        {
        }
        virtual auto end_query([[maybe_unused]] query_pool_handle pool, [[maybe_unused]] uint32_t query_index) -> void
        {
        }
        // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
        virtual auto reset_query_pool([[maybe_unused]] query_pool_handle pool, [[maybe_unused]] uint32_t first_query,
                                      [[maybe_unused]] uint32_t query_count) -> void
        {
        }

        // Debug markers and regions
        virtual auto begin_debug_region([[maybe_unused]] const debug_label& label) -> void
        {
        }
        virtual auto end_debug_region() -> void
        {
        }
        virtual auto insert_debug_marker([[maybe_unused]] const debug_label& label) -> void
        {
        }

      protected:
        command_list() = default;
    };

    struct device_features
    {
        bool ray_tracing;
        bool mesh_shading;
        bool ray_query;
    };

    enum class device_type : uint8_t
    {
        discrete_gpu,
        integrated_gpu,
        virtual_gpu,
        cpu,
        unknown,
    };

    enum class device_vendor : uint8_t
    {
        amd,
        apple,
        arm,
        imgtec,
        intel,
        khronos,
        nvidia,
        qualcomm,
        unknown,
    };

    struct device_limits
    {
        uint32_t max_image_dimension_1d{0};
        uint32_t max_image_dimension_2d{0};
        uint32_t max_image_dimension_3d{0};
        uint32_t max_image_dimension_cube{0};
        uint32_t max_image_array_layers{0};
        uint64_t max_uniform_buffer_range{0};
        uint64_t max_storage_buffer_range{0};
    };

    struct device_desc
    {
        guid device_uuid;
        device_features features;
        device_limits limits;
        string name;
        device_vendor vendor;
        device_type type;
    };

    enum class graphics_api : uint8_t
    {
        vulkan
    };

    struct context_desc
    {
        cstring_view application_name;
        uint32_t version_major;
        uint32_t version_minor;
        uint32_t version_patch;
        bool enable_api_validation;
        graphics_api api;
    };

    enum class swapchain_error : uint8_t;

    enum class device_creation_error : uint8_t
    {
        device_not_found,
        creation_failed,
        unsupported_features,
        unknown,
    };

    enum class resource_creation_error : uint8_t
    {
        out_of_memory,
        invalid_handle,
        invalid_argument,
        creation_failed,
    };

    enum class pipeline_creation_error : uint8_t
    {
        invalid_shader_module,
        shader_compilation_failed,
        creation_failed,
    };

    enum class descriptor_allocation_error : uint8_t
    {
        pool_exhausted,
        invalid_type,
    };

    enum class query_error : uint8_t
    {
        creation_failed,
        invalid_pool,
        not_ready,
        insufficient_buffer,
        invalid_query_range,
    };

    enum class context_creation_error : uint8_t
    {
        unsupported_api,
        context_creation_failed,
        no_valid_devices_found,
        unknown,
    };

    class TEMPEST_RHI_API_API context
    {
      public:
        context(const context&) = delete;
        context(context&&) noexcept = delete;
        virtual ~context() = default;

        context& operator=(const context&) = delete;     // NOLINT(modernize-use-trailing-return-type)
        context& operator=(context&&) noexcept = delete; // NOLINT(modernize-use-trailing-return-type)

        [[nodiscard]] virtual auto enumerate_devices() -> span<const device_desc> = 0;
        [[nodiscard]] virtual auto create_device(guid device_uuid)
            -> expected<unique_ptr<device>, device_creation_error> = 0;

      protected:
        context() = default;
    };

    TEMPEST_RHI_API_API auto create_context(const context_desc& desc, logger& log)
        -> expected<unique_ptr<context>, context_creation_error>;

    enum class surface_color_space : uint8_t
    {
        srgb_nonlinear,
        extended_srgb_linear,
        hdr10_st2084,
    };

    struct surface_format
    {
        render_surface_format format;
        surface_color_space color_space;
    };

    struct surface_capabilities
    {
        uint32_t min_image_count;
        uint32_t max_image_count;
        uint32_t max_image_array_layers;
        vector<surface_format> supported_formats;
        vector<present_mode> supported_present_modes;
    };

    struct raw_surface_handle
    {
        uint64_t handle;
    };

    enum class raw_surface_creation_error : uint8_t
    {
        unsupported_wsi_handle,
        surface_creation_failed,
        unknown,
    };

    struct render_surface_desc
    {
        raw_surface_handle raw_surface;
        present_mode present_mode;
        surface_format format;
        uint32_t width;
        uint32_t height;
        uint32_t min_image_count;
        uint32_t preferred_image_count;

        render_surface* old_surface = nullptr;
    };

    class TEMPEST_RHI_API_API device
    {
      public:
        device(const device&) = delete;
        device(device&&) noexcept = delete;
        virtual ~device() = default;

        device& operator=(const device&) = delete;     // NOLINT(modernize-use-trailing-return-type)
        device& operator=(device&&) noexcept = delete; // NOLINT(modernize-use-trailing-return-type)

        virtual auto wait_idle() -> void = 0;
        virtual auto wait_for_sync(host_sync_point sync_point) -> void = 0;

        // Device description & limits
        [[nodiscard]] virtual auto get_device_desc() const noexcept -> const device_desc& = 0;

        // Capabilities
        [[nodiscard]] virtual auto is_ray_tracing_supported() const -> bool = 0;
        [[nodiscard]] virtual auto is_mesh_shading_supported() const -> bool = 0;
        [[nodiscard]] virtual auto is_ray_query_supported() const -> bool = 0;

        // Surface management
        [[nodiscard]] virtual auto create_raw_surface(native_wsi_handle native_window_handle)
            -> expected<raw_surface_handle, raw_surface_creation_error> = 0;
        [[nodiscard]] virtual auto get_surface_capabilities(raw_surface_handle surface) -> surface_capabilities = 0;
        [[nodiscard]] virtual auto create_render_surface(const render_surface_desc& desc)
            -> expected<unique_ptr<render_surface>, swapchain_error> = 0;
        virtual auto destroy_render_surface(unique_ptr<render_surface> surface) -> void = 0;
        virtual auto destroy_raw_surface(raw_surface_handle surface) -> void = 0;

        // Sync queries & operations
        [[nodiscard]] virtual auto get_semaphore_value(semaphore_handle semaphore) const -> uint64_t = 0;
        virtual auto signal_semaphore(semaphore_handle semaphore, uint64_t value) -> void = 0;
        virtual auto wait_semaphores(span<const host_sync_point> sync_points, uint64_t timeout_ns = ~uint64_t{0},
                                     bool wait_any = false) -> wait_status = 0;

        // Execution ports
        [[nodiscard]] virtual auto get_graphics_execution_port() -> execution_port& = 0;
        [[nodiscard]] virtual auto get_async_compute_execution_port() -> execution_port& = 0;
        [[nodiscard]] virtual auto get_async_transfer_execution_port() -> execution_port& = 0;

        // Resource creation
        [[nodiscard]] virtual auto create_buffer(const buffer_desc& desc)
            -> expected<buffer_handle, resource_creation_error> = 0;
        [[nodiscard]] virtual auto create_texture(const texture_desc& desc)
            -> expected<texture_handle, resource_creation_error> = 0;
        [[nodiscard]] virtual auto create_texture_view(texture_handle texture, const texture_view_desc& desc)
            -> expected<texture_view_handle, resource_creation_error> = 0;
        [[nodiscard]] virtual auto create_sampler(const sampler_desc& desc)
            -> expected<sampler_handle, resource_creation_error> = 0;
        [[nodiscard]] virtual auto create_graphics_pipeline(const graphics_pipeline_desc& desc)
            -> expected<graphics_pipeline_handle, pipeline_creation_error> = 0;
        [[nodiscard]] virtual auto create_compute_pipeline(const compute_pipeline_desc& desc)
            -> expected<compute_pipeline_handle, pipeline_creation_error> = 0;
        [[nodiscard]] virtual auto create_event() -> expected<event_handle, resource_creation_error> = 0;
        [[nodiscard]] virtual auto create_timeline_semaphore()
            -> expected<semaphore_handle, resource_creation_error> = 0;
        [[nodiscard]] virtual auto create_binary_semaphore() -> expected<semaphore_handle, resource_creation_error> = 0;

        // Resource destruction
        virtual auto destroy_buffer(buffer_handle buffer) -> void = 0;
        virtual auto destroy_texture(texture_handle texture) -> void = 0;
        virtual auto destroy_texture_view(texture_view_handle view) -> void = 0;
        virtual auto destroy_sampler(sampler_handle sampler) -> void = 0;
        virtual auto destroy_graphics_pipeline(graphics_pipeline_handle pipeline) -> void = 0;
        virtual auto destroy_compute_pipeline(compute_pipeline_handle pipeline) -> void = 0;
        virtual auto destroy_event(event_handle event) -> void = 0;
        virtual auto destroy_semaphore(semaphore_handle semaphore) -> void = 0;

        // Descriptor management
        [[nodiscard]] virtual auto allocate_descriptor(descriptor_type type)
            -> expected<descriptor_handle, descriptor_allocation_error> = 0;
        virtual auto free_descriptor(descriptor_type type, descriptor_handle descriptor) -> void = 0;
        virtual auto write_sampler_descriptor(descriptor_handle slot, sampler_handle sampler) -> void = 0;
        virtual auto write_sampled_image_descriptor(descriptor_handle slot, texture_view_handle view,
                                                    image_layout layout = image_layout::general) -> void = 0;
        virtual auto write_storage_image_descriptor(descriptor_handle slot, texture_view_handle view,
                                                    image_layout layout = image_layout::general) -> void = 0;
        virtual auto process_deferred_retirements() -> void
        {
        }

        // Object naming
        virtual auto set_debug_name([[maybe_unused]] buffer_handle handle, [[maybe_unused]] cstring_view name) -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] texture_handle handle, [[maybe_unused]] cstring_view name) -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] texture_view_handle handle, [[maybe_unused]] cstring_view name)
            -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] sampler_handle handle, [[maybe_unused]] cstring_view name) -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] graphics_pipeline_handle handle,
                                    [[maybe_unused]] cstring_view name) -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] compute_pipeline_handle handle, [[maybe_unused]] cstring_view name)
            -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] event_handle handle, [[maybe_unused]] cstring_view name) -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] semaphore_handle handle, [[maybe_unused]] cstring_view name)
            -> void
        {
        }
        virtual auto set_debug_name([[maybe_unused]] query_pool_handle handle, [[maybe_unused]] cstring_view name)
            -> void
        {
        }

        // Queries & Calibration
        [[nodiscard]] virtual auto create_query_pool([[maybe_unused]] const query_pool_desc& desc)
            -> expected<query_pool_handle, query_error>
        {
            return unexpected(query_error::creation_failed);
        }
        virtual auto destroy_query_pool([[maybe_unused]] query_pool_handle pool) -> void
        {
        }
        virtual auto get_query_pool_results([[maybe_unused]] query_pool_handle pool,
                                            // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                                            [[maybe_unused]] uint32_t first_query,
                                            [[maybe_unused]] uint32_t query_count,
                                            [[maybe_unused]] span<uint64_t> results, [[maybe_unused]] bool wait = false)
            -> expected<void, query_error>
        {
            return unexpected(query_error::invalid_pool);
        }
        [[nodiscard]] virtual auto get_timestamp_period_ns() const noexcept -> float
        {
            return 1.0F;
        }
        [[nodiscard]] virtual auto get_calibrated_gpu_timestamp_offset_ns() const noexcept -> uint64_t
        {
            return 0;
        }
        [[nodiscard]] virtual auto convert_gpu_timestamp_to_cpu_ns([[maybe_unused]] uint64_t gpu_ticks) const noexcept
            -> uint64_t
        {
            return 0;
        }

      protected:
        device() = default;
    };

    enum class submit_error : uint8_t
    {
        out_of_device_memory,
        out_of_host_memory,
        device_lost,
        unspecified,
    };

    enum class command_list_lifetime : uint8_t
    {
        transient,
        long_lived,
    };

    class TEMPEST_RHI_API_API execution_port
    {
      public:
        execution_port(const execution_port&) = delete;
        execution_port(execution_port&&) noexcept = delete;
        virtual ~execution_port() = default;

        execution_port& operator=(const execution_port&) = delete;     // NOLINT(modernize-use-trailing-return-type)
        execution_port& operator=(execution_port&&) noexcept = delete; // NOLINT(modernize-use-trailing-return-type)

        virtual auto wait_idle() -> void = 0;

        // Timeline synchronization query
        [[nodiscard]] virtual auto get_timeline_sync_point() const noexcept -> host_sync_point = 0;

        // Command list management
        [[nodiscard]] virtual auto acquire_command_list(
            uint32_t thread_id = 0, command_list_lifetime lifetime = command_list_lifetime::transient)
            -> command_list& = 0;
        [[nodiscard]] virtual auto submit(span<const command_list*> commands,
                                          span<const device_sync_point> wait_semaphores,
                                          span<const device_sync_point> signal_semaphores)
            -> expected<void, submit_error> = 0;

        // Debug markers and regions
        virtual auto begin_debug_region([[maybe_unused]] const debug_label& label) -> void
        {
        }
        virtual auto end_debug_region() -> void
        {
        }
        virtual auto insert_debug_marker([[maybe_unused]] const debug_label& label) -> void
        {
        }

      protected:
        execution_port() = default;
    };

    struct swapchain_image
    {
        texture_handle texture;
        texture_view_handle view;
        uint32_t swapchain_image_index;
    };

    enum class swapchain_error : uint8_t
    {
        out_of_date,
        suboptimal,
        unspecified,
    };

    class TEMPEST_RHI_API_API render_surface
    {
      public:
        render_surface(const render_surface&) = delete;
        render_surface(render_surface&&) noexcept = delete;
        virtual ~render_surface() = default;

        render_surface& operator=(const render_surface&) = delete;     // NOLINT(modernize-use-trailing-return-type)
        render_surface& operator=(render_surface&&) noexcept = delete; // NOLINT(modernize-use-trailing-return-type)

        [[nodiscard]] virtual auto get_format() const -> render_surface_format = 0;
        [[nodiscard]] virtual auto get_present_mode() const -> present_mode = 0;
        [[nodiscard]] virtual auto get_width() const -> uint32_t = 0;
        [[nodiscard]] virtual auto get_height() const -> uint32_t = 0;
        [[nodiscard]] virtual auto acquire_next_image(device_sync_point signal_values, uint64_t timeout_ns = ~0ULL)
            -> expected<swapchain_image, swapchain_error> = 0;
        [[nodiscard]] virtual auto present(device_sync_point wait_values) -> expected<void, swapchain_error> = 0;
        [[nodiscard]] virtual auto present(execution_port& port, device_sync_point wait_values)
            -> expected<void, swapchain_error> = 0;

      protected:
        render_surface() = default;
    };
} // namespace tempest::rhi

namespace tempest
{
    template <>
    struct optional_traits<rhi::semaphore_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::semaphore_handle
        {
            return rhi::semaphore_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::semaphore_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::event_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::event_handle
        {
            return rhi::event_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::event_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::buffer_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::buffer_handle
        {
            return rhi::buffer_handle{.handle = invalid_handle, .gpu_address = 0, .cpu_address = nullptr};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::buffer_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::texture_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::texture_handle
        {
            return rhi::texture_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::texture_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::texture_view_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::texture_view_handle
        {
            return rhi::texture_view_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::texture_view_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::sampler_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::sampler_handle
        {
            return rhi::sampler_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::sampler_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::query_pool_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::query_pool_handle
        {
            return rhi::query_pool_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::query_pool_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::descriptor_handle>
    {
        static constexpr bool has_sentinel = true;
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::descriptor_handle
        {
            return rhi::descriptor_handle{.index = ~0U, .generation = 0};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::descriptor_handle& value) noexcept -> bool
        {
            return value.index != ~0U;
        }
    };

    template <>
    struct optional_traits<rhi::graphics_pipeline_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::graphics_pipeline_handle
        {
            return rhi::graphics_pipeline_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::graphics_pipeline_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::compute_pipeline_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::compute_pipeline_handle
        {
            return rhi::compute_pipeline_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::compute_pipeline_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };

    template <>
    struct optional_traits<rhi::raw_surface_handle>
    {
        static constexpr bool has_sentinel = true;
        static constexpr uint64_t invalid_handle = ~uint64_t{0};
        [[nodiscard]] static constexpr auto invalid_value() noexcept -> rhi::raw_surface_handle
        {
            return rhi::raw_surface_handle{.handle = invalid_handle};
        }
        [[nodiscard]] static constexpr auto is_valid(const rhi::raw_surface_handle& value) noexcept -> bool
        {
            return value.handle != invalid_handle;
        }
    };
} // namespace tempest

#endif
