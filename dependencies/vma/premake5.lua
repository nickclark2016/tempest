workspace('vma', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('vma', function()
        kind 'Utility'
        language 'C++'
        cppdialect 'C++20'

        files {
            'include/vk_mem_alloc.h',
        }

        usage('PUBLIC', function()
            uses { 'vulkan' }
        end)

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }
        end)
    end)
end)