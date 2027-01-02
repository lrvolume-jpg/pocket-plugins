cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
project(Fireball VERSION 1.0.0 LANGUAGES C CXX)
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

if(PT_TESTS)
  # Compile the framework once and share it between all the test programs.
  add_library(fire_juce STATIC)
  target_link_libraries(fire_juce PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
  target_compile_definitions(fire_juce PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    INTERFACE $<TARGET_PROPERTY:fire_juce,COMPILE_DEFINITIONS>)
  target_include_directories(fire_juce INTERFACE $<TARGET_PROPERTY:fire_juce,INCLUDE_DIRECTORIES>)
endif()

function(fire_plugin part code)
  set(name Fireball${part})
  string(TOLOWER ${part} id)
  if(PT_TESTS)
    add_executable(test_${name} Tests/plugin_test.cpp ${ARGN})
    target_link_libraries(test_${name} PRIVATE fire_juce)
    return()
  endif()
  juce_add_plugin(${name}
    PRODUCT_NAME "${name}"
    PLUGIN_NAME "Fireball ${part}"
    COMPANY_NAME "FIREBALL"
    BUNDLE_ID com.fireballkit.${id}
    PLUGIN_MANUFACTURER_CODE Fire
    PLUGIN_CODE ${code}
    FORMATS ${PT_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD ${APPLE})
  target_sources(${name} PRIVATE ${ARGN})
  target_compile_definitions(${name} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(${name} PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endfunction()

fire_plugin(Tune   Ftun Tune/Plugin.cpp Tune/Editor.cpp)
fire_plugin(EQ     Fpeq EQ/Plugin.cpp)
fire_plugin(DeEss  Fdes DeEss/Plugin.cpp)
fire_plugin(Comp   Fcmp Comp/Plugin.cpp)
fire_plugin(Mix    Fmix Mix/Plugin.cpp Mix/Editor.cpp)
fire_plugin(Double Fdbl Double/Plugin.cpp)
fire_plugin(Adlib  Fadl Adlib/Plugin.cpp)
fire_plugin(Delay  Fdly Delay/Plugin.cpp)
fire_plugin(Verb   Fvrb Verb/Plugin.cpp)
fire_plugin(Master Fmst Master/Plugin.cpp)
