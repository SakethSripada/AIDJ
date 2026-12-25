# spritz_module(name [JUCE] [LINK libraries...])
#
# A static library made of every source file in the calling directory. Modules without JUCE
# can't include it, which keeps the engine and everything around it testable by itself.
function(spritz_module name)
    cmake_parse_arguments(arg "JUCE" "" "LINK;PRIVATE_LINK" ${ARGN})
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS *.h *.cpp)
    list(FILTER sources EXCLUDE REGEX "/main\\.cpp$")

    add_library(${name} STATIC ${sources})
    target_include_directories(${name} PUBLIC ${PROJECT_SOURCE_DIR}/src)
    target_compile_features(${name} PUBLIC cxx_std_20)
    target_link_libraries(${name} PUBLIC ${arg_LINK} PRIVATE ${arg_PRIVATE_LINK})

    if(arg_JUCE)
        target_link_libraries(${name} PUBLIC spritz_platform)
        spritz_use_precompiled_headers(${name})
    endif()

    if(MSVC)
        target_compile_options(${name} PRIVATE /W4 /wd4244 /wd4267 /wd4305 /wd4458 /wd4996)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wshadow -Wno-sign-conversion)
    endif()
endfunction()
