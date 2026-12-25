cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(LoopEngine VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.8
  GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_console_app(LoopEngine PRODUCT_NAME "LoopEngine")

target_sources(LoopEngine PRIVATE Source/Main.cpp)

target_compile_definitions(LoopEngine PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_MODAL_LOOPS_PERMITTED=0
  JUCE_PLUGINHOST_VST3=1)

# Audio Units (macOS): hosted next to VST3, so Mac plug-ins that only exist as AU are found
if(APPLE)
  target_compile_definitions(LoopEngine PRIVATE JUCE_PLUGINHOST_AU=1)
  target_link_libraries(LoopEngine PRIVATE "-framework AudioUnit" "-framework CoreAudioKit")
endif()

target_link_libraries(LoopEngine PRIVATE
  juce::juce_audio_devices
  juce::juce_audio_processors
  juce::juce_gui_basics
  juce::juce_audio_basics
  juce::juce_events
  juce::juce_core
  PUBLIC
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)

# The program that holds one plug-in (or scans for plug-ins) in its own process, so a plug-in that crashes cannot take the engine down. It sits next to LoopEngine.
juce_add_console_app(LoopPluginHost PRODUCT_NAME "LoopPluginHost")

target_sources(LoopPluginHost PRIVATE Source/PluginHostMain.cpp)

target_compile_definitions(LoopPluginHost PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_MODAL_LOOPS_PERMITTED=0
  JUCE_PLUGINHOST_VST3=1)

if(APPLE)
  target_compile_definitions(LoopPluginHost PRIVATE JUCE_PLUGINHOST_AU=1)
  target_link_libraries(LoopPluginHost PRIVATE "-framework AudioUnit" "-framework CoreAudioKit")
endif()

target_link_libraries(LoopPluginHost PRIVATE
  juce::juce_audio_processors
  juce::juce_gui_basics
  juce::juce_audio_basics
  juce::juce_events
  juce::juce_core
  PUBLIC
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
