execute_process(
    COMMAND "${SNOWYARK_TEST_EXECUTABLE}" --log
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostic
)

if(NOT result STREQUAL "0")
    message(FATAL_ERROR "Log checks failed (${result}):\n${output}${diagnostic}")
endif()

if(NOT output STREQUAL "[info] plain {braces}\n[info] formatted info 1.25\n[info] direct info\n")
    message(FATAL_ERROR "Unexpected stdout log output:\n${output}")
endif()

if(NOT diagnostic STREQUAL "[warning] formatted warning\n[warning] direct warning\n[error] formatted error\n[error] direct error\n[error] fatal 42\n")
    message(FATAL_ERROR "Unexpected stderr log output:\n${diagnostic}")
endif()
