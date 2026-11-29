project('jolt-shim', function()
    kind 'SharedLib'

    files {
        'src/**.cpp',
        'include/**.hpp',
    }

    includedirs {
        'include',
    }

    defines {
        'JOLT_SHIM_EXPORTS',
        'JPH_CROSS_PLATFORM_DETERMINISTIC',
    }

    filter('configurations:Debug', function()
        optimize 'Off'
        defines {
            'JPH_ENABLE_ASSERTS',
        }
    end)

    filter({ 'toolset:clang', 'system:windows', 'action:not vs*' }, function()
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

    uses {
        'jolt',
    }

    usage('jolt-shim:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'jolt-shim:includedirs',
        }

        dependson {
            'jolt-shim',
        }

        links {
            'jolt-shim',
        }
    end)
end)

group('Tests', function()
    project('jolt-shim-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        includedirs {
            'include',
        }

        uses {
            'jolt-shim',
            'tempest',
            'core',
            'job',
            'logger',
            'googletest',
        }

        filter('system:linux', function()
            links { 'pthread', 'dl', 'atomic' }
        end)
    end)
end)
