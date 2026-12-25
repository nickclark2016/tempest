project('event', function()

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    tempest_runtime_module_api('TEMPEST_EVENT_API')

    usage('PUBLIC', function()
        uses { 'core' }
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

        tempest_module_dependencies {
            'event',
        }

        uses {
            'googletest',
        }
    end)
end)
