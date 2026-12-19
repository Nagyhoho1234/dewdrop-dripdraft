file(GLOB UI_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/*.hpp
)

add_library(irrigation_ui STATIC
    ${UI_SOURCES}
)

set_target_properties(irrigation_ui PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    AUTOUIC ON
)

target_include_directories(irrigation_ui
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(irrigation_ui
    PUBLIC
        irrigation_core
        irrigation_style
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::PrintSupport
)

if(WIN32)
    target_link_libraries(irrigation_ui PRIVATE gdi32)
endif()

target_compile_features(irrigation_ui PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(irrigation_ui PRIVATE /W4 /permissive-)
    target_compile_definitions(irrigation_ui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(irrigation_ui PRIVATE -Wall -Wextra -Wpedantic)
endif()
