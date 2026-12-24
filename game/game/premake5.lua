project('game-runtime', function()
    filter('options:engine-linkage=static', function()
        kind 'StaticLib'
    end)

    filter('not options:engine-linkage=static', function()
        kind 'SharedLib'
    end)

    files {
        'src/**.cpp',
        'src/**.hpp',
    }

    uses {
        'tempest',
    }

    usage('PUBLIC', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        links {
            'game-runtime',
        }
    end)
end)