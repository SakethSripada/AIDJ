spritz_tests(spritz_session_tests LINK spritz_session nlohmann_json::nlohmann_json)
target_compile_definitions(spritz_session_tests PRIVATE SPRITZ_SAMPLES="${PROJECT_SOURCE_DIR}/assets/samples")
