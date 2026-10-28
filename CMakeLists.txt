cmake_minimum_required(VERSION 3.28)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
project(tree-nity CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_MODULE_STD ON)
add_library(server_core)
target_sources(server_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/trie.ixx
    src/server/channels/cond_mx_channel.ixx
    src/server/msg_log.ixx
    src/server/commands.ixx
    src/server/topic.ixx
)
target_compile_options(server_core PRIVATE -Wall -Wextra -Wconversion)

add_executable(server src/server/main.cpp)
add_executable(client src/client/main.cpp)
target_link_libraries(server PRIVATE server_core)
target_compile_options(server PRIVATE  -Wall -Wextra )#-Wconversion
target_compile_options(client PRIVATE  -Wall -Wextra )

include(FetchContent)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
)
FetchContent_MakeAvailable(googletest)
add_executable(
  testserv EXCLUDE_FROM_ALL tests/test_trie.cpp tests/test_channel.cpp tests/test_msg_log.cpp
  tests/test_topic.cpp
  )
target_compile_options(testserv PRIVATE -Wall -Wextra -Wconversion)
target_link_libraries(testserv PRIVATE server_core GTest::gtest_main)

enable_testing()
include(GoogleTest)
gtest_discover_tests(testserv PROPERTIES TIMEOUT 10)
