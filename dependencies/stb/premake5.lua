workspace('stb', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('stb', function()
        kind 'Utility'
        language 'C'
        cdialect 'C11'

        files {
            'include/**.h',
        }

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }
        end)
    end)
end)
