workspace('yyjson', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('yyjson', function()
        kind 'StaticLib'
        language 'C'
        cdialect 'C11'

        files {
            'include/yyjson.h',
            'src/yyjson.c',
        }

        includedirs {
            'include',
        }

        warnings 'Off'

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'yyjson',
            }

            links {
                'yyjson',
            }
        end)
    end)
end)
