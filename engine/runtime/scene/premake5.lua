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

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('PUBLIC', function()
        uses {
            'api',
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
