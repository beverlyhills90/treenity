cmake_minimum_required(VERSION 3.28)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
project(tree-nity CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_MODULE_STD ON)
# thread-safe channel used by topics, Senders, the Sender owner and the logger
add_library(channel_core)
target_sources(channel_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/channels/cond_mx_channel.ixx
)
target_compile_options(channel_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)

add_library(server_core)
target_sources(server_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/trie.ixx
    src/server/msg_log.ixx
    src/server/commands.ixx
    src/server/topic.ixx
)
target_compile_options(server_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
# topic delivery looks subscribers up in the hashmap and builds MSG frames
target_link_libraries(server_core PUBLIC hashmap_core common_core channel_core logger_core)

# code shared by server and client (protocol frames)
add_library(common_core)
target_sources(common_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/common/protoRW.ixx
    src/common/protocol_type.ixx
    src/common/protocol.ixx
)
target_compile_options(common_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)

add_library(validation_core)
target_sources(validation_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/validation/validation.ixx
)
target_compile_options(validation_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)

add_library(topic_registry_core)
target_sources(topic_registry_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/topics/topic_registry.ixx
)
target_compile_options(topic_registry_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(topic_registry_core PUBLIC server_core common_core validation_core)

# logging thread: callers push records into a channel, one thread writes them out
add_library(logger_core)
target_sources(logger_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/logger/logger.ixx
)
target_compile_options(logger_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(logger_core PUBLIC channel_core)

# server: reply/delivery FIFOs opened for clients, removed on exit (TODO 3)
add_library(ipc_paths_core)
target_sources(ipc_paths_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/ipc_paths.ixx
)
target_compile_options(ipc_paths_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)

add_library(command_handler_core)
target_sources(command_handler_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/command_handler.ixx
)
target_compile_options(command_handler_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(command_handler_core
    PUBLIC topic_registry_core hashmap_core subscriber_sender_core sender_owner_core ipc_paths_core
    PRIVATE nlohmann_json::nlohmann_json
)

add_library(fifo_core EXCLUDE_FROM_ALL)
target_sources(fifo_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/fifo/fifo.ixx
    src/fifo/sigint_handler.ixx
    src/fifo/lock_file.ixx
)
target_compile_options(fifo_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)

add_library(frame_core EXCLUDE_FROM_ALL)
target_sources(frame_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/frame_parser/frame_parser.ixx
)
target_compile_options(frame_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(frame_core PUBLIC fifo_core)

# per-subscriber sender: channel -> frame -> subscriber FIFO
add_library(subscriber_sender_core EXCLUDE_FROM_ALL)
target_sources(subscriber_sender_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/subscriber_sender.ixx
)
target_compile_options(subscriber_sender_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(subscriber_sender_core PUBLIC server_core common_core fifo_core)

# owner thread: the only place where subscriber Senders are kept and destroyed
add_library(sender_owner_core EXCLUDE_FROM_ALL)
target_sources(sender_owner_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/server/sender_owner.ixx
)
target_compile_options(sender_owner_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(sender_owner_core PUBLIC subscriber_sender_core)

# client: sends one request frame to the main FIFO under flock on <main_fifo>.lock (TODO 1)
add_library(request_sender_core EXCLUDE_FROM_ALL)
target_sources(request_sender_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/client/request_sender.ixx
)
target_compile_options(request_sender_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(request_sender_core PUBLIC fifo_core)

# client: parses argv into a command (TODO 1.3)
add_library(client_args_core EXCLUDE_FROM_ALL)
target_sources(client_args_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/client/client_args.ixx
)
target_compile_options(client_args_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(client_args_core PUBLIC validation_core)

# client: its receive FIFO for RESPONSE/MSG frames (TODO 1.3)
add_library(reply_fifo_core EXCLUDE_FROM_ALL)
target_sources(reply_fifo_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/client/reply_fifo.ixx
)
target_compile_options(reply_fifo_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(reply_fifo_core PUBLIC fifo_core)

# client: `produce --raw` stdin records (TODO 1.3.5)
add_library(raw_mode_core EXCLUDE_FROM_ALL)
target_sources(raw_mode_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/client/raw_mode.ixx
)
target_compile_options(raw_mode_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(raw_mode_core PUBLIC common_core)

add_executable(server src/server/main.cpp)
add_executable(client src/client/main.cpp)
target_link_libraries(server PRIVATE command_handler_core frame_core fifo_core logger_core)
target_link_libraries(client PRIVATE common_core frame_core fifo_core validation_core request_sender_core client_args_core reply_fifo_core raw_mode_core)
target_compile_options(server PRIVATE  -Wall -Wextra -Wno-unused -Wno-unused-parameter )#-Wconversion
target_compile_options(client PRIVATE  -Wall -Wextra -Wno-unused -Wno-unused-parameter )

add_library(hashmap_core EXCLUDE_FROM_ALL)
target_sources(hashmap_core
    PUBLIC
    FILE_SET CXX_MODULES FILES
    src/hash_map/bucket.ixx
    src/hash_map/map.ixx
)
target_compile_options(hashmap_core PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)

include(FetchContent)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
)
FetchContent_MakeAvailable(googletest nlohmann_json)
add_executable(
  testserv EXCLUDE_FROM_ALL tests/test_trie.cpp tests/test_channel.cpp tests/test_msg_log.cpp
  tests/test_topic.cpp tests/test_protocol.cpp tests/test_protocol_deserialize.cpp
  )
target_compile_options(testserv PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(testserv PRIVATE server_core common_core GTest::gtest_main)

add_executable(testhashmap EXCLUDE_FROM_ALL tests/test_hash_map.cpp)
target_compile_options(testhashmap PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(testhashmap PRIVATE hashmap_core GTest::gtest_main)

add_executable(testfifo EXCLUDE_FROM_ALL tests/test_fifo.cpp)
target_compile_options(testfifo PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(testfifo PRIVATE fifo_core GTest::gtest)


add_executable(test_frame EXCLUDE_FROM_ALL tests/test_frame_parser.cpp)
target_compile_options(test_frame PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_frame PRIVATE frame_core common_core GTest::gtest_main)

add_executable(test_frame_dispatcher EXCLUDE_FROM_ALL tests/test_frame_dispatcher.cpp)
target_compile_options(test_frame_dispatcher PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_frame_dispatcher PRIVATE frame_core common_core GTest::gtest_main)

add_executable(test_topic_registry EXCLUDE_FROM_ALL tests/test_topic_registry.cpp)
target_compile_options(test_topic_registry PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_topic_registry PRIVATE topic_registry_core GTest::gtest_main)

add_executable(test_delivery EXCLUDE_FROM_ALL tests/test_delivery.cpp)
target_compile_options(test_delivery PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_delivery PRIVATE server_core GTest::gtest_main)

add_executable(test_topic_unsubscribe EXCLUDE_FROM_ALL tests/test_topic_unsubscribe.cpp)
target_compile_options(test_topic_unsubscribe PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_topic_unsubscribe PRIVATE server_core GTest::gtest_main)

add_executable(test_logger EXCLUDE_FROM_ALL tests/test_logger.cpp)
target_compile_options(test_logger PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_logger PRIVATE logger_core GTest::gtest_main)

add_executable(test_subscriber_sender EXCLUDE_FROM_ALL tests/test_subscriber_sender.cpp)
target_compile_options(test_subscriber_sender PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_subscriber_sender PRIVATE subscriber_sender_core GTest::gtest_main)

add_executable(test_command_handler EXCLUDE_FROM_ALL tests/test_command_handler.cpp)
target_compile_options(test_command_handler PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_command_handler PRIVATE command_handler_core nlohmann_json::nlohmann_json GTest::gtest_main)

add_executable(test_sender_owner EXCLUDE_FROM_ALL tests/test_sender_owner.cpp)
target_compile_options(test_sender_owner PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_sender_owner PRIVATE sender_owner_core GTest::gtest_main)

add_executable(test_ipc_paths EXCLUDE_FROM_ALL tests/test_ipc_paths.cpp)
target_compile_options(test_ipc_paths PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_ipc_paths PRIVATE ipc_paths_core GTest::gtest_main)

add_executable(test_request_sender EXCLUDE_FROM_ALL tests/test_request_sender.cpp)
target_compile_options(test_request_sender PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_request_sender PRIVATE request_sender_core GTest::gtest_main)

add_executable(test_lock_file EXCLUDE_FROM_ALL tests/test_lock_file.cpp)
target_compile_options(test_lock_file PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_lock_file PRIVATE fifo_core GTest::gtest_main)
add_executable(test_client_args EXCLUDE_FROM_ALL tests/test_client_args.cpp)
target_compile_options(test_client_args PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_client_args PRIVATE client_args_core GTest::gtest_main)
add_executable(test_reply_fifo EXCLUDE_FROM_ALL tests/test_reply_fifo.cpp)
target_compile_options(test_reply_fifo PRIVATE -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wconversion)
target_link_libraries(test_reply_fifo PRIVATE reply_fifo_core GTest::gtest_main)


enable_testing()
include(GoogleTest)
gtest_discover_tests(testserv TEST_FILTER "-TrieTest.BigRandomTest" PROPERTIES TIMEOUT 10)
gtest_discover_tests(testserv TEST_FILTER "TrieTest.BigRandomTest" PROPERTIES TIMEOUT 15)
gtest_discover_tests(testhashmap PROPERTIES TIMEOUT 10)
gtest_discover_tests(testfifo PROPERTIES TIMEOUT 5)
gtest_discover_tests(test_frame TEST_PREFIX "FrameParser." PROPERTIES TIMEOUT 5)
gtest_discover_tests(test_frame_dispatcher TEST_PREFIX "FrameDispatcher." PROPERTIES TIMEOUT 5)
gtest_discover_tests(test_topic_registry TEST_PREFIX "TopicRegistry." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_subscriber_sender TEST_PREFIX "SubscriberSender." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_delivery TEST_PREFIX "Delivery." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_topic_unsubscribe TEST_PREFIX "Unsubscribe." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_logger TEST_PREFIX "Logger." PROPERTIES TIMEOUT 10)

gtest_discover_tests(test_command_handler TEST_PREFIX "CommandHandler." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_sender_owner TEST_PREFIX "SenderOwner." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_ipc_paths TEST_PREFIX "IpcPaths." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_request_sender TEST_PREFIX "RequestSender." PROPERTIES TIMEOUT 20)
gtest_discover_tests(test_lock_file TEST_PREFIX "LockFile." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_client_args TEST_PREFIX "ClientArgs." PROPERTIES TIMEOUT 10)
gtest_discover_tests(test_reply_fifo TEST_PREFIX "ReplyFifo." PROPERTIES TIMEOUT 20)
