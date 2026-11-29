project('api', function()
    kind 'None'

    files {
        'include/**.hpp',
    }

    includedirs {
        'include',
    }

    usage('api:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        dependson {
            'api',
        }

        filter('options:shared-engine', function()
            defines {
                'TEMPEST_SHARED_LIB',
            }
        end)

        uses {
            'api:includedirs',
        }
    end)
end)