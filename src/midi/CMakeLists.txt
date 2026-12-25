# Without JUCE. What opens the ports is in the folder ports, a library of its own that the full build adds.
spritz_module(spritz_midi LINK spritz_engine $<TARGET_NAME_IF_EXISTS:spritz_booth> PRIVATE_LINK nlohmann_json::nlohmann_json)
get_target_property(sources spritz_midi SOURCES)
list(FILTER sources EXCLUDE REGEX "/midi/ports/")
set_property(TARGET spritz_midi PROPERTY SOURCES ${sources})

# The mappings become part of the program, so that there is no folder to lose. As numbers, because compilers
# limit how long a text may be.
file(GLOB mappings CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/controllers/*.json)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${mappings})
set(arrays "")
set(list "")
set(number 0)
foreach(file ${mappings})
    get_filename_component(name ${file} NAME)
    file(READ ${file} bytes HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${bytes}")
    string(APPEND arrays "constexpr unsigned char mapping${number}[] { ${bytes} };\n")
    string(APPEND list "    { \"${name}\", textOf (mapping${number}, sizeof (mapping${number})) },\n")
    math(EXPR number "${number} + 1")
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/BuiltIn.cpp @ONLY CONTENT [[
#include "midi/BuiltIn.h"

namespace spritz::midi
{
namespace
{
@arrays@
std::string_view textOf (const unsigned char* bytes, std::size_t size)     { return { reinterpret_cast<const char*> (bytes), size }; }
}

std::vector<std::pair<std::string_view, std::string_view>> builtInMappings()
{
    return {
@list@    };
}
}
]])
target_sources(spritz_midi PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/BuiltIn.cpp)
