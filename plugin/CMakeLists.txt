# AAX is deferred until after 1.0 (ADR 0005). JUCE 9 bundles the AAX SDK,
# so adding it later means appending AAX here plus PACE signing.
set(CIRRUS_FORMATS VST3 AU Standalone)

# Plugin identity is fixed at first release and must never change afterwards (ADR 0004).
# The values are recorded in docs/plugin-ids.md.
juce_add_plugin(Cirrus
    PRODUCT_NAME              "Cirrus"
    COMPANY_NAME              "Cirrus"
    BUNDLE_ID                 "io.github.leroidubuffet.cirrus"
    PLUGIN_MANUFACTURER_CODE  Crrs
    PLUGIN_CODE               Cms1
    FORMATS                   ${CIRRUS_FORMATS}
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          FALSE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES           Fx Mastering
    AU_MAIN_TYPE              kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD   FALSE)

clap_juce_extensions_plugin(TARGET Cirrus
    CLAP_ID       "io.github.leroidubuffet.cirrus"
    CLAP_FEATURES audio-effect mastering stereo)

target_sources(Cirrus PRIVATE
    src/Parameters.cpp
    src/Parameters.h
    src/FramePacer.h
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/Readings.h
    src/ui/InfoPanel.cpp
    src/ui/InfoPanel.h
    src/ui/IssuesPanel.cpp
    src/ui/IssuesPanel.h
    src/ui/Meters.cpp
    src/ui/Meters.h
    src/ui/Theme.h)

target_compile_definitions(Cirrus PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # GPU rendering (issue #25, docs/ui/m1-ui-spec.md). Windows draws with Direct2D, JUCE's
    # default there. On macOS this selects JUCE's Metal layer renderer, which redraws only
    # the regions that changed: the meters, not the whole window.
    JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1)

target_link_libraries(Cirrus
    PRIVATE
        cirrus::core
        cirrus::delivery
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
