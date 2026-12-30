cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version") # before project(), or the newest macOS wins
project(Minim VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(MINIM_JUCE_PATH "" CACHE PATH "Path to a JUCE checkout (optional; otherwise 8.0.9 is fetched)")
option(MINIM_INSTALL "Copy the plug-ins to ~/Library after a build" OFF)
option(MINIM_LTO "Link-time optimisation, for release builds" OFF)
if(MINIM_JUCE_PATH)
    add_subdirectory("${MINIM_JUCE_PATH}" juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.9 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(MINIM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MINIM_FORMATS AU)
endif()

# PLUGIN_CODE, PLUGIN_MANUFACTURER_CODE and BUNDLE_ID never change, even in a rename: projects find the plug-in by them.
juce_add_plugin(Minim
    PRODUCT_NAME "Minim"
    COMPANY_NAME "Fintonlabs"
    BUNDLE_ID "com.fintonlabs.minim"
    PLUGIN_MANUFACTURER_CODE Fntl
    PLUGIN_CODE Mnim
    FORMATS ${MINIM_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${MINIM_INSTALL}
    VST3_CATEGORIES Instrument
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

juce_add_binary_data(MinimAssets SOURCES assets/FamiljenGrotesk-Regular.ttf assets/FamiljenGrotesk-Bold.ttf)
set_target_properties(MinimAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Minim PRIVATE plugin/Processor.cpp plugin/Editor.cpp plugin/StepEditor.cpp)
target_include_directories(Minim PUBLIC core plugin)
target_compile_definitions(Minim PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Minim
    PRIVATE MinimAssets juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(MINIM_LTO)
    target_link_libraries(Minim PUBLIC juce::juce_recommended_lto_flags)
endif()

enable_testing()
add_executable(minim_engine_tests tests/engine_tests.cpp)
target_include_directories(minim_engine_tests PRIVATE core)
add_test(NAME engine COMMAND minim_engine_tests)
juce_add_console_app(minim_plugin_tests PRODUCT_NAME "minim_plugin_tests")
target_sources(minim_plugin_tests PRIVATE tests/plugin_tests.cpp)
target_include_directories(minim_plugin_tests PRIVATE $<TARGET_PROPERTY:MinimAssets,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(minim_plugin_tests PRIVATE Minim MinimAssets juce::juce_audio_utils)
add_test(NAME plugin COMMAND minim_plugin_tests)
if(MSVC) # Windows gives a program 1 MB of stack, and the test programs keep dozens of players on theirs. The plug-in keeps none there.
    target_link_options(minim_engine_tests PRIVATE /STACK:16777216)
    target_link_options(minim_plugin_tests PRIVATE /STACK:16777216)
endif()
