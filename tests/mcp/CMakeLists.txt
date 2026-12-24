aidj_tests(aidj_mcp_tests LINK aidj_mcp)
target_compile_definitions(aidj_mcp_tests PRIVATE AIDJ_BRIDGE="$<TARGET_FILE:aidj-mcp>")
add_dependencies(aidj_mcp_tests aidj-mcp)
