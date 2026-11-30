add_executable(core_tests
    core_tests.cpp)
target_link_libraries(core_tests PRIVATE taskbar_core)
# Le fichier d'exemple du dépôt doit rester identique à la configuration générée.
target_compile_definitions(core_tests PRIVATE
    SEVENTASKBAR_EXAMPLE_CONFIG="${PROJECT_SOURCE_DIR}/config.example.json")

add_test(NAME core_tests COMMAND core_tests)
