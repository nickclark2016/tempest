project('tlsf', function()
    kind 'StaticLib'
    language 'C'
    cdialect 'C11'

    files {
        'include/tlsf/tlsf.h',
        'src/tlsf.c',
    }

    includedirs {
        'include/tlsf',
    }

    usage('INTERFACE', function()
        externalincludedirs {
            'include',
        }

        dependson {
            'tlsf',
        }

        links {
            'tlsf',
        }
    end)
end)