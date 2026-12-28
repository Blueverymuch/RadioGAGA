cmake_minimum_required(VERSION 3.22)
project(RadioGAGA VERSION 1.0.0)

add_subdirectory("C:/JUCE" JUCE)

juce_add_gui_app(RadioGAGA
    PRODUCT_NAME "RadioGAGA")

target_sources(RadioGAGA PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/MainComponent.h)

target_compile_definitions(RadioGAGA PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

if (ANDROID)
    target_compile_definitions(RadioGAGA PRIVATE
        JUCE_PUSH_NOTIFICATIONS=1
        JUCE_PUSH_NOTIFICATIONS_ACTIVITY="com/rmsl/juce/JuceActivity")

    set_target_properties(RadioGAGA PROPERTIES
        OUTPUT_NAME "juce_jni")
endif()

juce_generate_juce_header(RadioGAGA)

target_link_libraries(RadioGAGA
    PRIVATE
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
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Windows/데스크톱에서만 VST3 타깃 추가
if (NOT ANDROID)
    juce_add_plugin(RadioGAGA_VST3
        COMPANY_NAME "Blueverymuch"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        PLUGIN_MANUFACTURER_CODE Bvmc
        PLUGIN_CODE Rgag
        FORMATS VST3
        PRODUCT_NAME "RadioGAGA")

    target_sources(RadioGAGA_VST3 PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        # 기존 공용 DSP/유틸 cpp만 같이 지정
    )

    target_compile_definitions(RadioGAGA_VST3 PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    juce_generate_juce_header(RadioGAGA_VST3)

    target_link_libraries(RadioGAGA_VST3
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
