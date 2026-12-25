file(GLOB ui_test_sources CONFIGURE_DEPENDS *.h *.cpp)
add_executable(spritz_ui_tests ${ui_test_sources})
target_link_libraries(spritz_ui_tests PRIVATE spritz_ui spritz_library Catch2::Catch2)
target_include_directories(spritz_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
spritz_use_precompiled_headers(spritz_ui_tests)
catch_discover_tests(spritz_ui_tests DISCOVERY_TIMEOUT 60)

# spritz_ui_shots <folder>    draws every state of the window into pictures, without a display
# spritz_ui_bench             measures how long painting takes
# spritz_ui_demo [scene]      opens the window on the made-up set, to try it by hand
foreach(tool shots bench demo)
    add_executable(spritz_ui_${tool} bench/${tool}.cpp bench/Painter.h UiFixture.h)
    target_link_libraries(spritz_ui_${tool} PRIVATE spritz_ui)
    target_include_directories(spritz_ui_${tool} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    spritz_use_precompiled_headers(spritz_ui_${tool})
endforeach()
