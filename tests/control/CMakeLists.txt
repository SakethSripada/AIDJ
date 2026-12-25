spritz_tests(spritz_control_tests LINK spritz_control spritz_library)

# The program that the end-to-end test talks to: the real tools and server over a set without sound.
get_target_property(sources spritz_control_tests SOURCES)
list(FILTER sources EXCLUDE REGEX "/host/|/session/|/WithoutCritic")
set_target_properties(spritz_control_tests PROPERTIES SOURCES "${sources}")

add_executable(spritz_control_host host/main.cpp FakeHost.cpp FakeHost.h)
target_link_libraries(spritz_control_host PRIVATE spritz_control spritz_mcp)
target_include_directories(spritz_control_host PRIVATE ${PROJECT_SOURCE_DIR}/tests/control)

# Until the critic is there, the one function of it that the tools call.
if(NOT TARGET spritz_critic)
    target_sources(spritz_control_tests PRIVATE WithoutCritic.cpp)
    target_sources(spritz_control_host PRIVATE WithoutCritic.cpp)
endif()

# The same tools over the real session, in the room that the session is tested in.
if(TARGET spritz_control_session)
    add_executable(spritz_control_session_tests session/session_test.cpp ${PROJECT_SOURCE_DIR}/tests/session/Room.cpp FakeHost.cpp)
    target_link_libraries(spritz_control_session_tests PRIVATE spritz_control_session spritz_library Catch2::Catch2WithMain)
    target_include_directories(spritz_control_session_tests PRIVATE ${PROJECT_SOURCE_DIR}/tests/session ${CMAKE_CURRENT_SOURCE_DIR})
    catch_discover_tests(spritz_control_session_tests DISCOVERY_TIMEOUT 60)
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME "agents play a set over MCP"
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/end_to_end.py $<TARGET_FILE:spritz_control_host> $<TARGET_FILE:spritz-dj-mcp>)
    set_tests_properties("agents play a set over MCP" PROPERTIES TIMEOUT 60)
endif()
