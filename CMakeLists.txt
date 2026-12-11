cmake_minimum_required(VERSION 3.22)
project(DjsArrangementArchitect VERSION 0.2.0 LANGUAGES CXX C)

# djs-arrangement-architect: from a loop to an arrangement, offline (DJS_Arrangement_Architect_Specifications.md).
# engine/ has no interface code, capture/ no JUCE in the plugin's part, app/ is a JUCE app on the DJS design system.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment target" FORCE)
endif()

include(CTest)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(DJS_SHARED_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared-ui" CACHE PATH "DJS shared UI checkout")
if(EXISTS "${DJS_SHARED_UI_DIR}/CMakeLists.txt")
    add_subdirectory(${DJS_SHARED_UI_DIR} ${CMAKE_BINARY_DIR}/djs-shared-ui)
else()
    FetchContent_Declare(djs_shared_ui GIT_REPOSITORY https://github.com/StefanoSilverado/djs-shared-ui.git GIT_TAG v0.2.9 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(djs_shared_ui)
endif()
djs_shared_ui_require(0.2.9)

# the app never uses the network: JUCE's optional network parts are left out
add_compile_definitions(JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_LOAD_CURL_SYMBOLS_LAZILY=0 JUCE_DISPLAY_SPLASH_SCREEN=0 ARCH_VERSION="${PROJECT_VERSION}")

set(E ${CMAKE_CURRENT_SOURCE_DIR}/engine)
add_library(arch_engine INTERFACE)
target_sources(arch_engine INTERFACE ${E}/Model.cpp ${E}/Render.cpp ${E}/Analysis.cpp ${E}/Arranger.cpp ${E}/Guide.cpp)
target_include_directories(arch_engine INTERFACE ${E})
target_link_libraries(arch_engine INTERFACE juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
target_compile_options(arch_engine INTERFACE -Wall -Wextra)

add_library(arch_capture INTERFACE)
target_sources(arch_capture INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/capture/ListenerLink.cpp ${CMAKE_CURRENT_SOURCE_DIR}/capture/Bridge.cpp)
target_include_directories(arch_capture INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/capture)

juce_add_console_app(archcli PRODUCT_NAME "archcli")
target_sources(archcli PRIVATE tools/archcli.cpp)
target_link_libraries(archcli PRIVATE arch_engine)

add_subdirectory(plugin)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt)
    add_subdirectory(tests)
endif()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
    add_subdirectory(app)
endif()
