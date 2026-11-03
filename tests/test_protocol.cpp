#include <gtest/gtest.h>
import std;
import protocol;
import readwrite;



TEST(Protocol,WriterU8){
    auto w = Writer{};
    w.u8(std::uint8_t(11));
    std::vector<std::byte> ref {std::byte(11)};
    EXPECT_EQ(w.buf,ref);
}


TEST(Protocol,WriterU32){
    auto w = Writer{};
    w.u32(std::uint32_t(255));
    std::vector<std::byte> ref{std::byte{0xFF}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};
    EXPECT_EQ(w.buf,ref);
}


TEST(Protocol,WriterStr){
    auto w = Writer{};
    w.str("hello");
    
    std::vector<std::byte> ref{std::byte{0x05}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{'h'}, std::byte{'e'}, std::byte{'l'},std::byte{'l'}, std::byte{'o'}};
    EXPECT_EQ(w.buf,ref);
}


TEST(Protocol,ReaderU8){
    std::vector<std::byte> buf{std::byte{0x05}, std::byte{0xFF}};
    auto r = Reader{};
    r.data = buf;

    EXPECT_EQ(r.u8(), std::uint8_t{0x05});
    EXPECT_EQ(r.u8(), std::uint8_t{0xFF});
    // nothing left
    EXPECT_EQ(r.u8(), std::nullopt);
}


TEST(Protocol,ReaderN){
    std::vector<std::byte> buf{std::byte{0x05}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
    std::byte{'h'}, std::byte{'e'}, std::byte{'l'}, std::byte{'l'}, std::byte{'o'}};
    auto r = Reader{};
    r.data = buf;

    auto len = r.u32();
    ASSERT_TRUE(len.has_value());
    EXPECT_EQ(*len, 5u);

    auto text = r.n(*len);
    ASSERT_TRUE(text.has_value());
    std::vector<std::byte> expected{std::byte{'h'}, std::byte{'e'}, std::byte{'l'}, std::byte{'l'}, std::byte{'o'}};
    EXPECT_EQ(std::vector<std::byte>(text->begin(), text->end()), expected);

    EXPECT_EQ(r.u8(), std::nullopt);
}

// --- MSG ---

static const auto subject_msg = MSG{.offset = 0, .key = "user.create", .value = R"({"user":"reach","age":25})"};

static auto as_bytes(std::initializer_list<unsigned char> list) -> std::vector<std::byte> {
    std::vector<std::byte> out;
    for (auto b : list)
        out.push_back(std::byte{b});
    return out;
}

static void expect_same(const MSG& got, const MSG& want) {
    EXPECT_EQ(got.offset, want.offset);
    EXPECT_EQ(got.key, want.key);
    EXPECT_EQ(got.value, want.value);
}

TEST(ProtocolMsg, MatchesProtocolExample){
    auto expected = as_bytes({
        0x01,                                                        // type = MSG
        0x30, 0x00, 0x00, 0x00,                                      // len = 48
        0x00, 0x00, 0x00, 0x00,                                      // offset = 0
        0x0B, 0x00, 0x00, 0x00,                                      // key_len = 11
        'u', 's', 'e', 'r', '.', 'c', 'r', 'e', 'a', 't', 'e',
        0x19, 0x00, 0x00, 0x00,                                      // value_len = 25
        '{', '"', 'u', 's', 'e', 'r', '"', ':', '"', 'r', 'e', 'a', 'c', 'h', '"', ',',
        '"', 'a', 'g', 'e', '"', ':', '2', '5', '}',
    });
    EXPECT_EQ(subject_msg.serialize(), expected);
}

TEST(ProtocolMsg, RoundTrip){
    auto decoded = MSG::deserialize(subject_msg.serialize());
    ASSERT_TRUE(decoded.has_value());
    expect_same(*decoded, subject_msg);
}

TEST(ProtocolMsg, RoundTripLargeOffset){
    auto msg = MSG{.offset = 0x01020304, .key = "k", .value = "v"};
    auto decoded = MSG::deserialize(msg.serialize());
    ASSERT_TRUE(decoded.has_value());
    expect_same(*decoded, msg);
}

TEST(ProtocolMsg, RoundTripEmptyKeyAndValue){
    auto msg = MSG{.offset = 7, .key = "", .value = ""};
    auto decoded = MSG::deserialize(msg.serialize());
    ASSERT_TRUE(decoded.has_value());
    expect_same(*decoded, msg);
}

TEST(ProtocolMsg, RoundTripNullAndColonBytes){
    using namespace std::string_literals;
    auto msg = MSG{.offset = 3, .key = "a:b\0c"s, .value = "\0x:y\0"s};
    ASSERT_EQ(msg.key.size(), 5u);
    ASSERT_EQ(msg.value.size(), 5u);
    auto decoded = MSG::deserialize(msg.serialize());
    ASSERT_TRUE(decoded.has_value());
    expect_same(*decoded, msg);
}

TEST(ProtocolMsg, CutAtAnyByteFails){
    auto frame = subject_msg.serialize();
    for (std::size_t size = 0; size < frame.size(); ++size){
        auto cut = std::span<const std::byte>(frame).first(size);
        EXPECT_FALSE(MSG::deserialize(cut).has_value()) << "cut to " << size << " bytes";
    }
}

TEST(ProtocolMsg, TrailingByteFails){
    auto frame = subject_msg.serialize();
    frame.push_back(std::byte{0x00});
    EXPECT_FALSE(MSG::deserialize(frame).has_value());
}

TEST(ProtocolMsg, LenNotMatchingFieldsFails){
    auto frame = subject_msg.serialize();
    frame[1] = std::byte{0x31};
    frame.push_back(std::byte{0x00});
    EXPECT_FALSE(MSG::deserialize(frame).has_value());
}

TEST(ProtocolMsg, LenAboveLimitFails){
    auto msg = MSG{.offset = 0, .key = std::string(1000, 'k'), .value = std::string(25, 'v')};
    EXPECT_FALSE(MSG::deserialize(msg.serialize()).has_value());
}


TEST(ProtocolSHD,SHDSerialize){
    auto shd = SHUTDOWN{};
    auto payload = shd.serialize();
    EXPECT_EQ(payload[0],std::byte(std::uint8_t(TYPE::SHUTDOWN)));
    EXPECT_EQ(payload[1],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[2],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[3],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[4],std::byte(std::uint32_t(0)));
}


TEST(ProtocolSHD,SHDDeserialize){
    std::vector<std::byte> shutdown{std::byte{0x08}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};
    auto shd = SHUTDOWN::deserialize(shutdown);
    EXPECT_TRUE(shd.has_value());
    EXPECT_EQ((*shd).type, static_cast<std::uint8_t>(TYPE::SHUTDOWN));
}

// --- serialize of the client <-> server frames ---
// Expected bytes follow PROTOCOL.md. `len` is written by hand in each test,
// so a wrong length in serialize() shows up here.
// Strings used: reply_path "/r" (2), topic "t", client_id "c", prefix "p",
// key "k", value "v" (1 byte each).

TEST(ProtocolSerialize, Create){
    auto expected = as_bytes({
        0x10,                       // type = CREATE
        0x0B, 0x00, 0x00, 0x00,     // len = 11
        0x02, 0x00, 0x00, 0x00, '/', 'r',
        0x01, 0x00, 0x00, 0x00, 't',
    });
    EXPECT_EQ((CREATE{.reply_path = "/r", .topic = "t"}).serialize(), expected);
}

TEST(ProtocolSerialize, List){
    auto expected = as_bytes({
        0x11,                       // type = LIST
        0x06, 0x00, 0x00, 0x00,     // len = 6
        0x02, 0x00, 0x00, 0x00, '/', 'r',
    });
    EXPECT_EQ((LIST{.reply_path = "/r"}).serialize(), expected);
}

TEST(ProtocolSerialize, ProduceOpen){
    auto expected = as_bytes({
        0x12,                       // type = PRODUCE_OPEN
        0x0B, 0x00, 0x00, 0x00,     // len = 11
        0x02, 0x00, 0x00, 0x00, '/', 'r',
        0x01, 0x00, 0x00, 0x00, 't',
    });
    EXPECT_EQ((PRODUCE_OPEN{.reply_path = "/r", .topic = "t"}).serialize(), expected);
}

TEST(ProtocolSerialize, Produce){
    auto expected = as_bytes({
        0x13,                       // type = PRODUCE
        0x15, 0x00, 0x00, 0x00,     // len = 21
        0x02, 0x00, 0x00, 0x00, '/', 'r',
        0x01, 0x00, 0x00, 0x00, 't',
        0x01, 0x00, 0x00, 0x00, 'k',
        0x01, 0x00, 0x00, 0x00, 'v',
    });
    EXPECT_EQ((PRODUCE{.reply_path = "/r", .topic = "t", .key = "k", .value = "v"}).serialize(), expected);
}

TEST(ProtocolSerialize, SubscribeWithoutOffset){
    auto expected = as_bytes({
        0x14,                       // type = SUBSCRIBE
        0x16, 0x00, 0x00, 0x00,     // len = 22
        0x02, 0x00, 0x00, 0x00, '/', 'r',
        0x01, 0x00, 0x00, 0x00, 'c',
        0x01, 0x00, 0x00, 0x00, 't',
        0x01, 0x00, 0x00, 0x00, 'p',
        0x00,                       // has_offset = 0, no offset follows
    });
    auto sub = SUBSCRIBE{.reply_path = "/r", .client_id = "c", .topic = "t", .prefix = "p",
                         .has_offset = 0, .offset = 0};
    EXPECT_EQ(sub.serialize(), expected);
}

TEST(ProtocolSerialize, SubscribeWithOffset){
    auto expected = as_bytes({
        0x14,                       // type = SUBSCRIBE
        0x1A, 0x00, 0x00, 0x00,     // len = 26
        0x02, 0x00, 0x00, 0x00, '/', 'r',
        0x01, 0x00, 0x00, 0x00, 'c',
        0x01, 0x00, 0x00, 0x00, 't',
        0x01, 0x00, 0x00, 0x00, 'p',
        0x01,                       // has_offset = 1
        0x04, 0x03, 0x02, 0x01,     // offset = 0x01020304
    });
    auto sub = SUBSCRIBE{.reply_path = "/r", .client_id = "c", .topic = "t", .prefix = "p",
                         .has_offset = 1, .offset = 0x01020304};
    EXPECT_EQ(sub.serialize(), expected);
}

TEST(ProtocolSerialize, Commit){
    auto expected = as_bytes({
        0x15,                       // type = COMMIT
        0x0D, 0x00, 0x00, 0x00,     // len = 13
        0x00, 0x00, 0x00, 0x00,     // empty reply_path
        0x01, 0x00, 0x00, 0x00, 'c',
        0x05, 0x00, 0x00, 0x00,     // next_offset = 5
    });
    EXPECT_EQ((COMMIT{.reply_path = "", .client_id = "c", .next_offset = 5}).serialize(), expected);
}

TEST(ProtocolSerialize, Disconnect){
    auto expected = as_bytes({
        0x16,                       // type = DISCONNECT
        0x09, 0x00, 0x00, 0x00,     // len = 9
        0x00, 0x00, 0x00, 0x00,     // empty reply_path
        0x01, 0x00, 0x00, 0x00, 'c',
    });
    EXPECT_EQ((DISCONNECT{.reply_path = "", .client_id = "c"}).serialize(), expected);
}

TEST(ProtocolSerialize, Info){
    auto expected = as_bytes({
        0x17,                       // type = INFO
        0x0B, 0x00, 0x00, 0x00,     // len = 11
        0x02, 0x00, 0x00, 0x00, '/', 'r',
        0x01, 0x00, 0x00, 0x00, 'c',
    });
    EXPECT_EQ((INFO{.reply_path = "/r", .client_id = "c"}).serialize(), expected);
}

TEST(ProtocolSerialize, Response){
    auto expected = as_bytes({
        0x20,                       // type = RESPONSE
        0x08, 0x00, 0x00, 0x00,     // len = 8
        0x14,                       // request_type = SUBSCRIBE (20)
        0x00,                       // status = 0, success
        0x02, 0x00, 0x00, 0x00, 'o', 'k',
    });
    EXPECT_EQ((RESPONSE{.request_type = 20, .status = 0, .text = "ok"}).serialize(), expected);
}
