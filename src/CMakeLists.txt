add_subdirectory(core)

if(KFENETRE_BUILD_EXPLORER)
    add_subdirectory(explorer)
endif()

add_subdirectory(tools/kfenetre-ctl)
add_subdirectory(apps)

if(KFENETRE_BUILD_SESSION)
    add_subdirectory(session)
endif()

if(KFENETRE_BUILD_APPBAR)
    add_subdirectory(appbar)
endif()

# Win32 / Qt modules are added here as they gain code (M1+):
# explorer, appbar, windowsystem, taskmanager, private-api, apps, tray,
# notifications, runners/windowssearch, applets-backends, tools/kfenetre-ctl
