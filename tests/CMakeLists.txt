if(NOT EXISTS ${PROJECT_SOURCE_DIR}/tests/lib/unity/CMakeLists.txt)
    message(FATAL_ERROR
        "Unity is missing. Try: git submodule update --init tests/lib/unity")
endif()

add_subdirectory(${PROJECT_SOURCE_DIR}/tests/lib/unity ${CMAKE_BINARY_DIR}/unity)

set(TEST_COMPILE_OPTIONS ${SIGNALETIC_MIDI_PARSER_WARNINGS})
set(TEST_LINK_OPTIONS)

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    set(SANITIZER_OPTIONS -fsanitize=address,undefined -fno-sanitize-recover=all)
    list(APPEND TEST_COMPILE_OPTIONS ${SANITIZER_OPTIONS})
    list(APPEND TEST_LINK_OPTIONS -fsanitize=address,undefined)
    target_compile_options(signaletic_midi_parser PRIVATE ${SANITIZER_OPTIONS})
    target_compile_options(signaletic_midi_parser_test_support PRIVATE ${SANITIZER_OPTIONS})
endif()

function(add_parser_test name source standard_property standard)
    add_executable(${name} ${source})
    target_compile_options(${name} PRIVATE ${TEST_COMPILE_OPTIONS})
    target_link_options(${name} PRIVATE ${TEST_LINK_OPTIONS})
    target_link_libraries(${name} PRIVATE signaletic_midi_parser signaletic_midi_parser_test_support unity::framework)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support)
    set_target_properties(${name} PROPERTIES
        ${standard_property} ${standard}
        ${standard_property}_REQUIRED ON
    )
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_parser_test(test-signaletic-midi-parser test-signaletic-midi-parser.c C_STANDARD 11)
add_parser_test(test-event-api test-event-api.c C_STANDARD 11)
add_parser_test(test-header-c99 test-header.c C_STANDARD 99)
add_parser_test(test-header-c11 test-header.c C_STANDARD 11)
add_parser_test(test-header-cxx14 test-header.cpp CXX_STANDARD 14)
add_parser_test(test-header-cxx20 test-header.cpp CXX_STANDARD 20)
add_parser_test(test-checker test-checker.c C_STANDARD 11)
add_parser_test(test-reference-model test-reference-model.c C_STANDARD 11)
add_parser_test(test-chromium-vectors test-chromium-vectors.c C_STANDARD 11)
add_parser_test(test-arduino-vectors test-arduino-vectors.c C_STANDARD 11)
