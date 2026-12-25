juce_add_binary_data(spritz_ui_data
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${PROJECT_SOURCE_DIR}/assets/fonts/IBMPlexSans.ttf)

spritz_module(spritz_ui JUCE LINK spritz_music spritz_engine spritz_plan spritz_booth spritz_midi spritz_devices PRIVATE_LINK spritz_ui_data)
