# Without JUCE, in the order in which they build on each other.
foreach(module dsp music media engine analysis library plan critic booth midi autopilot session control mcp host)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${module}/CMakeLists.txt)
        add_subdirectory(${module})
    endif()
endforeach()

if(NOT SPRITZ_CORE_ONLY)
    foreach(module platform devices midi/ports ui app)
        if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${module}/CMakeLists.txt)
            add_subdirectory(${module})
        endif()
    endforeach()
endif()
