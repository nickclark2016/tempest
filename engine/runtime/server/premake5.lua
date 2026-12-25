project('server', function()
    tempest_module_api('TEMPEST_SERVER_API')

    filter('not options:engine-linkage=static', function()
        kind 'SharedLib'

        filter({ 'system:windows', 'toolset:clang' }, function()
            linkoptions {
                '-Wl,/implib:%{binaries}/server.lib',
            }
        end)
    end)

    filter('options:engine-linkage=static', function()
        kind 'StaticLib'
    end)

    files {
        'include/**.hpp',
        'src/server_context.cpp',
    }

    includedirs {
        'include',
    }

    defines {
        'TEMPEST_HEADLESS_SERVER=1',
    }

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324',
        }
    end)

    usage('PUBLIC', function()
        tempest_module_dependencies {
            'core',
            'ecs',
            'event',
            'job',
            'logger',
            'network',
            'physics',
            'profiler',
        }
    end)

    usage('server:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'server:includedirs',
        }

        links {
            'server',
        }

        filter('options:engine-linkage=static', function()
            filter('system:windows', function()
                links {
                    'ws2_32',
                }
            end)

            filter('system:linux', function()
                links {
                    'pthread',
                    'dl',
                    'atomic',
                }
            end)
        end)
    end)

    filter('system:windows', function()
        links {
            'ws2_32',
        }
    end)

    filter('system:linux', function()
        links {
            'pthread',
            'dl',
            'atomic',
        }
    end)
end)

project('tempest-server', function()
    kind 'ConsoleApp'

    files {
        'src/main.cpp',
    }

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324',
        }
    end)

    uses {
        'server',
    }
end)

group('Tests', function()
    project('server-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        filter('toolset:msc*', function()
            buildoptions {
                '/wd4324',
            }
        end)

        uses {
            'server',
            'googletest',
        }
    end)
end)
