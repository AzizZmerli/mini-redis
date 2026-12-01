# Use GoogleTest from the conda environment if it is installed.
# If not, download it automatically (so the project builds anywhere).
find_package(GTest QUIET)

if(NOT GTest_FOUND)
    message(STATUS "GoogleTest not found, downloading it with FetchContent")
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

add_executable(run_all_tests
    test_hashtable.cpp
    test_protocol.cpp
    test_commands.cpp
    test_persistence.cpp
    test_thread_pool.cpp
)
target_link_libraries(run_all_tests PRIVATE miniredis_core GTest::gtest GTest::gtest_main)

# Registers every TEST() with CTest, so "ctest" runs them one by one.
include(GoogleTest)
gtest_discover_tests(run_all_tests)
