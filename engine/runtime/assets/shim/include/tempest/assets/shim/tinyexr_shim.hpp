#ifndef TEMPEST_ASSETS_SHIM_TINYEXR_SHIM_HPP
#define TEMPEST_ASSETS_SHIM_TINYEXR_SHIM_HPP

#include <stddef.h>

#ifdef _WIN32
    #ifdef TINYEXR_SHIM_EXPORTS
        #define TINYEXR_SHIM_API __declspec(dllexport)
    #else
        #define TINYEXR_SHIM_API __declspec(dllimport)
    #endif
#else
    #define TINYEXR_SHIM_API __attribute__((visibility("default")))
#endif

namespace tempest::assets::shim
{
    [[nodiscard]] TINYEXR_SHIM_API auto load_exr_from_memory(float** out_rgba, int* width, int* height,
                                                             const unsigned char* memory, size_t size,
                                                             const char** err) -> int;

    TINYEXR_SHIM_API void free_exr_image(float* rgba);

    TINYEXR_SHIM_API void free_exr_error_message(const char* err);
} // namespace tempest::assets::shim

#endif // TEMPEST_ASSETS_SHIM_TINYEXR_SHIM_HPP
