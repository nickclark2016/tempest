workspace('miniz', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('miniz', function()
        kind 'StaticLib'
        language 'C'
        cdialect 'C11'

        files {
            'include/miniz/miniz.h',
            'src/miniz.c',
        }

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'miniz',
            }

            links {
                'miniz',
            }
        end)
    end)
end)
