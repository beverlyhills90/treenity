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

namespace {

void expect_frame(FrameParser& parser, std::span<const std::byte> expected){
    const auto result = parser.next_frame();
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->has_value());
    EXPECT_TRUE(std::ranges::equal(**result, expected));
}

void expect_incomplete(FrameParser& parser){
    const auto result = parser.next_frame();
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->has_value());
}

}

TEST(FRAME_PARSER, BasicTest){
    const auto input = msg_frame + shutdown_frame;
    FrameParser parser;
    parser.append(std::as_bytes(std::span(input)));
    expect_frame(parser, std::as_bytes(std::span(msg_frame)));
    expect_frame(parser, std::as_bytes(std::span(shutdown_frame)));
    expect_incomplete(parser);
}

TEST(FRAME_PARSER, PartInput){
    FrameParser parser;
    const auto bytes = std::as_bytes(std::span(msg_frame));
    for (std::size_t i = 0; i + 1 < bytes.size(); ++i) {
        parser.append(bytes.subspan(i, 1));
        expect_incomplete(parser);
    }
    parser.append(bytes.last(1));
    expect_frame(parser, bytes);
}

TEST(FRAME_PARSER, ErrorTest){
    FrameParser parser;
    parser.append(std::as_bytes(std::span(msg_frame)).first(5));
    expect_incomplete(parser);
}

TEST(FRAME_PARSER, PARTIAL_MESSAGE_SAVE){
    const auto input = msg_frame_with_null + msg_frame;
    const auto bytes = std::as_bytes(std::span(input));
    const auto split = msg_frame_with_null.size() + 3;
    FrameParser parser;
    parser.append(bytes.first(split));
    expect_frame(parser, std::as_bytes(std::span(msg_frame_with_null)));
    expect_incomplete(parser);

    parser.append(bytes.subspan(split));
    expect_frame(parser, std::as_bytes(std::span(msg_frame)));
    expect_incomplete(parser);
}

TEST(FRAME_PARSER, LongPayload){
    const auto msg = MSG{.offset = 0, .key = "a", .value = std::string(300, 'x')}.serialize();
    FrameParser parser;
    parser.append(msg);
    expect_frame(parser, msg);
}

TEST(FRAME_PARSER, StressTest){
    std::string input;
    input.reserve(10000 * msg_frame.size());
    for (int i = 0; i < 10000; ++i)
        input += msg_frame;

    FrameParser parser;
    parser.append(std::as_bytes(std::span(input)));
    const auto bytes = std::as_bytes(std::span(msg_frame));
    for (int i = 0; i < 10000; ++i)
        ASSERT_NO_FATAL_FAILURE(expect_frame(parser, bytes));
    expect_incomplete(parser);
}

TEST(FRAME_PARSER, RejectsLengthThatWouldWrapFrameSize){
    auto frame = SHUTDOWN{}.serialize();
    std::ranges::fill(std::span{frame}.subspan(1), std::byte{0xff});
    FrameParser parser;
    parser.append(frame);

    const auto result = parser.next_frame();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), std::errc::message_size);
}

TEST(FRAME_PARSER, EnforcesRequestSizeLimitFromTheHeader){
    SUBSCRIBE request{
        .reply_path = "/tmp/reply", .client_id = "client0", .topic = "events",
        .prefix = "", .has_offset = 0, .offset = 0
    };
    request.prefix.resize(max_request_frame_size - request.serialize().size(), 'x');
    const auto at_limit = request.serialize();
    ASSERT_EQ(at_limit.size(), max_request_frame_size);

    FrameParser parser;
    parser.append(std::span{at_limit}.first(at_limit.size() - 1));
    expect_incomplete(parser);
    parser.append(std::span{at_limit}.last(1));
    expect_frame(parser, at_limit);

    request.prefix.push_back('x');
    const auto above_limit = request.serialize();
    parser.append(std::span{above_limit}.first(5));
    const auto result = parser.next_frame();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), std::errc::message_size);
}

TEST(FRAME_PARSER, MoreBytesDoNotExtendTheDeadline){
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{};
    const auto bytes = std::as_bytes(std::span(msg_frame));
    FrameParser parser;
    EXPECT_EQ(parser.pending_deadline(), std::nullopt);

    parser.append(bytes.first(2), start);
    expect_incomplete(parser);
    EXPECT_EQ(parser.pending_deadline(), start + 5s);

    parser.append(bytes.subspan(2, 4), start + 4s);
    expect_incomplete(parser);
    EXPECT_EQ(parser.pending_deadline(), start + 5s);

    parser.append(bytes.subspan(6), start + 4s);
    expect_frame(parser, bytes);
    EXPECT_EQ(parser.pending_deadline(), std::nullopt);
}

TEST(FRAME_PARSER, NextPartialFrameStartsItsOwnDeadline){
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{};
    const auto input = msg_frame + shutdown_frame;
    const auto bytes = std::as_bytes(std::span(input));
    FrameParser parser;

    parser.append(bytes.first(2), start);
    expect_incomplete(parser);
    parser.append(bytes.subspan(2, msg_frame.size()), start + 2s);
    expect_frame(parser, bytes.first(msg_frame.size()));
    expect_incomplete(parser);
    EXPECT_EQ(parser.pending_deadline(), start + 7s);
}
