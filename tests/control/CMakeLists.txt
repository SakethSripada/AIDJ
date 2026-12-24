aidj_tests(aidj_control_tests LINK aidj_control aidj_library)

# The program that the end-to-end test talks to: the real tools and server over a set without sound.
get_target_property(sources aidj_control_tests SOURCES)
list(FILTER sources EXCLUDE REGEX "/host/|/session/|/WithoutCritic")
set_target_properties(aidj_control_tests PROPERTIES SOURCES "${sources}")

add_executable(aidj_control_host host/main.cpp FakeHost.cpp FakeHost.h)
target_link_libraries(aidj_control_host PRIVATE aidj_control aidj_mcp)
target_include_directories(aidj_control_host PRIVATE ${PROJECT_SOURCE_DIR}/tests/control)

# Until the critic is there, the one function of it that the tools call.
if(NOT TARGET aidj_critic)
    target_sources(aidj_control_tests PRIVATE WithoutCritic.cpp)
    target_sources(aidj_control_host PRIVATE WithoutCritic.cpp)
endif()

# The same tools over the real session, in the room that the session is tested in.
if(TARGET aidj_control_session)
    add_executable(aidj_control_session_tests session/session_test.cpp ${PROJECT_SOURCE_DIR}/tests/session/Room.cpp FakeHost.cpp)
    target_link_libraries(aidj_control_session_tests PRIVATE aidj_control_session aidj_library Catch2::Catch2WithMain)
    target_include_directories(aidj_control_session_tests PRIVATE ${PROJECT_SOURCE_DIR}/tests/session ${CMAKE_CURRENT_SOURCE_DIR})
    catch_discover_tests(aidj_control_session_tests DISCOVERY_TIMEOUT 60)
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME "agents play a set over MCP"
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/end_to_end.py $<TARGET_FILE:aidj_control_host> $<TARGET_FILE:aidj-mcp>)
    set_tests_properties("agents play a set over MCP" PROPERTIES TIMEOUT 60)
endif()
