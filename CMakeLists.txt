cmake_minimum_required(VERSION 3.24)

# The worker's libraries (PyTorch, llvmlite) come for Apple Silicon only. Ignored on Windows.
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0 CACHE STRING "")

project(StemForge VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.2
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(StemForgeFonts SOURCES
    assets/fonts/FamiljenGrotesk-500.ttf
    assets/fonts/FamiljenGrotesk-700.ttf
)

set(STEMFORGE_VIEW_SOURCES
    src/LookAndFeel.cpp
    src/LookAndFeel.h
    src/StemBands.cpp
    src/StemBands.h
    src/StemForgeView.cpp
    src/StemForgeView.h
    src/StemPeaks.cpp
    src/StemPeaks.h
    src/StemTypes.h
)

juce_add_plugin(StemForge
    COMPANY_NAME "Plugins by Dom"
    BUNDLE_ID "com.pluginsbydom.stemforge"
    PLUGIN_MANUFACTURER_CODE StFg
    PLUGIN_CODE Sfg1
    FORMATS VST3 Standalone
    PRODUCT_NAME "StemForge"
    DESCRIPTION "Local six-stem music separator"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(StemForge PRIVATE
    src/PluginEditor.cpp
    src/PluginEditor.h
    src/PluginProcessor.cpp
    src/PluginProcessor.h
    src/AppPaths.h
    src/SafePaths.h
    src/StemMixer.cpp
    src/StemMixer.h
    src/WorkerClient.cpp
    src/WorkerClient.h
    ${STEMFORGE_VIEW_SOURCES}
)

file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/worker/stem_worker.py" STEMFORGE_WORKER_SCRIPT_PATH)

target_compile_definitions(StemForge PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(StemForge PRIVATE
    StemForgeFonts
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

option(STEMFORGE_DEV_WORKER "Let the plugin run the worker script from this checkout. Never ship this." OFF)
if(STEMFORGE_DEV_WORKER)
    target_compile_definitions(StemForge PRIVATE
        STEMFORGE_DEV_WORKER=1
        STEMFORGE_WORKER_SCRIPT="${STEMFORGE_WORKER_SCRIPT_PATH}")
endif()

juce_generate_juce_header(StemForge)

option(STEMFORGE_BUILD_TESTS "Build lightweight native tests" ON)
if(STEMFORGE_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(StemForgeTests PRODUCT_NAME "StemForgeTests")
    target_sources(StemForgeTests PRIVATE
        tests/StemForgeTests.cpp
        src/StemMixer.cpp
        src/StemMixer.h
        src/StemPeaks.cpp
        src/StemPeaks.h
        src/StemTypes.h
    )
    target_link_libraries(StemForgeTests PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_core
        juce::juce_data_structures
    )
    target_compile_definitions(StemForgeTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    juce_generate_juce_header(StemForgeTests)
    add_test(NAME StemForgeTests COMMAND StemForgeTests)

    # Draws the window in each of its states to PNG files, for a person to look at.
    juce_add_console_app(StemForgeUiSnapshot PRODUCT_NAME "StemForgeUiSnapshot")
    target_sources(StemForgeUiSnapshot PRIVATE tests/UiSnapshot.cpp ${STEMFORGE_VIEW_SOURCES})
    target_link_libraries(StemForgeUiSnapshot PRIVATE
        StemForgeFonts
        juce::juce_audio_formats
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
    target_compile_definitions(StemForgeUiSnapshot PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    juce_generate_juce_header(StemForgeUiSnapshot)

    if(WIN32 OR APPLE)
        add_executable(StemForgeVstSmoke tests/VstBundleSmoke.cpp)
        add_dependencies(StemForgeVstSmoke StemForge_VST3)
        add_test(NAME StemForgeVstBundleLoads
                 COMMAND StemForgeVstSmoke "$<TARGET_FILE:StemForge_VST3>")
    endif()

    if(APPLE)
        juce_add_console_app(StemForgeWorkerTests PRODUCT_NAME "StemForgeWorkerTests")
        target_sources(StemForgeWorkerTests PRIVATE
            tests/WorkerClientTests.cpp
            src/AppPaths.h
            src/WorkerClient.cpp
            src/WorkerClient.h
            src/StemTypes.h
        )
        target_link_libraries(StemForgeWorkerTests PRIVATE juce::juce_audio_formats juce::juce_core juce::juce_events)
        target_compile_definitions(StemForgeWorkerTests PRIVATE
            JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_MODAL_LOOPS_PERMITTED=1
            STEMFORGE_DEV_WORKER=1 STEMFORGE_WORKER_SCRIPT="")
        juce_generate_juce_header(StemForgeWorkerTests)
        add_test(NAME StemForgeWorkerTests COMMAND StemForgeWorkerTests)
    endif()
endif()
