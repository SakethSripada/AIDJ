spritz_tests(spritz_critic_tests LINK spritz_critic nlohmann_json::nlohmann_json)

# Programs for tuning the critic on real tracks. They need SPRITZ_TEST_MUSIC.
#   calibrate     says what is found in good mixes and in ones that are broken on purpose
#   evaluate      compares suggestions with simpler ways of mixing the same tracks
#   render_cost   how long rendering alone takes
foreach(program calibrate evaluate render_cost)
    add_executable(spritz_critic_${program} EXCLUDE_FROM_ALL bench/${program}.cpp TestMusic.cpp)
    target_link_libraries(spritz_critic_${program} PRIVATE spritz_critic nlohmann_json::nlohmann_json)
    target_include_directories(spritz_critic_${program} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()
