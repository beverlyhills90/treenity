#include <algorithm>
#include <gtest/gtest.h>
#include <span>


import protocol;
import frame_parser;
import std;

using namespace std::string_literals;

const std::string msg_frame =
		"\x01"                  // type = MSG
		"\x12\x00\x00\x00"      // payload_len = 18
		"\x00\x00\x00\x00"      // offset = 0
		"\x01\x00\x00\x00"      // key_len = 1
		"a"
		"\x05\x00\x00\x00"      // value_len = 5
		"hello"s;
const std::string msg_frame_with_null =
		"\x01"                  // type = MSG
		"\x13\x00\x00\x00"      // payload_len = 19
		"\x00\x00\x00\x00"      // offset = 0
		"\x01\x00\x00\x00"      // key_len = 1
		"a"
		"\x06\x00\x00\x00"      // value_len = 6
		"hel\0lo"s;
const std::string shutdown_frame = "\x08\x00\x00\x00\x00"s;

TEST(FRAME_PARSER, BasicTest){


	const std::string input = msg_frame + shutdown_frame;

	FrameParser parser;
	const auto bytes = std::as_bytes(std::span(input));
	const auto result = parser.read_bytes(bytes);
	ASSERT_TRUE(result.has_value());
	EXPECT_EQ(result->size(), bytes.size());
	EXPECT_TRUE(std::ranges::equal(*result, bytes));
}

TEST(FRAME_PARSER, PartInput){
	const std::string input = msg_frame + shutdown_frame;
	FrameParser parser;
	const auto msg_bytes = std::as_bytes(std::span(msg_frame));
	const auto shutdown_bytes = std::as_bytes(std::span(shutdown_frame));
	int pos = 0;
	std::expected<std::span<std::byte>, int> res;
	while(true){
		const auto bytes = std::as_bytes(std::span(input.data() + pos,1));
		pos++;
		res = parser.read_bytes(bytes);
		if(res.has_value())
			break;
	}
	EXPECT_EQ(res->size(), msg_bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, msg_bytes));

	while(true){
		const auto bytes = std::as_bytes(std::span(input.data() + pos,5));
;
		res = parser.read_bytes(bytes);
		if(res.has_value())
			break;
	}
	EXPECT_EQ(res->size(), shutdown_bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, shutdown_bytes));
}


TEST(FRAME_PARSER, ErrorTest){
	FrameParser parser;
	const std::string input = msg_frame + shutdown_frame;

	const auto bytes = std::as_bytes(std::span(input.data(), 5));
	const auto res = parser.read_bytes(bytes);
	EXPECT_EQ(res.error(), -1);
	EXPECT_FALSE(res.has_value());
}

TEST(FRAME_PARSER, PARTIAL_MESSAGE_SAVE){
	FrameParser parser;
	const std::string input = msg_frame_with_null + msg_frame;
	const auto msg_bytes = std::as_bytes(std::span(msg_frame));
	const auto null_bytes = std::as_bytes(std::span(msg_frame_with_null));
	int pos = 0;
	std::expected<std::span<std::byte>, int> res;
	while(true){
		const auto bytes = std::as_bytes(std::span(input.data() + pos, 25));
		pos += 25;
		res = parser.read_bytes(bytes);
		if (res.has_value())
			break;
	}
	EXPECT_EQ(res->size(), null_bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, null_bytes));
	const auto bytes = std::as_bytes(std::span(input.data(), 0));
	res = parser.read_bytes(bytes);
	EXPECT_EQ(res.error(), -1);
	while(true){
		const auto bytes = std::as_bytes(std::span(input.data() + pos, 22));
		pos += 22;
		res = parser.read_bytes(bytes);
		if (res.has_value())
			break;
	}
	EXPECT_EQ(res->size(), msg_bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, msg_bytes));
}

TEST(FRAME_PARSER, LongPayload){
	FrameParser parser;
	MSG message{
		.offset = 0,
		.key = "a",
		.value = std::string(300, 'x')
	};
	auto msg = message.serialize();
	const auto bytes = std::span(msg);
	auto res = parser.read_bytes(bytes);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res->size(), bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, bytes));
}

TEST(FRAME_PARSER, StressTest){
	FrameParser parser;
	std::string input;
	input.reserve(10000 * msg_frame.size());
	for (int i = 0; i < 10000; i++){
		input += msg_frame;
	}
	const auto bytes = std::as_bytes(std::span(input));
	const auto res = parser.read_bytes(bytes);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res->size(), bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, bytes));
}
