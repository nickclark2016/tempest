project('game-editor', function()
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
        'editor-core',
        'game-runtime',
    }

    usage('INTERFACE', function()
        links {
            'game-editor',
        }
    end)
end)