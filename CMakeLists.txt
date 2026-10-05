cmake_minimum_required(VERSION 3.22)

# These two must come before project(): project() creates them empty, and a later
# set(... CACHE ...) never overwrites them, so builds would only run on the Mac that made them.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary (Apple Silicon + Intel)")

project(AutoSum VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Names: change these two lines to rename the plugin ----
set(PLUGIN_DISPLAY_NAME "AutoSum")            # working title, shown in Logic and on the plugin window
set(PLUGIN_FILE_NAME    "AutoSum")            # file name on disk: letters and numbers only, no spaces
# -------------------------------------------------------------

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(AutoSum
    COMPANY_NAME             "Amberleg Technology Audio"
    COMPANY_WEBSITE          ""                     # add when you have one
    BUNDLE_ID                "com.amberlegtechnology.audio.autosum"
    PLUGIN_MANUFACTURER_CODE AmbA                   # your company's ID: keep it the same for every plugin you make
    PLUGIN_CODE              Cnc8                   # this plugin's ID: never change it after release
    PLUGIN_NAME              "${PLUGIN_DISPLAY_NAME}"
    PRODUCT_NAME             "${PLUGIN_FILE_NAME}"
    IS_SYNTH                 TRUE
    NEEDS_MIDI_INPUT         TRUE
    NEEDS_MIDI_OUTPUT        FALSE
    IS_MIDI_EFFECT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE             kAudioUnitType_MusicDevice
    VST3_CATEGORIES          Instrument Sampler
    FORMATS                  AU VST3 Standalone
    ICON_BIG                 "${CMAKE_CURRENT_SOURCE_DIR}/Resources/AutoSumIcon.png"   # Standalone app icon: the AutoSum sign
    COPY_PLUGIN_AFTER_BUILD  TRUE)                  # installs into ~/Library/Audio/Plug-Ins

target_sources(AutoSum PRIVATE
    Source/SumEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(AutoSum PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(AutoSum
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional: DSP engine test with no JUCE dependency
option(AUTOSUM_BUILD_TESTS "Build the engine test" OFF)
if(AUTOSUM_BUILD_TESTS)
    add_executable(EngineTest Tests/EngineTest.cpp Source/SumEngine.cpp)
    target_include_directories(EngineTest PRIVATE Source)
endif()
