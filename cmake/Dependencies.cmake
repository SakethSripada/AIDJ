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

# One header out of a repository of many. Writes PNG.
FetchContent_Declare(stb_image_write
    URL https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7/stb_image_write.h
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
add_library(aidj_pffft STATIC ${pffft_SOURCE_DIR}/src/pffft.c ${pffft_SOURCE_DIR}/src/pffft_common.c)
target_include_directories(aidj_pffft SYSTEM PUBLIC ${pffft_SOURCE_DIR}/include
    PRIVATE ${pffft_SOURCE_DIR}/include/pffft)
target_compile_definitions(aidj_pffft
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
set(aidj_sqlite_wrapper Backup Column Database Exception Savepoint Statement Transaction)
list(TRANSFORM aidj_sqlite_wrapper PREPEND ${sqlitecpp_SOURCE_DIR}/src/)
list(TRANSFORM aidj_sqlite_wrapper APPEND .cpp)
add_library(aidj_sqlite STATIC ${sqlitecpp_SOURCE_DIR}/sqlite3/sqlite3.c ${aidj_sqlite_wrapper})
target_include_directories(aidj_sqlite SYSTEM PUBLIC ${sqlitecpp_SOURCE_DIR}/include ${sqlitecpp_SOURCE_DIR}/sqlite3)
target_compile_definitions(aidj_sqlite PRIVATE SQLITE_ENABLE_FTS5 SQLITE_DQS=0 SQLITE_THREADSAFE=2
    SQLITE_DEFAULT_MEMSTATUS=0 SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_SHARED_CACHE)
target_link_libraries(aidj_sqlite PUBLIC Threads::Threads)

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
add_library(aidj_taglib INTERFACE)
target_link_libraries(aidj_taglib INTERFACE tag)
target_compile_definitions(aidj_taglib INTERFACE TAGLIB_STATIC)
target_include_directories(aidj_taglib SYSTEM INTERFACE ${taglib_BINARY_DIR} ${taglib_SOURCE_DIR}/taglib)
foreach(folder toolkit mpeg mpeg/id3v1 mpeg/id3v2 mpeg/id3v2/frames mp4 flac ogg ogg/vorbis ogg/flac ogg/opus riff riff/aiff riff/wav)
    target_include_directories(aidj_taglib SYSTEM INTERFACE ${taglib_SOURCE_DIR}/taglib/${folder})
endforeach()

# Time stretching. MIT, both. Headers only, of which one file is compiled in src/engine/deck.
FetchContent_Declare(signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG 88061fd4eda56a2353c5d65c74aa3f4ccf76f9da    # 1.3.2
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_Declare(signalsmith_linear
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/linear.git
    GIT_TAG 7bb1c8f36794d6980080ce817c91f8da8fe56a66
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(signalsmith_stretch signalsmith_linear)
add_library(aidj_signalsmith INTERFACE)
target_include_directories(aidj_signalsmith SYSTEM INTERFACE
    ${signalsmith_stretch_SOURCE_DIR}/include ${signalsmith_linear_SOURCE_DIR}/include)
target_compile_definitions(aidj_signalsmith INTERFACE SIGNALSMITH_USE_PFFFT)
target_link_libraries(aidj_signalsmith INTERFACE aidj_pffft)

if(NOT AIDJ_CORE_ONLY)
    FetchContent_MakeAvailable(JUCE)
endif()

if(AIDJ_BUILD_TESTS)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()
