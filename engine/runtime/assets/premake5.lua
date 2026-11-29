project('assets', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    uses {
        'stb',
        'tinyexr',
    }

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('PUBLIC', function()
        uses {
            'api',
            'core',
            'ecs',
            'logger',
            'serialization',
        }
    end)

    usage('assets:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'assets:includedirs',
        }

        dependson {
            'assets',
        }

        links {
            'assets',
            'miniz',
            'tinyexr',
        }
    end)

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)
end)

group('Tests', function()
    project('assets-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        uses {
            'googletest',
            'tempest',
            'tinyexr',
        }

        linkgroups 'On'
    end)
end)
