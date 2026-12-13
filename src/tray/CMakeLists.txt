# kfenetre-tray: Win32 notification-area host (Shell_TrayWnd) bridged to StatusNotifierItem on D-Bus,
# plus a minimal org.kde.StatusNotifierWatcher (the kded module is not available on Windows).
cmake_minimum_required(VERSION 3.16)
project(kfenetre-tray CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(ECM REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)
find_package(KF6StatusNotifierItem REQUIRED)
add_executable(kfenetre-tray WIN32 main.cpp)
target_link_libraries(kfenetre-tray PRIVATE Qt6::Widgets Qt6::DBus KF6::StatusNotifierItem user32 gdi32 shell32)
install(TARGETS kfenetre-tray RUNTIME DESTINATION bin)
