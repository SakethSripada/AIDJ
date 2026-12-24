aidj_tests(aidj_library_tests LINK aidj_library aidj_sqlite aidj_taglib)
target_compile_definitions(aidj_library_tests PRIVATE LIBRARY_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

add_executable(aidj_library_bench EXCLUDE_FROM_ALL bench/library_bench.cpp)
target_link_libraries(aidj_library_bench PRIVATE aidj_library Catch2::Catch2)
target_include_directories(aidj_library_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(aidj_library_bench PRIVATE LIBRARY_TEST_DATA="")
