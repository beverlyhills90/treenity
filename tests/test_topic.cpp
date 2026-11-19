#include <gtest/gtest.h>
import std;

import topic;
import msgs;
import hash_map;
import logger;


TEST(TestSingleTopic,CreateDeleteOk){
    std::shared_ptr<msg::Journal> j;
    {
        Logger logger{std::cerr};
        HashMap<SubscriberCard> clients{};
        auto topic = Topic("test", clients, logger);
        j = topic.get_journalptr();
    }
    EXPECT_EQ(j->next_offset(),0);
}

const auto create_reach = msg::Message{"user.create", R"({"user":"reach","age":25})"};
const auto update_norminet = msg::Message{"user.update", R"({"user":"norminet","age":42})"};
const auto delete_froz = msg::Message{"user.delete", R"({"user":"froz","age":24})"};

TEST(TestSingleTopic,Send3Commands){
    std::shared_ptr<msg::Journal> j;
    {
        Logger logger{std::cerr};
        HashMap<SubscriberCard> clients{};
        auto topic = Topic("test", clients, logger);
        j = topic.get_journalptr();
        topic.send_command(TopicCommand{Produce{"user.create", R"({"user":"reach","age":25})"}});
        topic.send_command(TopicCommand{Produce{"user.update", R"({"user":"norminet","age":42})"}});
        topic.send_command(TopicCommand{Produce{"user.delete", R"({"user":"froz","age":24})"}});
    }
    EXPECT_EQ(j->next_offset(),3);
    
}

TEST(TestSingleTopic,SendCommandAfterStop){
    std::shared_ptr<msg::Journal> j;
    {
        Logger logger{std::cerr};
        HashMap<SubscriberCard> clients{};
        auto topic = Topic("test", clients, logger);
        j = topic.get_journalptr();
        topic.send_command(TopicCommand{Produce{"user.create", R"({"user":"reach","age":25})"}});
        auto sended = topic.send_command(TopicCommand{Produce{"user.update", R"({"user":"norminet","age":42})"}});
        EXPECT_TRUE(sended);
        topic.stop();
        sended = topic.send_command(TopicCommand{Produce{"user.delete", R"({"user":"froz","age":24})"}});
        EXPECT_FALSE(sended);
    }
    auto expected_vector = std::vector<msg::Entry>{{0, create_reach},{1,update_norminet}};
    EXPECT_EQ(j->next_offset(),2);
    EXPECT_EQ(expected_vector, j->repeat_history(0, 3, "user"));
}

TEST(TestSingleTopic,StopTwice){
    {
        Logger logger{std::cerr};
        HashMap<SubscriberCard> clients{};
        auto topic = Topic("test", clients, logger);
        topic.stop();
        topic.stop();
    }   
}