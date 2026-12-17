# Companion/hide-mode control of Explorer's taskbar (Win32 only).
if(WIN32)
    add_library(KFenetreExplorer STATIC taskbar_win.cpp)
    add_library(KFenetre::Explorer ALIAS KFenetreExplorer)
    target_include_directories(KFenetreExplorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(KFenetreExplorer PUBLIC user32 shell32)
    kfenetre_target_defaults(KFenetreExplorer)
endif()
