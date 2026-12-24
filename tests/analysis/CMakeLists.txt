aidj_tests(aidj_analysis_tests LINK aidj_analysis)
target_compile_definitions(aidj_analysis_tests PRIVATE AIDJ_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/files/data")
