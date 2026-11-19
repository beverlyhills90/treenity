#include <gtest/gtest.h>

import topic;
import std;
import topic_registry;
import protocol;
import hash_map;
import logger;

TEST(TOPICREGISTRY, EmptySearch){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	const auto res = registry.find_topic("test_topic");
	EXPECT_FALSE(res);
}

TEST(TOPICREGISTRY, CreateTopics){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	for(int i = 0; i < 5; i++){
		const auto prefix = std::to_string(i);
		const auto res = registry.register_topic("test_topic_" + prefix, clients);
		ASSERT_EQ(res, 0);
	}
	std::vector<std::string> topics_name;
	for (int i =0; i < 5; i++){
		const auto prefix = std::to_string(i);
		const auto res = registry.find_topic("test_topic_" + prefix);
		ASSERT_TRUE(res);
		topics_name.push_back("test_topic_" + prefix);
	}
	const auto search_res = registry.get_topics_list();
	ASSERT_EQ(search_res.size(), topics_name.size());
	for (const auto &name : search_res){
		auto it = std::ranges::find(topics_name, name);
		EXPECT_TRUE(it != topics_name.end());
	}

}

TEST(TOPICREGISTRY, DoubleName){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	auto res = registry.register_topic("test_topic", clients);
	EXPECT_EQ(res, 0);
	auto new_res = registry.register_topic("test_topic", clients);
	EXPECT_EQ(new_res, 2);
}

TEST(TOPICREGISTRY, SingleCharacterNameAccepted){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	const std::string name = "a";
	ASSERT_EQ(registry.register_topic(name, clients), 0);
	EXPECT_NE(registry.find_topic(name), nullptr);
	EXPECT_EQ(registry.get_topics_list(), std::vector<std::string>{name});
}

TEST(TOPICREGISTRY, MaximumLengthNameAccepted){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	const std::string name(32, 'a');
	ASSERT_EQ(registry.register_topic(name, clients), 0);
	EXPECT_NE(registry.find_topic(name), nullptr);
	EXPECT_EQ(registry.get_topics_list(), std::vector<std::string>{name});
}

TEST(TOPICREGISTRY, EmptyNameRejected){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	EXPECT_EQ(registry.register_topic("", clients), 1);
	EXPECT_EQ(registry.find_topic(""), nullptr);
	EXPECT_TRUE(registry.get_topics_list().empty());
}

TEST(TOPICREGISTRY, NameOverMaximumLengthRejected){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	const std::string name(33, 'a');
	EXPECT_EQ(registry.register_topic(name, clients), 1);
	EXPECT_EQ(registry.find_topic(name), nullptr);
	EXPECT_TRUE(registry.get_topics_list().empty());
}


