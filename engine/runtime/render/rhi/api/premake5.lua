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

    tempest_runtime_module_api('TEMPEST_RHI_API_API')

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
            'core',
        }
    end)
end)

group('Tests', function()

end)