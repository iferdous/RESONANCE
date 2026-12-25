cmake_minimum_required(VERSION 3.24)
project(Resonance VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
option(RESONANCE_WHISPER "Build the local whisper.cpp inference backend" OFF)

add_library(resonance_core STATIC
    core/runtime.cpp
    core/wav.cpp
)
target_include_directories(resonance_core PUBLIC include)
target_compile_features(resonance_core PUBLIC cxx_std_20)
set_target_properties(resonance_core PROPERTIES CXX_EXTENSIONS OFF)

function(resonance_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
    endif()
endfunction()

resonance_warnings(resonance_core)
add_executable(resonance cli/main.cpp)
target_compile_definitions(resonance PRIVATE RESONANCE_VERSION="${PROJECT_VERSION}")
resonance_warnings(resonance)
install(TARGETS resonance RUNTIME DESTINATION bin)

if(RESONANCE_WHISPER)
    include(cmake/Whisper.cmake)
    add_library(resonance_inference STATIC core/whisper_backend.cpp)
    target_link_libraries(resonance_inference PUBLIC resonance_core PRIVATE whisper)
    set_target_properties(resonance_inference PROPERTIES CXX_EXTENSIONS OFF)
    resonance_warnings(resonance_inference)
    target_link_libraries(resonance PRIVATE resonance_inference)
    target_compile_definitions(resonance PRIVATE RESONANCE_HAS_WHISPER)
    target_sources(resonance PRIVATE cli/transcribe.cpp)
else()
    target_link_libraries(resonance PRIVATE resonance_core)
endif()

if(BUILD_TESTING)
    add_executable(runtime_test tests/runtime_test.cpp)
    target_link_libraries(runtime_test PRIVATE resonance_core)
    resonance_warnings(runtime_test)
    add_test(NAME runtime COMMAND runtime_test)

    find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
    add_executable(wav_test tests/wav_test.cpp)
    target_link_libraries(wav_test PRIVATE resonance_core)
    resonance_warnings(wav_test)
    add_test(NAME wav COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/wav_test.py"
        $<TARGET_FILE:wav_test>)

    function(add_cli_test name argument exit_code output error)
        add_test(NAME "${name}" COMMAND "${CMAKE_COMMAND}"
            "-DRESONANCE=$<TARGET_FILE:resonance>"
            "-DARGUMENT=${argument}"
            "-DEXPECTED_EXIT_CODE=${exit_code}"
            "-DEXPECTED_OUTPUT=${output}"
            "-DEXPECTED_ERROR=${error}"
            -P "${PROJECT_SOURCE_DIR}/tests/cli_contract.cmake")
    endfunction()

    set(usage "Usage: resonance [--help | --version]")
    if(RESONANCE_WHISPER)
        string(APPEND usage "\n       resonance transcribe RECORDING.wav [--model NAME_OR_PATH]"
                            "\n                            [--threads N] [--output text|json]")
    endif()
    add_cli_test(cli_help --help 0 "${usage}" "")
    add_cli_test(cli_default "" 0 "${usage}" "")
    add_cli_test(cli_version --version 0 "Resonance ${PROJECT_VERSION}" "")
    add_cli_test(cli_invalid_command unknown 2 ""
        "resonance [error] unknown command or option. Run resonance --help.")
endif()
