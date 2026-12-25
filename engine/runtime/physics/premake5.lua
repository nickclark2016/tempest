include 'shim/premake5.lua'

project('physics', function()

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

    tempest_runtime_module_api('TEMPEST_PHYSICS_API')

    usage('PUBLIC', function()
        uses {
            'core',
            'ecs',
            'event',
            'network',
            'jolt-shim',
        }
    end)

    usage('PRIVATE', function()
        uses {
            'logger',
            'job',
        }
    end)

    usage('physics:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'physics:includedirs',
        }

        links {
            'physics',
        }

        filter('options:engine-linkage=static', function()
            links {
                'job',
                'profiler',
                'miniz',
                'logger',
            }
        end)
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

        tempest_module_dependencies {
            'physics',
            'job',
            'logger',
            'profiler',
        }

        uses {
            'jolt-shim',
            'googletest',
        }
    end)
end)
