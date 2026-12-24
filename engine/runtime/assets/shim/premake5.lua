project('tinyexr-shim', function()
    kind 'SharedLib'

    files {
        'src/**.cpp',
        'include/**.hpp',
    }

    includedirs {
        'include',
    }

    defines {
        'TINYEXR_SHIM_EXPORTS',
    }

    filter('toolset:clang*', function()
        linker 'lld'
    end)

    filter({ 'toolset:clang', 'system:windows' }, function()
        linkoptions {
            '-Wl,/implib:%{binaries}/tinyexr-shim.lib',
        }

        filter('action:not vs*', function()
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

    uses {
        'tinyexr',
    }

    usage('tinyexr-shim:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'tinyexr-shim:includedirs',
        }

        dependson {
            'tinyexr-shim',
        }

        links {
            'tinyexr-shim',
        }
    end)
end)
