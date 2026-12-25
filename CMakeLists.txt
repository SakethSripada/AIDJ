cmake_minimum_required(VERSION 3.28)

set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0 CACHE STRING "Minimum macOS version")
project(SpritzDJ VERSION 0.1.0 LANGUAGES C CXX)

option(SPRITZ_BUILD_TESTS "Build the test suite" ON)
option(SPRITZ_CORE_ONLY "Build everything that needs no JUCE: engine, analysis, plans and their tests" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(cmake/Dependencies.cmake)
include(cmake/Module.cmake)
add_subdirectory(src)

if(SPRITZ_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
