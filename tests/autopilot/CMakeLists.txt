aidj_tests(aidj_autopilot_tests LINK aidj_autopilot)

# Plays an hour of real sound and measures it. Needs AIDJ_TEST_MUSIC.
add_executable(aidj_autopilot_hour EXCLUDE_FROM_ALL bench/hour.cpp ../critic/TestMusic.cpp)
target_link_libraries(aidj_autopilot_hour PRIVATE aidj_autopilot nlohmann_json::nlohmann_json)
