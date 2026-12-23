project('ecs', function()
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

    tempest_runtime_module_api('TEMPEST_ECS_API')

    usage('PUBLIC', function()
        uses {
            'core',
            'event',
        }
    end)

    usage('ecs:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'ecs:includedirs',
        }

        dependson {
            'ecs',
        }

        links {
            'ecs',
        }
    end)
end)

group('Tests', function()
    project('ecs-tests', function()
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
            'googletest',
        }

        filter('system:linux', function()
            links { 'X11' }
            linkgroups 'On'
        end)
    end)
end)