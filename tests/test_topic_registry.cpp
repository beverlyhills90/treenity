#include <gtest/gtest.h>

import topic;
import std;
import topic_registry;
import protocol;

TEST(TOPICREGISTRY, EmptySearch){
	TopicRegistry registry;
	const auto res = registry.find_topic("test_topic");
	EXPECT_EQ(res, nullptr);
}

TEST(TOPICREGISTRY, CreateTopics){
	TopicRegistry registry;
	for(int i = 0; i < 5; i++){
		const auto prefix = std::to_string(i);
		const auto res = registry.register_topic("test_topic_" + prefix);
		ASSERT_EQ(res.value(), 1);
	}
	std::vector<std::string> topics_name;
	for (int i =0; i < 5; i++){
		const auto prefix = std::to_string(i);
		const auto res = registry.find_topic("test_topic_" + prefix);
		ASSERT_NE(res, nullptr);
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
	TopicRegistry registry;
	auto res = registry.register_topic("test_topic");
	ASSERT_EQ(res.value(), 1);
	res = registry.register_topic("test_topic");
	EXPECT_FALSE(res.has_value());
}


