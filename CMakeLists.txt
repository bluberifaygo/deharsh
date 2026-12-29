cmake_minimum_required(VERSION 3.22)
project(DeHarsh VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(DeHarsh
  PRODUCT_NAME "DeHarsh"
  COMPANY_NAME "MyStudio"
  PLUGIN_MANUFACTURER_CODE Mstu
  PLUGIN_CODE Dhrs
  FORMATS VST3 Standalone
  VST3_CATEGORIES Fx EQ)

target_sources(DeHarsh PRIVATE Source/Plugin.cpp)
target_compile_definitions(DeHarsh PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DeHarsh
  PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
