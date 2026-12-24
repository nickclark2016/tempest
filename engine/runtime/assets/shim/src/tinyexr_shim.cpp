#include <tempest/assets/shim/tinyexr_shim.hpp>

#include <stdlib.h>

#include <tinyexr/tinyexr.h>

namespace tempest::assets::shim
{
    auto load_exr_from_memory(float** out_rgba, int* width, int* height, const unsigned char* memory, size_t size,
                              const char** err) -> int
    {
        return LoadEXRFromMemory(out_rgba, width, height, memory, size, err);
    }

    void free_exr_image(float* rgba)
    {
        if (rgba != nullptr)
        {
            free(rgba);
        }
    }

    void free_exr_error_message(const char* err)
    {
        if (err != nullptr)
        {
            FreeEXRErrorMessage(err);
        }
    }
} // namespace tempest::assets::shim
