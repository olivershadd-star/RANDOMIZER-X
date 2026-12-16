cmake_minimum_required(VERSION 3.22)
project(RANDOMIZER VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if (MSVC)
    add_compile_options(/Zc:__cplusplus /utf-8 /bigobj)
    add_link_options(/STACK:8388608)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RR_BUILD_PLUGIN "Build the JUCE VST3 and Standalone" ON)
option(RR_BUILD_TESTS "Build the core tests (no JUCE needed)" ON)

file(GLOB RR_STYLE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/Styles/*.json" "${CMAKE_CURRENT_SOURCE_DIR}/Styles/Fragments/*.json")

if (RR_BUILD_TESTS)
    enable_testing()
    add_executable(randomizer_tests Tests/CoreTests.cpp)
    target_compile_features(randomizer_tests PRIVATE cxx_std_17)
    add_test(NAME RANDOMIZER_Core COMMAND randomizer_tests ${RR_STYLE_FILES})
    add_test(NAME RANDOMIZER_X_Extensions COMMAND randomizer_tests --extensions ${RR_STYLE_FILES})
endif()

if (NOT RR_BUILD_PLUGIN)
    return()
endif()

if (DEFINED RR_JUCE_DIR AND EXISTS "${RR_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${RR_JUCE_DIR}" "${CMAKE_BINARY_DIR}/_juce")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.17-security
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(RANDOMIZER
    COMPANY_NAME "ANKS Labs"
    BUNDLE_ID "com.ankslabs.randomizerx"
    PLUGIN_MANUFACTURER_CODE Anks
    PLUGIN_CODE Rrx1
    PRODUCT_NAME "RANDOMIZER X"
    DESCRIPTION "Rack modulaire qui se cable tout seul selon un style"
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth Generator
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(RandomizerStyles SOURCES ${RR_STYLE_FILES})

# Polices de l'interface (licence SIL OFL, voir Assets/Fonts)
juce_add_binary_data(RandomizerFonts NAMESPACE FontData HEADER_NAME FontData.h SOURCES
    Assets/Fonts/Inter-Regular.ttf Assets/Fonts/Inter-SemiBold.ttf Assets/Fonts/SpaceGrotesk-Bold.ttf)

# Excitations de MODULAR (sons de synthese ANKS, sans source externe)
file(GLOB RR_EXCITATIONS "${CMAKE_CURRENT_SOURCE_DIR}/External/modular/Excitations/*.wav")
juce_add_binary_data(ANKSFactory NAMESPACE ANKSFactory HEADER_NAME FactoryBinary.h SOURCES ${RR_EXCITATIONS})

# Moteurs des autres instruments ANKS Labs (voir External/SOURCES.md)
set(RR_MS1_SOURCES
    External/ms1/PluginProcessor.cpp External/ms1/PluginEditor.cpp External/ms1/MS0Editor.cpp
    External/ms1/FactoryBank.cpp External/ms1/FxRack.cpp External/ms1/WavetableData.cpp External/ms1/TableLab.cpp)
set(RR_RMC7_SOURCES
    External/rmc7/Core/Params.cpp External/rmc7/Core/Project.cpp External/rmc7/Core/Presets.cpp
    External/rmc7/Engine/ToneEngine.cpp External/rmc7/Engine/DrumEngine.cpp External/rmc7/Engine/Mfx.cpp External/rmc7/Engine/Scatter.cpp)
set(RR_MODULAR_SOURCES External/modular/src/FactorySources.cpp)
# Plaits (Mutable Instruments, MIT) : compilé en mode « TEST » (sans le matériel STM32)
set(RR_PLAITS_SOURCES
    External/plaits/plaits/dsp/chords/chord_bank.cc
    External/plaits/plaits/dsp/engine/additive_engine.cc
    External/plaits/plaits/dsp/engine/bass_drum_engine.cc
    External/plaits/plaits/dsp/engine/chord_engine.cc
    External/plaits/plaits/dsp/engine/fm_engine.cc
    External/plaits/plaits/dsp/engine/grain_engine.cc
    External/plaits/plaits/dsp/engine/hi_hat_engine.cc
    External/plaits/plaits/dsp/engine/modal_engine.cc
    External/plaits/plaits/dsp/engine/noise_engine.cc
    External/plaits/plaits/dsp/engine/particle_engine.cc
    External/plaits/plaits/dsp/engine/snare_drum_engine.cc
    External/plaits/plaits/dsp/engine/speech_engine.cc
    External/plaits/plaits/dsp/engine/string_engine.cc
    External/plaits/plaits/dsp/engine/swarm_engine.cc
    External/plaits/plaits/dsp/engine/virtual_analog_engine.cc
    External/plaits/plaits/dsp/engine/waveshaping_engine.cc
    External/plaits/plaits/dsp/engine/wavetable_engine.cc
    External/plaits/plaits/dsp/engine2/chiptune_engine.cc
    External/plaits/plaits/dsp/engine2/phase_distortion_engine.cc
    External/plaits/plaits/dsp/engine2/six_op_engine.cc
    External/plaits/plaits/dsp/engine2/string_machine_engine.cc
    External/plaits/plaits/dsp/engine2/virtual_analog_vcf_engine.cc
    External/plaits/plaits/dsp/engine2/wave_terrain_engine.cc
    External/plaits/plaits/dsp/fm/algorithms.cc
    External/plaits/plaits/dsp/fm/dx_units.cc
    External/plaits/plaits/dsp/physical_modelling/modal_voice.cc
    External/plaits/plaits/dsp/physical_modelling/resonator.cc
    External/plaits/plaits/dsp/physical_modelling/string.cc
    External/plaits/plaits/dsp/physical_modelling/string_voice.cc
    External/plaits/plaits/dsp/speech/lpc_speech_synth.cc
    External/plaits/plaits/dsp/speech/lpc_speech_synth_controller.cc
    External/plaits/plaits/dsp/speech/lpc_speech_synth_phonemes.cc
    External/plaits/plaits/dsp/speech/lpc_speech_synth_words.cc
    External/plaits/plaits/dsp/speech/naive_speech_synth.cc
    External/plaits/plaits/dsp/speech/sam_speech_synth.cc
    External/plaits/plaits/dsp/voice.cc
    External/plaits/plaits/resources.cc
    External/plaits/stmlib/dsp/units.cc
    External/plaits/stmlib/dsp/atan.cc
    External/plaits/stmlib/utils/random.cc)
set_source_files_properties(${RR_PLAITS_SOURCES} Source/Engines/PlaitsModule.cpp PROPERTIES
    COMPILE_DEFINITIONS "TEST=1"
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/External/plaits")
set_source_files_properties(${RR_MS1_SOURCES} PROPERTIES COMPILE_DEFINITIONS "MS1_VERSION_TEXT=\"MS1 (RANDOMIZER)\";createPluginFilter=ms1_createPluginFilter")

target_sources(RANDOMIZER PRIVATE
    Source/Core/Json.h
    Source/Core/Dsp.h
    Source/Core/Modules.h
    Source/Core/RackModel.h
    Source/Core/Engine.h
    Source/Core/Recipe.h
    Source/Core/Generator.h
    Source/Core/Gen/GenActions.h
    Source/Core/Gen/GenRecette.h
    Source/Core/Gen/GenParties.h
    Source/Core/Gen/GenMoteurs.h
    Source/Core/Gen/GenBatterie.h
    Source/Core/Gen/GenMelodie.h
    Source/Core/Gen/GenTextures.h
    Source/Core/Gen/GenEffets.h
    Source/Core/Gen/GenSortie.h
    Source/Core/Gen/GenVivant.h
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/Processor/ProcCommon.h
    Source/Processor/ProcActions.cpp
    Source/Processor/ProcNotes.cpp
    Source/Processor/ProcArrange.cpp
    Source/Processor/ProcRack.cpp
    Source/Processor/ProcMixer.cpp
    Source/Processor/ProcExport.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Editor/EditorCommon.h
    Source/Editor/EditorLook.cpp
    Source/Editor/EditorTracks.cpp
    Source/Editor/EditorMixer.cpp
    Source/Editor/EditorModules.cpp
    Source/Editor/EditorRack.cpp
    Source/Editor/EditorArrange.cpp
    Source/Editor/EditorNotes.cpp
    Source/Engines/Engines.h
    Source/Engines/Engines.cpp
    Source/Engines/SurgeModules.cpp
    Source/Engines/ModularModules.cpp
    Source/Engines/PlaitsModule.cpp
    ${RR_PLAITS_SOURCES}
    ${RR_MS1_SOURCES}
    ${RR_RMC7_SOURCES}
    ${RR_MODULAR_SOURCES})

if (NOT MSVC)
    # Surge : certains effets demandent SSE4.1 (toujours disponible sous MSVC x64)
    set_source_files_properties(Source/Engines/SurgeModules.cpp PROPERTIES COMPILE_OPTIONS "-msse4.1")
endif()

target_include_directories(RANDOMIZER PRIVATE
    External/rmc7
    External/surge/include)

target_compile_definitions(RANDOMIZER PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    FMT_HEADER_ONLY=1
    SIMDE_UNAVAILABLE=1
    _USE_MATH_DEFINES=1
    ANKS_MAX_VOICES=4)

target_link_libraries(RANDOMIZER PRIVATE
    RandomizerStyles
    RandomizerFonts
    ANKSFactory
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_audio_formats
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

if (RR_BUILD_TESTS)
    add_executable(randomizer_plugin_tests Tests/PluginTests.cpp)
    target_compile_definitions(randomizer_plugin_tests PRIVATE JucePlugin_Name="RANDOMIZER X" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(randomizer_plugin_tests PRIVATE RANDOMIZER juce::juce_audio_utils juce::juce_audio_formats juce::juce_recommended_config_flags)
    add_test(NAME RANDOMIZER_Plugin COMMAND randomizer_plugin_tests)
endif()

if (RR_BUILD_TESTS)
    add_executable(randomizer_engines_tests Tests/EnginesTests.cpp)
    target_compile_definitions(randomizer_engines_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 RR_STYLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Styles")
    target_link_libraries(randomizer_engines_tests PRIVATE RANDOMIZER juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)
    add_test(NAME RANDOMIZER_Engines COMMAND randomizer_engines_tests)
endif()
