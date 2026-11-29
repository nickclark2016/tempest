project('render-graph', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('render-graph:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'render-graph:includedirs',
        }

        dependson {
            'render-graph',
        }

        links {
            'render-graph',
        }
    end)

    usage('PUBLIC', function()
        uses {
            'api',
            'core',
            'job',
            'logger',
            'profiler',
            'rhi-api',
        }
    end)
end)

group('Tests', function()
    project('render-graph-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
            'tests/**.hpp',
        }

        includedirs {
            'include',
        }

        uses {
            'googletest',
            'tempest',
        }
    end)
end)
