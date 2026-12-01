workspace('aftermath', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('aftermath', function()
        kind 'Utility'
        language 'C++'
        cppdialect 'C++20'

        location 'aftermath'

        usage('INTERFACE', function()
            externalincludedirs('aftermath/include')
            libdirs('aftermath/lib/x64')
            links('GFSDK_Aftermath_Lib.x64')
        end)

        usage('aftermath-runtime', function()
            postbuildcommands {
                '{COPYFILE} aftermath/lib/x64/GFSDK_Aftermath_Lib.x64.dll %{cfg.targetdir}',
            }
        end)
    end)
end)