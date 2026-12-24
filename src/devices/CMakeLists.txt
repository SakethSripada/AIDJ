aidj_module(aidj_devices JUCE LINK aidj_dsp aidj_engine)

if(APPLE)
    target_link_libraries(aidj_devices PRIVATE "-framework IOKit" "-framework CoreFoundation")
endif()
