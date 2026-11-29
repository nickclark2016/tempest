project('rhi-api', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('rhi-api:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'rhi-api:includedirs',
        }

        dependson {
            'rhi-api',
        }

        links {
            'rhi-api',
        }
    end)

    usage('PUBLIC', function()
        uses {
            'api',
            'core',
        }
    end)
end)

group('Tests', function()

end)