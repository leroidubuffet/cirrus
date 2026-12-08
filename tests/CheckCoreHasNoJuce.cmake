# Fails if any file under core/ mentions JUCE (ADR 0005).
file(GLOB_RECURSE core_files "${CORE_DIR}/*")
set(offenders "")

foreach(f IN LISTS core_files)
    file(STRINGS "${f}" hits REGEX "[Jj][Uu][Cc][Ee]")
    if(hits)
        list(APPEND offenders "${f}")
    endif()
endforeach()

if(offenders)
    list(JOIN offenders "\n  " msg)
    message(FATAL_ERROR "core/ must not depend on JUCE. Found references in:\n  ${msg}")
endif()
