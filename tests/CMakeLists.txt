include(Catch)

add_executable(cirrus_core_tests
    core/ChainTests.cpp)
target_link_libraries(cirrus_core_tests PRIVATE cirrus::core Catch2::Catch2WithMain)
catch_discover_tests(cirrus_core_tests)

# core/ must not depend on JUCE (ADR 0005).
add_test(NAME core_has_no_juce_dependency
    COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${PROJECT_SOURCE_DIR}/core
            -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckCoreHasNoJuce.cmake)
