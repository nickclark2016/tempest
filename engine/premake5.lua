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

newoption {
    trigger = 'shared-engine',
    description = 'Build the engine as a shared library',
    category = 'Tempest Engine'
}