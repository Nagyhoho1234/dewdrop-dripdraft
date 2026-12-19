file(GLOB STYLE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/*.hpp
)

file(GLOB_RECURSE DESIGN_ASSET_FILES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/resources/branding/*.svg
    ${CMAKE_SOURCE_DIR}/resources/branding/*.png
    ${CMAKE_SOURCE_DIR}/resources/icons/*.svg
    ${CMAKE_SOURCE_DIR}/resources/icons/*.png
    ${CMAKE_SOURCE_DIR}/resources/themes/*.qss
)

add_library(irrigation_style STATIC
    ${STYLE_SOURCES}
)

if(DESIGN_ASSET_FILES)
    qt_add_resources(irrigation_style "irrigation_design_assets"
        PREFIX "/"
        BASE "${CMAKE_SOURCE_DIR}/resources"
        FILES ${DESIGN_ASSET_FILES}
    )
endif()

set_target_properties(irrigation_style PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    AUTOUIC ON
)

target_include_directories(irrigation_style
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(irrigation_style
    PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Svg
        Qt6::SvgWidgets
)

target_compile_features(irrigation_style PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(irrigation_style PRIVATE /W4 /permissive-)
    target_compile_definitions(irrigation_style PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(irrigation_style PRIVATE -Wall -Wextra -Wpedantic)
endif()
