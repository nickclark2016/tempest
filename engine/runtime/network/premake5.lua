project('network', function()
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
            '/wd4324',
        }
    end)

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('PUBLIC', function()
        uses { 'api', 'core' }
    end)

    usage('network:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'network:includedirs',
        }

        dependson {
            'network',
        }

        links {
            'network',
        }

        filter('system:windows', function()
            links { 'ws2_32' }
        end)
    end)
end)

group('Tests', function()
    project('network-tests', function()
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

        filter('system:windows', function()
            links { 'ws2_32' }
        end)
    end)
end)
