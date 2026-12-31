add_executable(core_tests
    core_tests.cpp)
target_link_libraries(core_tests PRIVATE taskbar_core)
# Le fichier d'exemple du dépôt doit rester identique à la configuration générée.
target_compile_definitions(core_tests PRIVATE
    SEVENTASKBAR_EXAMPLE_CONFIG="${PROJECT_SOURCE_DIR}/config.example.json")

add_test(NAME core_tests COMMAND core_tests)

# Hôte de la zone de notification, avec de vraies fenêtres sur un bureau séparé.
add_executable(tray_host_tests
    tray_host_tests.cpp
    ../src/appbar/native_taskbar.cpp
    ../src/shell/local_files.cpp
    ../src/tray/tray_host.cpp
    ../src/tray/tray_store.cpp)
target_link_libraries(tray_host_tests PRIVATE taskbar_render)
add_test(NAME tray_host_tests COMMAND tray_host_tests)
set_tests_properties(tray_host_tests PROPERTIES TIMEOUT 60)

# Aperçu : à qui vont les clics, avec de vraies fenêtres sur un bureau séparé.
add_executable(peek_tests
    peek_tests.cpp
    ../src/ui/peek_window.cpp)
target_link_libraries(peek_tests PRIVATE taskbar_render)
add_test(NAME peek_tests COMMAND peek_tests)
set_tests_properties(peek_tests PROPERTIES TIMEOUT 60)

# Fil de capture des fenêtres sous la barre, avec un faux Windows qui peut se bloquer.
add_executable(capture_tests
    capture_tests.cpp
    ../src/shell/capture_thread.cpp)
target_link_libraries(capture_tests PRIVATE taskbar_render)
add_test(NAME capture_tests COMMAND capture_tests)
set_tests_properties(capture_tests PROPERTIES TIMEOUT 60)

# Volume : casque branché et débranché, avec de faux appareils audio.
add_executable(volume_tests
    volume_tests.cpp
    ../src/shell/volume_control.cpp)
target_link_libraries(volume_tests PRIVATE taskbar_render)
add_test(NAME volume_tests COMMAND volume_tests)
set_tests_properties(volume_tests PROPERTIES TIMEOUT 60)

# Symboles de la zone de notification : dessinés hors écran et mesurés au pixel.
add_executable(symbol_tests
    symbol_tests.cpp)
target_link_libraries(symbol_tests PRIVATE taskbar_render)
add_test(NAME symbol_tests COMMAND symbol_tests)
set_tests_properties(symbol_tests PROPERTIES TIMEOUT 60)
