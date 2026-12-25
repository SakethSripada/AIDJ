spritz_tests(spritz_midi_tests LINK spritz_midi)
# The real booth on an engine that is rendered by the tests.
target_sources(spritz_midi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../booth/BoothStage.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../engine/EngineTests.cpp)
target_include_directories(spritz_midi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
