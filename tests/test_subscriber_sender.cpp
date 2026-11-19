#include <gtest/gtest.h>
#include <cerrno>
#include <stdlib.h>

import std;
import fifo;
import subscriber_sender;
import protocol;
import logger;


class FIFO : public testing::Test {
protected:
        std::filesystem::path directory;
        std::string path;

        void SetUp() override {
                std::error_code error;
                const auto temporary_root = std::filesystem::temp_directory_path(error);
                ASSERT_FALSE(error) << error.message();

                std::string pattern = (temporary_root / "treenity-fifo-tests-XXXXXX").string();
                const char* created_directory = mkdtemp(pattern.data());
                ASSERT_NE(created_directory, nullptr)
                        << std::error_code(errno, std::generic_category()).message();

                directory = created_directory;
                path = (directory / "channel").string();
        }

        void TearDown() override {
                if (!directory.empty()) {
                        std::error_code error;
                        std::filesystem::remove_all(directory, error);
                        EXPECT_FALSE(error) << error.message();
                }
        }

        void OpenNonblockingPair(Fifo& reader, Fifo& writer) {
                        const auto created = reader.create_channel(path);
                        ASSERT_TRUE(created.has_value()) << created.error().message();
                        const auto reader_opened = reader.open_channel(path, true);
                        ASSERT_TRUE(reader_opened.has_value()) << reader_opened.error().message();
                        const auto writer_opened = writer.open_channel(path, true);
                        ASSERT_TRUE(writer_opened.has_value()) << writer_opened.error().message();
        }
};

TEST_F(FIFO,SingleOne){
    Fifo reader{{.read = true, .owner = true}};
    ASSERT_TRUE(reader.create_channel(path));
    ASSERT_TRUE(reader.open_channel(path, true)) ;
    auto msg = MSG{.offset=1,.key="test",.value="value0"};
    Logger logger{std::cerr};   // must outlive the Sender, so it is declared first
    {
        auto sender = Sender::create(path, logger);
        ASSERT_TRUE(sender.has_value()) << sender.error().message();
        (*sender)->channel()->send(msg.serialize());
    }
    std::array<std::byte,64> buf;
    std::vector<std::byte> result;
    for(;;){
        auto n = reader.read_from_channel(buf);
        ASSERT_TRUE(n.has_value()) << n.error().message();
        if (*n == 0)
            break;
        auto sub = std::span(buf).first(*n);
        result.insert(result.end(), sub.begin(), sub.end());
    }
    auto  expected = msg.serialize();
    auto shd = SHUTDOWN{}.serialize();
    expected.insert(expected.end(),shd.begin(),shd.end());
    ASSERT_EQ(result, expected);
    
    
}