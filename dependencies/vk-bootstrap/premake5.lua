project('vk-bootstrap', function()
    kind 'StaticLib'
    language 'C++'
    cppdialect 'C++20'

    files {
        'include/**.h',
        'include/**.inl',
        'src/**.cpp',
    }

    includedirs {
        'include',
    }

    usage('PUBLIC', function()
        uses { 'vulkan' }
    end)

    usage('INTERFACE', function()
        externalincludedirs {
            'include',
        }

        dependson {
            'vk-bootstrap',
        }

        links {
            'vk-bootstrap',
        }
    end)
end)