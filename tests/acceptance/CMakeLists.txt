file(GLOB ACCEPTANCE_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    ${CMAKE_SOURCE_DIR}/tests/fixtures/*.cpp
)

add_executable(test_acceptance ${ACCEPTANCE_TEST_SOURCES})

target_include_directories(test_acceptance
    PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/tests/common
        ${CMAKE_SOURCE_DIR}/tests/fixtures
)

target_compile_definitions(test_acceptance
    PRIVATE
        IRRIGATION_TESTDATA_DIR="${CMAKE_SOURCE_DIR}/testdata"
)

target_link_libraries(test_acceptance
    PRIVATE
        irrigation_core
)

target_compile_features(test_acceptance PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(test_acceptance PRIVATE /W4 /permissive-)
    target_compile_definitions(test_acceptance PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(test_acceptance PRIVATE -Wall -Wextra -Wpedantic)
endif()

irrigation_copy_sqlite_dll(test_acceptance)
irrigation_copy_libredwg_dll(test_acceptance)
add_test(NAME acceptance_tests COMMAND test_acceptance)
