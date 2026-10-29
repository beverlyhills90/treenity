#include <gtest/gtest.h>
import std;
import protocol;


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


TEST(ProtocolSHD,SHDMake){
    auto shd = SHUTDOWN::make();
    EXPECT_EQ(shd.type, static_cast<std::uint8_t>(TYPE::SHUTDOWN));
}


TEST(ProtocolSHD,SHDSerialize){
    auto shd = SHUTDOWN::make();
    auto payload = shd.serialize();
    EXPECT_EQ(payload[0],std::byte(std::uint8_t(TYPE::SHUTDOWN)));
    EXPECT_EQ(payload[1],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[2],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[3],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[4],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[5],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[6],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[7],std::byte(std::uint32_t(0)));
    EXPECT_EQ(payload[8],std::byte(std::uint32_t(0)));
}