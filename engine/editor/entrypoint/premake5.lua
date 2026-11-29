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

    dependson {
        'game-editor',
        'game-runtime',
    }

    if _OPTIONS['enable-aftermath'] then
        uses 'aftermath-runtime'
    end
end)