#include <gtest/gtest.h>
#include <span>
#include <variant>


import std;
import protocol;
import frame_parser;

using namespace std::string_literals;

const std::string msg_frame =
		"\x01"                  // type = MSG
		"\x12\x00\x00\x00"      // payload_len = 18
		"\x00\x00\x00\x00"      // offset = 0
		"\x01\x00\x00\x00"      // key_len = 1
		"a"
		"\x05\x00\x00\x00"      // value_len = 5
		"hello"s;

namespace {

template <typename T>
void expect_dispatch(const T& command){
	auto bytes = command.serialize();
	const auto result = frame_dispatcher(std::span(bytes));
	ASSERT_TRUE(result.has_value());
	ASSERT_TRUE(std::holds_alternative<T>(*result));
	EXPECT_EQ(std::get<T>(*result), command);
}

}

TEST(FRAME_DISPATCHER, BasicTest){
	FrameParser parser;
	const auto bytes = std::as_bytes(std::span(msg_frame));
	parser.append(bytes);
	const auto result = parser.next_frame();
	ASSERT_TRUE(result.has_value());
	ASSERT_TRUE(result->has_value());
	auto dispatcher_result = frame_dispatcher(**result);
	ASSERT_TRUE(dispatcher_result.has_value());
	ASSERT_TRUE(std::holds_alternative<MSG>(dispatcher_result.value()));
	const MSG expected{.offset = 0, .key = "a", .value = "hello"};
	EXPECT_EQ(std::get<MSG>(*dispatcher_result), expected);
}

TEST(FRAME_DISPATCHER, Shutdown){
	expect_dispatch(SHUTDOWN{});
}

TEST(FRAME_DISPATCHER, Create){
	expect_dispatch(CREATE{.reply_path = "/tmp/create_reply", .topic = "events"});
}

TEST(FRAME_DISPATCHER, List){
	expect_dispatch(LIST{.reply_path = "/tmp/list_reply"});
}

TEST(FRAME_DISPATCHER, ProduceOpen){
	expect_dispatch(PRODUCE_OPEN{.reply_path = "/tmp/producer_reply", .topic = "events"});
}

TEST(FRAME_DISPATCHER, Produce){
	expect_dispatch(PRODUCE{
		.reply_path = "/tmp/producer_reply",
		.topic = "events",
		.key = "user.created",
		.value = "hel\0lo"s
	});
}

TEST(FRAME_DISPATCHER, SubscribeWithOffset){
	expect_dispatch(SUBSCRIBE{
		.reply_path = "/tmp/consumer",
		.client_id = "client0",
		.topic = "events",
		.prefix = "user.",
		.has_offset = 1,
		.offset = 0x01020304
	});
}

TEST(FRAME_DISPATCHER, SubscribeWithoutOffset){
	expect_dispatch(SUBSCRIBE{
		.reply_path = "/tmp/consumer",
		.client_id = "client1",
		.topic = "events",
		.prefix = "",
		.has_offset = 0,
		.offset = 0
	});
}

TEST(FRAME_DISPATCHER, Commit){
	expect_dispatch(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 42});
}

TEST(FRAME_DISPATCHER, Disconnect){
	expect_dispatch(DISCONNECT{.reply_path = "", .client_id = "client0"});
}

TEST(FRAME_DISPATCHER, Info){
	expect_dispatch(INFO{.reply_path = "/tmp/info_reply", .client_id = "client0"});
}

TEST(FRAME_DISPATCHER, Response){
	expect_dispatch(RESPONSE{
		.request_type = CREATE::type,
		.status = 2,
		.text = "topic already exists"
	});
}

TEST(FRAME_DISPATCHER, EMPTY_INPUT){
	FrameParser parser;
	auto dispatcher_result = frame_dispatcher(std::span<std::byte>{});
	EXPECT_EQ(dispatcher_result, std::nullopt);
}
