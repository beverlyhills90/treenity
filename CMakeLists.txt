cmake_minimum_required(VERSION 3.28)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
project(tree-nity CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_MODULE_STD ON)
#add_library(protocol)
#target_sources(protocol
#    PUBLIC
#    FILE_SET CXX_MODULES FILES
#    protocol.ixx protocol_types.ixx parsing.ixx
#)
#target_compile_options(protocol PRIVATE -Wall -Wextra -Wconversion)

add_executable(server src/server/main.cpp)
add_executable(client src/client/main.cpp)
#target_link_libraries(myapp PRIVATE)
target_compile_options(server PRIVATE  -Wall -Wextra )#-Wconversion
target_compile_options(client PRIVATE  -Wall -Wextra ) #-Wall -Wextra -Wconversion

include(FetchContent)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
)
FetchContent_MakeAvailable(googletest)
add_executable(tests tests/test.cpp)
target_compile_options(tests PRIVATE ) #-Wall -Wextra -Wconversion
target_link_libraries(tests PRIVATE  GTest::gtest_main)
enable_testing()
include(GoogleTest)
gtest_discover_tests(tests)
