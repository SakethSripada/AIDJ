spritz_tests(spritz_autopilot_tests LINK spritz_autopilot)

# Plays an hour of real sound and measures it. Needs SPRITZ_TEST_MUSIC.
add_executable(spritz_autopilot_hour EXCLUDE_FROM_ALL bench/hour.cpp ../critic/TestMusic.cpp)
target_link_libraries(spritz_autopilot_hour PRIVATE spritz_autopilot nlohmann_json::nlohmann_json)
