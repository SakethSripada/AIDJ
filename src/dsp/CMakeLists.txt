# Plain C++20. Nothing here may include JUCE headers.
file(GLOB_RECURSE DSP_SOURCES CONFIGURE_DEPENDS *.h *.cpp)
add_library(spritz_dsp STATIC ${DSP_SOURCES})
target_include_directories(spritz_dsp PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(spritz_dsp PRIVATE spritz_pffft)
target_compile_features(spritz_dsp PUBLIC cxx_std_20)

if(NOT MSVC)
    target_compile_options(spritz_dsp PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)

    # Compilers assume by default that programs read errno and floating-point exception flags,
    # which stops them vectorizing loops with a condition or square root. Results don't change.
    target_compile_options(spritz_dsp PRIVATE -fno-math-errno -fno-trapping-math)
endif()

# Files named *Avx2.cpp hold faster versions that are chosen at run time.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64" OR CMAKE_OSX_ARCHITECTURES MATCHES "x86_64")
    file(GLOB_RECURSE DSP_AVX2_SOURCES CONFIGURE_DEPENDS *Avx2.cpp)

    if(MSVC)
        set(DSP_AVX2_OPTIONS /arch:AVX2)
    elseif(APPLE)
        # Only the Intel half of a universal build understands these.
        set(DSP_AVX2_OPTIONS "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mfma")
    else()
        set(DSP_AVX2_OPTIONS -mavx2 -mfma)
    endif()

    set_source_files_properties(${DSP_AVX2_SOURCES} PROPERTIES COMPILE_OPTIONS "${DSP_AVX2_OPTIONS}")
endif()
