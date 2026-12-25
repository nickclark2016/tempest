project('ecs', function()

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

        tempest_module_dependencies {
            'ecs',
        }

        uses {
            'googletest',
        }
    end)
end)