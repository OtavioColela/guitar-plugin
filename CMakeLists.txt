cmake_minimum_required(VERSION 3.22)
project(GuitarPlugin VERSION 0.4.1)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# macOS: binário universal (Apple Silicon + Intel), compatível a partir do macOS 11
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

# JUCE como submódulo git (versão fixa)
add_subdirectory(JUCE)

# Formatos por plataforma. AAX (Pro Tools) entra depois: exige SDK e conta Avid.
if(APPLE)
    set(PLUGIN_FORMATS VST3 AU Standalone)
elseif(WIN32)
    set(PLUGIN_FORMATS VST3 Standalone)
else()
    set(PLUGIN_FORMATS VST3 LV2 Standalone)
endif()

# Fontes da engine (compartilhadas entre o plugin e os testes)
set(ENGINE_SOURCES
    Source/PluginProcessor.cpp
    Source/Engine/Engine.cpp
    Source/Engine/Params.cpp
    Source/Presets/PresetManager.cpp)

# Interface gráfica
set(UI_SOURCES
    Source/UI/Theme.cpp
    Source/UI/PluginEditor.cpp)

# Fontes tipográficas embutidas (Inter e Barlow Condensed, licença OFL)
juce_add_binary_data(GuitarPluginData SOURCES
    Resources/Fonts/Inter-Regular.ttf
    Resources/Fonts/Inter-SemiBold.ttf
    Resources/Fonts/Inter-Bold.ttf
    Resources/Fonts/BarlowCondensed-SemiBold.ttf
    Resources/Fonts/BarlowCondensed-Bold.ttf)

set(COMMON_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
                JUCE_DISPLAY_SPLASH_SCREEN=0)

# ---------- Plugin ----------
juce_add_plugin(GuitarPlugin
    COMPANY_NAME "GuitarPluginDev"
    BUNDLE_ID "com.guitarplugindev.guitarplugin"
    PLUGIN_MANUFACTURER_CODE Gpdv
    PLUGIN_CODE Gtr1
    FORMATS ${PLUGIN_FORMATS}
    LV2URI "https://example.com/plugins/guitarplugin"
    PRODUCT_NAME "Guitar Plugin"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Distortion Delay Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(GuitarPlugin PRIVATE ${ENGINE_SOURCES} ${UI_SOURCES})
target_compile_definitions(GuitarPlugin PUBLIC ${COMMON_DEFS})
target_link_libraries(GuitarPlugin
    PRIVATE juce::juce_audio_utils juce::juce_dsp GuitarPluginData
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ---------- Testes automáticos ----------
juce_add_console_app(EngineTests PRODUCT_NAME "EngineTests")
target_sources(EngineTests PRIVATE Tests/EngineTests.cpp ${ENGINE_SOURCES})
target_compile_definitions(EngineTests PRIVATE ${COMMON_DEFS} GUITAR_HEADLESS=1)
target_link_libraries(EngineTests PRIVATE juce::juce_audio_processors juce::juce_dsp juce::juce_recommended_config_flags)

# ---------- Render de WAV (ouvir o resultado sem DAW) ----------
juce_add_console_app(Render PRODUCT_NAME "Render")
target_sources(Render PRIVATE Tests/Render.cpp ${ENGINE_SOURCES})
target_compile_definitions(Render PRIVATE ${COMMON_DEFS} GUITAR_HEADLESS=1)
target_link_libraries(Render PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)

# ---------- Demos (gera WAVs de exemplo dos timbres) ----------
juce_add_console_app(Demos PRODUCT_NAME "Demos")
target_sources(Demos PRIVATE Tests/Demos.cpp ${ENGINE_SOURCES})
target_compile_definitions(Demos PRIVATE ${COMMON_DEFS} GUITAR_HEADLESS=1)
target_link_libraries(Demos PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)

# ---------- Snapshot da interface (PNG) ----------
juce_add_console_app(Snapshot PRODUCT_NAME "Snapshot")
target_sources(Snapshot PRIVATE Tests/Snapshot.cpp ${ENGINE_SOURCES} ${UI_SOURCES})
target_compile_definitions(Snapshot PRIVATE ${COMMON_DEFS} GUITAR_NO_ENTRY=1)
target_link_libraries(Snapshot PRIVATE juce::juce_audio_utils juce::juce_dsp GuitarPluginData juce::juce_recommended_config_flags)

# ---------- Ajuste do modelo High Gain por gravações (ferramenta de desenvolvimento) ----------
juce_add_console_app(HgFit PRODUCT_NAME "HgFit")
target_sources(HgFit PRIVATE Tests/HgFit.cpp)
target_compile_definitions(HgFit PRIVATE ${COMMON_DEFS})
target_link_libraries(HgFit PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)
