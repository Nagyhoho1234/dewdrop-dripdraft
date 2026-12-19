add_executable(test_ui_shell
    test_ui_shell.cpp
)

set_target_properties(test_ui_shell PROPERTIES
    AUTOMOC ON
)

target_include_directories(test_ui_shell
    PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src/ui
)

target_link_libraries(test_ui_shell
    PRIVATE
        irrigation_ui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Test
)

target_compile_features(test_ui_shell PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(test_ui_shell PRIVATE /W4 /permissive-)
    target_compile_definitions(test_ui_shell PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(test_ui_shell PRIVATE -Wall -Wextra -Wpedantic)
endif()

function(irrigation_deploy_qt_test_runtime target_name)
    if(WIN32)
        get_target_property(_qt6_core_loc Qt6::Core IMPORTED_LOCATION_RELEASE)
        if(NOT _qt6_core_loc)
            get_target_property(_qt6_core_loc Qt6::Core IMPORTED_LOCATION_DEBUG)
        endif()
        if(_qt6_core_loc)
            get_filename_component(_qt6_bin_dir "${_qt6_core_loc}" DIRECTORY)
            find_program(_windeployqt_exe windeployqt HINTS "${_qt6_bin_dir}")
            if(_windeployqt_exe)
                add_custom_command(TARGET ${target_name} POST_BUILD
                    COMMAND "${_windeployqt_exe}"
                            $<IF:$<CONFIG:Debug>,--debug,--release>
                            --no-translations
                            --no-opengl-sw
                            "$<TARGET_FILE:${target_name}>"
                    COMMENT "Deploying Qt runtime DLLs for ${target_name} ($<CONFIG>)"
                )
            endif()
            set(_qt6_offscreen_src "${_qt6_bin_dir}/../plugins/platforms/$<IF:$<CONFIG:Debug>,qoffscreend.dll,qoffscreen.dll>")
            add_custom_command(TARGET ${target_name} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target_name}>/platforms"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt6_offscreen_src}"
                        "$<TARGET_FILE_DIR:${target_name}>/platforms"
                COMMENT "Deploying Qt offscreen platform plugin for ${target_name} ($<CONFIG>)"
            )
        endif()
    endif()
endfunction()

irrigation_copy_sqlite_dll(test_ui_shell)
irrigation_copy_libredwg_dll(test_ui_shell)
irrigation_deploy_qt_test_runtime(test_ui_shell)
add_test(NAME ui_shell_tests COMMAND test_ui_shell)
set_tests_properties(ui_shell_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_ui_interactive
    test_ui_interactive.cpp
)
set_target_properties(test_ui_interactive PROPERTIES
    AUTOMOC ON
)
target_include_directories(test_ui_interactive
    PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src/ui
)
target_compile_definitions(test_ui_interactive
    PRIVATE
        IRRIGATION_TESTDATA_DIR="${CMAKE_SOURCE_DIR}/testdata"
)
target_link_libraries(test_ui_interactive
    PRIVATE
        irrigation_ui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Test
)
target_compile_features(test_ui_interactive PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(test_ui_interactive PRIVATE /W4 /permissive-)
    target_compile_definitions(test_ui_interactive PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(test_ui_interactive PRIVATE -Wall -Wextra -Wpedantic)
endif()
irrigation_copy_sqlite_dll(test_ui_interactive)
irrigation_copy_libredwg_dll(test_ui_interactive)
irrigation_deploy_qt_test_runtime(test_ui_interactive)
add_test(NAME ui_interactive_tests COMMAND test_ui_interactive)
set_tests_properties(ui_interactive_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_ui_catalog
    test_ui_catalog.cpp
)
set_target_properties(test_ui_catalog PROPERTIES
    AUTOMOC ON
)
target_include_directories(test_ui_catalog
    PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src/ui
)
target_compile_definitions(test_ui_catalog
    PRIVATE
        IRRIGATION_TESTDATA_DIR="${CMAKE_SOURCE_DIR}/testdata"
)
target_link_libraries(test_ui_catalog
    PRIVATE
        irrigation_ui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Test
)
target_compile_features(test_ui_catalog PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(test_ui_catalog PRIVATE /W4 /permissive-)
    target_compile_definitions(test_ui_catalog PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(test_ui_catalog PRIVATE -Wall -Wextra -Wpedantic)
endif()
irrigation_copy_sqlite_dll(test_ui_catalog)
irrigation_copy_libredwg_dll(test_ui_catalog)
irrigation_deploy_qt_test_runtime(test_ui_catalog)
add_test(NAME ui_catalog_tests COMMAND test_ui_catalog)
set_tests_properties(ui_catalog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_ui_new_gui
    test_ui_new_gui.cpp
)
set_target_properties(test_ui_new_gui PROPERTIES
    AUTOMOC ON
)
target_include_directories(test_ui_new_gui
    PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src/ui
)
target_compile_definitions(test_ui_new_gui
    PRIVATE
        IRRIGATION_TESTDATA_DIR="${CMAKE_SOURCE_DIR}/testdata"
)
target_link_libraries(test_ui_new_gui
    PRIVATE
        irrigation_ui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Test
)
target_compile_features(test_ui_new_gui PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(test_ui_new_gui PRIVATE /W4 /permissive-)
    target_compile_definitions(test_ui_new_gui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(test_ui_new_gui PRIVATE -Wall -Wextra -Wpedantic)
endif()
irrigation_copy_sqlite_dll(test_ui_new_gui)
irrigation_copy_libredwg_dll(test_ui_new_gui)
irrigation_deploy_qt_test_runtime(test_ui_new_gui)
add_test(NAME ui_new_gui_tests COMMAND test_ui_new_gui)
set_tests_properties(ui_new_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
