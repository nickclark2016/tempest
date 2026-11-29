project('game-editor', function()
    kind 'SharedLib'

    files {
        'src/**.cpp',
        'src/**.hpp',
    }

    uses {
        'tempest',
        'editor-core',
        'game-runtime',
    }
end)