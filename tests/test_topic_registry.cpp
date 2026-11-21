#include <gtest/gtest.h>

import topic;
import std;
import topic_registry;
import protocol;
import hash_map;
import logger;
import channel;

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

// --- stop_all: first step of the server shutdown (PROTOCOL.md:400-402) ---

namespace {

using Bytes = std::vector<std::byte>;
using ByteChannel = chan::Channel<Bytes>;

auto subscriber_card(const std::string& topic, std::shared_ptr<ByteChannel> channel) -> SubscriberCard{
	return SubscriberCard{
		.topic = topic,
		.offset = 0,
		.prefix = "",
		.ipc_path = "",
		.channel = std::move(channel)
	};
}

// Takes everything already in the channel without waiting: closes it first, so
// receive() returns what is left and then nullopt.
auto take_all(ByteChannel& channel) -> std::vector<Bytes>{
	channel.close();
	std::vector<Bytes> out;
	while (auto frame = channel.receive())
		out.push_back(std::move(*frame));
	return out;
}

}

// The Senders write SHUTDOWN right after the topics are stopped, so stop_all()
// may return only when every queued command has been handled: a MSG delivered
// later would come after SHUTDOWN.
TEST(TOPICREGISTRY, StopAllDeliversQueuedMessagesBeforeReturning){
	constexpr std::uint32_t messages = 500;
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	std::array<std::shared_ptr<ByteChannel>, 3> channels;

	for (std::size_t t = 0; t < channels.size(); ++t){
		const auto topic_name = std::format("topic{}", t);
		const auto client_id = std::format("client{}", t);
		channels[t] = std::make_shared<ByteChannel>();
		ASSERT_EQ(registry.register_topic(topic_name, clients), 0);
		ASSERT_TRUE(clients.insert(client_id, subscriber_card(topic_name, channels[t])));
		auto* topic = registry.find_topic(topic_name);
		ASSERT_NE(topic, nullptr);
		ASSERT_TRUE(topic->send_command(Subscribe{.client_id = client_id, .prefix = ""}));
		for (std::uint32_t m = 0; m < messages; ++m)
			ASSERT_TRUE(topic->send_command(Produce{.key = "k", .value = std::to_string(m)}));
	}

	registry.stop_all();

	for (std::size_t t = 0; t < channels.size(); ++t){
		const auto got = take_all(*channels[t]);
		ASSERT_EQ(got.size(), messages) << "topic " << t;
		for (std::uint32_t m = 0; m < messages; ++m)
			EXPECT_EQ(got[m], (MSG{.offset = m, .key = "k", .value = std::to_string(m)}.serialize()))
				<< "topic " << t << ", message " << m;
	}
}

// After stop_all() a request that is still in flight must not reach a topic.
TEST(TOPICREGISTRY, StopAllRejectsNewCommands){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	ASSERT_EQ(registry.register_topic("a", clients), 0);
	ASSERT_EQ(registry.register_topic("b", clients), 0);

	registry.stop_all();

	for (const auto* name : {"a", "b"}){
		auto* topic = registry.find_topic(name);
		ASSERT_NE(topic, nullptr) << name;
		EXPECT_FALSE(topic->send_command(Produce{.key = "k", .value = "v"})) << name;
		EXPECT_FALSE(topic->send_command(Subscribe{.client_id = "c", .prefix = ""})) << name;
	}
}

// Topics stay listed: LIST and INFO may still be asked while the server stops.
TEST(TOPICREGISTRY, StopAllKeepsTopicsListed){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	TopicRegistry registry{logger};
	ASSERT_EQ(registry.register_topic("events", clients), 0);

	registry.stop_all();

	EXPECT_NE(registry.find_topic("events"), nullptr);
	EXPECT_EQ(registry.get_topics_list(), std::vector<std::string>{"events"});
}

TEST(TOPICREGISTRY, StopAllWithoutTopics){
	Logger logger{std::cerr};   // outlives the registry
	TopicRegistry registry{logger};
	registry.stop_all();
	EXPECT_TRUE(registry.get_topics_list().empty());
}

// main may call it explicitly and then the destructor stops the topics again.
TEST(TOPICREGISTRY, StopAllTwiceThenDestroy){
	Logger logger{std::cerr};   // outlives the registry and its topics
	HashMap<SubscriberCard> clients{};
	{
		TopicRegistry registry{logger};
		ASSERT_EQ(registry.register_topic("events", clients), 0);
		registry.stop_all();
		registry.stop_all();
	}
	SUCCEED();
}


