project('rhi-vk', function()

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
        'src',
    }

    tempest_runtime_module_api('TEMPEST_RHI_VK_API')

    usage('PRIVATE', function()
        uses {
            'logger',
        }
    end)

    filter('options:debug-shaders', function()
        defines {
            'TEMPEST_DEBUG_SHADERS',
        }
    end)

    usage('rhi-vk:includedirs', function()
        uses {
            'vma',
            'vulkan',
        }

        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'rhi-vk:includedirs',
        }

        links {
            'rhi-vk',
        }

        filter('options:engine-linkage=static', function()
            links {
                'logger',
            }
        end)
    end)

    usage('PUBLIC', function()
        uses {
            'core',
            'rhi-api',
            'vma',
            'vulkan',
        }
    end)
end)

group('Tests', function()
    project('rhi-vk-tests', function()
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
            'tests/**.hpp',
            'tests/shaders/**.slang',
        }

        includedirs {
            '%{cfg.objdir}/shaders',
        }

        local function touch_cmd(file)
            if _ACTION and _ACTION:startswith('vs') then
                return 'powershell -NoProfile -Command "(Get-Item \'' .. file .. '\').LastWriteTime = Get-Date"'
            else
                return 'touch ' .. file
            end
        end

        filter('files:tests/shaders/test_compute.slang', function()
            buildmessage 'Compiling %{file.relpath}'
            buildcommands {
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -entry CSMain -stage compute -fvk-use-entrypoint-name -source-embed-style u32 -source-embed-name test_compute_spv -o %{!cfg.objdir}/shaders/test_compute.comp.h',
                touch_cmd('%{!cfg.objdir}/shaders/test_compute.comp.h'),
            }
            buildoutputs {
                '%{!cfg.objdir}/shaders/test_compute.comp.h',
            }
        end)

        filter('files:tests/shaders/test_raster.slang', function()
            buildmessage 'Compiling %{file.relpath}'
            buildcommands {
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -entry VSMain -stage vertex -fvk-use-entrypoint-name -source-embed-style u32 -source-embed-name test_raster_vs_spv -o %{!cfg.objdir}/shaders/test_raster.vert.h',
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -entry FSMain -stage fragment -fvk-use-entrypoint-name -source-embed-style u32 -source-embed-name test_raster_fs_spv -o %{!cfg.objdir}/shaders/test_raster.frag.h',
                touch_cmd('%{!cfg.objdir}/shaders/test_raster.vert.h'),
                touch_cmd('%{!cfg.objdir}/shaders/test_raster.frag.h'),
            }
            buildoutputs {
                '%{!cfg.objdir}/shaders/test_raster.vert.h',
                '%{!cfg.objdir}/shaders/test_raster.frag.h',
            }
        end)

        filter('files:tests/shaders/test_bindless.slang', function()
            buildmessage 'Compiling %{file.relpath}'
            buildcommands {
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -entry compute_sample -stage compute -fvk-use-entrypoint-name -source-embed-style u32 -source-embed-name test_bindless_sample_spv -o %{!cfg.objdir}/shaders/test_bindless_sample.comp.h',
                '%{!assets.slang.compiler} %{!file.abspath} -target spirv -capability SPIRV_1_5 -entry compute_storage_write -stage compute -fvk-use-entrypoint-name -source-embed-style u32 -source-embed-name test_bindless_storage_spv -o %{!cfg.objdir}/shaders/test_bindless_storage.comp.h',
                touch_cmd('%{!cfg.objdir}/shaders/test_bindless_sample.comp.h'),
                touch_cmd('%{!cfg.objdir}/shaders/test_bindless_storage.comp.h'),
            }
            buildoutputs {
                '%{!cfg.objdir}/shaders/test_bindless_sample.comp.h',
                '%{!cfg.objdir}/shaders/test_bindless_storage.comp.h',
            }
        end)

        tempest_module_dependencies {
            'rhi-vk',
            'render-graph',
        }

        uses {
            'googletest',
            'glfw',
        }
    end)
end)
