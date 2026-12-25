project('scene', function()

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
            'core',
            'ecs',
        }
    end)

    usage('PRIVATE', function()
        uses {
            'assets',
            'job',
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

        links {
            'scene',
        }

        filter('options:engine-linkage=static', function()
            links {
                'assets',
                'serialization',
                'tinyexr-shim',
                'job',
                'profiler',
                'miniz',
                'logger',
            }
        end)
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

        tempest_module_dependencies {
            'scene',
        }

        uses {
            'googletest',
        }
    end)
end)
