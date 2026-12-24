juce_add_binary_data(aidj_ui_data
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${PROJECT_SOURCE_DIR}/assets/fonts/IBMPlexSans.ttf)

aidj_module(aidj_ui JUCE LINK aidj_music aidj_engine aidj_plan aidj_booth aidj_midi aidj_devices PRIVATE_LINK aidj_ui_data)
