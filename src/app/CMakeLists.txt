add_executable(irrigation_app
    main.cpp
)

set_target_properties(irrigation_app PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    AUTOUIC ON
)

target_link_libraries(irrigation_app
    PRIVATE
        irrigation_ui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)

target_compile_features(irrigation_app PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(irrigation_app PRIVATE /W4 /permissive-)
    target_compile_definitions(irrigation_app PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(irrigation_app PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_sources(irrigation_app PRIVATE app_icon.rc)
    irrigation_copy_sqlite_dll(irrigation_app)
    irrigation_copy_libredwg_dll(irrigation_app)
    add_custom_command(TARGET irrigation_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/LICENSE"
                "$<TARGET_FILE_DIR:irrigation_app>/LICENSE"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES"
                "$<TARGET_FILE_DIR:irrigation_app>/THIRD_PARTY_NOTICES"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/resources/icons/LICENSE.md"
                "$<TARGET_FILE_DIR:irrigation_app>/ICONS_LICENSE.md"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/docs/SOURCE_DISTRIBUTION.md"
                "$<TARGET_FILE_DIR:irrigation_app>/SOURCE_DISTRIBUTION.md"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/vcpkg.json"
                "$<TARGET_FILE_DIR:irrigation_app>/vcpkg.json"
        COMMENT "Deploying GPL-3.0 LICENSE, THIRD_PARTY_NOTICES, and source-offer docs for irrigation_app"
    )
    get_target_property(_qt6_core_loc Qt6::Core IMPORTED_LOCATION_RELEASE)
    if(NOT _qt6_core_loc)
        get_target_property(_qt6_core_loc Qt6::Core IMPORTED_LOCATION_DEBUG)
    endif()
    if(_qt6_core_loc)
        get_filename_component(_qt6_bin_dir "${_qt6_core_loc}" DIRECTORY)
        find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt6_bin_dir}")
        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET irrigation_app POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                        $<IF:$<CONFIG:Debug>,--debug,--release>
                        --no-translations
                        --no-opengl-sw
                        "$<TARGET_FILE:irrigation_app>"
                COMMENT "Deploying Qt runtime DLLs for irrigation_app ($<CONFIG>)"
            )
            set(_qt6_offscreen_src "${_qt6_bin_dir}/../plugins/platforms/$<IF:$<CONFIG:Debug>,qoffscreend.dll,qoffscreen.dll>")
            add_custom_command(TARGET irrigation_app POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:irrigation_app>/platforms"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt6_offscreen_src}"
                        "$<TARGET_FILE_DIR:irrigation_app>/platforms"
                COMMENT "Deploying Qt offscreen platform plugin for irrigation_app ($<CONFIG>)"
            )
        endif()
    endif()
endif()

if(WIN32)
    install(TARGETS irrigation_app RUNTIME DESTINATION .)
    install(FILES
        "${CMAKE_SOURCE_DIR}/LICENSE"
        "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES"
        "${CMAKE_SOURCE_DIR}/docs/SOURCE_DISTRIBUTION.md"
        "${CMAKE_SOURCE_DIR}/vcpkg.json"
        DESTINATION .
    )
    install(FILES "${CMAKE_SOURCE_DIR}/resources/icons/LICENSE.md"
        DESTINATION .
        RENAME "ICONS_LICENSE.md"
    )
    # Install deployed runtime DLLs and Qt plugin subdirectories (platforms,
    # imageformats, iconengines, styles, tls, generic, networkinformation)
    # from the matching config output directory, excluding symbols/artifacts.
    # Note: Do NOT exclude generic "*d.dll" because Qt TLS plugins such as
    # qcertonlybackend.dll, qopensslbackend.dll, and qschannelbackend.dll end in "d.dll".
    install(DIRECTORY "$<TARGET_FILE_DIR:irrigation_app>/"
        DESTINATION .
        FILES_MATCHING
            PATTERN "*.dll"
            PATTERN "*.pdb" EXCLUDE
            PATTERN "*.lib" EXCLUDE
            PATTERN "*.ilk" EXCLUDE
            PATTERN "*.exp" EXCLUDE
            PATTERN "*.obj" EXCLUDE
            PATTERN "*.exe" EXCLUDE
    )
elseif(APPLE)
    if(IRRIGATION_MACOS_BUNDLE)
        set_target_properties(irrigation_app PROPERTIES
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_BUNDLE_NAME "Dewdrop DripDraft"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.irrigationapp.desktop"
        )
        find_program(MACDEPLOYQT_EXECUTABLE macdeployqt)
        if(MACDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET irrigation_app POST_BUILD
                COMMAND "${MACDEPLOYQT_EXECUTABLE}" "$<TARGET_BUNDLE_DIR:irrigation_app>"
                COMMENT "Running macdeployqt on IrrigationApp.app"
            )
        endif()
    endif()
    install(TARGETS irrigation_app
        BUNDLE DESTINATION .
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
    install(FILES
        "${CMAKE_SOURCE_DIR}/LICENSE"
        "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES"
        "${CMAKE_SOURCE_DIR}/docs/SOURCE_DISTRIBUTION.md"
        "${CMAKE_SOURCE_DIR}/vcpkg.json"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    )
    install(FILES "${CMAKE_SOURCE_DIR}/resources/icons/LICENSE.md"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}"
        RENAME "ICONS_LICENSE.md"
    )
else()
    install(TARGETS irrigation_app RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES
        "${CMAKE_SOURCE_DIR}/LICENSE"
        "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES"
        "${CMAKE_SOURCE_DIR}/docs/SOURCE_DISTRIBUTION.md"
        "${CMAKE_SOURCE_DIR}/vcpkg.json"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    )
    install(FILES "${CMAKE_SOURCE_DIR}/resources/icons/LICENSE.md"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}"
        RENAME "ICONS_LICENSE.md"
    )
endif()
