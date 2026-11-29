project('game-runtime', function()
    kind 'SharedLib'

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