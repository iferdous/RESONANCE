cmake_minimum_required(VERSION 3.24)
project(Resonance VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
find_package(Threads REQUIRED)
option(RESONANCE_WHISPER "Build the local whisper.cpp inference backend" OFF)
set(RESONANCE_TEST_MODEL "" CACHE FILEPATH "Optional tiny.en or base.en weights for the inference smoke test")
set(RESONANCE_TEST_VAD_MODEL "" CACHE FILEPATH "Optional Silero weights for the VAD integration tests")

add_library(resonance_core STATIC
    core/runtime.cpp
    core/audio_sources.cpp
    core/dsp.cpp
    core/reconcile.cpp
    core/stream.cpp
    core/vad.cpp
    core/wav.cpp
)
target_include_directories(resonance_core PUBLIC include)
target_link_libraries(resonance_core PRIVATE Threads::Threads)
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
add_executable(resonance cli/main.cpp cli/capture.cpp cli/inspect.cpp cli/vad.cpp)
target_compile_definitions(resonance PRIVATE RESONANCE_VERSION="${PROJECT_VERSION}")
resonance_warnings(resonance)
install(TARGETS resonance RUNTIME DESTINATION bin)

if(APPLE)
    target_sources(resonance_core PRIVATE core/microphone_macos.cpp)
    target_link_libraries(resonance_core PRIVATE "-framework AudioToolbox" "-framework CoreAudio")
    target_link_options(resonance PRIVATE
        "LINKER:-sectcreate,__TEXT,__info_plist,${PROJECT_SOURCE_DIR}/cli/Info.plist")
    set_property(TARGET resonance APPEND PROPERTY LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cli/Info.plist")
endif()

if(RESONANCE_WHISPER)
    include(cmake/Whisper.cmake)
    add_library(resonance_inference STATIC core/whisper_backend.cpp)
    target_link_libraries(resonance_inference PUBLIC resonance_core PRIVATE whisper)
    set_target_properties(resonance_inference PROPERTIES CXX_EXTENSIONS OFF)
    resonance_warnings(resonance_inference)
    target_link_libraries(resonance PRIVATE resonance_inference)
    target_compile_definitions(resonance PRIVATE RESONANCE_HAS_WHISPER)
    target_sources(resonance PRIVATE cli/transcribe.cpp cli/stream.cpp)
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

    add_executable(audio_sources_test tests/audio_sources_test.cpp)
    target_link_libraries(audio_sources_test PRIVATE resonance_core Threads::Threads)
    resonance_warnings(audio_sources_test)
    add_test(NAME audio_buffer COMMAND audio_sources_test)
    set_tests_properties(audio_buffer PROPERTIES TIMEOUT 15)

    add_executable(dsp_resample_test tests/dsp_resample.cpp)
    target_link_libraries(dsp_resample_test PRIVATE resonance_core)
    resonance_warnings(dsp_resample_test)
    add_test(NAME dsp_resample COMMAND dsp_resample_test)
    add_test(NAME dsp_logmel COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/dsp_reference.py" $<TARGET_FILE:resonance>)
    set_tests_properties(dsp_logmel PROPERTIES TIMEOUT 30)

    add_executable(vad_test tests/vad_test.cpp)
    target_link_libraries(vad_test PRIVATE resonance_core)
    resonance_warnings(vad_test)
    add_test(NAME vad_gate COMMAND vad_test)

    add_executable(wav_replay_test tests/wav_replay_test.cpp)
    target_link_libraries(wav_replay_test PRIVATE resonance_core)
    resonance_warnings(wav_replay_test)
    add_test(NAME wav_replay COMMAND wav_replay_test)
    set_tests_properties(wav_replay PROPERTIES TIMEOUT 15)
    add_test(NAME capture_replay COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/capture_replay.py" $<TARGET_FILE:resonance>)
    set_tests_properties(capture_replay PROPERTIES TIMEOUT 15)

    add_executable(stream_test tests/stream_test.cpp)
    target_link_libraries(stream_test PRIVATE resonance_core)
    resonance_warnings(stream_test)
    add_test(NAME stream_pipeline COMMAND stream_test)
    set_tests_properties(stream_pipeline PROPERTIES TIMEOUT 15)

    add_executable(reconcile_test tests/reconcile_test.cpp)
    target_link_libraries(reconcile_test PRIVATE resonance_core)
    resonance_warnings(reconcile_test)
    add_test(NAME transcript_reconciliation COMMAND reconcile_test)

    if(RESONANCE_WHISPER AND RESONANCE_TEST_MODEL)
        if(NOT EXISTS "${RESONANCE_TEST_MODEL}")
            message(FATAL_ERROR "RESONANCE_TEST_MODEL must point to installed Whisper weights")
        endif()
        add_test(NAME offline_transcription COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/offline_transcribe.py"
            $<TARGET_FILE:resonance>
            "${whisper_cpp_SOURCE_DIR}/samples/jfk.wav"
            "${RESONANCE_TEST_MODEL}")
        add_test(NAME custom_features_transcription COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/offline_transcribe.py"
            $<TARGET_FILE:resonance>
            "${whisper_cpp_SOURCE_DIR}/samples/jfk.wav"
            "${RESONANCE_TEST_MODEL}"
            --custom)
        set_tests_properties(offline_transcription custom_features_transcription PROPERTIES TIMEOUT 120)

        function(add_stream_replay_test name)
            add_test(NAME stream_replay_${name} COMMAND "${Python3_EXECUTABLE}"
                "${PROJECT_SOURCE_DIR}/tests/stream_replay.py" $<TARGET_FILE:resonance>
                "${whisper_cpp_SOURCE_DIR}/samples/jfk.wav" "${RESONANCE_TEST_MODEL}" ${ARGN})
            set_tests_properties(stream_replay_${name} PROPERTIES TIMEOUT 60)
        endfunction()
        add_stream_replay_test(energy)
        add_stream_replay_test(consensus --repeated)
        if(RESONANCE_TEST_VAD_MODEL)
            add_stream_replay_test(silero --silero "${RESONANCE_TEST_VAD_MODEL}")
        endif()
    endif()

    if(RESONANCE_WHISPER AND RESONANCE_TEST_VAD_MODEL)
        if(NOT EXISTS "${RESONANCE_TEST_VAD_MODEL}")
            message(FATAL_ERROR "RESONANCE_TEST_VAD_MODEL must point to installed Silero weights")
        endif()
        add_executable(silero_vad_test tests/silero_vad_test.cpp)
        target_link_libraries(silero_vad_test PRIVATE resonance_inference)
        resonance_warnings(silero_vad_test)
        add_test(NAME vad_silero_state COMMAND silero_vad_test
            "${whisper_cpp_SOURCE_DIR}/samples/jfk.wav" "${RESONANCE_TEST_VAD_MODEL}")
        add_test(NAME vad_noise_conditions COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/benchmarks/vad_compare.py"
            $<TARGET_FILE:resonance>
            "${whisper_cpp_SOURCE_DIR}/samples/jfk.wav"
            --silero "${RESONANCE_TEST_VAD_MODEL}" --runs 1 --check)
        set_tests_properties(vad_silero_state vad_noise_conditions PROPERTIES TIMEOUT 30)
    endif()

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
    if(APPLE)
        string(APPEND usage "\n       resonance capture [SECONDS] [--json]")
        add_cli_test(capture_invalid_duration "capture;0" 2 ""
            "resonance [error] capture duration must be 1–30 seconds")
    endif()
    string(APPEND usage "\n       resonance capture --replay RECORDING.wav [--json]"
                        "\n       resonance inspect RECORDING.wav --spectrogram [--bands 80|128]"
                        "\n       resonance vad RECORDING.wav")
    if(RESONANCE_WHISPER)
        string(APPEND usage " [--silero MODEL]"
                            "\n       resonance transcribe RECORDING.wav [--model NAME_OR_PATH]"
                            "\n                            [--threads N] [--output text|json] [--features backend|custom]"
                            "\n       resonance replay RECORDING.wav [--model FILE] [--silero MODEL] [--threads N]"
                            "\n                        [--interval-ms MS] [--window-ms MS] [--decoder consensus|endpoint] [--json]")
        if(APPLE)
            string(APPEND usage "\n       resonance live [--seconds N] [--model FILE] [--silero MODEL] [--threads N]"
                                "\n                      [--interval-ms MS] [--window-ms MS] [--decoder consensus|endpoint] [--json]")
        endif()
        add_cli_test(replay_no_input replay 2 "" "resonance [error] replay requires a WAV input path")
        add_cli_test(replay_invalid_window "replay;sample.wav;--window-ms;0" 2 ""
            "resonance [error] stream option is outside its supported numeric range")
        add_cli_test(replay_invalid_decoder "replay;sample.wav;--decoder;unknown" 2 ""
            "resonance [error] decoder must be consensus or endpoint")
    endif()
    add_cli_test(cli_help --help 0 "${usage}" "")
    add_cli_test(cli_default "" 0 "${usage}" "")
    add_cli_test(vad_no_input vad 2 "" "resonance [error] usage: resonance vad RECORDING.wav [--silero MODEL]")
    add_cli_test(cli_version --version 0 "Resonance ${PROJECT_VERSION}" "")
    add_cli_test(cli_invalid_command unknown 2 ""
        "resonance [error] unknown command or option. Run resonance --help.")
endif()
