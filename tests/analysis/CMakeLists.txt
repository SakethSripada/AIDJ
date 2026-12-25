spritz_tests(spritz_analysis_tests LINK spritz_analysis)
target_compile_definitions(spritz_analysis_tests PRIVATE SPRITZ_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/files/data")
