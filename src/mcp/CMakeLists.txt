# The protocol and the local connection. aidj-mcp has nothing else in it, so that it stays small and starts at once.
find_package(Threads REQUIRED)

file(GLOB protocol_sources CONFIGURE_DEPENDS protocol/*.h protocol/*.cpp)
add_library(aidj_mcp_protocol STATIC ${protocol_sources} bridge/AgentKey.cpp bridge/AgentKey.h bridge/Bridge.cpp bridge/Bridge.h)
add_library(aidj_mcp STATIC Server.cpp Server.h)
add_executable(aidj-mcp bridge/main.cpp)

target_include_directories(aidj_mcp_protocol PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_include_directories(aidj_mcp_protocol SYSTEM PUBLIC ${asio_SOURCE_DIR}/asio/include)
target_compile_features(aidj_mcp_protocol PUBLIC cxx_std_20)
target_compile_definitions(aidj_mcp_protocol PUBLIC ASIO_STANDALONE ASIO_NO_DEPRECATED AIDJ_VERSION="${PROJECT_VERSION}")
target_link_libraries(aidj_mcp_protocol PUBLIC nlohmann_json::nlohmann_json Threads::Threads)
target_link_libraries(aidj_mcp PUBLIC aidj_mcp_protocol)
target_link_libraries(aidj-mcp PRIVATE aidj_mcp_protocol)

if(WIN32)
    target_compile_definitions(aidj_mcp_protocol PUBLIC _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(aidj_mcp_protocol PUBLIC ws2_32 mswsock advapi32)
endif()

foreach(target aidj_mcp_protocol aidj_mcp aidj-mcp)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4244 /wd4267 /wd4305 /wd4458 /wd4996)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wno-sign-conversion)
    endif()
endforeach()
