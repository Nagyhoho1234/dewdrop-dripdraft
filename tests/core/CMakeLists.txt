file(GLOB CORE_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
)

add_executable(test_core ${CORE_TEST_SOURCES})

target_include_directories(test_core
    PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/tests/common
)

target_link_libraries(test_core
    PRIVATE
        irrigation_core
)

target_compile_features(test_core PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(test_core PRIVATE /W4 /permissive-)
    target_compile_definitions(test_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(test_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

irrigation_copy_sqlite_dll(test_core)
irrigation_copy_libredwg_dll(test_core)
add_test(NAME core_tests COMMAND test_core)
