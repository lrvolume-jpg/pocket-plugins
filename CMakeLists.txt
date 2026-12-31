cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
project(PocketVocals VERSION 1.0.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} juce)
else()
  include(FetchContent)
  FetchContent_Declare(juce URL https://github.com/juce-framework/JUCE/archive/refs/tags/9.0.7.tar.gz)
  FetchContent_MakeAvailable(juce)
endif()

if(APPLE)
  set(PT_FORMATS AU)
else()
  set(PT_FORMATS VST3)
endif()

function(pocket_plugin name code id)
  juce_add_plugin(${name}
    PRODUCT_NAME "${name}"
    COMPANY_NAME "Pocket Audio"
    BUNDLE_ID com.pocketaudio.${id}
    PLUGIN_MANUFACTURER_CODE Pokt
    PLUGIN_CODE ${code}
    FORMATS ${PT_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD ${APPLE})
  target_sources(${name} PRIVATE ${ARGN})
  target_compile_definitions(${name} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(${name} PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
  if(PT_TESTS)
    add_executable(test_${name} Tests/plugin_test.cpp)
    target_link_libraries(test_${name} PRIVATE ${name} juce::juce_audio_utils juce::juce_dsp)
  endif()
endfunction()

pocket_plugin(PocketTune   Ptun pockettune   Tune/Plugin.cpp Tune/Editor.cpp)
pocket_plugin(PocketMix    Pmix pocketmix    Mix/Plugin.cpp Mix/Editor.cpp)
pocket_plugin(PocketDouble Pdbl pocketdouble Double/Plugin.cpp)
pocket_plugin(PocketAdlib  Padl pocketadlib  Adlib/Plugin.cpp)
pocket_plugin(PocketMaster Pmst pocketmaster Master/Plugin.cpp)
