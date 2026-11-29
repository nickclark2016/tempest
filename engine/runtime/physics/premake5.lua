include 'shim/premake5.lua'

project('physics', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('PRIVATE', function()
        uses {
            'jolt-shim',
            'core',
            'ecs',
            'event',
            'logger',
            'job',
            'network:includedirs',
        }
    end)

    usage('physics:includedirs', function()
        externalincludedirs {
            'include',
        }
        uses {
            'jolt-shim:includedirs',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'physics:includedirs',
            'jolt-shim',
            'core:includedirs',
            'ecs:includedirs',
            'event:includedirs',
            'network:includedirs',
        }

        dependson {
            'physics',
        }

        links {
            'physics',
        }
    end)
end)

group('Tests', function()
    project('physics-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        includedirs {
            'include',
        }

        uses {
            'tempest',
            'jolt-shim',
            'googletest',
        }

        filter('system:linux', function()
            links { 'pthread', 'dl', 'atomic' }
        end)
    end)
end)
