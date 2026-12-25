execute_process(
    COMMAND "${RESONANCE}" ${ARGUMENT}
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE standard_output
    ERROR_VARIABLE standard_error
)

if(NOT "${exit_code}" STREQUAL "${EXPECTED_EXIT_CODE}")
    message(FATAL_ERROR "Expected exit code ${EXPECTED_EXIT_CODE}, got ${exit_code}\n${standard_error}")
endif()

string(STRIP "${standard_output}" standard_output)
string(STRIP "${standard_error}" standard_error)
if(NOT "${standard_output}" STREQUAL "${EXPECTED_OUTPUT}")
    message(FATAL_ERROR "Unexpected stdout: ${standard_output}")
endif()
if(NOT "${standard_error}" STREQUAL "${EXPECTED_ERROR}")
    message(FATAL_ERROR "Unexpected stderr: ${standard_error}")
endif()
