add_library(KFenetreCore STATIC
    mode.cpp
    windowsbuild.cpp
)
add_library(KFenetre::Core ALIAS KFenetreCore)
target_include_directories(KFenetreCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
kfenetre_target_defaults(KFenetreCore)
