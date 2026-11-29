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

    dependson {
        'game-runtime',
    }
end)