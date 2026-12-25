project('render-system', function()

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
        -- Shaders
        'shaders/**.slang',
    }

    includedirs {
        'include',
    }

    prebuildcommands {
        '{MKDIR} "%{wks.basedir}/assets/shaders/engine"',
    }

    tempest_runtime_module_api('TEMPEST_RENDER_SYSTEM_API')

    usage('PUBLIC', function()
        uses {
            'core',
            'ecs',
            'event',
            'job',
            'logger',
            'assets',
            'profiler',
            'rhi-api',
            'render-graph',
        }
    end)

    usage('PRIVATE', function()
        uses {
            'vulkan',
            'rhi-vk',
        }
    end)

    usage('render-system:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'render-system:includedirs',
        }

        links {
            'render-system',
        }

        filter('options:engine-linkage=static', function()
            links {
                'rhi-vk',
                'tinyexr-shim',
            }
        end)
    end)

    premake.override(premake.fileconfig, "new", function(base, node, prj)
        local fcfg = base(node, prj)
        fcfg.terms.tags = table.shallowcopy(prj.terms.tags or {})
        for _, block in ipairs(prj.blocks or {}) do
            if block.tags then
                local basedir = block._basedir or prj.location or "."
                local rel = path.getrelative(basedir, fcfg.abspath)
                local m = premake.criteria.matches(block._criteria, { files = rel })
                if m then
                    for _, tag in ipairs(block.tags) do
                        table.insert(fcfg.terms.tags, tag)
                    end
                end
            end
        end
        return fcfg
    end)

    filter('files:shaders/raster/zprepass_opaque.slang or files:shaders/raster/shadow_depth_opaque.slang', function()
        tags { 'vertex-only' }
    end)

    filter('files:shaders/raster/**.slang', function()
        buildmessage 'Compiling %{file.relpath}'
        buildinputs {
            'shaders/common/**.slang',
        }

        filter('tags:vertex-only', function()
            filter('options:debug-shaders', function()
                buildcommands {
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv -entry VSMain -O0 -g3 -Wno-39001',
                }
            end)

            filter('options:not debug-shaders', function()
                filter('configurations:Release', function()
                    buildcommands {
                        '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv -entry VSMain -O3 -Wno-39001',
                    }
                end)

                filter('configurations:not Release', function()
                    buildcommands {
                        '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv -entry VSMain -O3 -g3 -Wno-39001',
                    }
                end)
            end)

            buildoutputs {
                '%{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv',
            }
        end)

        filter('tags:not vertex-only', function()
            filter('options:debug-shaders', function()
                buildcommands {
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv -entry VSMain -O0 -g3 -Wno-39001',
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.frag.spv -entry FSMain -O0 -g3 -Wno-39001',
                }
            end)

            filter('options:not debug-shaders', function()
                filter('configurations:Release', function()
                    buildcommands {
                        '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv -entry VSMain -O3 -Wno-39001',
                        '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.frag.spv -entry FSMain -O3 -Wno-39001',
                    }
                end)

                filter('configurations:not Release', function()
                    buildcommands {
                        '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv -entry VSMain -O3 -g3 -Wno-39001',
                        '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.frag.spv -entry FSMain -O3 -g3 -Wno-39001',
                    }
                end)
            end)

            buildoutputs {
                '%{!wks.basedir}/assets/shaders/engine/%{file.basename}.vert.spv',
                '%{!wks.basedir}/assets/shaders/engine/%{file.basename}.frag.spv',
            }
        end)
    end)

    filter('files:shaders/compute/**.slang', function()
        buildmessage 'Compiling %{file.relpath}'
        buildinputs {
            'shaders/common/**.slang',
        }

        filter('options:debug-shaders', function()
            buildcommands {
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.comp.spv -entry CSMain -O0 -g3',
            }
        end)

        filter('options:not debug-shaders', function()
            filter('configurations:Release', function()
                buildcommands {
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.comp.spv -entry CSMain -O3',
                }
            end)

            filter('configurations:not Release', function()
                buildcommands {
                    '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -fvk-use-entrypoint-name -o %{!wks.basedir}/assets/shaders/engine/%{file.basename}.comp.spv -entry CSMain -O3 -g3',
                }
            end)
        end)

        buildoutputs {
            '%{!wks.basedir}/assets/shaders/engine/%{file.basename}.comp.spv',
        }
    end)

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324', -- 'structure was padded due to alignment specifier'
        }
    end)
end)

group('Tests', function()
    project('render-system-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
            'tests/**.hpp',
        }

        includedirs {
            'include',
        }

        tempest_module_dependencies {
            'render-system',
            'rhi-vk',
        }

        uses {
            'googletest',
            'glfw',
        }

        filter('system:windows', function()
            links { 'user32' }
        end)

        linkgroups 'On'
    end)
end)
