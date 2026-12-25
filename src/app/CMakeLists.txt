# Everything but main.cpp is a library, so that tests can use it.
spritz_module(spritz_app_parts JUCE LINK spritz_ui spritz_devices spritz_control_session spritz_mcp spritz_midi_ports spritz_analysis PRIVATE_LINK nlohmann_json::nlohmann_json)
if(APPLE)
    target_sources(spritz_app_parts PRIVATE TitleBar.mm)
    set_source_files_properties(TitleBar.mm PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    target_link_libraries(spritz_app_parts PRIVATE "-framework AppKit")
endif()
target_compile_definitions(spritz_app_parts PRIVATE SPRITZ_APP_VERSION="${PROJECT_VERSION}")

# macOS shows small pictures inside an icon file as noise, and scales the big one well.
if(NOT APPLE)
    set(small_icon ICON_SMALL ${PROJECT_SOURCE_DIR}/assets/app/icon-48.png)
endif()

juce_add_gui_app(SpritzDJ
    PRODUCT_NAME "Spritz DJ"
    COMPANY_NAME "Spritz DJ"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID io.github.sakethsripada.spritzdj
    ICON_BIG ${PROJECT_SOURCE_DIR}/assets/app/icon-1024.png
    ${small_icon}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Spritz DJ needs the microphone to mix your voice into the set."
    PLIST_TO_MERGE "<plist><dict><key>LSAppNapIsDisabled</key><true/><key>LSApplicationCategoryType</key><string>public.app-category.music</string></dict></plist>")

target_sources(SpritzDJ PRIVATE main.cpp)
target_compile_definitions(SpritzDJ PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:SpritzDJ,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:SpritzDJ,JUCE_VERSION>")
target_link_libraries(SpritzDJ PRIVATE spritz_app_parts)
spritz_use_precompiled_headers(SpritzDJ)

# What runs beside the program or inside its bundle, so that a build can be started as it is.
add_dependencies(SpritzDJ spritz-dj-mcp)
if(APPLE)
    set(resources "$<TARGET_BUNDLE_CONTENT_DIR:SpritzDJ>/Resources")
else()
    set(resources "$<TARGET_FILE_DIR:SpritzDJ>")
endif()
add_custom_command(TARGET SpritzDJ POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:spritz-dj-mcp> $<TARGET_FILE_DIR:SpritzDJ>
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets/samples ${resources}/Samples
    VERBATIM)

# The library that runs the models goes along, and is looked for only there.
if(TARGET spritz_onnxruntime)
    if(APPLE)
        set(libraries "$<TARGET_BUNDLE_CONTENT_DIR:SpritzDJ>/Frameworks")
        set(origin "@executable_path/../Frameworks")
    else()
        set(libraries "$<TARGET_FILE_DIR:SpritzDJ>")
        set(origin "$ORIGIN")
    endif()
    set_target_properties(SpritzDJ PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "${origin}")
    add_custom_command(TARGET SpritzDJ POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${libraries}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:spritz_onnxruntime> ${libraries}
        VERBATIM)
endif()
