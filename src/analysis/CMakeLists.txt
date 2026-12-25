# Xiph's libraries before TagLib, which has a vorbis/vorbisfile.h too.
spritz_module(spritz_analysis LINK spritz_dsp spritz_music spritz_media
    PRIVATE_LINK spritz_picosha2 spritz_xiph spritz_taglib spritz_dr_libs spritz_r8brain spritz_xxhash spritz_pffft Threads::Threads)

if(SPRITZ_WITH_MODELS)
    target_link_libraries(spritz_analysis PRIVATE spritz_onnxruntime)
    target_compile_definitions(spritz_analysis PRIVATE SPRITZ_WITH_MODELS=1)
endif()

# AAC and Apple Lossless come from the system.
if(APPLE)
    target_link_libraries(spritz_analysis PRIVATE "-framework AudioToolbox" "-framework CoreFoundation")
elseif(WIN32)
    target_link_libraries(spritz_analysis PRIVATE mfplat mfreadwrite mfuuid ole32 propsys)
else()
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(spritz_ffmpeg IMPORTED_TARGET libavformat>=59.27 libavcodec>=59.37 libavutil>=57.28)
    endif()
    if(spritz_ffmpeg_FOUND)
        target_link_libraries(spritz_analysis PRIVATE PkgConfig::spritz_ffmpeg)
        target_compile_definitions(spritz_analysis PRIVATE SPRITZ_WITH_FFMPEG=1)
    else()
        message(STATUS "FFmpeg's libraries weren't found, so AAC and Apple Lossless can't be read")
    endif()
endif()
