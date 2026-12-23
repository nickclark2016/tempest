project('serialization', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    tempest_runtime_module_api('TEMPEST_SERIALIZATION_API')

    usage('PUBLIC', function()
        uses {
            'core',
            'logger',
        }
    end)

    usage('serialization:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'serialization:includedirs',
        }

        dependson {
            'serialization',
        }

        links {
            'serialization',
        }
    end)
end)

group('Tests', function()
    project('serialization-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        uses {
            'googletest',
            'tempest',
        }
    end)
end)