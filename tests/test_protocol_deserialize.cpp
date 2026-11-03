#include <gtest/gtest.h>
import std;
import protocol;

// Every frame struct is expected to have the same decoder as MSG:
//   static auto deserialize(std::span<const std::byte> frame) -> std::optional<T>;
// `frame` is a whole frame: type, len, payload.

namespace {

// Decoding what serialize() wrote gives a value with the same fields.
template <typename T, typename Same>
void expect_round_trip(const T& value, Same same) {
    auto decoded = T::deserialize(value.serialize());
    ASSERT_TRUE(decoded.has_value());
    same(*decoded, value);
}

// A frame cut short at any byte is rejected, never read past its end.
template <typename T>
void expect_cut_fails(const T& value) {
    auto frame = value.serialize();
    for (std::size_t size = 0; size < frame.size(); ++size) {
        auto cut = std::span<const std::byte>(frame).first(size);
        EXPECT_FALSE(T::deserialize(cut).has_value()) << "cut to " << size << " bytes";
    }
}

// A frame with one more byte than `len` says is rejected.
template <typename T>
void expect_trailing_byte_fails(const T& value) {
    auto frame = value.serialize();
    frame.push_back(std::byte{0x00});
    EXPECT_FALSE(T::deserialize(frame).has_value());
}

// `len` one larger than the fields, with the frame grown to match it, is
// rejected: the fields must fill the payload exactly.
template <typename T>
void expect_len_mismatch_fails(const T& value) {
    auto frame = value.serialize();
    frame[1] = std::byte(std::to_integer<unsigned>(frame[1]) + 1);
    frame.push_back(std::byte{0x00});
    EXPECT_FALSE(T::deserialize(frame).has_value());
}

template <typename T, typename Same>
void expect_decoder_is_strict(const T& value, Same same) {
    expect_round_trip(value, same);
    expect_cut_fails(value);
    expect_trailing_byte_fails(value);
    expect_len_mismatch_fails(value);
}

}

// --- SHUTDOWN ---

TEST(ProtocolDeserialize, ShutdownRoundTrip) {
    EXPECT_TRUE(SHUTDOWN::deserialize(SHUTDOWN{}.serialize()).has_value());
}

TEST(ProtocolDeserialize, ShutdownCutFails) {
    expect_cut_fails(SHUTDOWN{});
}

TEST(ProtocolDeserialize, ShutdownTrailingByteFails) {
    expect_trailing_byte_fails(SHUTDOWN{});
}

TEST(ProtocolDeserialize, ShutdownNonZeroLenFails) {
    // len = 1 with one payload byte: SHUTDOWN must have an empty payload
    std::vector<std::byte> frame{std::byte{0x08}, std::byte{0x01}, std::byte{0x00},
                                 std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};
    EXPECT_FALSE(SHUTDOWN::deserialize(frame).has_value());
}

// --- requests ---

TEST(ProtocolDeserialize, Create) {
    expect_decoder_is_strict(CREATE{.reply_path = "/tmp/reply", .topic = "user_events"},
        [](const CREATE& got, const CREATE& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
            EXPECT_EQ(got.topic, want.topic);
        });
}

TEST(ProtocolDeserialize, List) {
    expect_decoder_is_strict(LIST{.reply_path = "/tmp/reply"},
        [](const LIST& got, const LIST& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
        });
}

TEST(ProtocolDeserialize, ProduceOpen) {
    expect_decoder_is_strict(PRODUCE_OPEN{.reply_path = "/tmp/reply", .topic = "user_events"},
        [](const PRODUCE_OPEN& got, const PRODUCE_OPEN& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
            EXPECT_EQ(got.topic, want.topic);
        });
}

TEST(ProtocolDeserialize, Produce) {
    expect_decoder_is_strict(
        PRODUCE{.reply_path = "/tmp/reply", .topic = "user_events",
                .key = "user.create", .value = R"({"user":"reach","age":25})"},
        [](const PRODUCE& got, const PRODUCE& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
            EXPECT_EQ(got.topic, want.topic);
            EXPECT_EQ(got.key, want.key);
            EXPECT_EQ(got.value, want.value);
        });
}

TEST(ProtocolDeserialize, ProduceKeepsNullAndColonBytes) {
    using namespace std::string_literals;
    auto produce = PRODUCE{.reply_path = "/tmp/reply", .topic = "t",
                           .key = "a:b\0c"s, .value = "\0x:y\0"s};
    ASSERT_EQ(produce.key.size(), 5u);
    ASSERT_EQ(produce.value.size(), 5u);
    expect_round_trip(produce, [](const PRODUCE& got, const PRODUCE& want) {
        EXPECT_EQ(got.key, want.key);
        EXPECT_EQ(got.value, want.value);
    });
}

static void same_subscribe(const SUBSCRIBE& got, const SUBSCRIBE& want) {
    EXPECT_EQ(got.reply_path, want.reply_path);
    EXPECT_EQ(got.client_id, want.client_id);
    EXPECT_EQ(got.topic, want.topic);
    EXPECT_EQ(got.prefix, want.prefix);
    EXPECT_EQ(got.has_offset, want.has_offset);
    if (want.has_offset == 1)
        EXPECT_EQ(got.offset, want.offset);
}

TEST(ProtocolDeserialize, SubscribeWithoutOffset) {
    expect_decoder_is_strict(
        SUBSCRIBE{.reply_path = "/tmp/reply", .client_id = "client0", .topic = "user_events",
                  .prefix = "user.create", .has_offset = 0, .offset = 0},
        same_subscribe);
}

TEST(ProtocolDeserialize, SubscribeWithOffset) {
    expect_decoder_is_strict(
        SUBSCRIBE{.reply_path = "/tmp/reply", .client_id = "client0", .topic = "user_events",
                  .prefix = "user.create", .has_offset = 1, .offset = 0x01020304},
        same_subscribe);
}

TEST(ProtocolDeserialize, SubscribeExplicitZeroOffsetIsKept) {
    // PROTOCOL.md: an omitted offset and an explicit offset 0 are different requests
    auto decoded = SUBSCRIBE::deserialize(
        SUBSCRIBE{.reply_path = "/r", .client_id = "c", .topic = "t", .prefix = "",
                  .has_offset = 1, .offset = 0}.serialize());
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(decoded->has_offset, 1);
    EXPECT_EQ(decoded->offset, 0u);
}

TEST(ProtocolDeserialize, SubscribeHasOffsetOtherThanZeroOrOneFails) {
    // PROTOCOL.md: has_offset must be 0 or 1
    auto frame = SUBSCRIBE{.reply_path = "/r", .client_id = "c", .topic = "t", .prefix = "p",
                           .has_offset = 0, .offset = 0}.serialize();
    frame.back() = std::byte{0x02};   // has_offset is the last byte when it is 0
    EXPECT_FALSE(SUBSCRIBE::deserialize(frame).has_value());
}

TEST(ProtocolDeserialize, Commit) {
    expect_decoder_is_strict(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 4},
        [](const COMMIT& got, const COMMIT& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
            EXPECT_EQ(got.client_id, want.client_id);
            EXPECT_EQ(got.next_offset, want.next_offset);
        });
}

TEST(ProtocolDeserialize, Disconnect) {
    expect_decoder_is_strict(DISCONNECT{.reply_path = "", .client_id = "client0"},
        [](const DISCONNECT& got, const DISCONNECT& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
            EXPECT_EQ(got.client_id, want.client_id);
        });
}

TEST(ProtocolDeserialize, Info) {
    expect_decoder_is_strict(INFO{.reply_path = "/tmp/reply", .client_id = "client0"},
        [](const INFO& got, const INFO& want) {
            EXPECT_EQ(got.reply_path, want.reply_path);
            EXPECT_EQ(got.client_id, want.client_id);
        });
}

// --- RESPONSE ---

TEST(ProtocolDeserialize, Response) {
    expect_decoder_is_strict(RESPONSE{.request_type = 16, .status = 2, .text = "topic already exists"},
        [](const RESPONSE& got, const RESPONSE& want) {
            EXPECT_EQ(got.request_type, want.request_type);
            EXPECT_EQ(got.status, want.status);
            EXPECT_EQ(got.text, want.text);
        });
}

TEST(ProtocolDeserialize, ResponseEmptyText) {
    expect_round_trip(RESPONSE{.request_type = 17, .status = 0, .text = ""},
        [](const RESPONSE& got, const RESPONSE& want) {
            EXPECT_EQ(got.text, want.text);
        });
}
