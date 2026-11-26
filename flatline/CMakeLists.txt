cmake_minimum_required(VERSION 3.22)
project(FlatLine VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
endif()

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.6
  GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(FlatLine
  COMPANY_NAME "FlatLine"
  PLUGIN_MANUFACTURER_CODE Fltn
  PLUGIN_CODE Fln1
  FORMATS VST3
  PRODUCT_NAME "FlatLine"
  VST3_CATEGORIES Fx Dynamics EQ
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE)

target_sources(FlatLine PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginProcessor.h
  Source/Dsp.h
  Source/Leveler.h)

target_compile_definitions(FlatLine PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(FlatLine
  PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
