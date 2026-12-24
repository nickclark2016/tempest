workspace('glfw', function()
    configurations { 'Debug', 'Release' }
    platforms { 'x64' }

    project('glfw', function()
        filter('options:engine-linkage=static', function()
            kind 'StaticLib'
        end)

        filter('not options:engine-linkage=static', function()
            kind 'SharedLib'
            defines {
                '_GLFW_BUILD_DLL',
            }
        end)

        language 'C'
        cdialect 'C11'
        targetname 'glfw'

        files {
            'include/GLFW/glfw3.h',
            'include/GLFW/glfw3native.h',
            'src/glfw_config.h',
            'src/context.c',
            'src/init.c',
            'src/input.c',
            'src/monitor.c',
            'src/vulkan.c',
            'src/window.c',
        }

        filter('system:windows', function()
            systemversion 'latest'
            staticruntime 'Off'

            files {
                'src/egl_context.c',
                'src/osmesa_context.c',
                'src/wgl_context.c',
                'src/win32_init.c',
                'src/win32_joystick.c',
                'src/win32_joystick.h',
                'src/win32_monitor.c',
                'src/win32_platform.h',
                'src/win32_time.c',
                'src/win32_time.h',
                'src/win32_thread.c',
                'src/win32_thread.h',
                'src/win32_window.c',
            }

            defines {
                '_GLFW_WIN32',
                '_CRT_SECURE_NO_WARNINGS',
            }

            filter('not options:engine-linkage=static', function()
                links {
                    'gdi32',
                    'kernel32',
                    'opengl32',
                    'shell32',
                    'user32',
                }
            end)

            filter({ 'action:not vs*', 'toolset:not msc*' }, function()
                filter('configurations:Debug', function()
                    links { 'msvcrtd' }
                end)

                filter('configurations:not Debug', function()
                    links { 'msvcrt' }
                end)
            end)
        end)

        filter('system:linux', function()
            files {
                'src/egl_context.c',
                'src/glx_context.c',
                'src/osmesa_context.c',
                'src/linux_joystick.c',
                'src/posix_thread.c',
                'src/posix_thread.h',
                'src/posix_time.c',
                'src/posix_time.h',
                'src/x11_init.c',
                'src/x11_monitor.c',
                'src/x11_window.c',
                'src/xkb_unicode.c',
            }

            defines {
                '_GLFW_X11',
            }

            filter('not options:engine-linkage=static', function()
                defines {
                    'BUILD_SHARED_LIBS',
                }
            end)

            pic 'On'
        end)

        filter('toolset:clang', function()
            linker 'lld'
        end)

        usage('PUBLIC', function()
            filter('system:linux', function()
                links { 'X11' }
            end)
        end)

        usage('INTERFACE', function()
            externalincludedirs {
                'include',
            }

            dependson {
                'glfw',
            }

            links {
                'glfw',
            }

            filter({ 'options:engine-linkage=static', 'system:windows', 'kind:ConsoleApp or WindowedApp or SharedLib' }, function()
                links {
                    'gdi32',
                    'kernel32',
                    'opengl32',
                    'shell32',
                    'user32',
                }
            end)
        end)
    end)
end)
