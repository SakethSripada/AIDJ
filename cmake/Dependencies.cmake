# Third-party sources, pinned to exact commits so every build is reproducible.
#
# To build against a local checkout instead of downloading, configure with
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE

include(FetchContent)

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

FetchContent_MakeAvailable(nlohmann_json)

if(NOT AIDJ_CORE_ONLY)
    FetchContent_MakeAvailable(JUCE)
endif()

if(AIDJ_BUILD_TESTS)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()
