aidj_tests(aidj_booth_tests LINK aidj_booth)
# The sounds, plans and click detector of the engine's tests.
target_sources(aidj_booth_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine/EngineTests.cpp)
target_include_directories(aidj_booth_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
