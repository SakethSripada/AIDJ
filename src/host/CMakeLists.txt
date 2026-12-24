# Programs without a window: aidj-headless plays a set for agents, aidj does single things from a shell.
if(NOT TARGET aidj_control_session)
    return()
endif()

add_library(aidj_host STATIC Home.cpp Home.h Arguments.cpp Arguments.h Commands.cpp Commands.h Clock.cpp Clock.h)
target_link_libraries(aidj_host PUBLIC aidj_control_session aidj_mcp)
add_executable(aidj-headless headless.cpp)
add_executable(aidj-command command.cpp)
set_target_properties(aidj-command PROPERTIES OUTPUT_NAME aidj)
target_link_libraries(aidj-headless PRIVATE aidj_host)
target_link_libraries(aidj-command PRIVATE aidj_host)

foreach(target aidj_host aidj-headless aidj-command)
    target_include_directories(${target} PUBLIC ${PROJECT_SOURCE_DIR}/src)
    target_compile_features(${target} PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4244 /wd4267 /wd4305 /wd4458 /wd4996)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wno-sign-conversion)
    endif()
endforeach()

add_custom_command(TARGET aidj-headless POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets/samples $<TARGET_FILE_DIR:aidj-headless>/Samples
    VERBATIM)
