# cirrus-cli: render, measure, compare and generate audio offline (issue #11).

add_executable(cirrus_cli
    src/main.cpp
    src/Aliasing.cpp
    src/Aliasing.h
    src/Bench.cpp
    src/Bench.h
    src/Blind.cpp
    src/Blind.h
    src/CodecCheck.cpp
    src/CodecCheck.h
    src/Commands.cpp
    src/Commands.h
    src/Conformance.cpp
    src/Conformance.h
    src/DeliveryReport.cpp
    src/DeliveryReport.h
    src/Json.h
    src/Modules.cpp
    src/Modules.h
    src/TruePeakError.cpp
    src/TruePeakError.h
    src/TruePeakGate.cpp
    src/TruePeakGate.h
    src/WavFile.cpp
    src/WavFile.h)
set_target_properties(cirrus_cli PROPERTIES OUTPUT_NAME cirrus-cli)

# dr_wav is third-party: include it as a system header so its warnings stay out of ours.
target_include_directories(cirrus_cli SYSTEM PRIVATE ${dr_wav_SOURCE_DIR})
# The shared test signals (bit-identical to reference/cirrus_ref/signals.py).
target_include_directories(cirrus_cli PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
target_link_libraries(cirrus_cli PRIVATE cirrus::core cirrus::codec cirrus::delivery)

if(MSVC)
    target_compile_options(cirrus_cli PRIVATE /W4 /fp:precise)
    target_compile_definitions(cirrus_cli PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(cirrus_cli PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math)
endif()
