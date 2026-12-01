cmake_minimum_required(VERSION 3.16)
project(MiniRedis VERSION 1.0.0 LANGUAGES C CXX)

# ---- Language settings ----
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)          # gnu11: gives us the POSIX socket/thread APIs
set(CMAKE_CXX_STANDARD 17)          # only used by the GoogleTest tests
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---- Options (turn on with -DOPTION=ON) ----
option(BUILD_TESTS "Build the GoogleTest unit tests" ON)
option(ENABLE_DEBUG_LOGS "Print LOG_DEBUG messages (defines DEBUG)" OFF)

find_package(Threads REQUIRED)

# ---- Core library: everything except the two main() files ----
add_library(miniredis_core STATIC
    src/status.c
    src/hashtable.c
    src/protocol.c
    src/commands.c
    src/persistence.c
    src/server.c
    src/thread_pool.c
)
target_include_directories(miniredis_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(miniredis_core PUBLIC Threads::Threads)
target_compile_options(miniredis_core PRIVATE -Wall -Wextra -Wpedantic)

if(ENABLE_DEBUG_LOGS)
    target_compile_definitions(miniredis_core PUBLIC DEBUG)
endif()

# ---- Executables ----
add_executable(mini-redis-server src/main.c)
target_link_libraries(mini-redis-server PRIVATE miniredis_core)
target_compile_options(mini-redis-server PRIVATE -Wall -Wextra -Wpedantic)

add_executable(mini-redis-cli src/client_main.c)
target_link_libraries(mini-redis-cli PRIVATE miniredis_core)
target_compile_options(mini-redis-cli PRIVATE -Wall -Wextra -Wpedantic)

# ---- Tests ----
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
