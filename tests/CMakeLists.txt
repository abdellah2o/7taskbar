add_executable(core_tests
    command_line_tests.cpp)
target_link_libraries(core_tests PRIVATE taskbar_core)

add_test(NAME core_tests COMMAND core_tests)
