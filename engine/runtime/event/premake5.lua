project('event', function()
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

    usage('PUBLIC', function()
        uses { 'api', 'core' }
    end)

    usage('event:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'event:includedirs',
        }

        dependson {
            'event',
        }

        links {
            'event',
        }
    end)
end)

group('Tests', function()
    project('event-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        uses {
            'tempest',
            'googletest',
        }
    end)
end)
