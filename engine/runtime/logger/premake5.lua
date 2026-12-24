project('logger', function()

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    defines {
        '_SILENCE_ALL_MS_EXT_DEPRECATION_WARNINGS',
    }

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)

    tempest_runtime_module_api('TEMPEST_LOGGER_API')

    usage('PUBLIC', function()
        uses { 'core' }
    end)

    usage('logger:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'logger:includedirs',
        }

        dependson {
            'logger',
        }

        links {
            'logger',
        }
    end)
end)

group('Tests', function()
    project('logger-tests', function()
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
