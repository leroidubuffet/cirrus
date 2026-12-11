# Runs COMMAND (a ;-list) and fails unless it exits with EXPECTED.
# WILL_FAIL is not enough: it would also accept a crash or a usage error.
execute_process(COMMAND ${COMMAND} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
message("${out}${err}")
if(NOT code STREQUAL "${EXPECTED}")
    message(FATAL_ERROR "expected exit code ${EXPECTED}, got ${code}")
endif()
