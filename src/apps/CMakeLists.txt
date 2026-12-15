# kfenetre-appsync: Start Menu + shell:AppsFolder -> .desktop files for KService/kickoff.
# The core (naming, escaping, desktop entry and menu text) is platform-neutral and unit-tested.
add_library(KFenetreAppSyncCore STATIC appsync_core.cpp watch_core.cpp)
add_library(KFenetre::AppSyncCore ALIAS KFenetreAppSyncCore)
target_include_directories(KFenetreAppSyncCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
kfenetre_target_defaults(KFenetreAppSyncCore)

if(WIN32 AND KFENETRE_BUILD_APPS)
    add_executable(kfenetre-appsync main_win.cpp)
    target_link_libraries(kfenetre-appsync PRIVATE KFenetre::AppSyncCore ole32 oleaut32 shell32 shlwapi windowscodecs uuid propsys user32)
    target_compile_definitions(kfenetre-appsync PRIVATE UNICODE _UNICODE)
    kfenetre_target_defaults(kfenetre-appsync)
    install(TARGETS kfenetre-appsync RUNTIME DESTINATION bin)
endif()
