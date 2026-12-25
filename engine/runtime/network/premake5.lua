project('network', function()

    files {
        'include/**.hpp',
        'src/**.cpp',
        'src/**.hpp',
    }

    includedirs {
        'include',
    }

    filter('toolset:msc*', function()
        buildoptions {
            '/wd4324',
        }
    end)

    tempest_runtime_module_api('TEMPEST_NETWORK_API')

    filter({ 'options:engine-linkage=shared-libs', 'system:windows' }, function()
        links { 'ws2_32' }
    end)

    usage('PUBLIC', function()
        uses { 'core' }
    end)

    usage('network:includedirs', function()
        externalincludedirs {
            'include',
        }
    end)

    usage('INTERFACE', function()
        uses {
            'network:includedirs',
        }

        links {
            'network',
        }

        filter({ 'options:engine-linkage=static', 'system:windows' }, function()
            links { 'ws2_32' }
        end)
    end)
end)

group('Tests', function()
    project('network-tests', function()
        tags { 'non-gpu-test' }
        kind 'ConsoleApp'

        files {
            'tests/**.cpp',
        }

        includedirs {
            'include',
        }

        tempest_module_dependencies {
            'network',
        }

        uses {
            'googletest',
        }
    end)
end)
