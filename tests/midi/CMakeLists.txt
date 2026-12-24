aidj_tests(aidj_midi_tests LINK aidj_midi)
# The real booth on an engine that is rendered by the tests.
target_sources(aidj_midi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../booth/BoothStage.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../engine/EngineTests.cpp)
target_include_directories(aidj_midi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
