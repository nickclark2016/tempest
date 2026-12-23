project('scene', function()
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

    tempest_runtime_module_api('TEMPEST_SCENE_API')

    usage('PUBLIC', function()
        uses {
            'assets',
            'core',
            'ecs',
            'job',
            'logger',
            'serialization',
        }
    end)

    usage('scene:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'scene:includedirs',
        }

        dependson {
            'scene',
        }

        links {
            'scene',
        }
    end)
end)

group('Tests', function()
    project('scene-tests', function()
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
            'scene',
        }

        filter('system:linux', function()
            links { 'X11' }
            linkgroups 'On'
        end)
    end)
end)
