# Three libraries. The session runs scripts itself, the tools reach the session only through Host, and
# SessionHost joins the two.
file(GLOB script_sources CONFIGURE_DEPENDS script/*.h script/*.cpp)
file(GLOB control_sources CONFIGURE_DEPENDS *.h *.cpp tools/*.h tools/*.cpp picture/*.h picture/*.cpp)
list(FILTER control_sources EXCLUDE REGEX "SessionHost")

add_library(aidj_script STATIC ${script_sources})
target_link_libraries(aidj_script PUBLIC aidj_plan aidj_dsp)

add_library(aidj_control STATIC ${control_sources})
target_link_libraries(aidj_control PUBLIC aidj_script aidj_mcp_protocol)
target_include_directories(aidj_control SYSTEM PRIVATE ${stb_image_write_SOURCE_DIR})
if(TARGET aidj_critic)
    target_link_libraries(aidj_control PUBLIC aidj_critic)
endif()
set(control_targets aidj_script aidj_control)

if(EXISTS ${PROJECT_SOURCE_DIR}/src/session/CMakeLists.txt)
    add_library(aidj_control_session STATIC SessionHost.cpp SessionHost.h)
    target_link_libraries(aidj_control_session PUBLIC aidj_control aidj_session)
    list(APPEND control_targets aidj_control_session)
endif()

foreach(target ${control_targets})
    target_include_directories(${target} PUBLIC ${PROJECT_SOURCE_DIR}/src)
    target_compile_features(${target} PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4244 /wd4267 /wd4305 /wd4458 /wd4996)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wno-sign-conversion)
    endif()
endforeach()
