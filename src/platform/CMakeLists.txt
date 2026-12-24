# JUCE compiled once. Everything else links to this rather than to the JUCE modules, which
# would recompile them for every target.
add_library(aidj_platform STATIC)

target_link_libraries(aidj_platform
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags)

target_compile_definitions(aidj_platform
    PUBLIC
        JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        # AIDJ decodes files itself, and JUCE's copies of these libraries clash with those it uses.
        JUCE_USE_FLAC=0
        JUCE_USE_OGGVORBIS=0
        JUCE_USE_OPUS=0
        JUCE_USE_MP3AUDIOFORMAT=0
        JUCE_USE_WINDOWS_MEDIA_FORMAT=0
        # The driver of nearly every interface on Windows. JUCE brings the headers, which are GPL 3 or later.
        $<$<PLATFORM_ID:Windows>:JUCE_ASIO=1>
        JUCE_PLUGINHOST_VST3=1
        $<$<PLATFORM_ID:Darwin>:JUCE_PLUGINHOST_AU=1>
        # Otherwise macOS paints the smallest rectangle around everything that changed, which
        # for waveforms and meters is the whole window.
        $<$<PLATFORM_ID:Darwin>:JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1>
        JUCE_MODAL_LOOPS_PERMITTED=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        $<$<CONFIG:Debug>:DEBUG=1>
        $<$<CONFIG:Debug>:_DEBUG=1>
        $<$<NOT:$<CONFIG:Debug>>:NDEBUG=1>
    INTERFACE
        $<TARGET_PROPERTY:aidj_platform,COMPILE_DEFINITIONS>)

target_include_directories(aidj_platform SYSTEM
    INTERFACE $<TARGET_PROPERTY:aidj_platform,INCLUDE_DIRECTORIES>)

# Parsing JUCE's headers takes most of the time of compiling a small file, so targets that
# use them share one precompiled header.
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/precompiled.cpp "")
add_library(aidj_precompiled OBJECT ${CMAKE_CURRENT_BINARY_DIR}/precompiled.cpp)
target_link_libraries(aidj_precompiled PRIVATE aidj_platform)
target_compile_features(aidj_precompiled PRIVATE cxx_std_20)
target_precompile_headers(aidj_precompiled PRIVATE
    <juce_audio_utils/juce_audio_utils.h>
    <juce_gui_extra/juce_gui_extra.h>)
if(MSVC)
    # The level of the files that use it, or each of them warns about the difference.
    target_compile_options(aidj_precompiled PRIVATE /W4)
endif()

function(aidj_use_precompiled_headers target)
    target_precompile_headers(${target} REUSE_FROM aidj_precompiled)

    # CMake compiles executables with -fPIE, which can't use a header compiled with -fPIC.
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "EXECUTABLE" AND NOT MSVC)
        target_compile_options(${target} PRIVATE -fPIC)
    endif()
endfunction()
