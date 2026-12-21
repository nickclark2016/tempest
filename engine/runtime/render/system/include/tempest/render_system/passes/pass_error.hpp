#ifndef tempest_render_system_passes_pass_error_hpp
#define tempest_render_system_passes_pass_error_hpp

#include <tempest/int.hpp>

namespace tempest::render_system
{
    enum class pass_setup_error : uint8_t
    {
        shader_setup_failed,
        pipeline_creation_failed,
        missing_camera,
        missing_input,
        atlas_allocation_failed,
        invalid_resource,
    };
} // namespace tempest::render_system

#endif // tempest_render_system_passes_pass_error_hpp
