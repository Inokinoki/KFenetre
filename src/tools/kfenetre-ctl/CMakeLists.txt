# kfenetre-ctl: CLI to start/stop/inspect a session and to restore Explorer (Win32 only, no Qt).
add_library(KFenetreCtlCore STATIC ctloptions.cpp)
add_library(KFenetre::CtlCore ALIAS KFenetreCtlCore)
target_include_directories(KFenetreCtlCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
kfenetre_target_defaults(KFenetreCtlCore)

if(WIN32 AND KFENETRE_BUILD_EXPLORER)
    add_executable(kfenetre-ctl main_win.cpp)
    target_link_libraries(kfenetre-ctl PRIVATE KFenetre::CtlCore KFenetre::Core KFenetre::Explorer user32 shell32)
    target_compile_definitions(kfenetre-ctl PRIVATE UNICODE _UNICODE)
    kfenetre_target_defaults(kfenetre-ctl)
    install(TARGETS kfenetre-ctl RUNTIME DESTINATION bin)
endif()
