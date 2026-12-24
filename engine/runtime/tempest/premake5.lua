project('tempest', function()
    tempest_module_api('TEMPEST_TEMPEST_API')

    filter('not options:engine-linkage=static', function()
        kind 'SharedLib'
    end)

    filter('options:engine-linkage=static', function()
        kind 'StaticLib'
    end)

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    filter('toolset:clang*', function()
        linker 'lld'
    end)

    filter('toolset:clang', function()
        filter('system:windows', function()
            linkoptions {
                '-Wl,/implib:%{binaries}/tempest.lib',
            }

            filter({ 'action:not vs*', 'kind:ConsoleApp or SharedLib or WindowedApp' }, function()
                filter('configurations:Debug', function()
                    linkoptions {
                        '-dll_dbg',
                        '-Xlinker /NODEFAULTLIB:libcmt',
                    }
                    links { 'msvcrtd' }
                end)

                filter('configurations:RelWithDebugInfo or Release', function()
                    linkoptions {
                        '-dll',
                        '-Xlinker /NODEFAULTLIB:libcmt',
                    }
                    links { 'msvcrt' }
                end)
            end)
        end)

        filter('system:linux', function()
            -- Workaround a bug in Premake where the wholearchive option double-applies linked libraries
            linkoptions {
                '-Wl,--allow-multiple-definition',
            }
        end)
    end)

    filter({ 'system:windows', 'not options:engine-linkage=static' }, function()
        links {
            'Advapi32',
            'Synchronization',
            'ws2_32',
        }
    end)

    usage('PRIVATE', function()
        uses {
            'assets',
            'core',
            'ecs',
            'event',
            'glfw',
            'job',
            'logger',
            'network',
            'physics',
            'profiler',
            'render-graph',
            'render-system',
            'rhi-vk',
            'scene',
            'serialization',
        }
    end)

    filter('options:engine-linkage=shared-monolith', function()
        wholearchive {
            'assets',
            'core',
            'ecs',
            'event',
            'job',
            'logger',
            'network',
            'physics',
            'profiler',
            'render-graph',
            'render-system',
            'rhi-vk',
            'scene',
            'serialization',

            'miniz',
            'yyjson',
            'tlsf',
        }
    end)

    usage('INTERFACE', function()
        externalincludedirs {
            'include',
        }

        tempest_monolith_interface_apis()

        filter('options:engine-linkage=shared-libs', function()
            uses {
                'assets',
                'core',
                'ecs',
                'event',
                'job',
                'logger',
                'network',
                'physics',
                'profiler',
                'render-graph',
                'render-system',
                'rhi-api',
                'rhi-vk',
                'scene',
                'serialization',
            }
        end)

        uses {
            'assets:includedirs',
            'core:defines',
            'core:includedirs',
            'ecs:includedirs',
            'event:includedirs',
            'job:includedirs',
            'jolt-shim:includedirs',
            'logger:includedirs',
            'network:includedirs',
            'physics:includedirs',
            'profiler:includedirs',
            'render-graph:includedirs',
            'render-system:includedirs',
            'rhi-api:includedirs',
            'rhi-vk:includedirs',
            'scene:includedirs',
            'serialization:includedirs',
        }

        dependson {
            'tempest',
        }

        links {
            'tempest',
        }

        filter('options:engine-linkage=static', function()
            links {
                'scene',
                'render-system',
                'render-graph',
                'rhi-vk',
                'physics',
                'network',
                'assets',
                'serialization',
                'profiler',
                'job',
                'ecs',
                'event',
                'logger',
                'core',

                'glfw',
                'miniz',
                'yyjson',
                'tlsf',
                'tinyexr-shim',
                'jolt-shim',
            }

            uses {
                'vulkan',
            }

            filter({ 'system:windows', 'toolset:not msc*' }, function()
                links {
                    'bcrypt',
                }
            end)

            filter('system:windows', function()
                links {
                    'gdi32',
                    'opengl32',
                    'shell32',
                }
            end)
        end)

        if _OPTIONS['enable-aftermath'] then
            libdirs('dependencies/aftermath/lib/x64')
            links('GFSDK_Aftermath_Lib.x64')
        end

        filter('system:windows', function()
            links {
                'kernel32',
                'user32',
                'Advapi32',
                'Synchronization',
                'ws2_32',
            }
        end)

        filter('system:linux', function()
            links {
                'pthread',
                'dl',
                'X11',
                'atomic',
            }
        end)

        filter('options:enable-lto', function()
            linktimeoptimization 'On'
        end)
    end)

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)
end)

group('Tests', function()
    project('tempest-tests', function()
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
            'tempest',
            'googletest',
        }

        linkgroups 'On'
    end)
end)

local gcc = premake.tools.gcc
local gcc_whole_archive = gcc.wholearchive

if os.target() == 'windows' then
    local msc = premake.tools.msc
    local msc_whole_archive = msc.wholearchive

    gcc.wholearchive = function(cfg)
        local archives = premake.config.getwholearchive(cfg)
        archives = table.translate(archives, function(archive)
            return '-Wl,/WHOLEARCHIVE:' .. archive
        end)
        return archives
    end
end

newoption {
    trigger = 'enable-lto',
    description = 'Enable Link Time Optimization',
    category = 'Tempest Engine',
}
