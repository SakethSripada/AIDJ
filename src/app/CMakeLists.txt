# Everything but main.cpp is a library, so that tests can use it.
aidj_module(aidj_app_parts JUCE LINK aidj_ui aidj_devices aidj_control_session aidj_mcp aidj_midi_ports aidj_analysis PRIVATE_LINK nlohmann_json::nlohmann_json)
if(APPLE)
    target_sources(aidj_app_parts PRIVATE TitleBar.mm)
    set_source_files_properties(TitleBar.mm PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    target_link_libraries(aidj_app_parts PRIVATE "-framework AppKit")
endif()
target_compile_definitions(aidj_app_parts PRIVATE AIDJ_APP_VERSION="${PROJECT_VERSION}")

# macOS shows small pictures inside an icon file as noise, and scales the big one well.
if(NOT APPLE)
    set(small_icon ICON_SMALL ${PROJECT_SOURCE_DIR}/assets/app/icon-48.png)
endif()

juce_add_gui_app(AIDJ
    PRODUCT_NAME "AIDJ"
    COMPANY_NAME "AIDJ"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID org.aidj.app
    ICON_BIG ${PROJECT_SOURCE_DIR}/assets/app/icon-1024.png
    ${small_icon}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "AIDJ needs the microphone to mix your voice into the set."
    PLIST_TO_MERGE "<plist><dict><key>LSAppNapIsDisabled</key><true/><key>LSApplicationCategoryType</key><string>public.app-category.music</string></dict></plist>")

target_sources(AIDJ PRIVATE main.cpp)
target_compile_definitions(AIDJ PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AIDJ,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AIDJ,JUCE_VERSION>")
target_link_libraries(AIDJ PRIVATE aidj_app_parts)
aidj_use_precompiled_headers(AIDJ)

# What runs beside the program or inside its bundle, so that a build can be started as it is.
add_dependencies(AIDJ aidj-mcp)
if(APPLE)
    set(resources "$<TARGET_BUNDLE_CONTENT_DIR:AIDJ>/Resources")
else()
    set(resources "$<TARGET_FILE_DIR:AIDJ>")
endif()
add_custom_command(TARGET AIDJ POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:aidj-mcp> $<TARGET_FILE_DIR:AIDJ>
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets/samples ${resources}/Samples
    VERBATIM)

# The library that runs the models goes along, and is looked for only there.
if(TARGET aidj_onnxruntime)
    if(APPLE)
        set(libraries "$<TARGET_BUNDLE_CONTENT_DIR:AIDJ>/Frameworks")
        set(origin "@executable_path/../Frameworks")
    else()
        set(libraries "$<TARGET_FILE_DIR:AIDJ>")
        set(origin "$ORIGIN")
    endif()
    set_target_properties(AIDJ PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "${origin}")
    add_custom_command(TARGET AIDJ POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${libraries}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:aidj_onnxruntime> ${libraries}
        VERBATIM)
endif()
