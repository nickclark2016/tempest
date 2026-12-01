workspace('jolt', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('jolt', function()
        kind 'StaticLib'
        language 'C++'
        cppdialect 'C++20'

        files {
            'include/**.h',
            'include/**.inl',
            'src/**.cpp',
            'src/**.h',
        }

        includedirs {
            'include',
        }

        warnings 'Off'

        defines {
            'JPH_CROSS_PLATFORM_DETERMINISTIC',
        }

        filter('configurations:Debug', function()
            optimize 'Off'
            defines {
                'JPH_ENABLE_ASSERTS',
            }
        end)

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'jolt',
            }

            links {
                'jolt',
            }
        end)
    end)
end)
