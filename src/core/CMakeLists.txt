add_library(irrigation_core STATIC
    units.cpp
    layers.cpp
    catalog.cpp
    entities.cpp
    project.cpp
    validator.cpp
    persistence.cpp
    auto_backup.cpp
    project_service.cpp
    curve_fitting.cpp
    catalog_sqlite.cpp
    catalog_manager.cpp
    geometry_cad.cpp
    cad_editing.cpp
    network_layout.cpp
    node_topology.cpp
    terrain_areas.cpp
    hydraulics_models.cpp
    elevation_resolver.cpp
    hydraulic_engine.cpp
    hydraulic_reports.cpp
    fitting_selection.cpp
    bom_costing.cpp
    labeling.cpp
    plotting.cpp
    cad_import_export.cpp
    project_maintenance.cpp
    number_format.cpp
)

target_include_directories(irrigation_core
    PUBLIC
        ${CMAKE_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(irrigation_core
    PRIVATE
        nlohmann_json::nlohmann_json
        irrigation::dep_sqlite3
        irrigation::dep_libredwg
)

target_compile_features(irrigation_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(irrigation_core PRIVATE /W4 /permissive-)
    target_compile_definitions(irrigation_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(irrigation_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
