# Platform-neutral session logic (state machines, option parsing).
add_library(KFenetreSessionCore STATIC
    watchdogpolicy.cpp
    sessionoptions.cpp
)
add_library(KFenetre::SessionCore ALIAS KFenetreSessionCore)
target_include_directories(KFenetreSessionCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
kfenetre_target_defaults(KFenetreSessionCore)

# Win32 launcher/watchdog (plain Win32, no Qt, so it survives whatever breaks the shell).
if(WIN32 AND KFENETRE_BUILD_EXPLORER)
    add_executable(kfenetre-session WIN32 main_win.cpp)
    target_link_libraries(kfenetre-session PRIVATE KFenetre::SessionCore KFenetre::Explorer user32 shell32)
    target_compile_definitions(kfenetre-session PRIVATE UNICODE _UNICODE)
    kfenetre_target_defaults(kfenetre-session)
    install(TARGETS kfenetre-session RUNTIME DESTINATION bin)
endif()
