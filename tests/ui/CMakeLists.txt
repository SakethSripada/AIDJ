file(GLOB ui_test_sources CONFIGURE_DEPENDS *.h *.cpp)
add_executable(aidj_ui_tests ${ui_test_sources})
target_link_libraries(aidj_ui_tests PRIVATE aidj_ui Catch2::Catch2)
target_include_directories(aidj_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
aidj_use_precompiled_headers(aidj_ui_tests)
catch_discover_tests(aidj_ui_tests DISCOVERY_TIMEOUT 60)

# aidj_ui_shots <folder>    draws every state of the window into pictures, without a display
# aidj_ui_bench             measures how long painting takes
# aidj_ui_demo [scene]      opens the window on the made-up set, to try it by hand
foreach(tool shots bench demo)
    add_executable(aidj_ui_${tool} bench/${tool}.cpp bench/Painter.h UiFixture.h)
    target_link_libraries(aidj_ui_${tool} PRIVATE aidj_ui)
    target_include_directories(aidj_ui_${tool} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    aidj_use_precompiled_headers(aidj_ui_${tool})
endforeach()
