juce_add_console_app(arch_engine_tests PRODUCT_NAME "arch_engine_tests")
target_sources(arch_engine_tests PRIVATE EngineTests.cpp)
target_link_libraries(arch_engine_tests PRIVATE arch_engine)
add_test(NAME engine COMMAND arch_engine_tests)

juce_add_console_app(arch_capture_tests PRODUCT_NAME "arch_capture_tests")
target_sources(arch_capture_tests PRIVATE CaptureTests.cpp ${PROJECT_SOURCE_DIR}/plugin/Source/PluginProcessor.cpp ${PROJECT_SOURCE_DIR}/plugin/Source/PluginEditor.cpp)
target_include_directories(arch_capture_tests PRIVATE ${PROJECT_SOURCE_DIR}/plugin/Source)
target_compile_definitions(arch_capture_tests PRIVATE LISTENER_VERSION="test" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1
    LISTENER_VST3="$<TARGET_FILE_DIR:DjsListener_VST3>/../..")
target_link_libraries(arch_capture_tests PRIVATE arch_engine arch_capture djs::shared_ui juce::juce_audio_utils juce::juce_audio_processors)
add_dependencies(arch_capture_tests DjsListener_VST3)
add_test(NAME capture COMMAND arch_capture_tests)
