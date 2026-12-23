project('rhi-api', function()
    kind 'None'

    files {
        'include/**.hpp',
    }

    includedirs {
        'include',
    }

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
    end)

    usage('PUBLIC', function()
        uses {
            'core',
        }
    end)
end)

group('Tests', function()

end)
