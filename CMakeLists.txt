cmake_minimum_required(VERSION 3.24)

# Keep classic mode against pre-installed vcpkg packages by default even when
# vcpkg.json is present at the repository root. Pass -DVCPKG_MANIFEST_MODE=ON
# on the command line to opt into manifest mode.
set(VCPKG_MANIFEST_MODE OFF CACHE BOOL "Use pre-installed classic vcpkg packages by default; pass -DVCPKG_MANIFEST_MODE=ON for manifest mode")

project(IrrigationApp VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    option(IRRIGATION_MACOS_BUNDLE "Build irrigation_app as a macOS .app bundle" ON)
endif()

if(WIN32)
    if(EXISTS "C:/Qt/6.8.3/msvc2022_64")
        list(APPEND CMAKE_PREFIX_PATH "C:/Qt/6.8.3/msvc2022_64")
    endif()
    if(EXISTS "C:/vcpkg/installed/x64-windows")
        list(APPEND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x64-windows")
    endif()
endif()

# nlohmann/json (vcpkg or system package)
find_package(nlohmann_json CONFIG REQUIRED)

# SQLite 3 (prefer vcpkg unofficial-sqlite3; fall back to standard FindSQLite3)
find_package(unofficial-sqlite3 CONFIG QUIET)
add_library(irrigation_dep_sqlite3 INTERFACE)
add_library(irrigation::dep_sqlite3 ALIAS irrigation_dep_sqlite3)
if(TARGET unofficial::sqlite3::sqlite3)
    target_link_libraries(irrigation_dep_sqlite3 INTERFACE unofficial::sqlite3::sqlite3)
else()
    find_package(SQLite3 REQUIRED)
    target_link_libraries(irrigation_dep_sqlite3 INTERFACE SQLite::SQLite3)
endif()

# GNU LibreDWG (prefer vcpkg unofficial-libredwg; fall back to PkgConfig / manual find)
find_package(unofficial-libredwg CONFIG QUIET)
add_library(irrigation_dep_libredwg INTERFACE)
add_library(irrigation::dep_libredwg ALIAS irrigation_dep_libredwg)
if(TARGET unofficial::libredwg::libredwg)
    target_link_libraries(irrigation_dep_libredwg INTERFACE unofficial::libredwg::libredwg)
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LIBREDWG IMPORTED_TARGET libredwg)
    endif()
    if(TARGET PkgConfig::LIBREDWG)
        target_link_libraries(irrigation_dep_libredwg INTERFACE PkgConfig::LIBREDWG)
    else()
        find_path(LIBREDWG_INCLUDE_DIR NAMES libredwg/dwg.h dwg.h)
        find_library(LIBREDWG_LIBRARY NAMES redwg libredwg)
        if(NOT LIBREDWG_INCLUDE_DIR OR NOT LIBREDWG_LIBRARY)
            message(FATAL_ERROR
                "LibreDWG not found. Install via vcpkg (libredwg), pkg-config, "
                "or set LIBREDWG_INCLUDE_DIR and LIBREDWG_LIBRARY.")
        endif()
        target_include_directories(irrigation_dep_libredwg INTERFACE "${LIBREDWG_INCLUDE_DIR}")
        target_link_libraries(irrigation_dep_libredwg INTERFACE "${LIBREDWG_LIBRARY}")
    endif()
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg SvgWidgets PrintSupport Test)

function(irrigation_copy_sqlite_dll target_name)
    if(WIN32 AND TARGET unofficial::sqlite3::sqlite3)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:unofficial::sqlite3::sqlite3>"
                    "$<TARGET_FILE_DIR:${target_name}>"
            COMMENT "Copying sqlite3 runtime DLL for ${target_name} ($<CONFIG>)"
        )
    endif()
endfunction()

function(irrigation_copy_libredwg_dll target_name)
    if(WIN32 AND TARGET unofficial::libredwg::libredwg)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:unofficial::libredwg::libredwg>"
                    "$<TARGET_FILE_DIR:${target_name}>"
            COMMENT "Copying libredwg runtime DLL for ${target_name} ($<CONFIG>)"
        )
        set(_vcpkg_prefix "C:/vcpkg/installed/x64-windows")
        if(DEFINED unofficial-libredwg_DIR)
            get_filename_component(_vcpkg_prefix "${unofficial-libredwg_DIR}/../.." ABSOLUTE)
        endif()
        set(_vcpkg_bin_dir "$<IF:$<CONFIG:Debug>,${_vcpkg_prefix}/debug/bin,${_vcpkg_prefix}/bin>")
        foreach(_dep_dll "iconv-2.dll" "charset-1.dll")
            if(EXISTS "${_vcpkg_prefix}/bin/${_dep_dll}")
                add_custom_command(TARGET ${target_name} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                            "${_vcpkg_bin_dir}/${_dep_dll}"
                            "$<TARGET_FILE_DIR:${target_name}>"
                    COMMENT "Copying ${_dep_dll} runtime DLL for ${target_name} ($<CONFIG>)"
                )
            endif()
        endforeach()
    endif()
endfunction()

enable_testing()

include(GNUInstallDirs)

add_subdirectory(src/core)
add_subdirectory(src/ui/style)
add_subdirectory(src/ui)
add_subdirectory(src/app)
add_subdirectory(tests/core)
add_subdirectory(tests/acceptance)
add_subdirectory(tests/ui)

if(WIN32)
    set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
    include(InstallRequiredSystemLibraries)
endif()

set(CPACK_PACKAGE_NAME "IrrigationApp")
set(CPACK_PACKAGE_VENDOR "IrrigationApp Contributors")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Irrigation CAD and hydraulic design desktop application")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
    set(CPACK_SOURCE_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_SOURCE_GENERATOR "TGZ")
endif()
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_SOURCE_IGNORE_FILES
    "/build($|/)"
    "/build-[^/]*($|/)"
    "/build_[^/]*($|/)"
    "/out($|/)"
    "/\\.claude($|/)"
    "/\\.git($|/)"
    "/\\.vs($|/)"
    "/\\.vscode($|/)"
    "/CMakeFiles($|/)"
    "\\.pdb$"
    "\\.ilk$"
    "\\.exp$"
    "\\.lib$"
    "\\.obj$"
    "\\.exe$"
    "\\.dll$"
    "\\.user$"
    "\\.suo$"
    "\\.DS_Store$"
)
include(CPack)
