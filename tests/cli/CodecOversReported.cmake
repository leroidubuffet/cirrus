# Codec overs are reported correctly (M1 gate, issue #28).
#
# Encodes a limited master, then checks the report against an independent reading:
#   - the decoded true peak `codec` reports equals what `measure` reads from the decoded file
#     it wrote (so the figure is the decoded audio's, not the master's);
#   - "over" is true exactly when that true peak is above the ceiling, and the exit code says
#     the same (1 over, 0 not), at a ceiling below and a ceiling above the decoded peak.
#
# Inputs: CLI, MASTER (a WAV limited to -1 dBTP), WORK (a scratch directory), CODEC, BITRATE.

function(run_codec ceiling out_json out_code)
    execute_process(COMMAND ${CLI} codec ${MASTER} --codec ${CODEC} --bitrate ${BITRATE}
                            --ceiling ${ceiling} --decoded ${WORK}/decoded_${CODEC}.wav --json
                    RESULT_VARIABLE code OUTPUT_VARIABLE json ERROR_VARIABLE err)
    if(NOT code STREQUAL "0" AND NOT code STREQUAL "1")
        message(FATAL_ERROR "codec failed (exit ${code}): ${err}")
    endif()
    set(${out_json} "${json}" PARENT_SCOPE)
    set(${out_code} "${code}" PARENT_SCOPE)
endfunction()

run_codec(-1 report code)
string(JSON reported GET "${report}" true_peak_after)
string(JSON over GET "${report}" over)

execute_process(COMMAND ${CLI} measure ${WORK}/decoded_${CODEC}.wav --json
                RESULT_VARIABLE mcode OUTPUT_VARIABLE measured_json)
if(NOT mcode STREQUAL "0")
    message(FATAL_ERROR "measure failed on the decoded file")
endif()
string(JSON measured GET "${measured_json}" true_peak_dbtp)
message("${CODEC} ${BITRATE}: reported ${reported} dBTP, measured ${measured} dBTP, over=${over}, exit ${code}")

# The two readings come from the same meter on the same samples (the decoded file is 32-bit
# float), so they agree to the printed precision.
if(NOT reported STREQUAL measured)
    # Allow for the last digit of %.17g formatting.
    string(SUBSTRING "${reported}" 0 12 r)
    string(SUBSTRING "${measured}" 0 12 m)
    if(NOT r STREQUAL m)
        message(FATAL_ERROR "reported true peak ${reported} is not the decoded file's ${measured}")
    endif()
endif()

# Is it over -1? Compare as numbers: CMake has no floats, so test the sign of (peak + 1) by text.
if(reported MATCHES "^-0\\.|^[0-9]")
    set(expect_over ON)   # above -1 dBTP
else()
    set(expect_over OFF)
endif()
if((over AND NOT expect_over) OR (NOT over AND expect_over))
    message(FATAL_ERROR "over=${over} but the decoded true peak is ${reported} against a -1 dBTP ceiling")
endif()
if((expect_over AND NOT code STREQUAL "1") OR (NOT expect_over AND NOT code STREQUAL "0"))
    message(FATAL_ERROR "exit code ${code} does not match over=${over}")
endif()

# A ceiling above the decoded peak: never over, exit 0.
run_codec(3 report_high code_high)
string(JSON over_high GET "${report_high}" over)
if(over_high OR NOT code_high STREQUAL "0")
    message(FATAL_ERROR "at a +3 dBTP ceiling the report says over=${over_high}, exit ${code_high}")
endif()
