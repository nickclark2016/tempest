tempest_runtime_module_api_macros = {
    'TEMPEST_ASSETS_API',
    'TEMPEST_CORE_API',
    'TEMPEST_ECS_API',
    'TEMPEST_EVENT_API',
    'TEMPEST_JOB_API',
    'TEMPEST_LOGGER_API',
    'TEMPEST_NETWORK_API',
    'TEMPEST_PHYSICS_API',
    'TEMPEST_PROFILER_API',
    'TEMPEST_RENDER_GRAPH_API',
    'TEMPEST_RENDER_SYSTEM_API',
    'TEMPEST_RHI_VK_API',
    'TEMPEST_SCENE_API',
    'TEMPEST_SERIALIZATION_API',
}

function tempest_module_api(macro_name)
    filter({ 'not options:engine-linkage=static', 'system:windows' }, function()
        defines {
            macro_name .. '=__declspec(dllexport)',
        }
    end)

    filter({ 'not options:engine-linkage=static', 'system:not windows' }, function()
        defines {
            macro_name .. '=__attribute__((visibility("default")))',
        }
    end)

    filter('options:engine-linkage=static', function()
        defines {
            macro_name .. '=',
        }
    end)

    usage('INTERFACE', function()
        filter({ 'not options:engine-linkage=static', 'system:windows' }, function()
            defines {
                macro_name .. '=__declspec(dllimport)',
            }
        end)

        filter('options:engine-linkage=static or not system:windows', function()
            defines {
                macro_name .. '=',
            }
        end)
    end)
end

function tempest_runtime_module_api(macro_name)
    filter('options:engine-linkage=shared-libs', function()
        kind 'SharedLib'

        filter('toolset:clang*', function()
            linker 'lld'
        end)

        filter({ 'toolset:clang', 'system:windows' }, function()
            linkoptions {
                '-Wl,/implib:%{binaries}/%{prj.name}.lib',
            }
        end)
    end)

    filter('not options:engine-linkage=shared-libs', function()
        kind 'StaticLib'
    end)

    filter({ 'not options:engine-linkage=static', 'system:windows' }, function()
        defines {
            macro_name .. '=__declspec(dllexport)',
        }
    end)

    filter({ 'not options:engine-linkage=static', 'system:not windows' }, function()
        defines {
            macro_name .. '=__attribute__((visibility("default")))',
        }
    end)

    filter('options:engine-linkage=static', function()
        defines {
            macro_name .. '=',
        }
    end)

    usage('INTERFACE', function()
        filter({ 'options:engine-linkage=shared-libs', 'system:windows' }, function()
            defines {
                macro_name .. '=__declspec(dllimport)',
            }
        end)

        filter({ 'options:engine-linkage=shared-monolith', 'system:windows' }, function()
            defines {
                macro_name .. '=__declspec(dllexport)',
            }
        end)

        filter({ 'options:engine-linkage=shared-monolith', 'system:not windows' }, function()
            defines {
                macro_name .. '=__attribute__((visibility("default")))',
            }
        end)

        filter('options:engine-linkage=static', function()
            defines {
                macro_name .. '=',
            }
        end)

        filter({ 'options:engine-linkage=shared-libs', 'system:not windows' }, function()
            defines {
                macro_name .. '=',
            }
        end)
    end)
end

function tempest_monolith_interface_apis()
    filter({ 'options:engine-linkage=shared-monolith', 'system:windows' }, function()
        for _, macro_name in ipairs(tempest_runtime_module_api_macros) do
            defines {
                macro_name .. '=__declspec(dllimport)',
            }
        end
    end)

    filter({ 'options:engine-linkage=shared-monolith', 'system:not windows' }, function()
        for _, macro_name in ipairs(tempest_runtime_module_api_macros) do
            defines {
                macro_name .. '=',
            }
        end
    end)

    filter('options:engine-linkage=static', function()
        for _, macro_name in ipairs(tempest_runtime_module_api_macros) do
            defines {
                macro_name .. '=',
            }
        end
    end)
end

function tempest_module_dependencies(modules)
    filter('options:engine-linkage=shared-monolith', function()
        uses {
            'tempest',
        }
    end)

    filter('not options:engine-linkage=shared-monolith', function()
        uses(modules)
    end)
end

group('Engine', function()
    language 'C++'
    cppdialect 'C++20'
    externalwarnings 'Off'
    warnings 'Extra'

    filter('system:windows', function()
        defines {
            'TEMPEST_PLATFORM_WINDOWS',
        }
    end)

    filter('system:linux', function()
        defines {
            'TEMPEST_PLATFORM_LINUX',
        }
    end)

    filter({
        'kind:StaticLib or SharedLib',
        'system:not windows',
    }, function()
        pic 'On'
    end)

    include 'editor/premake5.lua'
    include 'runtime/premake5.lua'
end)