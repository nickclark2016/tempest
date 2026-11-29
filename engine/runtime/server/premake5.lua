project('server', function()
    filter('options:shared-engine', function()
        kind 'SharedLib'

        filter('system:windows', function()
            defines {
                'TEMPEST_SERVER_API=__declspec(dllexport)',
            }

            filter('toolset:clang', function()
                linkoptions {
                    '-Wl,/implib:%{binaries}/server.lib',
                }
            end)
        end)

        filter('system:linux', function()
            defines {
                'TEMPEST_SERVER_API=__attribute__((visibility("default")))',
            }
        end)
    end)

    filter('not options:shared-engine', function()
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
        uses {
            'tempest',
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

        dependson {
            'server',
        }

        links {
            'server',
        }

        filter({ 'options:shared-engine', 'system:windows' }, function()
            defines {
                'TEMPEST_SERVER_API=__declspec(dllimport)',
            }
        end)

        filter('not options:shared-engine or not system:windows', function()
            defines {
                'TEMPEST_SERVER_API=',
            }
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
