cmake_minimum_required(VERSION 3.22)

# Universal binary (Apple Silicon + Intel). These must come BEFORE project(),
# otherwise CMake may build only for the machine it runs on.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(Loadout VERSION 0.1.0)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Loadout
    COMPANY_NAME "BdV"
    BUNDLE_ID "com.bdv.loadout"
    PLUGIN_MANUFACTURER_CODE BdVs        # 4 chars, unique to BdV
    PLUGIN_CODE Ldot                     # 4 chars, unique per plug-in
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Loadout"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE                # for the Heart stone
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicEffect   # an effect that also takes MIDI (Heart)
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD TRUE)        # installs into ~/Library/Audio/Plug-Ins

# Stone images: any PNG in Resources/stones is used in place of the built-in renderer
file(GLOB STONE_IMAGES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/stones/*.png)

juce_add_binary_data(LoadoutData SOURCES
    ${STONE_IMAGES}
    Resources/fonts/Silkscreen-Regular.ttf
    Resources/fonts/VT323-Regular.ttf
    Resources/signature.png)

target_sources(Loadout PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Loadout PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Loadout
    PRIVATE LoadoutData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)
