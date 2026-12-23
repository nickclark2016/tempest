project('job', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    tempest_runtime_module_api('TEMPEST_JOB_API')

    usage('PUBLIC', function()
        uses {
            'core',
            'logger',
            'profiler',
        }
    end)

    filter('system:linux', function()
        links { 'pthread', 'dl', 'atomic' }
    end)

    usage('job:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'job:includedirs',
            'core',
        }

        dependson {
            'job',
        }

        links {
            'job',
        }
    end)
end)

group('Tests', function()
    project('job-tests', function()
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

        filter('system:linux', function()
            links { 'pthread', 'dl', 'atomic' }
        end)
    end)
end)
