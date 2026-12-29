cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS")
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin" AND NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal")
endif()
project(NamKnobProX VERSION 1.2.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(NK_JUCE_DIR "" CACHE PATH "Use this JUCE checkout instead of downloading one")
if(NK_JUCE_DIR)
  add_subdirectory(${NK_JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

# ---- neural engine -------------------------------------------------------
file(GLOB_RECURSE NAM_SRC CONFIGURE_DEPENDS third_party/nam/NAM/*.cpp)
add_library(nam_core OBJECT ${NAM_SRC})
set_target_properties(nam_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(nam_core SYSTEM PUBLIC third_party/nam third_party/nam/nlohmann third_party/eigen third_party/adt)
target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST EIGEN_MAX_ALIGN_BYTES=32 $<$<PLATFORM_ID:Windows>:NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES>)
# Never -ffast-math as a whole: the engines depend on NaN checks. Speed-only flags are safe.
target_compile_options(nam_core PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/O2 /bigobj /W0> $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-O3 -fno-math-errno -w>)

# Intel builds of the engine need AVX2 + FMA (Intel Haswell 2013 / AMD Zen or newer). Only this library is
# built that way; the plugin checks the processor before it touches the engine and says so on older ones.
if(APPLE)
  target_compile_options(nam_core PRIVATE "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mfma")
elseif(MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
  target_compile_options(nam_core PRIVATE /arch:AVX2)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
  target_compile_options(nam_core PRIVATE -mavx2 -mfma)
endif()

juce_add_binary_data(NkAssets SOURCES Resources/fonts/Barlow-Medium.ttf Resources/fonts/Barlow-SemiBold.ttf Resources/fonts/Barlow-Bold.ttf Resources/fonts/B612Mono-Bold.ttf)
set_target_properties(NkAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(NK_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND NK_FORMATS AU)
endif()
juce_add_plugin(NamKnobProX
  PRODUCT_NAME "NAM KNOB PRO X" COMPANY_NAME "VFXA" BUNDLE_ID "com.vfxa.namknobprox"
  PLUGIN_MANUFACTURER_CODE Vfxa PLUGIN_CODE Nkpx FORMATS ${NK_FORMATS}
  IS_SYNTH FALSE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Fx Distortion AU_MAIN_TYPE kAudioUnitType_Effect
  MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "NAM KNOB PRO X needs your audio input to hear the guitar."
  HARDENED_RUNTIME_ENABLED TRUE HARDENED_RUNTIME_OPTIONS com.apple.security.device.audio-input
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
  COPY_PLUGIN_AFTER_BUILD FALSE)

set(NK_SRC Source/NAMEngine/NamSlot.cpp Source/Plugin/Processor.cpp Source/GUI/Editor.cpp)
set(NK_LIBS NkAssets juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra)
target_sources(NamKnobProX PRIVATE ${NK_SRC})
target_compile_definitions(NamKnobProX PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0 JUCE_MODAL_LOOPS_PERMITTED=0)
target_link_libraries(NamKnobProX PRIVATE nam_core ${NK_LIBS} PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
if(MSVC)
  target_compile_options(NamKnobProX PRIVATE /bigobj /utf-8)
endif()

# ---- tests ---------------------------------------------------------------
option(NK_BUILD_TESTS "Build the test runner" ON)
if(NK_BUILD_TESTS)
  juce_add_console_app(NkTests PRODUCT_NAME "NkTests")
  target_sources(NkTests PRIVATE Tests/Tests.cpp ${NK_SRC})
  target_compile_definitions(NkTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NAM KNOB PRO X" JucePlugin_WantsMidiInput=1 JUCE_STANDALONE_APPLICATION=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 NK_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Tests/fixtures")
  target_link_libraries(NkTests PRIVATE nam_core ${NK_LIBS} juce::juce_recommended_config_flags)
  if(MSVC)
    target_compile_options(NkTests PRIVATE /bigobj /utf-8)
  endif()
  enable_testing()
  add_test(NAME engine COMMAND NkTests)
endif()
