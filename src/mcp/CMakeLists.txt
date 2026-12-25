# The protocol and the local connection. spritz-dj-mcp has nothing else in it, so that it stays small and starts at once.
find_package(Threads REQUIRED)

file(GLOB protocol_sources CONFIGURE_DEPENDS protocol/*.h protocol/*.cpp)
add_library(spritz_mcp_protocol STATIC ${protocol_sources} bridge/AgentKey.cpp bridge/AgentKey.h bridge/Bridge.cpp bridge/Bridge.h)
add_library(spritz_mcp STATIC Server.cpp Server.h)
add_executable(spritz-dj-mcp bridge/main.cpp)

target_include_directories(spritz_mcp_protocol PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_include_directories(spritz_mcp_protocol SYSTEM PUBLIC ${asio_SOURCE_DIR}/asio/include)
target_compile_features(spritz_mcp_protocol PUBLIC cxx_std_20)
target_compile_definitions(spritz_mcp_protocol PUBLIC ASIO_STANDALONE ASIO_NO_DEPRECATED SPRITZ_VERSION="${PROJECT_VERSION}")
target_link_libraries(spritz_mcp_protocol PUBLIC nlohmann_json::nlohmann_json Threads::Threads)
target_link_libraries(spritz_mcp PUBLIC spritz_mcp_protocol)
target_link_libraries(spritz-dj-mcp PRIVATE spritz_mcp_protocol)

if(WIN32)
    target_compile_definitions(spritz_mcp_protocol PUBLIC _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(spritz_mcp_protocol PUBLIC ws2_32 mswsock advapi32)
endif()

foreach(target spritz_mcp_protocol spritz_mcp spritz-dj-mcp)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4244 /wd4267 /wd4305 /wd4458 /wd4996)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wno-sign-conversion)
    endif()
endforeach()
