cmake_minimum_required(VERSION 3.25)

project(7taskbar VERSION 1.3.0 LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "7taskbar se compile uniquement avec MSVC (Visual Studio 2022).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Runtime statique : l'exécutable ne dépend pas du redistribuable Visual C++.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(SEVENTASKBAR_BUILD_TESTS "Compiler les tests" ON)
option(SEVENTASKBAR_BUILD_TOOLS "Compiler les outils de développement" ON)

add_library(project_options INTERFACE)
target_compile_options(project_options INTERFACE /W4 /WX /permissive- /utf-8)
target_compile_definitions(project_options INTERFACE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

# Logique pure, sans Win32 : c'est la partie couverte par les tests.
add_library(taskbar_core STATIC
    src/core/command_line.cpp
    src/core/config.cpp
    src/core/restore_state.cpp
    src/core/tray_snapshot.cpp)
target_include_directories(taskbar_core PUBLIC src)
# Bibliothèques externes : traitées comme en-têtes système, hors avertissements.
target_include_directories(taskbar_core SYSTEM PUBLIC third_party)
target_link_libraries(taskbar_core PUBLIC project_options)

# Dessin et icônes : partagés avec l'outil d'aperçu.
add_library(taskbar_render STATIC
    src/render/aero_glass.cpp
    src/render/aero_panel.cpp
    src/render/app_icon.cpp
    src/render/bar_background.cpp
    src/render/buttons.cpp
    src/render/calendar_paint.cpp
    src/render/flyout_paint.cpp
    src/render/gradients.cpp
    src/render/hide_button_paint.cpp
    src/render/jump_menu_paint.cpp
    src/render/notification_paint.cpp
    src/render/orb.cpp
    src/render/panel_text.cpp
    src/render/peek_paint.cpp
    src/render/show_desktop_paint.cpp
    src/render/surface.cpp
    src/render/volume_paint.cpp
    src/render/window_frame.cpp
    src/shell/accent.cpp
    src/shell/icons.cpp)
target_link_libraries(taskbar_render PUBLIC taskbar_core
    user32 gdi32 shell32 ole32 propsys windowscodecs d3d11 dxgi d2d1
    dwmapi runtimeobject dcomp dwrite dxguid)

add_executable(7taskbar WIN32
    src/main.cpp
    src/appbar/appbar.cpp
    src/appbar/native_taskbar.cpp
    src/appbar/watchdog.cpp
    src/render/backdrop.cpp
    src/render/glass.cpp
    src/render/renderer.cpp
    src/shell/apps.cpp
    src/shell/capture_thread.cpp
    src/shell/config_store.cpp
    src/shell/journal.cpp
    src/shell/language.cpp
    src/shell/local_files.cpp
    src/shell/native_surface.cpp
    src/shell/openshell_button.cpp
    src/shell/screen_capture.cpp
    src/shell/startup.cpp
    src/shell/system_info.cpp
    src/shell/system_tools.cpp
    src/shell/volume_control.cpp
    src/shell/volume_sample.cpp
    src/shell/wallpaper.cpp
    src/shell/window_capture.cpp
    src/shell/window_actions.cpp
    src/shell/window_query.cpp
    src/shell/wireless.cpp
    src/ui/bar_window.cpp
    src/tray/notify_settings_reader.cpp
    src/tray/tray_host.cpp
    src/tray/tray_store.cpp
    src/ui/button_list.cpp
    src/ui/button_tip.cpp
    src/ui/calendar_window.cpp
    src/ui/frame_pacer.cpp
    src/ui/jump_menu.cpp
    src/ui/layer_window.cpp
    src/ui/maximized_refresh.cpp
    src/ui/native_hide_button.cpp
    src/ui/notification_area.cpp
    src/ui/overflow_window.cpp
    src/ui/panel_window.cpp
    src/ui/peek_window.cpp
    src/ui/thumbnail_flyout.cpp
    src/ui/popup_menu.cpp
    src/ui/resize_guard.cpp
    src/ui/settings_window.cpp
    src/ui/volume_window.cpp
    src/7taskbar.manifest
    src/7taskbar.rc)
target_link_libraries(7taskbar PRIVATE taskbar_render comctl32 comdlg32 iphlpapi oleaut32
    taskschd secur32 winmm wlanapi)

# Surveillance : programme séparé, à côté de 7taskbar.exe, qui restaure la barre
# native si 7taskbar est arrêté de force.
add_executable(7taskbar-garde WIN32
    src/guard/main.cpp
    src/appbar/native_taskbar.cpp
    src/7taskbar.rc)
target_link_libraries(7taskbar-garde PRIVATE taskbar_core user32 shell32 ole32)
add_dependencies(7taskbar 7taskbar-garde)

if(SEVENTASKBAR_BUILD_TOOLS)
    add_executable(render_preview tools/preview/main.cpp)
    target_link_libraries(render_preview PRIVATE taskbar_render)
endif()

if(SEVENTASKBAR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
