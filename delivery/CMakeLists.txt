# Delivery report and platform targets (issue #23). Offline, no JUCE (ADR 0005).

add_library(cirrus_delivery STATIC
    include/cirrus/delivery/LiveIssues.h
    include/cirrus/delivery/Report.h
    include/cirrus/delivery/Targets.h
    src/LiveIssues.cpp
    src/Report.cpp
    src/Targets.cpp)
add_library(cirrus::delivery ALIAS cirrus_delivery)

target_include_directories(cirrus_delivery PUBLIC include)
target_link_libraries(cirrus_delivery PUBLIC cirrus::codec cirrus::core)
target_compile_features(cirrus_delivery PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(cirrus_delivery PRIVATE /W4 /fp:precise)
else()
    target_compile_options(cirrus_delivery PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math)
endif()
