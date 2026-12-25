# Programs without a window: spritz-dj-headless plays a set for agents, spritz does single things from a shell.
if(NOT TARGET spritz_control_session)
    return()
endif()

add_library(spritz_host STATIC Home.cpp Home.h Arguments.cpp Arguments.h Commands.cpp Commands.h Clock.cpp Clock.h)
target_link_libraries(spritz_host PUBLIC spritz_control_session spritz_mcp)
add_executable(spritz-dj-headless headless.cpp)
add_executable(spritz-dj-command command.cpp)
set_target_properties(spritz-dj-command PROPERTIES OUTPUT_NAME spritz)
target_link_libraries(spritz-dj-headless PRIVATE spritz_host)
target_link_libraries(spritz-dj-command PRIVATE spritz_host)

foreach(target spritz_host spritz-dj-headless spritz-dj-command)
    target_include_directories(${target} PUBLIC ${PROJECT_SOURCE_DIR}/src)
    target_compile_features(${target} PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4244 /wd4267 /wd4305 /wd4458 /wd4996)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wno-sign-conversion)
    endif()
endforeach()

add_custom_command(TARGET spritz-dj-headless POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets/samples $<TARGET_FILE_DIR:spritz-dj-headless>/Samples
    VERBATIM)
