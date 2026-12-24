# Xiph's libraries before TagLib, which has a vorbis/vorbisfile.h too.
aidj_module(aidj_analysis LINK aidj_dsp aidj_music aidj_media
    PRIVATE_LINK aidj_picosha2 aidj_xiph aidj_taglib aidj_dr_libs aidj_r8brain aidj_xxhash aidj_pffft Threads::Threads)

if(AIDJ_WITH_MODELS)
    target_link_libraries(aidj_analysis PRIVATE aidj_onnxruntime)
    target_compile_definitions(aidj_analysis PRIVATE AIDJ_WITH_MODELS=1)
endif()

# AAC and Apple Lossless come from the system.
if(APPLE)
    target_link_libraries(aidj_analysis PRIVATE "-framework AudioToolbox" "-framework CoreFoundation")
elseif(WIN32)
    target_link_libraries(aidj_analysis PRIVATE mfplat mfreadwrite mfuuid ole32 propsys)
else()
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(aidj_ffmpeg IMPORTED_TARGET libavformat>=59.27 libavcodec>=59.37 libavutil>=57.28)
    endif()
    if(aidj_ffmpeg_FOUND)
        target_link_libraries(aidj_analysis PRIVATE PkgConfig::aidj_ffmpeg)
        target_compile_definitions(aidj_analysis PRIVATE AIDJ_WITH_FFMPEG=1)
    else()
        message(STATUS "FFmpeg's libraries weren't found, so AAC and Apple Lossless can't be read")
    endif()
endif()
