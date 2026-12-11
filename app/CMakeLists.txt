set(ARCH_APP_SOURCES Core.cpp Player.cpp Timeline.cpp Panels.cpp Pages.cpp MainComponent.cpp)
list(TRANSFORM ARCH_APP_SOURCES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/Source/)
function(arch_app target)
    target_sources(${target} PRIVATE ${ARCH_APP_SOURCES})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_link_libraries(${target} PRIVATE arch_engine arch_capture djs::shared_ui juce::juce_gui_extra juce::juce_audio_utils)
endfunction()

juce_add_gui_app(DjsArrangementArchitect
    PRODUCT_NAME "djs-arrangement-architect" COMPANY_NAME "DJ Silverado Music" BUNDLE_ID "com.djsilverado.arrangementarchitect"
    VERSION ${PROJECT_VERSION} ICON_BIG "${DJS_SHARED_UI_DIR}/assets/dj-silverado-logo.png" DOCUMENT_EXTENSIONS djsarch)
target_sources(DjsArrangementArchitect PRIVATE Source/Main.cpp)
arch_app(DjsArrangementArchitect)

# Draws every page off-screen and drives the real interface: no display, no audio device, none of the user's settings
juce_add_console_app(arch_ui_tests PRODUCT_NAME "arch_ui_tests")
target_sources(arch_ui_tests PRIVATE Source/Snapshot.cpp)
target_compile_definitions(arch_ui_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
arch_app(arch_ui_tests)
add_test(NAME ui COMMAND arch_ui_tests)
