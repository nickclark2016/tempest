project('core', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
        'natvis/**.natvis',
    }

    includedirs {
        'include',
    }

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)

    filter('system:linux', function()
        links {
            'dl',
            'pthread',
            'atomic',
        }
    end)

    uses { 'glfw', 'tlsf', 'yyjson' }

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('core:defines', function()
        filter('system:windows', function()
            defines {
                'TEMPEST_WIN_THREADS',
            }
        end)

        filter('system:linux', function()
            defines {
                'TEMPEST_POSIX_THREADS',
            }
        end)
    end)

    usage('PUBLIC', function()
        uses { 'api', 'core:defines' }
    end)

    usage('core:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'core:includedirs',
        }

        dependson {
            'core',
        }

        links {
            'core',
            'glfw',
            'tlsf',
            'yyjson',
        }

        filter({ 'system:linux', 'kind:ConsoleApp or SharedLib or WindowedApp' }, function()
            links { 'atomic' }
        end)

        filter('system:windows', function()
            filter('kind:ConsoleApp or SharedLib or WindowedApp', function()
                links { 'Synchronization' }
            end)

            filter('toolset:not msc*', function()
                links { 'bcrypt' }
            end)
        end)
    end)
end)

group('Tests', function()
    project('core-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        uses {
            'tempest',
            'googletest',
        }

        filter('system:linux', function()
            links { 'atomic' }
        end)
    end)
end)
