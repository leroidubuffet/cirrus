# Blind ABX kit (issue #27, docs/listening.md), end to end through cirrus-cli.
#
#   - A and B come out loudness-matched (measure reads the same integrated loudness), and the
#     louder one is turned down, never the quieter up;
#   - every X file is byte-identical to the one the key names;
#   - a seed gives the same key on every platform;
#   - scoring: all right is significant, all wrong is not, and bad or missing answers fail;
#   - an existing test is never overwritten.
#
# Inputs: CLI, A_WAV and B_WAV (two WAVs of the same rate and channels, B quieter), WORK (scratch dir).

# Modern policies: without them, if(x STREQUAL "A") would read "A" as a variable (CMP0054).
cmake_minimum_required(VERSION 3.22)

function(run expect_code)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code STREQUAL "${expect_code}")
        message(FATAL_ERROR "expected exit ${expect_code}, got ${code}: ${ARGN}\n${out}${err}")
    endif()
    set(out "${out}" PARENT_SCOPE)
endfunction()

function(integrated file result)
    run(0 ${CLI} measure ${file} --json)
    string(JSON v GET "${out}" integrated_lufs)
    set(${result} ${v} PARENT_SCOPE)
endfunction()

set(dir ${WORK}/blind)
file(REMOVE_RECURSE ${dir})
run(0 ${CLI} blind make ${A_WAV} ${B_WAV} ${dir} --trials 12 --start 1 --seconds 8 --seed 42)

# The key for seed 42 is fixed by std::mt19937_64, which the standard specifies exactly.
file(READ ${dir}/key.json key_json)
string(JSON key GET "${key_json}" key)
if(NOT key STREQUAL "BBBABABAAAAB")
    message(FATAL_ERROR "seed 42 gave key ${key}; it must be the same on every platform")
endif()
string(JSON gain_b GET "${key_json}" gain_b_db)
string(JSON gain_a GET "${key_json}" gain_a_db)
if(NOT gain_b EQUAL 0 OR NOT gain_a LESS 0)
    message(FATAL_ERROR "the louder file (A) must be turned down and B left alone: A ${gain_a} dB, B ${gain_b} dB")
endif()

integrated(${dir}/listener/A.wav la)
integrated(${dir}/listener/B.wav lb)
# CMake has no floating-point math: compare the readings at 0.01 LU by rounding in strings.
foreach(v la lb)
    string(REGEX REPLACE "^(-?[0-9]+\\.[0-9][0-9]).*" "\\1" ${v}_r "${${v}}")
endforeach()
if(NOT la_r STREQUAL lb_r)
    message(FATAL_ERROR "A and B are not loudness-matched: ${la} and ${lb} LUFS")
endif()

file(SHA256 ${dir}/listener/A.wav hash_A)
file(SHA256 ${dir}/listener/B.wav hash_B)
if(hash_A STREQUAL hash_B)
    message(FATAL_ERROR "A and B are identical")
endif()
string(LENGTH "${key}" n)
math(EXPR last "${n} - 1")
set(right "")
set(wrong "")
foreach(i RANGE ${last})
    string(SUBSTRING "${key}" ${i} 1 x)
    math(EXPR t "${i} + 1")
    if(t LESS 10)
        set(t "0${t}")
    endif()
    file(SHA256 ${dir}/listener/X${t}.wav hash_X)
    if(NOT hash_X STREQUAL "${hash_${x}}")
        message(FATAL_ERROR "X${t} is not a copy of ${x}")
    endif()
    string(APPEND right "X${t}: ${x}\n")
    if(x STREQUAL "A")
        string(APPEND wrong "X${t}: b\n")
    else()
        string(APPEND wrong "x${t} = a   # a comment\n")
    endif()
endforeach()

file(WRITE ${WORK}/blind_right.txt "${right}")
run(0 ${CLI} blind score ${dir}/key.json ${WORK}/blind_right.txt --json)
string(JSON correct GET "${out}" correct)
string(JSON heard GET "${out}" difference_heard)
if(NOT correct EQUAL 12 OR NOT heard)
    message(FATAL_ERROR "all right must score 12 and be significant: ${out}")
endif()

file(WRITE ${WORK}/blind_wrong.txt "${wrong}")
run(0 ${CLI} blind score ${dir}/key.json ${WORK}/blind_wrong.txt --json)
string(JSON correct GET "${out}" correct)
string(JSON heard GET "${out}" difference_heard)
if(NOT correct EQUAL 0 OR heard)
    message(FATAL_ERROR "all wrong must score 0 and not be significant: ${out}")
endif()

file(WRITE ${WORK}/blind_partial.txt "X01: A\n")
run(2 ${CLI} blind score ${dir}/key.json ${WORK}/blind_partial.txt)
file(WRITE ${WORK}/blind_bad.txt "${right}X03: maybe\n")
run(2 ${CLI} blind score ${dir}/key.json ${WORK}/blind_bad.txt)
run(2 ${CLI} blind make ${A_WAV} ${B_WAV} ${dir})
