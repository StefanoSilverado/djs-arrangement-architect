# DJS Listener: the DAW side of the capture
option(LISTENER_INSTALL "Install the plugin after each build (turn off while a DAW is using it)" ON)
set(LISTENER_VERSION 1.0.0)
juce_add_plugin(DjsListener
    PRODUCT_NAME "djs-listener" COMPANY_NAME "DJ Silverado Music" VERSION ${LISTENER_VERSION}
    PLUGIN_MANUFACTURER_CODE Djsm PLUGIN_CODE Dsls BUNDLE_ID "com.djsilveradomusic.djslistener"
    FORMATS VST3 AU VST3_CATEGORIES Fx Analyzer AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${LISTENER_INSTALL})
target_sources(DjsListener PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp ${PROJECT_SOURCE_DIR}/capture/ListenerLink.cpp)
target_include_directories(DjsListener PRIVATE Source ${PROJECT_SOURCE_DIR}/capture)
target_compile_definitions(DjsListener PUBLIC JUCE_VST3_CAN_REPLACE_VST2=0 LISTENER_VERSION="${LISTENER_VERSION}")
target_link_libraries(DjsListener PRIVATE djs::shared_ui juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
