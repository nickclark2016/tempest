workspace('tinyexr', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('tinyexr', function()
        kind 'StaticLib'
        language 'C++'
        cppdialect 'C++20'

        files {
            'include/tinyexr/tinyexr.h',
            'src/tinyexr.cc',
        }

        uses { 'miniz' }

        defines {
            'TINYEXR_USE_MINIZ=1',
        }

        usage('PUBLIC', function()
            defines {
                'TINYEXR_USE_MINIZ=1',
            }
        end)

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'tinyexr',
            }

            links {
                'tinyexr',
                'miniz',
            }
        end)
    end)
end)