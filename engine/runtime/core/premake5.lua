project('core', function()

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

    tempest_runtime_module_api('TEMPEST_CORE_API')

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
        uses { 'core:defines' }
    end)

    filter({ 'options:engine-linkage=shared-libs', 'system:windows' }, function()
        links {
            'Advapi32',
            'Synchronization',
        }

        filter('toolset:not msc*', function()
            links {
                'bcrypt',
            }
        end)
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

        links {
            'core',
        }

        filter('options:engine-linkage=static', function()
            links {
                'glfw',
                'tlsf',
                'yyjson',
            }

            filter('system:windows', function()
                links {
                    'gdi32',
                    'kernel32',
                    'opengl32',
                    'shell32',
                    'user32',
                    'Advapi32',
                }
            end)

            filter('system:linux', function()
                links {
                    'dl',
                    'X11',
                }
            end)
        end)

        filter('system:linux', function()
            links {
                'atomic',
                'pthread',
            }
        end)

        filter('system:windows', function()
            filter('not options:engine-linkage=shared-monolith', function()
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

        tempest_module_dependencies {
            'core',
        }

        uses {
            'googletest',
        }
    end)
end)
