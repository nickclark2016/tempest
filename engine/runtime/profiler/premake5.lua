project('profiler', function()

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

    tempest_runtime_module_api('TEMPEST_PROFILER_API')

    filter({ 'options:engine-linkage=shared-libs', 'system:windows' }, function()
        links { 'ws2_32' }
    end)

    usage('PUBLIC', function()
        uses { 'core' }
    end)

    usage('PRIVATE', function()
        uses { 'miniz' }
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

        links {
            'profiler',
        }

        filter('options:engine-linkage=static', function()
            links { 'miniz' }

            filter('system:windows', function()
                links { 'ws2_32' }
            end)
        end)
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

        tempest_module_dependencies {
            'profiler',
        }

        uses {
            'googletest',
        }

        filter('system:windows', function()
            links { 'ws2_32' }
        end)
    end)
end)
