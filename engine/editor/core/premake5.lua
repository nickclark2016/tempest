project('editor-core', function()
    filter('options:engine-linkage=static', function()
        kind 'StaticLib'
    end)

    filter('not options:engine-linkage=static', function()
        kind 'SharedLib'
    end)

    tempest_module_api('TEMPEST_EDITOR_API')

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
        'shaders/**.slang',
    }

    prebuildcommands {
        '{MKDIR} "%{wks.basedir}/assets/shaders/editor"',
    }

    uses {
        'tempest',
        'imgui',
        'glfw',
        'server',
    }

    usage('PUBLIC', function()
        uses {
            'tempest',
            'imgui',
            'glfw',
            'server',
        }

        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        links {
            'editor-core',
        }
    end)

    filter('files:shaders/**.slang', function()
        buildmessage 'Compiling %{file.relpath}'

        filter('options:debug-shaders', function()
            buildcommands {
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/editor/%{file.basename}.vert.spv -entry VSMain -O0 -g3',
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/editor/%{file.basename}.frag.spv -entry FSMain -O0 -g3',
            }
        end)

        filter('options:not debug-shaders', function()
            filter('configurations:Release', function()
                buildcommands {
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/editor/%{file.basename}.vert.spv -entry VSMain -O3',
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/editor/%{file.basename}.frag.spv -entry FSMain -O3',
                }
            end)

            filter('configurations:not Release', function()
                buildcommands {
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/editor/%{file.basename}.vert.spv -entry VSMain -O3 -g3',
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/editor/%{file.basename}.frag.spv -entry FSMain -O3 -g3',
                }
            end)
        end)

        buildoutputs {
            '%{!wks.basedir}/assets/shaders/editor/%{file.basename}.vert.spv',
            '%{!wks.basedir}/assets/shaders/editor/%{file.basename}.frag.spv'
        }
    end)
end)

group('Tests', function()
    project('editor-core-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
            'tests/**.hpp',
        }

        includedirs {
            'include',
        }

        uses {
            'googletest',
            'editor-core',
            'tempest',
            'imgui',
            'glfw',
        }

        filter('options:engine-linkage=static', function()
            uses {
                'game-runtime',
            }
        end)
    end)
end)