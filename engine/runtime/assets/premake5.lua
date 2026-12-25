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

    usage('PRIVATE', function()
        uses {
            'logger',
            'stb',
            'tinyexr-shim',
        }
    end)

    tempest_runtime_module_api('TEMPEST_ASSETS_API')

    usage('PUBLIC', function()
        uses {
            'core',
            'ecs',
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

        links {
            'assets',
        }

        filter('options:engine-linkage=static', function()
            links {
                'logger',
            }
        end)

        filter('not options:engine-linkage=shared-libs', function()
            links {
                'tinyexr-shim',
            }
        end)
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

        tempest_module_dependencies {
            'assets',
        }

        uses {
            'googletest',
            'tinyexr',
        }

        linkgroups 'On'
    end)
end)
