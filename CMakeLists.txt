cmake_minimum_required(VERSION 3.24)
project(Resonance VERSION 0.1.0 LANGUAGES CXX)

include(CTest)


add_library(resonance_core STATIC core/runtime.cpp)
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
target_link_libraries(resonance PRIVATE resonance_core)
target_compile_definitions(resonance PRIVATE RESONANCE_VERSION="${PROJECT_VERSION}")
resonance_warnings(resonance)
install(TARGETS resonance RUNTIME DESTINATION bin)



if(BUILD_TESTING)
    add_executable(runtime_test tests/runtime_test.cpp)
    target_link_libraries(runtime_test PRIVATE resonance_core)
    resonance_warnings(runtime_test)
    add_test(NAME runtime COMMAND runtime_test)


    add_test(NAME cli_help COMMAND resonance --help)
    add_test(NAME cli_version COMMAND resonance --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "Resonance ${PROJECT_VERSION}")
    add_test(NAME cli_invalid_command COMMAND resonance unknown)
    set_tests_properties(cli_invalid_command PROPERTIES WILL_FAIL TRUE)
endif()
