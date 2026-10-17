#include <gtest/gtest.h>
import std;
import msgs;

TEST(JournalTest,ReadMsgFromEmptyJournal){
    auto journal = msg::Journal{};
    EXPECT_FALSE(journal.read_msg(0).has_value());
}

// the producer example from the subject: offsets 0..3
const auto create_reach      = msg::Message{"user.create", R"({"user":"reach","age":25})"};
const auto update_norminet   = msg::Message{"user.update", R"({"user":"norminet","age":42})"};
const auto delete_froz       = msg::Message{"user.delete", R"({"user":"froz","age":24})"};
const auto create_moulinette = msg::Message{"user.create", R"({"user":"moulinette","age":1337})"};

void create_example(msg::Journal& journal){
    for (const auto& m : {create_reach, update_norminet, delete_froz, create_moulinette})
        journal.add(m.key, m.value);
}

TEST(JournalTest,AddReturnsSequentialOffsets){
    auto journal = msg::Journal{};
    EXPECT_EQ(journal.add(create_reach.key, create_reach.value), 0);
    EXPECT_EQ(journal.add(update_norminet.key, update_norminet.value), 1);
    EXPECT_EQ(journal.add(delete_froz.key, delete_froz.value), 2);
}

TEST(JournalTest,NextOffsetOfEmptyJournal){
    auto journal = msg::Journal{};
    EXPECT_EQ(journal.next_offset(), 0u);
}

TEST(JournalTest,NextOffsetAfterAdds){
    auto journal = msg::Journal{};
    create_example(journal);
    EXPECT_EQ(journal.next_offset(), 4u);
}

TEST(JournalTest,ReadReturnsAdded){
    auto journal = msg::Journal{};
    create_example(journal);
    auto read_return = journal.read_msg(1);
    ASSERT_TRUE(read_return.has_value());
    EXPECT_EQ(*read_return, update_norminet);
}

//should not segfault
TEST(JournalTest,ReadBeyond){
    auto journal = msg::Journal{};
    create_example(journal);
    EXPECT_FALSE(journal.read_msg(4).has_value());
    EXPECT_FALSE(journal.read_msg(100).has_value());
}

TEST(JournalTest, KeepsNullBytes){
    using namespace std::string_literals;
    auto journal = msg::Journal{};
    auto key   = "\0user.create\0"s;
    auto value = "{\"user\":\0\"reach\"}"s;

    ASSERT_EQ(key.size(), 13u);
    ASSERT_EQ(value.size(), 17u);

    auto ret = journal.add(key, value);
    EXPECT_EQ(ret, 0);

    auto read_return = journal.read_msg(0);
    ASSERT_TRUE(read_return.has_value());
    auto expected_msg = msg::Message{key, value};
    EXPECT_EQ(*read_return, expected_msg);
}

// repeat_history(start, end, prefix) reads [start, end): end is NOT included

TEST(JournalTest,RepeatFiltersByPrefix){
    auto journal = msg::Journal{};
    create_example(journal);
    auto expected_vector = std::vector<msg::Entry>{{0, create_reach}, {3, create_moulinette}};
    EXPECT_EQ(journal.repeat_history(0, 4, "user.create"), expected_vector);
}

TEST(JournalTest,RepeatFromMiddle){
    auto journal = msg::Journal{};
    create_example(journal);
    auto expected_vector = std::vector<msg::Entry>{{3, create_moulinette}};
    EXPECT_EQ(journal.repeat_history(2, 4, "user.create"), expected_vector);
}

TEST(JournalTest,RepeatEndIsExcluded){
    auto journal = msg::Journal{};
    create_example(journal);
    // offset 3 is the end, so create_moulinette must not be there
    auto expected_vector = std::vector<msg::Entry>{{0, create_reach}};
    EXPECT_EQ(journal.repeat_history(0, 3, "user.create"), expected_vector);
}

TEST(JournalTest,RepeatWithEmptyPrefix){
    auto journal = msg::Journal{};
    create_example(journal);
    auto expected_vector = std::vector<msg::Entry>{{1, update_norminet}, {2, delete_froz}, {3, create_moulinette}};
    EXPECT_EQ(journal.repeat_history(1, 4, ""), expected_vector);
}

TEST(JournalTest,RepeatWithOffsetAfterLast){
    auto journal = msg::Journal{};
    create_example(journal);
    EXPECT_TRUE(journal.repeat_history(10, 200, "").empty());
}


TEST(JournalTest,MultithreadingTsan){
    std::latch start{2};
    auto journal = msg::Journal{};
    {
    //consumer
        std::jthread worker([&journal,&start](){
            start.arrive_and_wait();
            std::uint32_t i = 0;
            for (;;){
                if (i == 100000)
                    break;
                if(auto ms = journal.read_msg(i);ms){
                    i++;
                    if (i % 1000 == 0){
                        journal.next_offset();
                        journal.repeat_history(i - 1000,journal.next_offset(),"");
                    }
                }
                else {
                    std::this_thread::sleep_for(std::chrono::microseconds(10));
                }
                
            } 
        });
        
    //producer
        start.arrive_and_wait();
        for (std::size_t i = 0; i <= 100000;++i){
            journal.add("", std::format("{}",i));
        }
    }
}