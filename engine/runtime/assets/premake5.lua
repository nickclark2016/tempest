include 'shim/premake5.lua'

project('assets', function()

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
        'tinyexr-shim',
    }

    tempest_runtime_module_api('TEMPEST_ASSETS_API')

    usage('PUBLIC', function()
        uses {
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
            'tinyexr-shim',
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
