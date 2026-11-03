#include <algorithm>
#include <gtest/gtest.h>
#include <span>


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
		const auto bytes = std::as_bytes(std::span(input.data() + pos,1));
		pos++;
		res = parser.read_bytes(bytes);
		if(res.has_value())
			break;
	}
	EXPECT_EQ(res->size(), shutdown_bytes.size());
	EXPECT_TRUE(std::ranges::equal(*res, shutdown_bytes));
}
