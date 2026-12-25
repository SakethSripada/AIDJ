spritz_module(spritz_devices JUCE LINK spritz_dsp spritz_engine)

if(APPLE)
    target_link_libraries(spritz_devices PRIVATE "-framework IOKit" "-framework CoreFoundation")
endif()
