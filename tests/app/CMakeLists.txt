file(GLOB app_test_sources CONFIGURE_DEPENDS *.h *.cpp)
add_executable(aidj_app_tests ${app_test_sources})
target_link_libraries(aidj_app_tests PRIVATE aidj_app_parts Catch2::Catch2)
target_include_directories(aidj_app_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
aidj_use_precompiled_headers(aidj_app_tests)
catch_discover_tests(aidj_app_tests DISCOVERY_TIMEOUT 60)

# aidj_app_shots <folder>    draws every page of the settings and every card into pictures, without a display
add_executable(aidj_app_shots bench/shots.cpp)
target_link_libraries(aidj_app_shots PRIVATE aidj_app_parts)
target_include_directories(aidj_app_shots PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
aidj_use_precompiled_headers(aidj_app_shots)
