set(CIRRUS_FORMATS VST3 AU Standalone)

if(CIRRUS_AAX_SDK_PATH)
    juce_set_aax_sdk_path(${CIRRUS_AAX_SDK_PATH})
    list(APPEND CIRRUS_FORMATS AAX)
endif()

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
    AAX_CATEGORY              AAX_ePlugInCategory_Dynamics
    COPY_PLUGIN_AFTER_BUILD   FALSE)

clap_juce_extensions_plugin(TARGET Cirrus
    CLAP_ID       "io.github.leroidubuffet.cirrus"
    CLAP_FEATURES audio-effect mastering stereo)

target_sources(Cirrus PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_compile_definitions(Cirrus PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Cirrus
    PRIVATE
        cirrus::core
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
