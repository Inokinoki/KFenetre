# Platform-neutral session logic (state machines). The Win32 launcher
# (kfenetre-session.exe) is added under if(WIN32) in M2.
add_library(KFenetreSessionCore STATIC
    watchdogpolicy.cpp
)
add_library(KFenetre::SessionCore ALIAS KFenetreSessionCore)
target_include_directories(KFenetreSessionCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
kfenetre_target_defaults(KFenetreSessionCore)
