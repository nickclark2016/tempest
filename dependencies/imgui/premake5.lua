workspace('imgui', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('imgui', function()
        kind 'StaticLib'
        language 'C++'
        cppdialect 'C++20'

        files {
            'include/**',
            'src/**',
        }

        includedirs {
            'include',
        }

        defines {
            'IMGUI_IMPL_VULKAN_NO_PROTOTYPES',
        }

        warnings 'Off'

        usage('PUBLIC', function()
            uses { 'glfw', 'vma', 'vulkan' }
        end)

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'imgui',
            }

            links {
                'imgui',
            }
        end)
    end)
end)