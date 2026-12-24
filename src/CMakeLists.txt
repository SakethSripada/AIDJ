# Without JUCE, in the order in which they build on each other.
foreach(module dsp music media engine analysis library plan critic booth autopilot session control mcp host)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${module}/CMakeLists.txt)
        add_subdirectory(${module})
    endif()
endforeach()

if(NOT AIDJ_CORE_ONLY)
    foreach(module platform devices midi ui app)
        if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${module}/CMakeLists.txt)
            add_subdirectory(${module})
        endif()
    endforeach()
endif()
