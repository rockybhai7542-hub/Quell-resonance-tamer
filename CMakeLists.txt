cmake_minimum_required(VERSION 3.22)
project(Deburr VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

# Use a local JUCE checkout with -DJUCE_DIR=/path/to/JUCE, otherwise it is downloaded.
set(JUCE_DIR "" CACHE PATH "Path to a JUCE checkout")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

juce_add_plugin(Deburr
    COMPANY_NAME "Deburr Audio"
    BUNDLE_ID com.deburraudio.deburr
    PLUGIN_MANUFACTURER_CODE Dbra
    PLUGIN_CODE Dbr1
    FORMATS VST3
    PRODUCT_NAME "Deburr"
    VST3_CATEGORIES Fx EQ Dynamics
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE)

target_sources(Deburr PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Deburr PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Deburr
    PRIVATE juce::juce_audio_processors juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

enable_testing()
add_executable(engine_test Tests/engine_test.cpp)
add_test(NAME engine COMMAND engine_test)

add_executable(plugin_check Tests/plugin_check.cpp)
target_link_libraries(plugin_check PRIVATE Deburr)
target_include_directories(plugin_check PRIVATE $<TARGET_PROPERTY:Deburr,INCLUDE_DIRECTORIES>)
target_compile_definitions(plugin_check PRIVATE $<TARGET_PROPERTY:Deburr,COMPILE_DEFINITIONS>)
add_test(NAME plugin COMMAND plugin_check window.png)
