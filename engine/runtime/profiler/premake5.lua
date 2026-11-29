project('profiler', function()
    kind 'StaticLib'

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
        'web/**.html',
        'web/**.css',
        'web/**.js',
    }

    includedirs {
        'include',
    }

    filter('files:web/index.html', function()
        buildmessage 'Embedding web assets from %{file.relpath}'
        buildcommands {
            'premake5 --file=%{!wks.basedir}/premake5.lua embed-web-assets',
        }
        buildoutputs {
            '%{!wks.basedir}/engine/runtime/profiler/src/web_assets.cpp',
        }
        buildinputs {
            '%{!wks.basedir}/engine/runtime/profiler/web/styles.css',
            '%{!wks.basedir}/engine/runtime/profiler/web/app.js',
        }
    end)

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)

    filter('options:shared-engine', function()
        defines {
            'TEMPEST_API_EXPORT',
        }
    end)

    usage('PUBLIC', function()
        uses { 'api', 'core', 'miniz' }
    end)

    usage('profiler:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'profiler:includedirs',
        }

        dependson {
            'profiler',
        }

        links {
            'profiler',
        }
    end)
end)

group('Tests', function()
    project('profiler-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        includedirs {
            'include',
        }

        uses {
            'tempest',
            'googletest',
        }

        filter('system:windows', function()
            links { 'ws2_32' }
        end)

        filter('system:linux', function()
            links { 'X11' }
            linkgroups 'On'
        end)
    end)
end)
