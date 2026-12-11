cmake_minimum_required(VERSION 3.20)
project(KFenetre VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ECM is required for the Qt/KF6 modules (Windows/Craft builds) but optional for
# the platform-neutral cores, so they stay buildable on any dev host.
find_package(ECM 6.0.0 QUIET NO_MODULE)
if(ECM_FOUND)
    set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
endif()

option(KFENETRE_BUILD_TESTS "Build unit tests" ON)
option(KFENETRE_WERROR "Treat warnings as errors in KFenetre code" OFF)

# Per-module switches. Win32 modules are only meaningful on Windows.
option(KFENETRE_BUILD_SESSION "Build kfenetre-session" ON)
option(KFENETRE_BUILD_EXPLORER "Build companion-mode Explorer control" ${WIN32})
option(KFENETRE_BUILD_APPBAR "Build AppBar panel placement" ${WIN32})
option(KFENETRE_BUILD_TASKMANAGER "Build libtaskmanager Windows backend" ${WIN32})
option(KFENETRE_BUILD_APPS "Build kfenetre-appsync" ${WIN32})
option(KFENETRE_BUILD_TRAY "Build kfenetre-trayhost" ${WIN32})

function(kfenetre_target_defaults target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
        if(KFENETRE_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(KFENETRE_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

if(KFENETRE_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(src)
if(KFENETRE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
