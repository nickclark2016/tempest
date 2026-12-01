group('Vendor', function()
    local deps = {
        'vulkan',
        'glfw',
        'googletest',
        'vma',
        'imgui',
        'jolt',
        'miniz',
        'yyjson',
        'stb',
        'tinyexr',
        'tlsf',
    }

    local fetch_options = {
        inherit = true,
        config_map = {
            ['RelWithDebugInfo'] = 'Release',
        },
    }

    for _, dep in ipairs(deps) do
        fetch(dep, { path = './' .. dep }, fetch_options)
    end

    filter({
        'kind:StaticLib or SharedLib',
        'system:not windows',
    }, function()
        pic 'On'
    end)

    if _OPTIONS['enable-aftermath'] then
        fetch('aftermath', { path = './aftermath-premake5.lua' }, fetch_options)
    end
end)
