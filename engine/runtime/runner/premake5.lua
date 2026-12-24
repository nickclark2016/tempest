project('runner', function()
    filter('system:windows', function()
        kind 'WindowedApp'

        links {
            'shell32',
        }
    end)

    filter('system:not windows', function()
        kind 'ConsoleApp'
    end)

    files {
        'src/**.hpp',
        'src/**.cpp',
    }

    uses {
        'tempest',
    }

    filter('options:engine-linkage=static', function()
        uses {
            'game-runtime',
        }
    end)

    filter('not options:engine-linkage=static', function()
        dependson {
            'game-runtime',
        }
    end)
end)