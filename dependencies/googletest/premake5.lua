workspace('googletest', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('googletest', function()
        kind 'StaticLib'
        language 'C++'
        cppdialect 'C++20'

        files {
            './src/gmock-all.cc',
            './src/gtest-all.cc',
        }

        includedirs {
            '.',
            './include',
        }

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'googletest',
            }

            links {
                'googletest',
            }
        end)
    end)
end)
