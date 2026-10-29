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


// "hello" as Writer::str writes it: u32 length, then the bytes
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
    // std::span has no operator==, so compare its bytes as a vector
    EXPECT_EQ(std::vector<std::byte>(text->begin(), text->end()), expected);

    // everything was read
    EXPECT_EQ(r.u8(), std::nullopt);
}