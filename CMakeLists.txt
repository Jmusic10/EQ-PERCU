cmake_minimum_required(VERSION 3.22)
project(EQPerc VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
  add_compile_options(/utf-8)
endif()
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(EQPerc
    COMPANY_NAME "Jezoar Martinez"
    PRODUCT_NAME "EQ Perc"
    PLUGIN_MANUFACTURER_CODE Jzmr
    PLUGIN_CODE Eqpc
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx EQ
    NEEDS_WEB_BROWSER FALSE)
juce_add_binary_data(EQPercAssets SOURCES assets/background.png assets/icons.png)
target_sources(EQPerc PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(EQPerc PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(EQPerc
    PRIVATE EQPercAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
