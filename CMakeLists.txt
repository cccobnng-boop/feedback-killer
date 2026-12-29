cmake_minimum_required(VERSION 3.22)
project(FeedbackKiller VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(FeedbackKiller
    PRODUCT_NAME "Feedback Killer"
    PLUGIN_MANUFACTURER_CODE Fbkl
    PLUGIN_CODE Fbk1
    FORMATS VST3)
target_sources(FeedbackKiller PRIVATE Source/Plugin.cpp)
target_compile_definitions(FeedbackKiller PUBLIC JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(FeedbackKiller PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
