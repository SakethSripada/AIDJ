# Third-party sources, pinned to exact commits so every build is reproducible.
#
# To build against a local checkout instead of downloading, configure with
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE

include(FetchContent)
find_package(Threads REQUIRED)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a    # 9.0.7
    EXCLUDE_FROM_ALL)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.8.1
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)

FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG 55f93686c01528224f448c19128836e7df245f72    # 3.12.0
    EXCLUDE_FROM_ALL)

FetchContent_Declare(asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG 231cb29bab30f82712fcd54faaea42424cc6e710    # 1.36.0
    EXCLUDE_FROM_ALL)

# One header out of a repository of many. Writes PNG. GitHub sometimes turns away its own runners, so there is a mirror.
FetchContent_Declare(stb_image_write
    URL https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7/stb_image_write.h
        https://cdn.jsdelivr.net/gh/nothings/stb@21866938dc8288aec83f31bb02e655a0d3847cd7/stb_image_write.h
    URL_HASH SHA256=5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b
    DOWNLOAD_NO_EXTRACT ON)

# FFTPACK license (BSD style). Its own build adds tests and several CPU variants, so
# SOURCE_SUBDIR points nowhere and the two files needed are compiled below.
FetchContent_Declare(pffft
    GIT_REPOSITORY https://github.com/marton78/pffft.git
    GIT_TAG c136dfb36314058c8e2fcbca5cd5a113b083ea26
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(pffft)
add_library(spritz_pffft STATIC ${pffft_SOURCE_DIR}/src/pffft.c ${pffft_SOURCE_DIR}/src/pffft_common.c)
target_include_directories(spritz_pffft SYSTEM PUBLIC ${pffft_SOURCE_DIR}/include
    PRIVATE ${pffft_SOURCE_DIR}/include/pffft)
target_compile_definitions(spritz_pffft
    PUBLIC PFFFT_STATIC_DEFINE
    PRIVATE PFFFT_COMMON_NO_DOUBLE PFFFT_DISABLE_WIDE _USE_MATH_DEFINES)

FetchContent_MakeAvailable(nlohmann_json asio stb_image_write)

# For the library. The amalgamation of SQLite 3.55.0 (public domain) comes with SQLiteCpp (MIT), its C++
# wrapper. Both are compiled below, because their own build doesn't let the options of SQLite be chosen.
FetchContent_Declare(SQLiteCpp
    GIT_REPOSITORY https://github.com/SRombauts/SQLiteCpp.git
    GIT_TAG c6b7ea9cce7f5fa029e74c137850ea1859a4d8f0
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(SQLiteCpp)
set(spritz_sqlite_wrapper Backup Column Database Exception Savepoint Statement Transaction)
list(TRANSFORM spritz_sqlite_wrapper PREPEND ${sqlitecpp_SOURCE_DIR}/src/)
list(TRANSFORM spritz_sqlite_wrapper APPEND .cpp)
add_library(spritz_sqlite STATIC ${sqlitecpp_SOURCE_DIR}/sqlite3/sqlite3.c ${spritz_sqlite_wrapper})
target_include_directories(spritz_sqlite SYSTEM PUBLIC ${sqlitecpp_SOURCE_DIR}/include ${sqlitecpp_SOURCE_DIR}/sqlite3)
target_compile_definitions(spritz_sqlite PRIVATE SQLITE_ENABLE_FTS5 SQLITE_DQS=0 SQLITE_THREADSAFE=2
    SQLITE_DEFAULT_MEMSTATUS=0 SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_SHARED_CACHE)
target_link_libraries(spritz_sqlite PUBLIC Threads::Threads)

# Tags of audio files. LGPL 2.1 or MPL 1.1.
set(WITH_ZLIB OFF CACHE BOOL "" FORCE)
set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(taglib
    GIT_REPOSITORY https://github.com/taglib/taglib.git
    GIT_TAG deadc2990767dfbda0701e0ab35fdeea653db08f    # 2.3.2
    SYSTEM EXCLUDE_FROM_ALL)

# A streaming XML parser. MIT.
foreach(part TOOLS EXAMPLES TESTS DOCS PKGCONFIG)
    set(EXPAT_BUILD_${part} OFF CACHE BOOL "" FORCE)
endforeach()
set(EXPAT_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(EXPAT_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(expat
    URL https://github.com/libexpat/libexpat/releases/download/R_2_8_5/expat-2.8.5.tar.xz
    URL_HASH SHA256=1e727b8933ec51a77a9a9d9afcf8e688bce45d907c13e36ab7393fe36e703182
    SYSTEM EXCLUDE_FROM_ALL)

# Case folding, accents and normal forms of Unicode text. MIT.
set(UTF8PROC_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(utf8proc
    GIT_REPOSITORY https://github.com/JuliaStrings/utf8proc.git
    GIT_TAG 79cdd5ab40c79afa559f689ffc13b76812dee1ac    # 2.12.0
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(taglib expat utf8proc)

# TagLib only tells where its headers are once it is installed.
add_library(spritz_taglib INTERFACE)
target_link_libraries(spritz_taglib INTERFACE tag)
target_compile_definitions(spritz_taglib INTERFACE TAGLIB_STATIC)
target_include_directories(spritz_taglib SYSTEM INTERFACE ${taglib_BINARY_DIR} ${taglib_SOURCE_DIR}/taglib)
foreach(folder toolkit mpeg mpeg/id3v1 mpeg/id3v2 mpeg/id3v2/frames mp4 flac ogg ogg/vorbis ogg/flac ogg/opus riff riff/aiff riff/wav)
    target_include_directories(spritz_taglib SYSTEM INTERFACE ${taglib_SOURCE_DIR}/taglib/${folder})
endforeach()

# Time stretching. MPL 2.0, and so is Eigen, which it computes with. Its own build wants a newer CMake and
# brings another copy of pffft.
FetchContent_Declare(bungee
    GIT_REPOSITORY https://github.com/bungee-audio-stretch/bungee.git
    GIT_TAG f52feafedd8e7423982daba1a9a48f7ddfd76f85    # 2.4.43
    GIT_SUBMODULES submodules/eigen
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(bungee)

# Changed in one place. It takes the phases from the sum of all channels, in which sound that is on both sides
# with opposite signs cancels out. With the right side turned by a quarter it doesn't.
set(spritz_bungee_sum "const auto x = transformed.row(i).sum();")
set(spritz_bungee_turned "std::complex<float> x{};
			for (Eigen::Index c = 0; c < transformed.cols(); ++c)
			{
				const std::complex<float> v = transformed(i, c);
				x += (c & 1) != 0 ? std::complex<float>{-v.imag(), v.real()} : v;
			}")
file(READ ${bungee_SOURCE_DIR}/src/Stretcher.cpp spritz_bungee_code)
string(REPLACE "${spritz_bungee_sum}" "${spritz_bungee_turned}" spritz_bungee_changed "${spritz_bungee_code}")
if(spritz_bungee_changed STREQUAL spritz_bungee_code)
    message(FATAL_ERROR "Bungee isn't the version that the change of its phases is made for.")
endif()
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/bungee/Stretcher.cpp CONTENT "${spritz_bungee_changed}" @ONLY)

set(spritz_bungee_sources Assert Fourier Grain Grains Input Instrumentation Output Partials Stretch Synthesis Timing Window version)
list(TRANSFORM spritz_bungee_sources PREPEND ${bungee_SOURCE_DIR}/src/)
list(TRANSFORM spritz_bungee_sources APPEND .cpp)
add_library(spritz_bungee STATIC ${CMAKE_BINARY_DIR}/bungee/Stretcher.cpp ${spritz_bungee_sources})
target_compile_features(spritz_bungee PRIVATE cxx_std_20)
target_include_directories(spritz_bungee SYSTEM PUBLIC ${bungee_SOURCE_DIR}
    PRIVATE ${bungee_SOURCE_DIR}/src ${bungee_SOURCE_DIR}/submodules/eigen ${pffft_SOURCE_DIR}/include/pffft)
target_compile_definitions(spritz_bungee PUBLIC BUNGEE_VISIBILITY=
    PRIVATE BUNGEE_SELF_TEST=0 BUNGEE_VERSION="2.4.43" eigen_assert=BUNGEE_ASSERT1 EIGEN_DONT_PARALLELIZE=1
        _USE_MATH_DEFINES NOMINMAX)
target_link_libraries(spritz_bungee PRIVATE spritz_pffft)
if(MSVC)
    target_compile_options(spritz_bungee PRIVATE /w /Zc:preprocessor)
else()
    # It counts phases in integers that wrap around.
    target_compile_options(spritz_bungee PRIVATE -w -fwrapv)
endif()

# Reading and writing sound files. dr_libs (public domain) reads WAV, AIFF and MP3. The reference libraries
# of Xiph (BSD) do FLAC, Vorbis and Opus.
FetchContent_Declare(dr_libs
    GIT_REPOSITORY https://github.com/mackron/dr_libs.git
    GIT_TAG dfbebc36e7a17a0f9511798c1bd77d96f0e74413
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_Declare(flac
    GIT_REPOSITORY https://github.com/xiph/flac.git
    GIT_TAG 1507800de4b70e21be71f38caa0d9079d0bc6e45    # 1.5.0
    GIT_SUBMODULES ""
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(ogg
    GIT_REPOSITORY https://github.com/xiph/ogg.git
    GIT_TAG be05b13e98b048f0b5a0f5fa8ce514d56db5f822    # 1.3.6
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_Declare(vorbis
    GIT_REPOSITORY https://github.com/xiph/vorbis.git
    GIT_TAG 0657aee69dec8508a0011f47f3b69d7538e9d262    # 1.3.7
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_Declare(opus
    GIT_REPOSITORY https://github.com/xiph/opus.git
    GIT_TAG 22244de5a79bd1d6d623c32e72bf1954b56235be    # 1.6.1
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(opusfile
    GIT_REPOSITORY https://github.com/xiph/opusfile.git
    GIT_TAG 6dfd29e7adb87f2e193575fc3fa88cbf1a0b27df
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)

# A function, so that these settings don't reach other projects.
function(spritz_add_xiph)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    foreach(setting BUILD_CXXLIBS BUILD_PROGRAMS BUILD_EXAMPLES BUILD_TESTING BUILD_DOCS BUILD_SHARED_LIBS
            INSTALL_MANPAGES INSTALL_PKGCONFIG_MODULES INSTALL_CMAKE_CONFIG_MODULE WITH_OGG ENABLE_MULTITHREADING
            OPUS_INSTALL_PKG_CONFIG_MODULE OPUS_INSTALL_CMAKE_CONFIG_MODULE)
        set(${setting} OFF)
    endforeach()
    set(CMAKE_BUILD_TYPE Release)       # in others, libFLAC prints a line for every damaged sample
    FetchContent_MakeAvailable(dr_libs flac ogg vorbis opus opusfile)

    add_library(spritz_dr_libs INTERFACE)
    target_include_directories(spritz_dr_libs SYSTEM INTERFACE ${dr_libs_SOURCE_DIR})

    # What the configure script of libogg would write. Windows and macOS don't use it.
    file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/ogg/ogg/config_types.h CONTENT "#include <stdint.h>
typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;
")
    set(vorbis mdct smallft block envelope window lsp lpc analysis synthesis psy info floor1 floor0 res0 mapping0
        registry codebook sharedbook lookup bitrate vorbisfile vorbisenc)
    list(TRANSFORM vorbis PREPEND ${vorbis_SOURCE_DIR}/lib/)
    list(TRANSFORM vorbis APPEND .c)
    set(opusfile info internal opusfile stream)
    list(TRANSFORM opusfile PREPEND ${opusfile_SOURCE_DIR}/src/)
    list(TRANSFORM opusfile APPEND .c)
    add_library(spritz_xiph STATIC ${ogg_SOURCE_DIR}/src/bitwise.c ${ogg_SOURCE_DIR}/src/framing.c ${vorbis} ${opusfile})
    target_include_directories(spritz_xiph SYSTEM PUBLIC ${ogg_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/ogg
        ${vorbis_SOURCE_DIR}/include ${opusfile_SOURCE_DIR}/include PRIVATE ${vorbis_SOURCE_DIR}/lib)
    target_link_libraries(spritz_xiph PUBLIC opus FLAC)
    if(MSVC)
        target_compile_options(spritz_xiph PRIVATE /w)
        target_compile_definitions(spritz_xiph PRIVATE _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(spritz_xiph PRIVATE -w)
        target_link_libraries(spritz_xiph PUBLIC m)
    endif()
endfunction()
spritz_add_xiph()

# Converting between sample rates. MIT.
FetchContent_Declare(r8brain
    GIT_REPOSITORY https://github.com/avaneev/r8brain-free-src.git
    GIT_TAG 5792291ad66b04e87fd61a3d92606214632c6cfc
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(r8brain)
add_library(spritz_r8brain STATIC ${r8brain_SOURCE_DIR}/fft/pffft_double.c)
target_include_directories(spritz_r8brain SYSTEM INTERFACE ${r8brain_SOURCE_DIR})
target_compile_definitions(spritz_r8brain INTERFACE R8B_PFFFT_DOUBLE=1 PRIVATE _USE_MATH_DEFINES)
# It brings its own copy of pffft for doubles, with functions that ours has too.
foreach(function aligned_malloc aligned_free is_power_of_two next_power_of_two)
    target_compile_definitions(spritz_r8brain PUBLIC pffftd_${function}=r8b_pffftd_${function})
endforeach()
if(NOT MSVC)
    target_compile_options(spritz_r8brain PRIVATE -w)
endif()

# Recognizes files by their content. BSD.
FetchContent_Declare(xxhash
    GIT_REPOSITORY https://github.com/Cyan4973/xxHash.git
    GIT_TAG c87183a77d67f7d37e3d2d1b7eaac5e7c695e4f0    # 0.8.4
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(xxhash)
add_library(spritz_xxhash INTERFACE)
target_include_directories(spritz_xxhash SYSTEM INTERFACE ${xxhash_SOURCE_DIR})

# Runs the models that find beats and separate stems. MIT. Microsoft's own builds. Newer ones need macOS 13 or
# 14, and don't exist for Macs with Intel processors.
option(SPRITZ_WITH_MODELS "Find beats and separate stems with neural networks" ON)
if(SPRITZ_WITH_MODELS)
    set(spritz_onnx_release https://github.com/microsoft/onnxruntime/releases/download/v1.19.2/onnxruntime)
    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" processor)
    if(APPLE)
        set(spritz_onnx osx-universal2-1.19.2.tgz b0289ddbc32f76e5d385abc7b74cc7c2c51cdf2285b7d118bf9d71206e5aee3a)
    elseif(WIN32 AND processor MATCHES "^(amd64|x86_64)$")
        set(spritz_onnx win-x64-1.19.2.zip dc4f841e511977c0a4f02e5066c3d9a58427644010ab4f89b918614a1cd4c2b0)
    elseif(WIN32 AND processor STREQUAL "arm64")
        set(spritz_onnx win-arm64-1.19.2.zip 8c0ffad278a65ea72b8c95d008733ec151602031e35f29d6b510b795b13a42fa)
    elseif(LINUX AND processor MATCHES "^(amd64|x86_64)$")
        set(spritz_onnx linux-x64-1.19.2.tgz eb00c64e0041f719913c4080e0fed7d9963dc3aa9b54664df6036d8308dbcd33)
    elseif(LINUX AND processor MATCHES "^(aarch64|arm64)$")
        set(spritz_onnx linux-aarch64-1.19.2.tgz 5e30145277d6d6fcb0e8f14f0d0ab5048af7b13ffd608023bb1e2875621fab07)
    else()
        message(WARNING "There is no build of ONNX Runtime for this processor. Beats are found without a model, and stems can't be separated.")
        set(SPRITZ_WITH_MODELS OFF)
    endif()
endif()
if(SPRITZ_WITH_MODELS)
    list(GET spritz_onnx 0 archive)
    list(GET spritz_onnx 1 hash)
    FetchContent_Declare(onnxruntime
        URL ${spritz_onnx_release}-${archive}
        URL_HASH SHA256=${hash}
        SOURCE_SUBDIR none
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(onnxruntime)
    add_library(spritz_onnxruntime SHARED IMPORTED GLOBAL)
    target_include_directories(spritz_onnxruntime SYSTEM INTERFACE ${onnxruntime_SOURCE_DIR}/include)
    if(WIN32)
        set_target_properties(spritz_onnxruntime PROPERTIES IMPORTED_LOCATION ${onnxruntime_SOURCE_DIR}/lib/onnxruntime.dll
            IMPORTED_IMPLIB ${onnxruntime_SOURCE_DIR}/lib/onnxruntime.lib)
        # Windows has an old onnxruntime.dll of its own, which is used unless ours is next to the program.
        # So all programs go into one folder.
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/bin>)
        file(COPY ${onnxruntime_SOURCE_DIR}/lib/onnxruntime.dll DESTINATION ${CMAKE_BINARY_DIR}/bin)
    elseif(APPLE)
        set_target_properties(spritz_onnxruntime PROPERTIES IMPORTED_LOCATION ${onnxruntime_SOURCE_DIR}/lib/libonnxruntime.1.19.2.dylib
            IMPORTED_SONAME @rpath/libonnxruntime.1.19.2.dylib)
    else()
        set_target_properties(spritz_onnxruntime PROPERTIES IMPORTED_LOCATION ${onnxruntime_SOURCE_DIR}/lib/libonnxruntime.so.1
            IMPORTED_SONAME libonnxruntime.so.1)
    endif()
endif()

# SHA-256, to check downloaded models. One header, MIT.
FetchContent_Declare(picosha2
    GIT_REPOSITORY https://github.com/okdshin/PicoSHA2.git
    GIT_TAG 161cb3fc4170fa7a3eca9e582cebd27cc4d1fe29
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(picosha2)
add_library(spritz_picosha2 INTERFACE)
target_include_directories(spritz_picosha2 SYSTEM INTERFACE ${picosha2_SOURCE_DIR})

if(NOT SPRITZ_CORE_ONLY)
    FetchContent_MakeAvailable(JUCE)
endif()

if(SPRITZ_BUILD_TESTS)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()
