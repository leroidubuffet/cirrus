include(Catch)

add_executable(cirrus_core_tests
    core/ChainTests.cpp
    core/GoldenTests.cpp
    core/LoudnessMeterTests.cpp)
target_link_libraries(cirrus_core_tests PRIVATE cirrus::core Catch2::Catch2WithMain)
# Golden files come from reference/ (issue #12); see reference/README.md.
target_include_directories(cirrus_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support)
target_compile_definitions(cirrus_core_tests PRIVATE
    CIRRUS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
catch_discover_tests(cirrus_core_tests DISCOVERY_MODE PRE_TEST)

# core/ must not depend on JUCE (ADR 0005).
add_test(NAME core_has_no_juce_dependency
    COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${PROJECT_SOURCE_DIR}/core
            -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckCoreHasNoJuce.cmake)

# Plugin processor tests: drive the JUCE processor directly, without a host.
# The sanitizer jobs in CI run these, so audio-thread code is exercised under
# ASan, UBSan, TSan and RealtimeSanitizer.
if(TARGET Cirrus)
    add_executable(cirrus_plugin_tests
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
endif()
