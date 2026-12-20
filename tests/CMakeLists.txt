include(Catch)

add_executable(cirrus_core_tests
    core/ChainTests.cpp
    core/GoldenTests.cpp
    core/LoudnessMeterTests.cpp
    core/OversampledBlockTests.cpp
    core/ClipperTests.cpp
    core/CompressorTests.cpp
    core/LimiterTests.cpp
    core/MultibandTests.cpp
    core/TranslationTests.cpp
    core/TruePeakLimiterTests.cpp
    core/DitherTests.cpp
    core/EqualizerTests.cpp
    core/VersionTests.cpp)
target_link_libraries(cirrus_core_tests PRIVATE cirrus::core Catch2::Catch2WithMain)
# Golden files come from reference/ (issue #12); see reference/README.md.
target_include_directories(cirrus_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support)
target_compile_definitions(cirrus_core_tests PRIVATE
    CIRRUS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
catch_discover_tests(cirrus_core_tests DISCOVERY_MODE PRE_TEST)

# Codec round trip (issue #22).
if(TARGET cirrus_codec)
    add_executable(cirrus_codec_tests codec/CodecTests.cpp)
    target_link_libraries(cirrus_codec_tests PRIVATE cirrus::codec Catch2::Catch2WithMain)
    target_include_directories(cirrus_codec_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support)
    catch_discover_tests(cirrus_codec_tests DISCOVERY_MODE PRE_TEST)
endif()

# Delivery report and platform targets (issue #23).
if(TARGET cirrus_delivery)
    add_executable(cirrus_delivery_tests delivery/DeliveryTests.cpp
        delivery/LiveIssuesTests.cpp)
    target_link_libraries(cirrus_delivery_tests PRIVATE cirrus::delivery Catch2::Catch2WithMain)
    catch_discover_tests(cirrus_delivery_tests DISCOVERY_MODE PRE_TEST)
endif()

# core/ must not depend on JUCE (ADR 0005).
add_test(NAME core_has_no_juce_dependency
    COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${PROJECT_SOURCE_DIR}/core
            -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckCoreHasNoJuce.cmake)

# Plugin processor tests: drive the JUCE processor directly, without a host.
# The sanitizer jobs in CI run these, so audio-thread code is exercised under
# ASan, UBSan, TSan and RealtimeSanitizer.
if(TARGET Cirrus)
    add_executable(cirrus_plugin_tests
        plugin/EditorTests.cpp
        plugin/LatencyTests.cpp
        plugin/PerformanceTests.cpp
        plugin/ProcessorTests.cpp)
    # Reuse the plugin's compiled JUCE code: take its include paths and definitions
    # instead of linking the JUCE modules again, which would duplicate symbols.
    target_include_directories(cirrus_plugin_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/plugin/src
        $<TARGET_PROPERTY:Cirrus,INCLUDE_DIRECTORIES>)
    target_compile_definitions(cirrus_plugin_tests PRIVATE
        $<TARGET_PROPERTY:Cirrus,COMPILE_DEFINITIONS>)
    target_link_libraries(cirrus_plugin_tests PRIVATE Cirrus cirrus::core Catch2::Catch2WithMain)
    catch_discover_tests(cirrus_plugin_tests DISCOVERY_MODE PRE_TEST)
    # M1 gate (issue #30): load time. Hidden from the discovered tests; timings need Release.
    add_test(NAME plugin_load_time COMMAND cirrus_plugin_tests "[perf]")
    set_tests_properties(plugin_load_time PROPERTIES LABELS perf RUN_SERIAL TRUE)
endif()

# End-to-end tests of cirrus-cli (issue #11): the golden-file runner.
if(TARGET cirrus_cli)
    set(cli $<TARGET_FILE:cirrus_cli>)
    set(work ${CMAKE_CURRENT_BINARY_DIR}/cli)
    set(golden ${CMAKE_CURRENT_SOURCE_DIR}/golden)
    file(MAKE_DIRECTORY ${work})

    # Expects exactly exit code 1 (a mismatch), not a crash or usage error.
    function(cirrus_cli_expect_mismatch name)
        add_test(NAME ${name} COMMAND ${CMAKE_COMMAND}
            "-DCOMMAND=${ARGN}" -DEXPECTED=1 -P ${CMAKE_CURRENT_SOURCE_DIR}/cli/ExpectExitCode.cmake)
    endfunction()

    foreach(rate 44100 48000 96000)
        add_test(NAME cli_generate_program_${rate}
            COMMAND ${cli} generate program ${work}/program_${rate}.wav --rate ${rate})
        set_tests_properties(cli_generate_program_${rate} PROPERTIES FIXTURES_SETUP cli_program_${rate})

        # The meter, run from a WAV file, matches the Python reference.
        add_test(NAME cli_measure_matches_reference_${rate}
            COMMAND ${cli} measure ${work}/program_${rate}.wav
                    --expect ${golden}/loudness/program_${rate}_values.json)
        set_tests_properties(cli_measure_matches_reference_${rate} PROPERTIES FIXTURES_REQUIRED cli_program_${rate})
    endforeach()

    # The default chain (true-peak limiter at -1 dBTP) delivers the programme under the ceiling.
    # An odd block size exercises partial blocks.
    add_test(NAME cli_render_chain
        COMMAND ${cli} render chain ${work}/program_48000.wav ${work}/chain_48000.wav --block-size 333)
    set_tests_properties(cli_render_chain PROPERTIES FIXTURES_REQUIRED cli_program_48000 FIXTURES_SETUP cli_chain)
    add_test(NAME cli_chain_holds_the_ceiling
        COMMAND ${cli} deliver ${work}/chain_48000.wav --target apple-music --no-codecs)
    set_tests_properties(cli_chain_holds_the_ceiling PROPERTIES FIXTURES_REQUIRED cli_chain)

    # Integer PCM output is dithered and noise shaped (issue #21): the shaped error peaks near 10 LSB.
    foreach(bits 16 24)
        if(bits EQUAL 16)
            set(tolerance -65)
        else()
            set(tolerance -110)
        endif()
        add_test(NAME cli_render_pcm${bits}
            COMMAND ${cli} render chain ${work}/program_48000.wav ${work}/chain_pcm${bits}.wav --format pcm${bits} --noise-shaping)
        set_tests_properties(cli_render_pcm${bits} PROPERTIES FIXTURES_REQUIRED cli_program_48000 FIXTURES_SETUP cli_pcm${bits})
        add_test(NAME cli_pcm${bits}_is_within_dither
            COMMAND ${cli} compare ${work}/chain_pcm${bits}.wav ${work}/chain_48000.wav --tolerance-db ${tolerance})
        set_tests_properties(cli_pcm${bits}_is_within_dither PROPERTIES FIXTURES_REQUIRED "cli_pcm${bits};cli_chain")
    endforeach()

    # EBU Tech 3341 and 3342 minimum requirements, synthesized from the specifications
    # (issue #16). 48 kHz is the gate; the other rates guard rate-dependent code.
    foreach(rate 44100 48000 96000)
        add_test(NAME ebu_conformance_${rate} COMMAND ${cli} conformance --rate ${rate})
        # The published true-peak error (docs/true-peak.md, issue #50) still holds.
        add_test(NAME true_peak_error_${rate} COMMAND ${cli} truepeak-error --rate ${rate} --check)
        set_tests_properties(ebu_conformance_${rate} true_peak_error_${rate} PROPERTIES LABELS conformance)
    endforeach()

    # Delivery report (issue #23): a quiet master passes, a hot one fails, and both export.
    add_test(NAME cli_generate_quiet_sine COMMAND ${cli} generate sine ${work}/sine_quiet.wav --level -20 --seconds 5)
    add_test(NAME cli_generate_hot_sine COMMAND ${cli} generate sine ${work}/sine_hot.wav --level -0.5 --seconds 5)
    set_tests_properties(cli_generate_quiet_sine cli_generate_hot_sine PROPERTIES FIXTURES_SETUP cli_delivery_sines)
    add_test(NAME cli_deliver_quiet_master_passes
        COMMAND ${cli} deliver ${work}/sine_quiet.wav --target spotify,apple-music --no-codecs
                --json-out ${work}/delivery.json --markdown-out ${work}/delivery.md)
    cirrus_cli_expect_mismatch(cli_deliver_hot_master_fails
        ${cli} deliver ${work}/sine_hot.wav --target spotify --no-codecs)
    set_tests_properties(cli_deliver_quiet_master_passes cli_deliver_hot_master_fails
        PROPERTIES FIXTURES_REQUIRED cli_delivery_sines)

    # Aliasing of every nonlinear module stays under its limit (issues #14 and #39). The command
    # checks its own analysis first, so a broken FFT cannot pass.
    add_test(NAME cli_aliasing COMMAND ${cli} aliasing --check)

    # M1 gate (issue #28): the true-peak ceiling holds on the stress suite at every rate...
    add_test(NAME truepeak_gate COMMAND ${cli} truepeak-gate --no-codecs)
    set_tests_properties(truepeak_gate PROPERTIES LABELS conformance)
    # ...and codec overs are reported correctly: the reported decoded true peak is the decoded
    # file's own, and "over" and the exit code follow it.
    add_test(NAME cli_render_program_limited
        COMMAND ${cli} render limit-tp ${work}/program_48000.wav ${work}/program_limited.wav)
    set_tests_properties(cli_render_program_limited PROPERTIES
        FIXTURES_REQUIRED cli_program_48000 FIXTURES_SETUP cli_program_limited)
    set(gate_codecs vorbis)
    if(APPLE OR WIN32)
        list(APPEND gate_codecs aac)  # Linux has no system AAC encoder
    endif()
    foreach(codec ${gate_codecs})
        add_test(NAME codec_overs_reported_${codec}
            COMMAND ${CMAKE_COMMAND} -DCLI=${cli} -DMASTER=${work}/program_limited.wav -DWORK=${work}
                    -DCODEC=${codec} -DBITRATE=256 -P ${CMAKE_CURRENT_SOURCE_DIR}/cli/CodecOversReported.cmake)
        set_tests_properties(codec_overs_reported_${codec} PROPERTIES FIXTURES_REQUIRED cli_program_limited)
    endforeach()

    # M1 gate (issue #30): CPU and callback budgets (docs/performance.md). Timed, so labelled
    # perf and run alone; CI runs the gate itself with a margin for shared runners.
    add_test(NAME cli_bench COMMAND ${cli} bench --seconds 2)
    set_tests_properties(cli_bench PROPERTIES LABELS perf RUN_SERIAL TRUE)

    # Blind ABX kit (issue #27): matching, the key, and scoring.
    add_test(NAME cli_blind_abx
        COMMAND ${CMAKE_COMMAND} -DCLI=${cli} -DA_WAV=${work}/program_48000.wav -DB_WAV=${work}/noise_48000.wav
                -DWORK=${work} -P ${CMAKE_CURRENT_SOURCE_DIR}/cli/BlindTest.cmake)
    set_tests_properties(cli_blind_abx PROPERTIES FIXTURES_REQUIRED "cli_noise;cli_program_48000")

    # The checks must fail when they should.
    add_test(NAME cli_generate_noise COMMAND ${cli} generate noise ${work}/noise_48000.wav --seconds 20 --level -20)
    set_tests_properties(cli_generate_noise PROPERTIES FIXTURES_SETUP cli_noise)
    cirrus_cli_expect_mismatch(cli_compare_detects_difference
        ${cli} compare ${work}/noise_48000.wav ${work}/program_48000.wav --tolerance-db -60)
    cirrus_cli_expect_mismatch(cli_measure_detects_wrong_reference
        ${cli} measure ${work}/noise_48000.wav --expect ${golden}/loudness/program_48000_values.json)
    set_tests_properties(cli_compare_detects_difference cli_measure_detects_wrong_reference
        PROPERTIES FIXTURES_REQUIRED "cli_noise;cli_program_48000")
endif()
