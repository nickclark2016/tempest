project('editor-entrypoint', function()
    debugdir '%{wks.basedir}'

    filter('system:not windows', function()
        kind 'ConsoleApp'
        linkgroups 'On'
    end)

    filter('system:windows', function()
        kind 'WindowedApp'

        links {
            'shell32',
        }
    end)

    files {
        'src/**.cpp',
        'src/**.hpp',
    }

    uses {
        'tempest',
        'editor-core',
    }

    filter('options:engine-linkage=static', function()
        uses {
            'game-runtime',
            'game-editor',
        }
    end)

    filter('not options:engine-linkage=static', function()
        dependson {
            'game-editor',
            'game-runtime',
        }
    end)

    if _OPTIONS['enable-aftermath'] then
        uses 'aftermath-runtime'
    end
end)