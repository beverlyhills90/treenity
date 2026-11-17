#include <gtest/gtest.h>
import std;
import logger;


TEST(LoggerTest, FourThread){
    std::ostringstream out;
    auto sh_ptr = std::make_shared<Logger>(out);
    {
        std::vector<std::jthread> writers;
        for (int t = 0; t < 4; ++t)
            writers.emplace_back([&sh_ptr, t] { 
                for (int i = 0; i < 10000; ++i) {
                    sh_ptr->log(Level::Info, std::format("thread {}",t), std::to_string(i));
                }
            });
    }
}

TEST(LoggerTest,OneWrite){
    std::ostringstream out;
    std::string expected = "[INFO] test: a\n[WARN] test: b\n[ERROR] test: c\n";
    {
        Logger log_stream{out};
        ASSERT_TRUE(log_stream.log(Level::Info,  "test", "a"));
        ASSERT_TRUE(log_stream.log(Level::Warn,  "test", "b"));
        ASSERT_TRUE(log_stream.log(Level::Error, "test", "c"));
    }
    EXPECT_EQ(out.str(), expected);
}


TEST(LoggerTest, OneThread){
    std::ostringstream out;
    std::string expected;

    {
        Logger logger{out};
        for (int i = 0; i < 1000; ++i){
            const auto text = "msg " + std::to_string(i);
            ASSERT_TRUE(logger.log(Level::Info, "test", text));
            expected += LogRecord{.level = Level::Info, .source = "test", .text = text}.str();
        }
    } 

    EXPECT_EQ(out.str(), expected);
}


TEST(LoggerTest,LogAfterStop){
    std::ostringstream out;
    std::string expected;
    {
        Logger log_stream{out};
        const auto text = "msg " + std::to_string(1);
        ASSERT_TRUE(log_stream.log(Level::Info, "test", text));
        expected += LogRecord{.level = Level::Info, .source = "test", .text = text}.str();
        log_stream.stop();
        ASSERT_FALSE(log_stream.log(Level::Info, "test", text));
    }
    EXPECT_EQ(out.str(), expected);
}


TEST(LoggerTest,DoubleStop){
    std::ostringstream out;
    std::string expected;
    {
        Logger log_stream{out};
        const auto text = "msg " + std::to_string(1);
        ASSERT_TRUE(log_stream.log(Level::Info, "test", text));
        expected += LogRecord{.level = Level::Info, .source = "test", .text = text}.str();
        log_stream.stop();
        log_stream.stop();
        ASSERT_FALSE(log_stream.log(Level::Info, "test", text));
    }
    EXPECT_EQ(out.str(), expected);
}

