project('logger', function()
    kind 'StaticLib'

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

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('PUBLIC', function()
        uses { 'api', 'core' }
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
