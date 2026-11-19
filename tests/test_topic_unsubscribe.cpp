#include <gtest/gtest.h>

import std;
import topic;
import hash_map;
import channel;
import protocol;
import logger;

namespace {

using Bytes = std::vector<std::byte>;
using ByteChannel = chan::Channel<Bytes>;

auto make_card(std::string prefix, std::shared_ptr<ByteChannel> channel) -> SubscriberCard{
	return SubscriberCard{
		.topic = "events",
		.offset = 0,
		.prefix = std::move(prefix),
		.ipc_path = "",
		.channel = std::move(channel)
	};
}

auto msg_bytes(std::uint32_t offset, std::string key, std::string value) -> Bytes{
	return MSG{.offset = offset, .key = std::move(key), .value = std::move(value)}.serialize();
}

auto drain(ByteChannel& channel) -> std::vector<Bytes>{
	channel.close();
	std::vector<Bytes> frames;
	while (auto frame = channel.receive())
		frames.push_back(std::move(*frame));
	return frames;
}

}

TEST(TopicUnsubscribe, UnsubscribedGetsNothing){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	auto control = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));
	ASSERT_TRUE(clients.insert("control", make_card("", control)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "control", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.x", .value = "v"}));
	// control (prefix "") is served before "user." subscribers, so wait for a later frame
	// that only control gets: by then the topic has finished delivering "user.x" to everyone.
	ASSERT_TRUE(topic.send_command(Produce{.key = "marker", .value = "m"}));

	const auto first = control->receive();
	const auto marker = control->receive();
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(marker.has_value());
	EXPECT_EQ(*first, msg_bytes(0, "user.x", "v"));
	EXPECT_EQ(*marker, msg_bytes(1, "marker", "m"));

	EXPECT_TRUE(drain(*a).empty());
}

TEST(TopicUnsubscribe, OthersOnSamePrefixKeepReceiving){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	auto b = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));
	ASSERT_TRUE(clients.insert("b", make_card("user.", b)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "b", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.x", .value = "v"}));

	const auto to_b = b->receive();
	ASSERT_TRUE(to_b.has_value());
	EXPECT_EQ(*to_b, msg_bytes(0, "user.x", "v"));

	EXPECT_TRUE(drain(*a).empty());
}

TEST(TopicUnsubscribe, DeliveredBeforeUnsubscribeStays){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	auto control = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));
	ASSERT_TRUE(clients.insert("control", make_card("", control)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "control", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.1", .value = "before"}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.2", .value = "after"}));

	const auto first = control->receive();
	const auto second = control->receive();
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	EXPECT_EQ(*first, msg_bytes(0, "user.1", "before"));
	EXPECT_EQ(*second, msg_bytes(1, "user.2", "after"));

	// Unsubscribe takes effect exactly where it stands in the topic's queue.
	EXPECT_EQ(drain(*a), std::vector<Bytes>{msg_bytes(0, "user.1", "before")});
}

TEST(TopicUnsubscribe, UnknownClientIsNoop){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto control = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("control", make_card("", control)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "control", .prefix = ""}));
	// "ghost" is neither in the trie nor in the hashmap; "nope." is not even a path in the trie.
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "ghost", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "ghost", .prefix = "nope."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "k", .value = "v"}));

	const auto frame = control->receive();
	ASSERT_TRUE(frame.has_value());
	EXPECT_EQ(*frame, msg_bytes(0, "k", "v"));
}

TEST(TopicUnsubscribe, UnsubscribeTwice){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	auto control = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));
	ASSERT_TRUE(clients.insert("control", make_card("", control)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "control", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.x", .value = "v"}));
	// control (prefix "") is served before "user." subscribers, so wait for a later frame
	// that only control gets: by then the topic has finished delivering "user.x" to everyone.
	ASSERT_TRUE(topic.send_command(Produce{.key = "marker", .value = "m"}));

	const auto first = control->receive();
	const auto marker = control->receive();
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(marker.has_value());
	EXPECT_EQ(*first, msg_bytes(0, "user.x", "v"));
	EXPECT_EQ(*marker, msg_bytes(1, "marker", "m"));

	EXPECT_TRUE(drain(*a).empty());
}

TEST(TopicUnsubscribe, ResubscribeAfterUnsubscribe){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	auto control = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));
	ASSERT_TRUE(clients.insert("control", make_card("", control)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "control", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.1", .value = "while away"}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.2", .value = "back"}));
	// control (prefix "") is served before "user." subscribers, so wait for a later frame
	// that only control gets: by then the topic has finished delivering "user.2" to a.
	ASSERT_TRUE(topic.send_command(Produce{.key = "marker", .value = "m"}));

	const auto first = control->receive();
	const auto second = control->receive();
	const auto marker = control->receive();
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	ASSERT_TRUE(marker.has_value());
	EXPECT_EQ(*second, msg_bytes(1, "user.2", "back"));
	EXPECT_EQ(*marker, msg_bytes(2, "marker", "m"));

	// Nothing while unsubscribed, exactly one copy after coming back.
	EXPECT_EQ(drain(*a), std::vector<Bytes>{msg_bytes(1, "user.2", "back")});
}

TEST(TopicUnsubscribe, SiblingPrefixSurvivesCleanup){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	auto b = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));
	ASSERT_TRUE(clients.insert("b", make_card("user.created", b)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "b", .prefix = "user.created"}));
	// a sits on a node that is on b's path: removing a must not prune b's branch.
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.created.1", .value = "v"}));

	const auto to_b = b->receive();
	ASSERT_TRUE(to_b.has_value());
	EXPECT_EQ(*to_b, msg_bytes(0, "user.created.1", "v"));

	EXPECT_TRUE(drain(*a).empty());
}

TEST(TopicUnsubscribe, WrongPrefixDoesNotUnsubscribe){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto a = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("a", make_card("user.", a)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "a", .prefix = "user."}));
	// The prefix must be the one `a` subscribed with; any other one misses in the trie.
	ASSERT_TRUE(topic.send_command(Unsubscribe{.client_id = "a", .prefix = "order."}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.x", .value = "v"}));

	const auto frame = a->receive();
	ASSERT_TRUE(frame.has_value());
	EXPECT_EQ(*frame, msg_bytes(0, "user.x", "v"));
}
