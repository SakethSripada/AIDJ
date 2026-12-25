spritz_tests(spritz_mcp_tests LINK spritz_mcp)
target_compile_definitions(spritz_mcp_tests PRIVATE SPRITZ_BRIDGE="$<TARGET_FILE:spritz-dj-mcp>")
add_dependencies(spritz_mcp_tests spritz-dj-mcp)
