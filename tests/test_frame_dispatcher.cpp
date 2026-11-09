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

TEST(FRAME_DISPATCHER, BasicTest){
	FrameParser parser;
	const auto bytes = std::as_bytes(std::span(msg_frame));
	const auto result = parser.read_bytes(bytes);
	ASSERT_TRUE(result.has_value());
	auto dispatcher_result = frame_dispatcher(result.value());
	ASSERT_TRUE(dispatcher_result.has_value());
	EXPECT_TRUE(std::holds_alternative<MSG>(dispatcher_result.value()));
}
