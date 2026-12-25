spritz_tests(spritz_booth_tests LINK spritz_booth)
# The sounds, plans and click detector of the engine's tests.
target_sources(spritz_booth_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine/EngineTests.cpp)
target_include_directories(spritz_booth_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
